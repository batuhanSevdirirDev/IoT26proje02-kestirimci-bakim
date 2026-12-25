using System.Diagnostics.CodeAnalysis;
using System.Text.Json;
using Iot26.Contracts;

namespace Iot26.Server.Api;

/// <summary>POST /api/devices/{id}/commands isteğinin gövdesi. Örnek: { "cmd": "set_pwm", "params": { "pwm": 80 } }</summary>
public sealed record CommandRequest
{
    public string? Cmd { get; init; }

    /// <summary>
    /// Parametreler önce JsonElement olarak okunur. Böylece "pwm": "80" gibi yanlış tipteki bir değer
    /// istek çözülürken hata vermez; CommandValidator onu bulup anlaşılır bir mesajla 400 döndürür.
    /// </summary>
    public Dictionary<string, JsonElement>? Params { get; init; }
}

/// <summary>Panelden gelen komut isteğini denetler ve cihaza gidecek parametreleri hazırlar.</summary>
public static class CommandValidator
{
    public const double MinTemperatureThreshold = 20;
    public const double MaxTemperatureThreshold = 100;
    public const int MinPwm = 0;
    public const int MaxPwm = 100;

    /// <summary>
    /// İzin verilen komutlar:
    /// calibrate: parametre almaz.
    /// set_threshold: yalnızca "temp" alır, 20 ile 100 arasında bir sayı.
    /// set_pwm: yalnızca "pwm" alır, 0 ile 100 arasında bir tam sayı.
    /// </summary>
    public static bool TryValidate(
        CommandRequest request,
        [NotNullWhen(true)] out string? cmd,
        out IReadOnlyDictionary<string, double>? parameters,
        [NotNullWhen(false)] out string? error)
    {
        cmd = null;
        parameters = null;
        Dictionary<string, JsonElement> givenParams = request.Params ?? [];

        switch (request.Cmd)
        {
            case CommandNames.Calibrate:
                if (givenParams.Count > 0)
                {
                    error = "calibrate komutu parametre almaz.";
                    return false;
                }

                cmd = CommandNames.Calibrate;
                error = null;
                return true;

            case CommandNames.SetThreshold:
                if (!HasOnlyKey(givenParams, "temp", out error))
                {
                    return false;
                }

                // Tip önce denetlenir: TryGetDouble sayı olmayan bir değerde false döndürmez, istisna fırlatır.
                if (givenParams["temp"].ValueKind != JsonValueKind.Number || !givenParams["temp"].TryGetDouble(out double temp))
                {
                    error = "temp bir sayı olmalı.";
                    return false;
                }

                if (temp < MinTemperatureThreshold || temp > MaxTemperatureThreshold)
                {
                    error = $"temp {MinTemperatureThreshold} ile {MaxTemperatureThreshold} arasında olmalı.";
                    return false;
                }

                cmd = CommandNames.SetThreshold;
                parameters = new Dictionary<string, double> { ["temp"] = temp };
                return true;

            case CommandNames.SetPwm:
                if (!HasOnlyKey(givenParams, "pwm", out error))
                {
                    return false;
                }

                if (givenParams["pwm"].ValueKind != JsonValueKind.Number || !givenParams["pwm"].TryGetInt32(out int pwm))
                {
                    error = "pwm bir tam sayı olmalı.";
                    return false;
                }

                if (pwm < MinPwm || pwm > MaxPwm)
                {
                    error = $"pwm {MinPwm} ile {MaxPwm} arasında olmalı.";
                    return false;
                }

                cmd = CommandNames.SetPwm;
                parameters = new Dictionary<string, double> { ["pwm"] = pwm };
                return true;

            default:
                error = $"Bilinmeyen komut: '{request.Cmd}'. İzin verilenler: calibrate, set_threshold, set_pwm.";
                return false;
        }
    }

    private static bool HasOnlyKey(Dictionary<string, JsonElement> givenParams, string key, [NotNullWhen(false)] out string? error)
    {
        if (givenParams.Count != 1 || !givenParams.ContainsKey(key))
        {
            error = $"Bu komut yalnızca '{key}' parametresini alır.";
            return false;
        }

        error = null;
        return true;
    }
}
