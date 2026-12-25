namespace Iot26.Server.Data.Entities;

/// <summary>
/// telemetry tablosunun EF Core karşılığı. Dışarıya TelemetryRow olarak verilir.
/// TelemetryRow tipinde Id yoktur; böylece API yanıtları ve canlı akış bu sütunu içermez.
/// </summary>
public sealed class TelemetryRecord
{
    /// <summary>SQLite'ın kendisinin artırdığı satır numarası.</summary>
    public long Id { get; set; }

    public string DeviceId { get; set; } = "";

    /// <summary>Ölçüm zamanı, epoch ms.</summary>
    public long Ts { get; set; }

    public long? Seq { get; set; }

    // Üç ölçümden biri boşsa o anda sensör arızalıydı ve ölçüm yapılamadı.
    public double? VibRmsG { get; set; }
    public double? CurrentMa { get; set; }
    public double? TempC { get; set; }

    public int? Pwm { get; set; }
    public string State { get; set; } = "";
}
