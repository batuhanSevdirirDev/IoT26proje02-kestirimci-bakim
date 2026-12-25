using System.Text;
using System.Text.Json;
using Iot26.Contracts;
using Iot26.Server.Ingest;

namespace Iot26.Server.Tests;

/// <summary>Cihazdan gelen mesajların okunması ve denetlenmesi.</summary>
public class PayloadValidatorTests
{
    private const string ValidTelemetry =
        """{"seq":1234,"ts":1734480000123,"vib_rms_g":0.042,"current_ma":187.5,"temp_c":31.6,"pwm":60,"state":"normal"}""";

    private static byte[] Utf8(string text) => Encoding.UTF8.GetBytes(text);

    // ---------- telemetry ----------

    [Fact]
    public void Telemetry_Valid_IsParsedWithAllFields()
    {
        bool ok = PayloadValidator.TryParseTelemetry(Utf8(ValidTelemetry), out TelemetryPayload? telemetry, out string? error);

        Assert.True(ok, error);
        Assert.Equal(1234, telemetry!.Seq);
        Assert.Equal(1734480000123, telemetry.Ts);
        Assert.Equal(0.042, telemetry.VibRmsG);
        Assert.Equal(187.5, telemetry.CurrentMa);
        Assert.Equal(31.6, telemetry.TempC);
        Assert.Equal(60, telemetry.Pwm);
        Assert.Equal("normal", telemetry.State);
    }

    [Fact]
    public void Telemetry_WithoutOptionalFields_IsAccepted()
    {
        // seq, ts ve pwm isteğe bağlıdır.
        string json = """{"vib_rms_g":0.04,"current_ma":180,"temp_c":30,"state":"calibrating"}""";

        Assert.True(PayloadValidator.TryParseTelemetry(Utf8(json), out _, out string? error), error);
    }

    [Fact]
    public void Telemetry_WithUnknownExtraFields_IsAccepted()
    {
        string json = """{"vib_rms_g":0.04,"current_ma":180,"temp_c":30,"state":"normal","rssi":-61,"fw":"1.2.0"}""";

        Assert.True(PayloadValidator.TryParseTelemetry(Utf8(json), out _, out string? error), error);
    }

    [Theory]
    [InlineData("vib_rms_g")]
    [InlineData("current_ma")]
    [InlineData("temp_c")]
    [InlineData("state")]
    public void Telemetry_MissingRequiredField_IsRejected(string fieldToRemove)
    {
        string json = RemoveField(ValidTelemetry, fieldToRemove);

        bool ok = PayloadValidator.TryParseTelemetry(Utf8(json), out _, out string? error);

        Assert.False(ok);
        Assert.Contains(fieldToRemove, error);
    }

    [Theory]
    [InlineData("""{"vib_rms_g":"0.04","current_ma":180,"temp_c":30,"state":"normal"}""")]  // sayı yerine metin
    [InlineData("""{"vib_rms_g":0.04,"current_ma":180,"temp_c":30,"state":1}""")]          // metin yerine sayı
    [InlineData("""{"vib_rms_g":0.04,"current_ma":180,"temp_c":30,"state":"normal","seq":1.5}""")] // tam sayı yerine ondalık
    [InlineData("""{"vib_rms_g":0.04,"current_ma":180,"temp_c":NaN,"state":"normal"}""")] // JSON'da NaN yoktur
    public void Telemetry_WrongType_IsRejected(string json)
    {
        Assert.False(PayloadValidator.TryParseTelemetry(Utf8(json), out _, out _));
    }

    [Theory]
    [InlineData("""{"vib_rms_g":0.04,"current_ma":180,"temp_c":250.1,"state":"normal"}""")] // sıcaklık üst sınırın üstünde
    [InlineData("""{"vib_rms_g":0.04,"current_ma":180,"temp_c":-50.1,"state":"normal"}""")] // sıcaklık alt sınırın altında
    [InlineData("""{"vib_rms_g":0.04,"current_ma":-0.1,"temp_c":30,"state":"normal"}""")]   // negatif akım
    [InlineData("""{"vib_rms_g":-0.01,"current_ma":180,"temp_c":30,"state":"normal"}""")]   // negatif titreşim
    [InlineData("""{"vib_rms_g":0.04,"current_ma":180,"temp_c":30,"state":"broken"}""")]    // tanınmayan durum
    [InlineData("""{"vib_rms_g":0.04,"current_ma":180,"temp_c":30,"state":"normal","pwm":101}""")]
    [InlineData("""{"vib_rms_g":0.04,"current_ma":180,"temp_c":30,"state":"normal","seq":-1}""")]
    [InlineData("""{"vib_rms_g":0.04,"current_ma":180,"temp_c":30,"state":"normal","ts":-5}""")]
    public void Telemetry_UnreasonableValue_IsRejected(string json)
    {
        Assert.False(PayloadValidator.TryParseTelemetry(Utf8(json), out _, out _));
    }

    [Theory]
    [InlineData("""{"vib_rms_g":0.04,"current_ma":180,"temp_c":250,"state":"normal"}""")]
    [InlineData("""{"vib_rms_g":0.04,"current_ma":0,"temp_c":-50,"state":"normal"}""")]
    public void Telemetry_ValuesExactlyOnTheLimits_AreAccepted(string json)
    {
        Assert.True(PayloadValidator.TryParseTelemetry(Utf8(json), out _, out string? error), error);
    }

    [Theory]
    [InlineData("")]
    [InlineData("null")]
    [InlineData("{not json")]
    [InlineData("[1,2,3]")]
    [InlineData("online")]
    public void Telemetry_BrokenJson_IsRejectedWithoutException(string text)
    {
        Assert.False(PayloadValidator.TryParseTelemetry(Utf8(text), out _, out string? error));
        Assert.False(string.IsNullOrEmpty(error));
    }

    // ---------- telemetry: arızalı sensör ----------

    [Theory]
    [InlineData("vib_rms_g", "vibration")]
    [InlineData("current_ma", "current")]
    [InlineData("temp_c", "temperature")]
    public void Telemetry_FaultySensorWithoutValue_IsAccepted_AndOnlyItsValueIsEmpty(string missingField, string faultySensor)
    {
        string json = WithFaults(RemoveField(ValidTelemetry, missingField), $"[\"{faultySensor}\"]");

        bool ok = PayloadValidator.TryParseTelemetry(Utf8(json), out TelemetryPayload? telemetry, out string? error);

        Assert.True(ok, error);
        Assert.Equal(faultySensor == SensorNames.Vibration ? null : 0.042, telemetry!.VibRmsG);
        Assert.Equal(faultySensor == SensorNames.Current ? null : 187.5, telemetry.CurrentMa);
        Assert.Equal(faultySensor == SensorNames.Temperature ? null : 31.6, telemetry.TempC);
        Assert.Equal([faultySensor], telemetry.SensorFaults);
    }

    [Theory]
    [InlineData("vibration")]
    [InlineData("current")]
    [InlineData("temperature")]
    public void Telemetry_FaultySensorWithValue_ValueIsDiscarded(string faultySensor)
    {
        // Eski cihaz yazılımı arıza süresince son geçerli değeri göndermeye devam eder. Bu değer ölçüm sayılmamalı.
        string json = WithFaults(ValidTelemetry, $"[\"{faultySensor}\"]");

        bool ok = PayloadValidator.TryParseTelemetry(Utf8(json), out TelemetryPayload? telemetry, out string? error);

        Assert.True(ok, error);
        Assert.Equal(faultySensor == SensorNames.Vibration ? null : 0.042, telemetry!.VibRmsG);
        Assert.Equal(faultySensor == SensorNames.Current ? null : 187.5, telemetry.CurrentMa);
        Assert.Equal(faultySensor == SensorNames.Temperature ? null : 31.6, telemetry.TempC);
    }

    [Fact]
    public void Telemetry_FaultySensorWithUnreasonableValue_IsAccepted()
    {
        // Arızalı sensörün değeri kullanılmadığı için aralık denetiminden de geçmez.
        string json = """
            {"vib_rms_g":-1,"current_ma":-5,"temp_c":999,"state":"normal","sensor_faults":["vibration","current","temperature"]}
            """;

        bool ok = PayloadValidator.TryParseTelemetry(Utf8(json), out TelemetryPayload? telemetry, out string? error);

        Assert.True(ok, error);
        Assert.Null(telemetry!.VibRmsG);
        Assert.Null(telemetry.CurrentMa);
        Assert.Null(telemetry.TempC);
    }

    [Fact]
    public void Telemetry_AllSensorsFaulty_WithoutAnyValue_IsAccepted()
    {
        // Üç sensör de çalışmasa bile cihazın kendisi çalışıyor; mesaj reddedilirse panel cihazı çevrimdışı gösterir.
        string json = """{"seq":3,"state":"calibrating","sensor_faults":["vibration","current","temperature"]}""";

        Assert.True(PayloadValidator.TryParseTelemetry(Utf8(json), out _, out string? error), error);
    }

    [Theory]
    [InlineData("vib_rms_g", "current")]
    [InlineData("current_ma", "temperature")]
    [InlineData("temp_c", "vibration")]
    public void Telemetry_MissingValueOfSensorNotInFaultList_IsRejected(string missingField, string otherFaultySensor)
    {
        string json = WithFaults(RemoveField(ValidTelemetry, missingField), $"[\"{otherFaultySensor}\"]");

        bool ok = PayloadValidator.TryParseTelemetry(Utf8(json), out _, out string? error);

        Assert.False(ok);
        Assert.Contains(missingField, error);
    }

    [Theory]
    [InlineData("""["pressure"]""")]              // tanınmayan sensör
    [InlineData("""["Vibration"]""")]             // büyük harf
    [InlineData("""["vibration","tempereture"]""")] // yazım hatası
    [InlineData("""[null]""")]
    [InlineData("""[1]""")]
    [InlineData("\"vibration\"")]                 // liste yerine metin
    public void Telemetry_InvalidFaultList_IsRejected(string faultList)
    {
        Assert.False(PayloadValidator.TryParseTelemetry(Utf8(WithFaults(ValidTelemetry, faultList)), out _, out string? error));
        Assert.False(string.IsNullOrEmpty(error));
    }

    [Theory]
    [InlineData("[]")]
    [InlineData("null")]
    public void Telemetry_EmptyFaultList_MeansEveryValueIsStillRequired(string faultList)
    {
        Assert.True(PayloadValidator.TryParseTelemetry(Utf8(WithFaults(ValidTelemetry, faultList)), out _, out string? error), error);
        Assert.False(PayloadValidator.TryParseTelemetry(
            Utf8(WithFaults(RemoveField(ValidTelemetry, "temp_c"), faultList)), out _, out _));
    }

    /// <summary>
    /// Bu metinler cihaz yazılımının ürettiği mesajların aynısıdır. firmware/test/test_device_app içindeki testler,
    /// cihazın tam olarak bu metinleri ürettiğini denetler. Biri değişirse diğeri de değiştirilmelidir.
    /// </summary>
    [Theory]
    [InlineData("""{"seq":7,"ts":1797788891605,"vib_rms_g":0.0421,"current_ma":187.5,"temp_c":31.62,"pwm":60,"state":"normal"}""")]
    [InlineData("""{"seq":7,"ts":1797788891605,"current_ma":187.5,"temp_c":31.62,"pwm":60,"state":"normal","sensor_faults":["vibration"]}""")]
    [InlineData("""{"seq":7,"ts":1797788891605,"pwm":60,"state":"normal","sensor_faults":["vibration","current","temperature"]}""")]
    public void Telemetry_MessagesProducedByDeviceFirmware_AreAccepted(string json)
    {
        Assert.True(PayloadValidator.TryParseTelemetry(Utf8(json), out _, out string? error), error);
    }

    // ---------- alarm ----------

    [Fact]
    public void Alarm_Valid_IsParsed()
    {
        string json = """{"ts":1734480000123,"type":"vibration","event":"start","value":0.31,"threshold":0.12}""";

        bool ok = PayloadValidator.TryParseAlarm(Utf8(json), out AlarmPayload? alarm, out string? error);

        Assert.True(ok, error);
        Assert.Equal("vibration", alarm!.Type);
        Assert.Equal("start", alarm.Event);
        Assert.Equal(0.31, alarm.Value);
        Assert.Equal(0.12, alarm.Threshold);
    }

    [Theory]
    [InlineData("""{"type":"offline","event":"start"}""")]     // çevrimdışı olmak bir alarm türü değildir
    [InlineData("""{"type":"pressure","event":"start"}""")]    // tanınmayan tür
    [InlineData("""{"type":"vibration","event":"pause"}""")]   // tanınmayan olay
    [InlineData("""{"event":"start"}""")]                      // tür eksik
    [InlineData("""{"type":"vibration"}""")]                   // olay eksik
    public void Alarm_Invalid_IsRejected(string json)
    {
        Assert.False(PayloadValidator.TryParseAlarm(Utf8(json), out _, out _));
    }

    // ---------- status ----------

    [Theory]
    [InlineData("online", "online")]
    [InlineData("offline", "offline")]
    [InlineData("online\n", "online")] // baştaki ve sondaki boşluklar atılır
    public void Status_Valid_IsParsed(string text, string expected)
    {
        Assert.True(PayloadValidator.TryParseStatus(Utf8(text), out string? status, out _));
        Assert.Equal(expected, status);
    }

    [Theory]
    [InlineData("")]
    [InlineData("ONLINE")]
    [InlineData("\"online\"")]
    [InlineData("1")]
    public void Status_Invalid_IsRejected(string text)
    {
        Assert.False(PayloadValidator.TryParseStatus(Utf8(text), out _, out _));
    }

    [Fact]
    public void Status_InvalidUtf8_IsRejectedWithoutException()
    {
        byte[] invalidUtf8 = [0xFF, 0xFE, 0xFD];

        Assert.False(PayloadValidator.TryParseStatus(invalidUtf8, out _, out string? error));
        Assert.Contains("UTF-8", error);
    }

    // ---------- calib ----------

    [Fact]
    public void Calib_Valid_IsParsed()
    {
        string json = """
            { "ts": 1734480000123,
              "vib":  {"mean": 0.035, "std": 0.004, "threshold": 0.047},
              "current": {"mean": 180.0, "std": 3.1, "threshold": 234.0},
              "temp": {"threshold": 50.0} }
            """;

        bool ok = PayloadValidator.TryParseCalib(Utf8(json), out CalibPayload? calib, out string? error);

        Assert.True(ok, error);
        Assert.Equal(0.047, calib!.Vib!.Threshold);
        Assert.Equal(234.0, calib.Current!.Threshold);
        Assert.Equal(50.0, calib.Temp!.Threshold);
    }

    [Theory]
    [InlineData("""{"current":{"threshold":234},"temp":{"threshold":50}}""")]                          // vib eksik
    [InlineData("""{"vib":{"mean":0.03},"current":{"threshold":234},"temp":{"threshold":50}}""")]      // vib eşiği eksik
    [InlineData("""{"vib":{"threshold":0.05},"current":{"threshold":234}}""")]                          // temp eksik
    [InlineData("""{"vib":{"threshold":"x"},"current":{"threshold":234},"temp":{"threshold":50}}""")]  // yanlış tip
    public void Calib_Invalid_IsRejected(string json)
    {
        Assert.False(PayloadValidator.TryParseCalib(Utf8(json), out _, out _));
    }

    /// <summary>JSON nesnesinin sonuna, verilen metinle sensor_faults alanını ekler.</summary>
    private static string WithFaults(string json, string faultList) => $"{json[..^1]},\"sensor_faults\":{faultList}}}";

    /// <summary>Geçerli telemetri JSON'undan bir alanı çıkarır.</summary>
    private static string RemoveField(string json, string fieldName)
    {
        Dictionary<string, JsonElement> fields = JsonSerializer.Deserialize<Dictionary<string, JsonElement>>(json)!;
        fields.Remove(fieldName);
        return JsonSerializer.Serialize(fields);
    }
}
