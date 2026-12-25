namespace Iot26.Server.Data.Entities;

/// <summary>
/// devices tablosunun EF Core karşılığı. Tablo ve sütun adları IotDbContext.OnModelCreating içinde eşlenir.
/// Bu sınıf yalnızca Data klasörünün içinde kullanılır; dışarıya DeviceRow olarak çevrilip verilir.
/// </summary>
public sealed class Device
{
    public string Id { get; set; } = "";

    /// <summary>Cihazdan ilk mesajın geldiği an, epoch ms.</summary>
    public long FirstSeen { get; set; }

    /// <summary>Cihazdan son mesajın sunucuya ulaştığı an (sunucu saati), epoch ms.</summary>
    public long LastSeen { get; set; }

    /// <summary>"online", "offline" ya da henüz durum bilinmiyorsa "unknown".</summary>
    public string Status { get; set; } = DeviceStatuses.Unknown;

    public string? CalibJson { get; set; }
}

/// <summary>devices.status sütununun alabileceği değerlerden yalnızca veritabanına özgü olanı.</summary>
public static class DeviceStatuses
{
    /// <summary>Cihaz tabloya eklendi ama henüz "online" ya da "offline" bilgisi gelmedi.</summary>
    public const string Unknown = "unknown";
}
