using System.ComponentModel.DataAnnotations;

namespace Iot26.Server.Options;

/// <summary>appsettings.json içindeki "Mqtt" bölümü. Docker'da Mqtt__Host gibi ortam değişkenleriyle ezilir.</summary>
public sealed class MqttOptions
{
    public const string SectionName = "Mqtt";

    [Required]
    public string Host { get; set; } = "localhost";

    [Range(1, 65535)]
    public int Port { get; set; } = 1883;

    [Required]
    public string Username { get; set; } = "";

    /// <summary>Koda ya da appsettings.json'a yazılmaz. Ortam değişkeninden ya da user-secrets'tan gelir.</summary>
    [Required]
    public string Password { get; set; } = "";

    [Required]
    public string ClientId { get; set; } = "iot26-server";
}
