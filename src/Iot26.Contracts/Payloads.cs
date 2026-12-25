namespace Iot26.Contracts;

// Bu dosyadaki tipler ESP32 ile sunucu arasında gidip gelen JSON mesajlarının birebir karşılığıdır.
// Alan adları JSON'da snake_case yazılır (VibRmsG özelliği "vib_rms_g" olur). Bu dönüşümü Json.Options yapar.
//
// Cihazdan gelen mesajlardaki alanlar bilerek boş bırakılabilir (nullable) tanımlandı.
// Böylece eksik bir alan sessizce 0 değerine dönüşmez; PayloadValidator eksik alanı görür ve mesajı reddeder.
// Tek istisna telemetrideki üç ölçümdür: sensör arızalıysa cihaz değeri göndermez, sensörün adını SensorFaults'a yazar.

/// <summary>Cihazın her saniye gönderdiği ölçüm mesajı.</summary>
public sealed record TelemetryPayload
{
    /// <summary>Cihaz açıldığından beri artan sayaç. Paket kaybını fark etmek için kullanılır.</summary>
    public long? Seq { get; init; }

    /// <summary>Unix zamanı, milisaniye. 0 ya da yoksa sunucu kendi alış zamanını kullanır.</summary>
    public long? Ts { get; init; }

    public double? VibRmsG { get; init; }
    public double? CurrentMa { get; init; }
    public double? TempC { get; init; }
    public int? Pwm { get; init; }

    /// <summary>TelemetryStates içindeki değerlerden biri.</summary>
    public string? State { get; init; }

    /// <summary>
    /// Bu ölçümde geçerli değer veremeyen sensörlerin adları (SensorNames). Arıza yoksa alan gönderilmez.
    /// Listedeki sensörün değer alanı mesajda bulunmaz. Örnek: titreşim sensörü koptuysa "vib_rms_g" yazılmaz ve
    /// bu listede "vibration" olur.
    /// </summary>
    public IReadOnlyList<string>? SensorFaults { get; init; }
}

/// <summary>Cihazın bir alarm başladığında ya da bittiğinde gönderdiği mesaj.</summary>
public sealed record AlarmPayload
{
    public long? Ts { get; init; }

    /// <summary>AlarmTypes.Vibration, AlarmTypes.Current ya da AlarmTypes.Temperature.</summary>
    public string? Type { get; init; }

    /// <summary>AlarmEvents.Start ya da AlarmEvents.End.</summary>
    public string? Event { get; init; }

    public double? Value { get; init; }
    public double? Threshold { get; init; }
}

/// <summary>Kalibrasyon sonucu: normal çalışmadaki ortalama, standart sapma ve bunlardan hesaplanan eşikler.</summary>
public sealed record CalibPayload
{
    public long? Ts { get; init; }
    public CalibChannel? Vib { get; init; }
    public CalibChannel? Current { get; init; }
    public CalibChannel? Temp { get; init; }
}

/// <summary>Tek bir ölçüm kanalının kalibrasyon değerleri. Sıcaklık için yalnızca eşik gönderilir.</summary>
public sealed record CalibChannel
{
    public double? Mean { get; init; }
    public double? Std { get; init; }
    public double? Threshold { get; init; }
}

/// <summary>Sunucunun cihaza gönderdiği komut.</summary>
public sealed record CommandPayload
{
    /// <summary>"c-" ve ardından 8 onaltılık karakter. Sunucu üretir.</summary>
    public required string Id { get; init; }

    /// <summary>CommandNames içindeki değerlerden biri.</summary>
    public required string Cmd { get; init; }

    /// <summary>Komutun sayısal parametreleri. Örnek: set_pwm için {"pwm": 80}. Parametresiz komutta yazılmaz.</summary>
    public IReadOnlyDictionary<string, double>? Params { get; init; }
}

public static class TelemetryStates
{
    public const string Calibrating = "calibrating";
    public const string Normal = "normal";
    public const string Warning = "warning";
    public const string Alarm = "alarm";

    public static readonly IReadOnlySet<string> All = new HashSet<string> { Calibrating, Normal, Warning, Alarm };
}

/// <summary>Cihazdaki üç sensörün mesajlardaki adları. O sensörün alarm türüyle aynı ad kullanılır.</summary>
public static class SensorNames
{
    public const string Vibration = AlarmTypes.Vibration;
    public const string Current = AlarmTypes.Current;
    public const string Temperature = AlarmTypes.Temperature;

    public static readonly IReadOnlySet<string> All = new HashSet<string> { Vibration, Current, Temperature };
}

public static class AlarmTypes
{
    public const string Vibration = "vibration";
    public const string Current = "current";
    public const string Temperature = "temperature";

    public static readonly IReadOnlySet<string> All = new HashSet<string> { Vibration, Current, Temperature };
}

public static class AlarmEvents
{
    public const string Start = "start";
    public const string End = "end";

    public static readonly IReadOnlySet<string> All = new HashSet<string> { Start, End };
}

public static class StatusValues
{
    public const string Online = "online";
    public const string Offline = "offline";
}

public static class CommandNames
{
    public const string Calibrate = "calibrate";
    public const string SetThreshold = "set_threshold";
    public const string SetPwm = "set_pwm";
}
