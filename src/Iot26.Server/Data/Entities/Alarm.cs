namespace Iot26.Server.Data.Entities;

/// <summary>alarms tablosunun EF Core karşılığı. Dışarıya AlarmRow olarak verilir.</summary>
public sealed class Alarm
{
    /// <summary>SQLite'ın kendisinin artırdığı satır numarası.</summary>
    public long Id { get; set; }

    public string DeviceId { get; set; } = "";

    /// <summary>"vibration", "current" ya da "temperature".</summary>
    public string Type { get; set; } = "";

    public long StartedAt { get; set; }

    /// <summary>Boşsa alarm hâlâ devam ediyor.</summary>
    public long? EndedAt { get; set; }

    /// <summary>
    /// true ise cihaz alarmın bittiğini bildirmedi ve gerçek bitiş zamanı bilinmiyor.
    /// EndedAt bu durumda sunucunun kaydı kapattığı andır.
    /// </summary>
    public bool EndUnknown { get; set; }

    public double? PeakValue { get; set; }
    public double? Threshold { get; set; }
}
