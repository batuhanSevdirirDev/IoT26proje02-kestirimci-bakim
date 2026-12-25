using Iot26.Contracts;

namespace Iot26.Simulator;

/// <summary>
/// Tek bir ölçüm kanalı için ESP32'deki alarm mantığının aynısı:
/// art arda 3 ölçüm eşiği aşarsa alarm başlar, alarm sürerken art arda 3 ölçüm eşiğin altında kalırsa alarm biter.
/// Tek bir sıçrama alarm başlatmaz, tek bir normal ölçüm de alarmı bitirmez.
/// </summary>
public sealed class ThresholdDetector(string alarmType)
{
    public const int RequiredConsecutiveSamples = 3;

    private int _consecutiveAbove;
    private int _consecutiveBelow;

    public string AlarmType { get; } = alarmType;

    /// <summary>Alarm başladı ve henüz bitmedi.</summary>
    public bool IsAlarmActive { get; private set; }

    /// <summary>Son ölçüm eşiğin üzerindeydi. Alarm henüz başlamadıysa cihaz durumu "warning" olur.</summary>
    public bool IsLastSampleAbove { get; private set; }

    /// <summary>
    /// Yeni ölçümü işler. Alarm bu ölçümle başladıysa AlarmEvents.Start, bittiyse AlarmEvents.End,
    /// hiçbir şey değişmediyse null döndürür.
    /// </summary>
    public string? Update(double value, double threshold)
    {
        IsLastSampleAbove = value > threshold;

        if (IsLastSampleAbove)
        {
            _consecutiveAbove++;
            _consecutiveBelow = 0;
            if (!IsAlarmActive && _consecutiveAbove >= RequiredConsecutiveSamples)
            {
                IsAlarmActive = true;
                return AlarmEvents.Start;
            }
        }
        else
        {
            _consecutiveBelow++;
            _consecutiveAbove = 0;
            if (IsAlarmActive && _consecutiveBelow >= RequiredConsecutiveSamples)
            {
                IsAlarmActive = false;
                return AlarmEvents.End;
            }
        }

        return null;
    }

    /// <summary>Sayaçları ve alarm durumunu sıfırlar. Yeniden kalibrasyonda kullanılır.</summary>
    public void Reset()
    {
        _consecutiveAbove = 0;
        _consecutiveBelow = 0;
        IsAlarmActive = false;
        IsLastSampleAbove = false;
    }
}
