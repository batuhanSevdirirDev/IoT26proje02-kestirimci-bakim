using System.Diagnostics.CodeAnalysis;
using System.Text;
using System.Text.Json;
using Iot26.Contracts;

namespace Iot26.Server.Ingest;

/// <summary>
/// Cihazdan gelen mesajları JSON'dan okur ve değerlerin mantıklı olup olmadığını denetler.
/// Her işlev ya geçerli bir mesaj döndürür ya da reddetme sebebini Türkçe bir cümleyle döndürür.
/// Hiçbir işlev istisna fırlatmaz; bozuk bir mesaj servisi durduramaz.
/// </summary>
public static class PayloadValidator
{
    public const double MinTemperatureC = -50;
    public const double MaxTemperatureC = 250;
    public const int MinPwm = 0;
    public const int MaxPwm = 100;

    public static bool TryParseTelemetry(
        byte[] payload,
        [NotNullWhen(true)] out TelemetryPayload? telemetry,
        [NotNullWhen(false)] out string? error)
    {
        telemetry = null;
        if (!TryDeserialize(payload, out TelemetryPayload? parsed, out error))
        {
            return false;
        }

        // Bir yazım hatası arızayı gizlemesin diye tanınmayan sensör adı kabul edilmez.
        foreach (string? sensor in parsed.SensorFaults ?? [])
        {
            if (sensor is null || !SensorNames.All.Contains(sensor))
            {
                error = $"sensor_faults geçersiz: '{sensor}'";
                return false;
            }
        }

        // Üç ölçüm ve state zorunludur; seq, ts ve pwm isteğe bağlıdır.
        // Arızalı bildirilen sensörün ölçümü ise yoktur: değeri ne istenir ne de denetlenir.
        bool vibrationFaulty = HasFault(parsed, SensorNames.Vibration);
        bool currentFaulty = HasFault(parsed, SensorNames.Current);
        bool temperatureFaulty = HasFault(parsed, SensorNames.Temperature);

        if (!vibrationFaulty && !IsValidNonNegative("vib_rms_g", parsed.VibRmsG, out error)) { return false; }
        if (!currentFaulty && !IsValidNonNegative("current_ma", parsed.CurrentMa, out error)) { return false; }
        if (!temperatureFaulty && !IsValidTemperature("temp_c", parsed.TempC, out error)) { return false; }
        if (parsed.State is null) { error = "state alanı eksik"; return false; }

        if (!TelemetryStates.All.Contains(parsed.State))
        {
            error = $"state geçersiz: '{parsed.State}'";
            return false;
        }

        if (parsed.Seq is < 0)
        {
            error = $"seq negatif olamaz: {parsed.Seq}";
            return false;
        }

        if (parsed.Ts is < 0)
        {
            error = $"ts negatif olamaz: {parsed.Ts}";
            return false;
        }

        if (parsed.Pwm is < MinPwm or > MaxPwm)
        {
            error = $"pwm geçersiz: {parsed.Pwm}. {MinPwm} ile {MaxPwm} arasında olmalı.";
            return false;
        }

        // Cihaz yazılımının 24 Aralık 2026'dan önceki sürümleri, sensör koptuktan sonra da son geçerli değeri göndermeye
        // devam eder. O değer yeni bir ölçüm olmadığı için burada boşaltılır. Bundan sonra boş değer her zaman
        // "sensör arızalı" demektir.
        telemetry = parsed with
        {
            VibRmsG = vibrationFaulty ? null : parsed.VibRmsG,
            CurrentMa = currentFaulty ? null : parsed.CurrentMa,
            TempC = temperatureFaulty ? null : parsed.TempC,
        };
        return true;
    }

    public static bool TryParseAlarm(
        byte[] payload,
        [NotNullWhen(true)] out AlarmPayload? alarm,
        [NotNullWhen(false)] out string? error)
    {
        alarm = null;
        if (!TryDeserialize(payload, out AlarmPayload? parsed, out error))
        {
            return false;
        }

        if (parsed.Type is null || !AlarmTypes.All.Contains(parsed.Type))
        {
            error = $"type geçersiz: '{parsed.Type}'";
            return false;
        }

        if (parsed.Event is null || !AlarmEvents.All.Contains(parsed.Event))
        {
            error = $"event geçersiz: '{parsed.Event}'";
            return false;
        }

        if (parsed.Value is double value && !double.IsFinite(value))
        {
            error = "value sonlu bir sayı olmalı";
            return false;
        }

        if (parsed.Threshold is double threshold && !double.IsFinite(threshold))
        {
            error = "threshold sonlu bir sayı olmalı";
            return false;
        }

        if (parsed.Ts is < 0)
        {
            error = $"ts negatif olamaz: {parsed.Ts}";
            return false;
        }

        alarm = parsed;
        return true;
    }

    public static bool TryParseCalib(
        byte[] payload,
        [NotNullWhen(true)] out CalibPayload? calib,
        [NotNullWhen(false)] out string? error)
    {
        calib = null;
        if (!TryDeserialize(payload, out CalibPayload? parsed, out error))
        {
            return false;
        }

        // Panel eşik çizgisini çizmek için üç kanalın da eşiğine ihtiyaç duyar.
        if (parsed.Vib?.Threshold is null) { error = "vib.threshold alanı eksik"; return false; }
        if (parsed.Current?.Threshold is null) { error = "current.threshold alanı eksik"; return false; }
        if (parsed.Temp?.Threshold is null) { error = "temp.threshold alanı eksik"; return false; }

        foreach ((string name, CalibChannel channel) in new[] { ("vib", parsed.Vib), ("current", parsed.Current), ("temp", parsed.Temp) })
        {
            if (!IsFiniteOrMissing(channel.Mean) || !IsFiniteOrMissing(channel.Std) || !IsFiniteOrMissing(channel.Threshold))
            {
                error = $"{name} içindeki sayılar sonlu olmalı";
                return false;
            }
        }

        calib = parsed;
        return true;
    }

    /// <summary>Durum mesajı JSON değildir, düz metindir: "online" ya da "offline".</summary>
    public static bool TryParseStatus(
        byte[] payload,
        [NotNullWhen(true)] out string? status,
        [NotNullWhen(false)] out string? error)
    {
        status = null;
        string text;
        try
        {
            // throwOnInvalidBytes: true olan kodlayıcı, geçersiz UTF-8 baytlarında sessizce "?" üretmek yerine hata verir.
            text = new UTF8Encoding(encoderShouldEmitUTF8Identifier: false, throwOnInvalidBytes: true).GetString(payload).Trim();
        }
        catch (DecoderFallbackException)
        {
            error = "durum metni geçerli UTF-8 değil";
            return false;
        }

        if (text != StatusValues.Online && text != StatusValues.Offline)
        {
            error = $"durum 'online' ya da 'offline' olmalı, gelen: '{Shorten(text)}'";
            return false;
        }

        status = text;
        error = null;
        return true;
    }

    private static bool TryDeserialize<T>(
        byte[] payload,
        [NotNullWhen(true)] out T? value,
        [NotNullWhen(false)] out string? error)
        where T : class
    {
        value = null;
        try
        {
            value = JsonSerializer.Deserialize<T>(payload, Json.Options);
        }
        catch (JsonException ex)
        {
            // Bozuk JSON ve yanlış tipte alan (örneğin sayı yerine metin) bu yoldan reddedilir.
            error = $"JSON okunamadı: {ex.Message}";
            return false;
        }

        if (value is null)
        {
            error = "mesaj boş ya da 'null'";
            return false;
        }

        error = null;
        return true;
    }

    private static bool HasFault(TelemetryPayload telemetry, string sensor)
        => telemetry.SensorFaults?.Contains(sensor) == true;

    /// <summary>Değer var, sonlu ve sıfır ya da pozitifse true döner. double.IsFinite, NaN ve sonsuz değerleri yakalar.</summary>
    private static bool IsValidNonNegative(string fieldName, double? value, [NotNullWhen(false)] out string? error)
    {
        if (value is not double number)
        {
            error = $"{fieldName} alanı eksik";
            return false;
        }

        if (!double.IsFinite(number) || number < 0)
        {
            error = $"{fieldName} geçersiz: {number}. Sonlu ve sıfır ya da pozitif olmalı.";
            return false;
        }

        error = null;
        return true;
    }

    private static bool IsValidTemperature(string fieldName, double? value, [NotNullWhen(false)] out string? error)
    {
        if (value is not double number)
        {
            error = $"{fieldName} alanı eksik";
            return false;
        }

        if (!double.IsFinite(number) || number < MinTemperatureC || number > MaxTemperatureC)
        {
            error = $"{fieldName} geçersiz: {number}. {MinTemperatureC} ile {MaxTemperatureC} arasında olmalı.";
            return false;
        }

        error = null;
        return true;
    }

    private static bool IsFiniteOrMissing(double? number) => number is not double value || double.IsFinite(value);

    // Log satırı çok uzamasın diye gelen metnin yalnızca başı yazılır.
    private static string Shorten(string text) => text.Length <= 40 ? text : text[..40] + "...";
}
