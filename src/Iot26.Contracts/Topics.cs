using System.Diagnostics.CodeAnalysis;
using System.Text.RegularExpressions;

namespace Iot26.Contracts;

/// <summary>Bir MQTT konusunun sonundaki mesaj türü.</summary>
public enum MessageKind
{
    Telemetry,
    Alarm,
    Status,
    Calib,
    Command,
}

/// <summary>
/// MQTT konu adlarının tek kaynağı. Sunucu ve simülatör konu adlarını yalnızca buradan üretir,
/// böylece ESP32 ile paylaşılan konu biçimi tek bir yerde tanımlı kalır.
/// Biçim: iot26/p02/{device_id}/{telemetry|alarm|status|calib|cmd}
/// </summary>
public static class Topics
{
    public const string Root = "iot26/p02";

    /// <summary>
    /// Sunucunun kendi çevrimiçi/çevrimdışı durumunu yayınladığı konu.
    /// "_server" alt çizgi içerdiği için geçerli bir cihaz kimliği değildir ve hiçbir cihazla karışmaz.
    /// </summary>
    public const string ServerStatus = Root + "/_server/status";

    /// <summary>Sunucunun abone olduğu dört konu filtresi. "+" tek bir konu seviyesindeki her değeri kabul eder.</summary>
    public static readonly IReadOnlyList<string> ServerSubscriptions =
    [
        Root + "/+/telemetry",
        Root + "/+/alarm",
        Root + "/+/status",
        Root + "/+/calib",
    ];

    // Cihaz kimliği yalnızca küçük harf, rakam ve tire içerir, 3 ile 32 karakter arasıdır.
    // Sondaki \z, "$" işaretinden farklı olarak metnin sonunda bir satır sonu karakterine de izin vermez.
    private static readonly Regex DeviceIdPattern = new("^[a-z0-9-]{3,32}\\z", RegexOptions.CultureInvariant);

    public static bool IsValidDeviceId([NotNullWhen(true)] string? deviceId)
        => deviceId is not null && DeviceIdPattern.IsMatch(deviceId);

    public static string Build(string deviceId, MessageKind kind)
    {
        if (!IsValidDeviceId(deviceId))
        {
            throw new ArgumentException($"Geçersiz cihaz kimliği: '{deviceId}'", nameof(deviceId));
        }

        return $"{Root}/{deviceId}/{KindToSuffix(kind)}";
    }

    /// <summary>
    /// Konuyu parçalarına ayırır. Kök farklıysa, seviye sayısı dört değilse,
    /// cihaz kimliği geçersizse ya da son seviye tanınmıyorsa false döner.
    /// </summary>
    public static bool TryParse(string? topic, [NotNullWhen(true)] out string? deviceId, out MessageKind kind)
    {
        deviceId = null;
        kind = default;

        if (topic is null)
        {
            return false;
        }

        // Beklenen parçalar: "iot26", "p02", cihaz kimliği, mesaj türü.
        string[] parts = topic.Split('/');
        if (parts.Length != 4 || parts[0] != "iot26" || parts[1] != "p02")
        {
            return false;
        }

        if (!IsValidDeviceId(parts[2]) || !TrySuffixToKind(parts[3], out kind))
        {
            return false;
        }

        deviceId = parts[2];
        return true;
    }

    private static string KindToSuffix(MessageKind kind) => kind switch
    {
        MessageKind.Telemetry => "telemetry",
        MessageKind.Alarm => "alarm",
        MessageKind.Status => "status",
        MessageKind.Calib => "calib",
        MessageKind.Command => "cmd",
        _ => throw new ArgumentOutOfRangeException(nameof(kind), kind, "Bilinmeyen mesaj türü"),
    };

    private static bool TrySuffixToKind(string suffix, out MessageKind kind)
    {
        switch (suffix)
        {
            case "telemetry": kind = MessageKind.Telemetry; return true;
            case "alarm": kind = MessageKind.Alarm; return true;
            case "status": kind = MessageKind.Status; return true;
            case "calib": kind = MessageKind.Calib; return true;
            case "cmd": kind = MessageKind.Command; return true;
            default: kind = default; return false;
        }
    }
}
