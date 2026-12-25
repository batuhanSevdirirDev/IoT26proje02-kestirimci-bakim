using System.ComponentModel.DataAnnotations;

namespace Iot26.Server.Options;

/// <summary>appsettings.json içindeki "Monitor" bölümü.</summary>
public sealed class MonitorOptions
{
    public const string SectionName = "Monitor";

    /// <summary>Çevrimiçi bir cihazdan bu kadar saniye hiç mesaj gelmezse cihaz çevrimdışı sayılır.</summary>
    [Range(3, 3600)]
    public int OfflineAfterSeconds { get; set; } = 10;
}
