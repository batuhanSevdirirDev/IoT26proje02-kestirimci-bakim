using Iot26.Contracts;

namespace Iot26.Server.Tests;

/// <summary>MQTT konu adlarının üretilmesi ve ayrıştırılması.</summary>
public class TopicTests
{
    [Theory]
    [InlineData("iot26/p02/esp32-01/telemetry", "esp32-01", MessageKind.Telemetry)]
    [InlineData("iot26/p02/esp32-01/alarm", "esp32-01", MessageKind.Alarm)]
    [InlineData("iot26/p02/esp32-01/status", "esp32-01", MessageKind.Status)]
    [InlineData("iot26/p02/esp32-01/calib", "esp32-01", MessageKind.Calib)]
    [InlineData("iot26/p02/abc/cmd", "abc", MessageKind.Command)]
    public void TryParse_AcceptsValidTopics(string topic, string expectedDeviceId, MessageKind expectedKind)
    {
        bool parsed = Topics.TryParse(topic, out string? deviceId, out MessageKind kind);

        Assert.True(parsed);
        Assert.Equal(expectedDeviceId, deviceId);
        Assert.Equal(expectedKind, kind);
    }

    [Theory]
    [InlineData(null)]
    [InlineData("")]
    [InlineData("iot26/p02/esp32-01")]                 // tür seviyesi eksik
    [InlineData("iot26/p02/esp32-01/telemetry/extra")] // fazla seviye
    [InlineData("iot26/p03/esp32-01/telemetry")]       // yanlış proje kökü
    [InlineData("other/p02/esp32-01/telemetry")]       // yanlış kök
    [InlineData("iot26/p02/esp32-01/unknown")]         // tanınmayan tür
    [InlineData("iot26/p02/ESP32-01/telemetry")]       // büyük harf
    [InlineData("iot26/p02/ab/telemetry")]             // 3 karakterden kısa
    [InlineData("iot26/p02/esp_32/telemetry")]         // alt çizgi
    [InlineData("iot26/p02/_server/status")]           // sunucunun kendi durum konusu
    [InlineData("iot26/p02/+/telemetry")]              // joker karakter
    public void TryParse_RejectsInvalidTopics(string? topic)
    {
        bool parsed = Topics.TryParse(topic, out string? deviceId, out _);

        Assert.False(parsed);
        Assert.Null(deviceId);
    }

    [Fact]
    public void TryParse_RejectsDeviceIdLongerThan32Characters()
    {
        string tooLong = new('a', 33);
        string longest = new('a', 32);

        Assert.False(Topics.TryParse($"iot26/p02/{tooLong}/telemetry", out _, out _));
        Assert.True(Topics.TryParse($"iot26/p02/{longest}/telemetry", out _, out _));
    }

    [Fact]
    public void IsValidDeviceId_RejectsTrailingNewline()
    {
        // "$" ile yazılmış bir düzenli ifade sondaki satır sonunu kabul ederdi. Bu test o hatayı yakalar.
        Assert.False(Topics.IsValidDeviceId("esp32-01\n"));
    }

    [Fact]
    public void Build_ThenTryParse_ReturnsSameDeviceAndKind()
    {
        foreach (MessageKind kind in Enum.GetValues<MessageKind>())
        {
            string topic = Topics.Build("esp32-07", kind);

            Assert.True(Topics.TryParse(topic, out string? deviceId, out MessageKind parsedKind));
            Assert.Equal("esp32-07", deviceId);
            Assert.Equal(kind, parsedKind);
        }
    }

    [Fact]
    public void Build_RejectsInvalidDeviceId()
    {
        Assert.Throws<ArgumentException>(() => Topics.Build("Bad_Id", MessageKind.Telemetry));
    }

    [Fact]
    public void ServerSubscriptions_CoverTheFourDeviceToServerTopics()
    {
        Assert.Equal(
            ["iot26/p02/+/telemetry", "iot26/p02/+/alarm", "iot26/p02/+/status", "iot26/p02/+/calib"],
            Topics.ServerSubscriptions);
    }
}
