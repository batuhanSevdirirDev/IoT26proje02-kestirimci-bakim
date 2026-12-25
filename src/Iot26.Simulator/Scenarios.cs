using Iot26.Contracts;

namespace Iot26.Simulator;

public enum ScenarioKind
{
    /// <summary>Her şey normal.</summary>
    Normal,

    /// <summary>30. saniyede titreşim 4 katına çıkar, 60. saniyede normale döner.</summary>
    Imbalance,

    /// <summary>30. saniyeden sonra akım ve sıcaklık kademeli olarak yükselir.</summary>
    Overload,

    /// <summary>20. saniyede cihaz son vasiyet mesajı göndermeden sessizce kesilir.</summary>
    Dropout,

    /// <summary>Sıcaklık sensörü açılışta 20 saniye başlamaz. Titreşim sensörü 40. saniyede kopar, 60. saniyede geri gelir.</summary>
    SensorFault,
}

/// <summary>
/// Senaryoların ölçümlere etkisi. Bütün süreler simülatörün başladığı andan itibaren saniye cinsindendir.
/// İlk 10 saniye kalibrasyondur; senaryo etkileri bu yüzden 20. ve 30. saniyeden sonra başlar.
/// </summary>
public static class Scenarios
{
    public const double ImbalanceStartSeconds = 30;

    /// <summary>
    /// Dengesizlik 30 saniye sürer, sonra titreşim normale döner. Böylece alarmın hem açılması hem kapanması
    /// aynı senaryoda görülür.
    /// </summary>
    public const double ImbalanceEndSeconds = 60;

    public const double ImbalanceVibrationMultiplier = 4;

    public const double OverloadStartSeconds = 30;
    public const double OverloadCurrentRiseMaPerSecond = 2;
    public const double OverloadCurrentMaxRiseMa = 200;
    public const double OverloadTemperatureRiseCPerSecond = 0.3;
    public const double OverloadTemperatureMaxRiseC = 45;

    public const double DropoutAtSeconds = 20;

    /// <summary>Sensör arızası senaryosunda sıcaklık sensörü bu ana kadar hiç ölçüm vermez.</summary>
    public const double TemperatureSensorStartsAtSeconds = 20;

    public const double VibrationSensorLostAtSeconds = 40;
    public const double VibrationSensorBackAtSeconds = 60;

    public static bool TryParse(string name, out ScenarioKind kind)
    {
        switch (name.ToLowerInvariant())
        {
            case "normal": kind = ScenarioKind.Normal; return true;
            case "imbalance": kind = ScenarioKind.Imbalance; return true;
            case "overload": kind = ScenarioKind.Overload; return true;
            case "dropout": kind = ScenarioKind.Dropout; return true;
            case "sensor-fault": kind = ScenarioKind.SensorFault; return true;
            default: kind = default; return false;
        }
    }

    /// <summary>Titreşimin çarpılacağı katsayı. Dengesizlik süresince 4, diğer zamanlarda 1.</summary>
    public static double VibrationMultiplier(ScenarioKind scenario, double elapsedSeconds)
    {
        bool imbalanceActive = scenario == ScenarioKind.Imbalance
            && elapsedSeconds >= ImbalanceStartSeconds
            && elapsedSeconds < ImbalanceEndSeconds;
        return imbalanceActive ? ImbalanceVibrationMultiplier : 1;
    }

    /// <summary>Aşırı yük senaryosunda akıma eklenen değer. Saniyede 2 mA artar, en fazla 200 mA olur.</summary>
    public static double ExtraCurrentMa(ScenarioKind scenario, double elapsedSeconds)
    {
        if (scenario != ScenarioKind.Overload || elapsedSeconds < OverloadStartSeconds)
        {
            return 0;
        }

        return Math.Min((elapsedSeconds - OverloadStartSeconds) * OverloadCurrentRiseMaPerSecond, OverloadCurrentMaxRiseMa);
    }

    /// <summary>Aşırı yük senaryosunda sıcaklığa eklenen değer. Saniyede 0,3 °C artar, en fazla 45 °C olur.</summary>
    public static double ExtraTemperatureC(ScenarioKind scenario, double elapsedSeconds)
    {
        if (scenario != ScenarioKind.Overload || elapsedSeconds < OverloadStartSeconds)
        {
            return 0;
        }

        return Math.Min((elapsedSeconds - OverloadStartSeconds) * OverloadTemperatureRiseCPerSecond, OverloadTemperatureMaxRiseC);
    }

    /// <summary>O anda ölçüm veremeyen sensörlerin adları. Diğer senaryolarda her zaman boştur.</summary>
    public static IReadOnlyList<string> FaultySensors(ScenarioKind scenario, double elapsedSeconds)
    {
        if (scenario != ScenarioKind.SensorFault)
        {
            return [];
        }

        if (elapsedSeconds < TemperatureSensorStartsAtSeconds)
        {
            return [SensorNames.Temperature];
        }

        bool vibrationLost = elapsedSeconds >= VibrationSensorLostAtSeconds && elapsedSeconds < VibrationSensorBackAtSeconds;
        return vibrationLost ? [SensorNames.Vibration] : [];
    }

    public static bool ShouldDropOut(ScenarioKind scenario, double elapsedSeconds)
        => scenario == ScenarioKind.Dropout && elapsedSeconds >= DropoutAtSeconds;
}
