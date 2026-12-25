using System.ComponentModel.DataAnnotations;

namespace Iot26.Server.Options;

/// <summary>appsettings.json içindeki "Storage" bölümü.</summary>
public sealed class StorageOptions
{
    public const string SectionName = "Storage";

    /// <summary>SQLite dosyasının yolu. Göreli yol verilirse uygulamanın içerik klasörüne göre çözülür.</summary>
    [Required]
    public string DbPath { get; set; } = "data/iot.db";

    /// <summary>Telemetri kaç gün saklanır. Daha eski kayıtlar saatte bir silinir. Alarmlar silinmez.</summary>
    [Range(1, 3650)]
    public int RetentionDays { get; set; } = 7;
}
