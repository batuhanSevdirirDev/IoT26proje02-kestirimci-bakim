using System.Buffers;
using System.Collections.Concurrent;
using System.Text;
using System.Text.Json;
using Iot26.Contracts;
using MQTTnet;
using MQTTnet.Protocol;

namespace Iot26.Simulator;

/// <summary>Komut satırından gelen bağlantı ve senaryo ayarları.</summary>
public sealed record SimulatorOptions(string DeviceId, ScenarioKind Scenario, string Host, int Port, string Username, string Password);

/// <summary>
/// ESP32'nin MQTT davranışını taklit eder: aynı konular, aynı JSON alanları, aynı son vasiyet mesajı.
/// Saniyede bir ölçüm üretir, ilk 10 saniye kalibrasyon yapar, eşik aşımında alarm olayı gönderir
/// ve cmd konusundan gelen komutları uygular.
/// </summary>
public sealed class DeviceSimulator(SimulatorOptions options)
{
    private static readonly TimeSpan SampleInterval = TimeSpan.FromSeconds(1);
    private static readonly TimeSpan CalibrationDuration = TimeSpan.FromSeconds(10);
    private static readonly TimeSpan KeepAlivePeriod = TimeSpan.FromSeconds(15);

    // Normal çalışmadaki değerler.
    private const double NormalVibrationMeanG = 0.035;
    private const double NormalVibrationStdG = 0.004;
    private const double NormalCurrentMeanMa = 180;
    private const double NormalCurrentStdMa = 3;
    private const int DefaultPwm = 60;

    // Sıcaklık 28 °C'den başlar ve 35 °C'ye doğru yavaşça yükselir. Zaman sabiti 120 saniye: 2 dakikada farkın yaklaşık üçte ikisi kapanır.
    private const double StartTemperatureC = 28;
    private const double SteadyTemperatureC = 35;
    private const double TemperatureTimeConstantSeconds = 120;
    private const double TemperatureNoiseC = 0.1;

    private const double DefaultTemperatureThresholdC = 50;

    /// <summary>Eşik = ortalama + 3 × standart sapma.</summary>
    private const double ThresholdSigmaMultiplier = 3;

    private readonly IMqttClient _client = new MqttClientFactory().CreateMqttClient();

    // Komutlar MQTTnet'in kendi iş parçacığında gelir. Ölçüm döngüsüyle aynı anda durum değiştirmesinler diye
    // önce bu kuyruğa bırakılır, ölçüm döngüsü her turun başında kuyruğu boşaltıp komutları uygular.
    private readonly ConcurrentQueue<CommandPayload> _pendingCommands = new();

    private readonly ThresholdDetector _vibrationDetector = new(AlarmTypes.Vibration);
    private readonly ThresholdDetector _currentDetector = new(AlarmTypes.Current);
    private readonly ThresholdDetector _temperatureDetector = new(AlarmTypes.Temperature);

    private readonly List<double> _calibrationVibrationSamples = [];
    private readonly List<double> _calibrationCurrentSamples = [];

    private long _seq;
    private int _pwm = DefaultPwm;
    private DateTimeOffset _calibrationEndsAt;
    private bool _isCalibrating;
    private CalibPayload? _calibration;
    private double _temperatureThresholdC = DefaultTemperatureThresholdC;

    public async Task RunAsync(CancellationToken cancellationToken)
    {
        _client.ApplicationMessageReceivedAsync += OnMessageReceivedAsync;

        DateTimeOffset startedAt = DateTimeOffset.UtcNow;
        StartCalibration(startedAt);

        using var timer = new PeriodicTimer(SampleInterval);
        try
        {
            do
            {
                DateTimeOffset now = DateTimeOffset.UtcNow;
                double elapsedSeconds = (now - startedAt).TotalSeconds;

                if (Scenarios.ShouldDropOut(options.Scenario, elapsedSeconds))
                {
                    await DropOutAsync();
                    return;
                }

                await EnsureConnectedAsync(cancellationToken);
                await ApplyPendingCommandsAsync(now, cancellationToken);
                await TickAsync(now, elapsedSeconds, cancellationToken);
            }
            while (await timer.WaitForNextTickAsync(cancellationToken));
        }
        catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
        {
            await ShutdownCleanlyAsync();
        }
    }

    /// <summary>Bir ölçüm turu: ölç, kalibrasyonu ya da eşik denetimini yap, telemetriyi gönder.</summary>
    private async Task TickAsync(DateTimeOffset now, double elapsedSeconds, CancellationToken cancellationToken)
    {
        double vibRmsG = Math.Max(0, (NormalVibrationMeanG + NextGaussian() * NormalVibrationStdG)
            * Scenarios.VibrationMultiplier(options.Scenario, elapsedSeconds));

        // Akım PWM ile orantılıdır: PWM 60 iken ortalama 180 mA.
        double currentMa = Math.Max(0, NormalCurrentMeanMa * _pwm / DefaultPwm
            + NextGaussian() * NormalCurrentStdMa
            + Scenarios.ExtraCurrentMa(options.Scenario, elapsedSeconds));

        double tempC = SteadyTemperatureC
            - (SteadyTemperatureC - StartTemperatureC) * Math.Exp(-elapsedSeconds / TemperatureTimeConstantSeconds)
            + NextGaussian() * TemperatureNoiseC
            + Scenarios.ExtraTemperatureC(options.Scenario, elapsedSeconds);

        IReadOnlyList<string> faultySensors = Scenarios.FaultySensors(options.Scenario, elapsedSeconds);
        bool vibrationFaulty = faultySensors.Contains(SensorNames.Vibration);
        bool currentFaulty = faultySensors.Contains(SensorNames.Current);
        bool temperatureFaulty = faultySensors.Contains(SensorNames.Temperature);

        string state;
        if (_isCalibrating)
        {
            // Kalibrasyon titreşim ve akımı birlikte ister. Biri arızalıysa o saniye sayılmaz ve süre bir saniye uzar.
            if (vibrationFaulty || currentFaulty)
            {
                _calibrationEndsAt += SampleInterval;
            }
            else
            {
                _calibrationVibrationSamples.Add(vibRmsG);
                _calibrationCurrentSamples.Add(currentMa);
            }

            state = TelemetryStates.Calibrating;

            if (now >= _calibrationEndsAt)
            {
                await FinishCalibrationAsync(now, cancellationToken);
                state = TelemetryStates.Normal;
            }
        }
        else
        {
            await CheckThresholdsAsync(now, vibRmsG, currentMa, tempC, faultySensors, cancellationToken);
            state = CurrentState(faultySensors);
        }

        var telemetry = new TelemetryPayload
        {
            Seq = _seq++,
            Ts = now.ToUnixTimeMilliseconds(),
            // Arızalı sensörün değeri mesaja yazılmaz; adı sensor_faults listesine eklenir. Arıza yoksa liste de yazılmaz.
            VibRmsG = vibrationFaulty ? null : Math.Round(vibRmsG, 4),
            CurrentMa = currentFaulty ? null : Math.Round(currentMa, 1),
            TempC = temperatureFaulty ? null : Math.Round(tempC, 2),
            Pwm = _pwm,
            State = state,
            SensorFaults = faultySensors.Count > 0 ? faultySensors : null,
        };

        await PublishJsonAsync(MessageKind.Telemetry, telemetry, MqttQualityOfServiceLevel.AtMostOnce, retain: false, cancellationToken);
        Log($"seq={telemetry.Seq} vib={telemetry.VibRmsG:0.0000} g  akım={telemetry.CurrentMa:0.0} mA  sıcaklık={telemetry.TempC:0.00} °C  pwm={_pwm}  durum={state}"
            + (faultySensors.Count > 0 ? $"  arızalı sensör={string.Join(",", faultySensors)}" : ""));
    }

    private async Task CheckThresholdsAsync(
        DateTimeOffset now, double vibRmsG, double currentMa, double tempC, IReadOnlyList<string> faultySensors,
        CancellationToken cancellationToken)
    {
        // Kalibrasyon bitmeden bu işlev çağrılmaz; _calibration bu noktada her zaman doludur.
        CalibPayload calibration = _calibration!;

        var checks = new (ThresholdDetector Detector, double Value, double Threshold)[]
        {
            (_vibrationDetector, vibRmsG, calibration.Vib!.Threshold!.Value),
            (_currentDetector, currentMa, calibration.Current!.Threshold!.Value),
            (_temperatureDetector, tempC, _temperatureThresholdC),
        };

        foreach ((ThresholdDetector detector, double value, double threshold) in checks)
        {
            // Arızalı sensörün ölçümü yoktur; sayaçları ve süren alarmı olduğu gibi kalır. Sensör adı ile alarm türü aynıdır.
            if (faultySensors.Contains(detector.AlarmType))
            {
                continue;
            }

            string? alarmEvent = detector.Update(value, threshold);
            if (alarmEvent is null)
            {
                continue;
            }

            var alarm = new AlarmPayload
            {
                Ts = now.ToUnixTimeMilliseconds(),
                Type = detector.AlarmType,
                Event = alarmEvent,
                Value = Math.Round(value, 4),
                Threshold = Math.Round(threshold, 4),
            };

            await PublishJsonAsync(MessageKind.Alarm, alarm, MqttQualityOfServiceLevel.AtLeastOnce, retain: false, cancellationToken);
            Log($"ALARM {alarmEvent}: {detector.AlarmType}, değer {value:0.####}, eşik {threshold:0.####}");
        }
    }

    /// <summary>
    /// Alarmı süren kanal varsa "alarm", eşiği aşan ama henüz alarm başlatmayan kanal varsa "warning".
    /// Arızalı sensörün arızadan önceki son ölçümü "warning" için sayılmaz.
    /// </summary>
    private string CurrentState(IReadOnlyList<string> faultySensors)
    {
        ThresholdDetector[] detectors = [_vibrationDetector, _currentDetector, _temperatureDetector];
        if (detectors.Any(detector => detector.IsAlarmActive))
        {
            return TelemetryStates.Alarm;
        }

        bool anyLastSampleAbove = detectors.Any(
            detector => detector.IsLastSampleAbove && !faultySensors.Contains(detector.AlarmType));
        return anyLastSampleAbove ? TelemetryStates.Warning : TelemetryStates.Normal;
    }

    private void StartCalibration(DateTimeOffset now)
    {
        _isCalibrating = true;
        _calibrationEndsAt = now + CalibrationDuration;
        _calibrationVibrationSamples.Clear();
        _calibrationCurrentSamples.Clear();
        Log($"Kalibrasyon başladı ({CalibrationDuration.TotalSeconds} sn).");
    }

    private async Task FinishCalibrationAsync(DateTimeOffset now, CancellationToken cancellationToken)
    {
        (double vibMean, double vibStd) = MeanAndStandardDeviation(_calibrationVibrationSamples);
        (double currentMean, double currentStd) = MeanAndStandardDeviation(_calibrationCurrentSamples);

        _calibration = new CalibPayload
        {
            Ts = now.ToUnixTimeMilliseconds(),
            Vib = new CalibChannel
            {
                Mean = Math.Round(vibMean, 4),
                Std = Math.Round(vibStd, 4),
                Threshold = Math.Round(vibMean + ThresholdSigmaMultiplier * vibStd, 4),
            },
            Current = new CalibChannel
            {
                Mean = Math.Round(currentMean, 1),
                Std = Math.Round(currentStd, 2),
                Threshold = Math.Round(currentMean + ThresholdSigmaMultiplier * currentStd, 1),
            },
            Temp = new CalibChannel { Threshold = _temperatureThresholdC },
        };

        _isCalibrating = false;
        await PublishCalibrationAsync(cancellationToken);
        Log($"Kalibrasyon bitti. Titreşim eşiği {_calibration.Vib.Threshold} g, akım eşiği {_calibration.Current.Threshold} mA, sıcaklık eşiği {_temperatureThresholdC} °C.");
    }

    private Task PublishCalibrationAsync(CancellationToken cancellationToken)
    {
        // Kalibrasyon sonucu "retain" ile gönderilir: broker son kalibrasyonu saklar ve sonradan bağlanan sunucuya da iletir.
        return _calibration is null
            ? Task.CompletedTask
            : PublishJsonAsync(MessageKind.Calib, _calibration, MqttQualityOfServiceLevel.AtLeastOnce, retain: true, cancellationToken);
    }

    private async Task ApplyPendingCommandsAsync(DateTimeOffset now, CancellationToken cancellationToken)
    {
        while (_pendingCommands.TryDequeue(out CommandPayload? command))
        {
            Log($"Komut alındı: {command.Id} {command.Cmd} {FormatParams(command.Params)}");

            switch (command.Cmd)
            {
                case CommandNames.Calibrate:
                    // Yeniden kalibrasyondan önce süren alarmlar kapatılır. Yoksa sunucuda bitişi hiç gelmeyen açık alarmlar kalır.
                    await EndActiveAlarmsAsync(now, cancellationToken);
                    StartCalibration(now);
                    break;

                case CommandNames.SetThreshold when command.Params?.TryGetValue("temp", out double temp) == true:
                    _temperatureThresholdC = temp;
                    if (_calibration is not null)
                    {
                        _calibration = _calibration with { Ts = now.ToUnixTimeMilliseconds(), Temp = new CalibChannel { Threshold = temp } };
                        await PublishCalibrationAsync(cancellationToken);
                    }

                    Log($"Sıcaklık eşiği {temp} °C yapıldı.");
                    break;

                case CommandNames.SetPwm when command.Params?.TryGetValue("pwm", out double pwm) == true:
                    _pwm = (int)Math.Clamp(Math.Round(pwm), 0, 100);
                    Log($"PWM {_pwm} yapıldı.");
                    break;

                default:
                    Log($"Tanınmayan ya da parametresi eksik komut atlandı: {command.Cmd}");
                    break;
            }
        }
    }

    private async Task EndActiveAlarmsAsync(DateTimeOffset now, CancellationToken cancellationToken)
    {
        foreach (ThresholdDetector detector in new[] { _vibrationDetector, _currentDetector, _temperatureDetector })
        {
            if (detector.IsAlarmActive)
            {
                var alarm = new AlarmPayload
                {
                    Ts = now.ToUnixTimeMilliseconds(),
                    Type = detector.AlarmType,
                    Event = AlarmEvents.End,
                };
                await PublishJsonAsync(MessageKind.Alarm, alarm, MqttQualityOfServiceLevel.AtLeastOnce, retain: false, cancellationToken);
                Log($"ALARM end: {detector.AlarmType} (yeniden kalibrasyon)");
            }

            detector.Reset();
        }
    }

    private async Task EnsureConnectedAsync(CancellationToken cancellationToken)
    {
        if (_client.IsConnected)
        {
            return;
        }

        try
        {
            MqttClientOptions clientOptions = new MqttClientOptionsBuilder()
                .WithTcpServer(options.Host, options.Port)
                .WithCredentials(options.Username, options.Password)
                .WithClientId(options.DeviceId)
                .WithCleanSession(true)
                .WithKeepAlivePeriod(KeepAlivePeriod)
                .WithTimeout(TimeSpan.FromSeconds(5))
                // Son vasiyet mesajı: bağlantı düzgün kapatılmadan koparsa broker status konusuna "offline" yazar.
                .WithWillTopic(Topics.Build(options.DeviceId, MessageKind.Status))
                .WithWillPayload(Encoding.UTF8.GetBytes(StatusValues.Offline))
                .WithWillQualityOfServiceLevel(MqttQualityOfServiceLevel.AtLeastOnce)
                .WithWillRetain(true)
                .Build();

            await _client.ConnectAsync(clientOptions, cancellationToken);

            MqttClientSubscribeOptions subscribeOptions = new MqttClientSubscribeOptionsBuilder()
                .WithTopicFilter(filter => filter
                    .WithTopic(Topics.Build(options.DeviceId, MessageKind.Command))
                    .WithQualityOfServiceLevel(MqttQualityOfServiceLevel.AtLeastOnce))
                .Build();
            await _client.SubscribeAsync(subscribeOptions, cancellationToken);

            await PublishTextAsync(MessageKind.Status, StatusValues.Online, retain: true, cancellationToken);

            // Bağlantı koptuktan sonra yeniden bağlanıldıysa son kalibrasyon tekrar gönderilir.
            await PublishCalibrationAsync(cancellationToken);
            Log($"MQTT bağlandı: {options.Host}:{options.Port}, istemci kimliği {options.DeviceId}");
        }
        catch (Exception ex) when (!cancellationToken.IsCancellationRequested)
        {
            // Gerçek cihazda olduğu gibi ölçüm ve yerel alarm mantığı bağlantı olmadan da çalışmaya devam eder.
            Log($"MQTT'ye bağlanılamadı: {ex.Message}. Bir sonraki ölçümde tekrar denenecek.");
        }
    }

    /// <summary>
    /// Dropout senaryosu: cihaz son vasiyet mesajı yayınlanmadan susar.
    ///
    /// MQTT 3.1.1'de broker son vasiyet mesajını yalnızca bağlantı düzgün kapatılmadan koptuğunda yayınlar.
    /// Burada bağlantı normal bir DISCONNECT paketiyle kapatılır, bu yüzden broker "offline" yazmaz ve
    /// status konusunda saklı değer "online" olarak kalır. Sunucu cihazın koptuğunu yalnızca sessizlikten,
    /// yani OfflineMonitor ile anlayabilir. Bu senaryonun amacı tam olarak bu denetimi sınamaktır.
    /// </summary>
    private async Task DropOutAsync()
    {
        Log($"Dropout: {Scenarios.DropoutAtSeconds} sn doldu. Cihaz son vasiyet mesajı göndermeden susuyor.");
        try
        {
            MqttClientDisconnectOptions disconnectOptions = new MqttClientDisconnectOptionsBuilder()
                .WithReason(MqttClientDisconnectOptionsReason.NormalDisconnection)
                .Build();
            await _client.DisconnectAsync(disconnectOptions, CancellationToken.None);
        }
        catch (Exception ex)
        {
            Log($"Bağlantı kapatılırken hata: {ex.Message}");
        }
    }

    /// <summary>Ctrl+C ile kapatma: "offline" yayınlanır ve bağlantı düzgün kapatılır.</summary>
    private async Task ShutdownCleanlyAsync()
    {
        if (!_client.IsConnected)
        {
            return;
        }

        try
        {
            await PublishTextAsync(MessageKind.Status, StatusValues.Offline, retain: true, CancellationToken.None);
            await _client.DisconnectAsync(new MqttClientDisconnectOptionsBuilder().Build(), CancellationToken.None);
            Log("Simülatör kapatıldı.");
        }
        catch (Exception ex)
        {
            Log($"Kapanırken hata: {ex.Message}");
        }
    }

    private async Task PublishJsonAsync<T>(
        MessageKind kind, T payload, MqttQualityOfServiceLevel qos, bool retain, CancellationToken cancellationToken)
    {
        if (!_client.IsConnected)
        {
            return;
        }

        MqttApplicationMessage message = new MqttApplicationMessageBuilder()
            .WithTopic(Topics.Build(options.DeviceId, kind))
            .WithPayload(JsonSerializer.SerializeToUtf8Bytes(payload, Json.Options))
            .WithQualityOfServiceLevel(qos)
            .WithRetainFlag(retain)
            .Build();

        try
        {
            await _client.PublishAsync(message, cancellationToken);
        }
        catch (Exception ex) when (!cancellationToken.IsCancellationRequested)
        {
            Log($"Yayın başarısız ({kind}): {ex.Message}");
        }
    }

    private async Task PublishTextAsync(MessageKind kind, string text, bool retain, CancellationToken cancellationToken)
    {
        MqttApplicationMessage message = new MqttApplicationMessageBuilder()
            .WithTopic(Topics.Build(options.DeviceId, kind))
            .WithPayload(text)
            .WithQualityOfServiceLevel(MqttQualityOfServiceLevel.AtLeastOnce)
            .WithRetainFlag(retain)
            .Build();
        await _client.PublishAsync(message, cancellationToken);
    }

    private Task OnMessageReceivedAsync(MqttApplicationMessageReceivedEventArgs eventArgs)
    {
        try
        {
            byte[] payload = eventArgs.ApplicationMessage.Payload.ToArray();
            CommandPayload? command = JsonSerializer.Deserialize<CommandPayload>(payload, Json.Options);
            if (command is not null)
            {
                _pendingCommands.Enqueue(command);
            }
        }
        catch (JsonException ex)
        {
            Log($"Okunamayan komut atlandı: {ex.Message}");
        }

        return Task.CompletedTask;
    }

    private static (double Mean, double StandardDeviation) MeanAndStandardDeviation(IReadOnlyList<double> samples)
    {
        if (samples.Count == 0)
        {
            return (0, 0);
        }

        double mean = samples.Average();
        double variance = samples.Sum(sample => (sample - mean) * (sample - mean)) / samples.Count;
        return (mean, Math.Sqrt(variance));
    }

    /// <summary>
    /// Ortalaması 0, standart sapması 1 olan normal dağılımlı rastgele sayı (Box-Muller yöntemi).
    /// .NET'in Random sınıfında bu dağılım hazır olmadığı için iki düzgün dağılımlı sayıdan üretilir.
    /// </summary>
    private static double NextGaussian()
    {
        double uniform1 = 1.0 - Random.Shared.NextDouble(); // 0 değerini dışarıda bırakır; log(0) tanımsızdır.
        double uniform2 = Random.Shared.NextDouble();
        return Math.Sqrt(-2.0 * Math.Log(uniform1)) * Math.Cos(2.0 * Math.PI * uniform2);
    }

    private static string FormatParams(IReadOnlyDictionary<string, double>? parameters)
        => parameters is null ? "" : string.Join(", ", parameters.Select(pair => $"{pair.Key}={pair.Value}"));

    private void Log(string message)
        => Console.WriteLine($"{DateTime.Now:HH:mm:ss} [{options.DeviceId}] {message}");
}
