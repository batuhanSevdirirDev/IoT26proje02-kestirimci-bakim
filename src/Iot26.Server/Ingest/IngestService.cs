using System.Collections.Concurrent;
using System.Text.Json;
using Iot26.Contracts;
using Iot26.Server.Data;
using Iot26.Server.Live;
using Iot26.Server.Mqtt;

namespace Iot26.Server.Ingest;

/// <summary>HandleAsync işlevinin sonucu. Testler mesajın kabul edilip edilmediğini buradan okur.</summary>
public enum IngestResult
{
    /// <summary>Mesaj doğrulandı ve işlendi.</summary>
    Accepted,

    /// <summary>Mesaj bozuk ya da mantıksız olduğu için reddedildi ve loglandı.</summary>
    Rejected,

    /// <summary>Sunucunun işlemediği bir mesaj türü geldi (örneğin cmd).</summary>
    Ignored,
}

/// <summary>
/// Cihazdan gelen mesajlara uygulanan iş kuralları.
/// MQTT'yi hiç bilmez: girdi olarak IncomingMessage alır. Bu sayede birim testlerinde broker olmadan doğrudan çağrılır.
/// </summary>
public sealed class IngestService(
    DeviceRepository devices,
    TelemetryRepository telemetry,
    AlarmRepository alarms,
    DeviceStatusTracker statusTracker,
    LiveHub liveHub,
    ILogger<IngestService> logger)
{
    /// <summary>
    /// 1 Ocak 2020 00:00 UTC, epoch ms.
    /// ESP32 saatini NTP'den alamadıysa açılıştan beri geçen süreyi gönderir ve bu değer 1970 yılına denk gelir.
    /// Bu tarihten önceki zaman damgalarına güvenilmez; onların yerine sunucunun mesajı aldığı an kullanılır.
    /// Aksi hâlde ölçümler 1970 tarihiyle kaydedilir, grafikte görünmez ve saklama servisi onları hemen siler.
    /// </summary>
    public const long EarliestTrustedDeviceTimestampMs = 1_577_836_800_000;

    /// <summary>
    /// Cihaz "alarm" durumundan çıktıktan sonra alarmın bitiş mesajı için beklenen süre.
    /// Cihaz bu mesajı, alarmın bittiği ölçümden hemen sonra gönderir; broker onayı gelmezse 10 saniye sonra yeniden dener.
    /// Süre bu yeniden denemeyi de kapsar. Mesaj bu sürede gelmediyse artık gelmeyecektir.
    /// </summary>
    public const long AlarmEndGracePeriodMs = 15_000;

    // Her cihazın seq taşıyan son ölçümü. Paket kaybını ve cihazın yeniden başladığını anlamak için bellekte tutulur.
    private readonly ConcurrentDictionary<string, TelemetryRow> _lastTelemetryByDevice = new();

    // Her cihazdan gelen son alarm mesajı. Aynı mesajın ikinci kez geldiğini anlamak için bellekte tutulur.
    private readonly ConcurrentDictionary<string, AlarmPayload> _lastAlarmMessageByDevice = new();

    // Cihazın "alarm" dışındaki durumları kesintisiz bildirmeye başladığı ölçümün zamanı. Cihaz "alarm" bildirince silinir.
    private readonly ConcurrentDictionary<string, long> _noAlarmSinceByDevice = new();

    // Her cihazın son telemetrisindeki arızalı sensörler. Yalnızca değişikliği bir kez loglamak için tutulur.
    private readonly ConcurrentDictionary<string, string> _lastSensorFaultsByDevice = new();

    public Task<IngestResult> HandleAsync(IncomingMessage message, CancellationToken cancellationToken) => message.Kind switch
    {
        MessageKind.Telemetry => HandleTelemetryAsync(message, cancellationToken),
        MessageKind.Alarm => HandleAlarmAsync(message, cancellationToken),
        MessageKind.Status => HandleStatusAsync(message, cancellationToken),
        MessageKind.Calib => HandleCalibAsync(message, cancellationToken),
        _ => Task.FromResult(IngestResult.Ignored),
    };

    /// <summary>
    /// Cihazın gönderdiği zaman damgası güvenilirse onu, değilse sunucunun alış zamanını döndürür.
    /// 0, eksik ya da 2020'den önceki değerler güvenilmez sayılır.
    /// </summary>
    public static long ResolveTimestamp(long? deviceTimestampMs, long receivedAtMs)
        => deviceTimestampMs is long ts && ts >= EarliestTrustedDeviceTimestampMs ? ts : receivedAtMs;

    private async Task<IngestResult> HandleTelemetryAsync(IncomingMessage message, CancellationToken cancellationToken)
    {
        if (!PayloadValidator.TryParseTelemetry(message.Payload, out TelemetryPayload? payload, out string? error))
        {
            LogRejected(message, error);
            return IngestResult.Rejected;
        }

        long receivedAtMs = message.ReceivedAt.ToUnixTimeMilliseconds();

        // Üç ölçümden boş olan varsa sensörü arızalıdır; PayloadValidator bunu denetledi. Boş değer 0 yapılmadan saklanır.
        var row = new TelemetryRow
        {
            DeviceId = message.DeviceId,
            Ts = ResolveTimestamp(payload.Ts, receivedAtMs),
            Seq = payload.Seq,
            VibRmsG = payload.VibRmsG,
            CurrentMa = payload.CurrentMa,
            TempC = payload.TempC,
            Pwm = payload.Pwm,
            State = payload.State,
        };

        TelemetryRow? lastRowBeforeRestart = CheckSequence(row);
        LogSensorFaultChange(message.DeviceId, payload.SensorFaults ?? []);

        await telemetry.InsertAsync(row, cancellationToken);
        string statusBefore = await devices.MarkSeenAsync(message.DeviceId, receivedAtMs, cancellationToken);

        // Cihaz telemetri gönderiyorsa çalışıyor demektir. Daha önce sessiz kaldığı için çevrimdışı sayıldıysa
        // ya da hiç durum mesajı göndermediyse burada çevrimiçi yapılır.
        // Bu yapılmazsa kısa bir ağ kesintisinden sonra veri akmaya devam ederken panel cihazı çevrimdışı gösterir.
        if (statusBefore != StatusValues.Online)
        {
            await statusTracker.SetOnlineAsync(message.DeviceId, receivedAtMs, cancellationToken);
        }

        // Eski alarmlar tepe değerlerden önce kapatılır. Sıra ters olsaydı yeniden başlayan cihazın ilk ölçümü eski alarmın
        // tepe değerini yükseltebilirdi.
        await CloseAlarmsWithLostEndAsync(row, lastRowBeforeRestart, cancellationToken);
        await alarms.RaisePeaksFromTelemetryAsync(message.DeviceId, row.VibRmsG, row.CurrentMa, row.TempC, cancellationToken);

        liveHub.Publish(LiveEventTypes.Telemetry, message.DeviceId, row);
        return IngestResult.Accepted;
    }

    private async Task<IngestResult> HandleAlarmAsync(IncomingMessage message, CancellationToken cancellationToken)
    {
        if (!PayloadValidator.TryParseAlarm(message.Payload, out AlarmPayload? payload, out string? error))
        {
            LogRejected(message, error);
            return IngestResult.Rejected;
        }

        long receivedAtMs = message.ReceivedAt.ToUnixTimeMilliseconds();
        long eventAtMs = ResolveTimestamp(payload.Ts, receivedAtMs);
        string alarmType = payload.Type!;

        await devices.MarkSeenAsync(message.DeviceId, receivedAtMs, cancellationToken);

        if (IsRepeatedAlarmMessage(message.DeviceId, payload))
        {
            logger.LogInformation(
                "Aynı alarm mesajı ikinci kez geldi, atlandı: {DeviceId} {AlarmType} {AlarmEvent}",
                message.DeviceId, alarmType, payload.Event);
            return IngestResult.Accepted;
        }

        if (payload.Event == AlarmEvents.Start)
        {
            // Cihaz, süren bir alarmın bitişini bildirmeden aynı türde yeni bir alarm başlatmaz. Açık alarm bu alarmdan önce
            // başlamışsa onun bitiş mesajı kaybolmuştur; örneğin cihaz alarm sürerken yeniden başlamıştır. Eski alarm
            // kapatılmasaydı yeni alarm ayrı kaydedilmez, eskisinin devamı gibi görünürdü.
            await CloseWithUnknownEndAsync(
                message.DeviceId, alarmType, startedBeforeMs: eventAtMs, closedAtMs: eventAtMs,
                reason: "cihaz aynı türde yeni bir alarm başlattı", cancellationToken);

            (AlarmRow alarm, bool created) = await alarms.OpenOrRaisePeakAsync(
                message.DeviceId, alarmType, eventAtMs, payload.Value, payload.Threshold, cancellationToken);

            if (created)
            {
                logger.LogWarning(
                    "Alarm başladı: {DeviceId} {AlarmType}, değer {Value}, eşik {Threshold}",
                    message.DeviceId, alarmType, payload.Value, payload.Threshold);
            }
            else
            {
                logger.LogInformation(
                    "Aynı türde açık alarm zaten var, yeni alarm açılmadı: {DeviceId} {AlarmType}",
                    message.DeviceId, alarmType);
            }

            liveHub.Publish(LiveEventTypes.Alarm, message.DeviceId, alarm);
        }
        else
        {
            AlarmRow? closedAlarm = await alarms.CloseOpenAsync(message.DeviceId, alarmType, eventAtMs, cancellationToken);
            if (closedAlarm is null)
            {
                // Sunucu, alarmın başladığı sırada kapalıysa başlangıç mesajını hiç almamış olabilir.
                logger.LogInformation(
                    "Bitiş mesajı geldi ama açık alarm yok: {DeviceId} {AlarmType}",
                    message.DeviceId, alarmType);
            }
            else
            {
                logger.LogInformation("Alarm bitti: {DeviceId} {AlarmType}", message.DeviceId, alarmType);
                liveHub.Publish(LiveEventTypes.Alarm, message.DeviceId, closedAlarm);
            }
        }

        return IngestResult.Accepted;
    }

    private async Task<IngestResult> HandleStatusAsync(IncomingMessage message, CancellationToken cancellationToken)
    {
        if (!PayloadValidator.TryParseStatus(message.Payload, out string? status, out string? error))
        {
            LogRejected(message, error);
            return IngestResult.Rejected;
        }

        long receivedAtMs = message.ReceivedAt.ToUnixTimeMilliseconds();

        if (status == StatusValues.Online)
        {
            await statusTracker.SetOnlineAsync(message.DeviceId, receivedAtMs, cancellationToken);
        }
        else
        {
            logger.LogWarning("Cihaz çevrimdışı mesajı geldi: {DeviceId}", message.DeviceId);
            await statusTracker.SetOfflineAsync(message.DeviceId, receivedAtMs, cancellationToken);
        }

        return IngestResult.Accepted;
    }

    private async Task<IngestResult> HandleCalibAsync(IncomingMessage message, CancellationToken cancellationToken)
    {
        if (!PayloadValidator.TryParseCalib(message.Payload, out CalibPayload? payload, out string? error))
        {
            LogRejected(message, error);
            return IngestResult.Rejected;
        }

        // Gelen metin olduğu gibi değil, okunan nesneden yeniden üretilerek saklanır.
        // Böylece veritabanında yalnızca tanınan alanlar ve geçerli JSON bulunur.
        string calibJson = JsonSerializer.Serialize(payload, Json.Options);
        long receivedAtMs = message.ReceivedAt.ToUnixTimeMilliseconds();

        await devices.SetCalibAsync(message.DeviceId, calibJson, receivedAtMs, cancellationToken);
        logger.LogInformation("Kalibrasyon kaydedildi: {DeviceId}", message.DeviceId);

        liveHub.Publish(LiveEventTypes.Calib, message.DeviceId, payload);
        return IngestResult.Accepted;
    }

    /// <summary>
    /// Cihazın bir önceki alarm mesajıyla birebir aynı olan mesaj, onun tekrarıdır. Alarm mesajları QoS 1 ile gelir ve aynı
    /// mesaj birden fazla kez teslim edilebilir. Cihaz bir olayın onayını almadan sıradakini göndermediği için tekrar her
    /// zaman aslının hemen arkasından gelir; bir önceki mesaja bakmak yeterlidir.
    /// Başlangıç zamanını karşılaştırmak yetmez: cihaz saatini henüz bilmiyorsa mesajda zaman yoktur ve yerine yazılan alış
    /// zamanı iki teslimde farklı olur.
    /// </summary>
    private bool IsRepeatedAlarmMessage(string deviceId, AlarmPayload payload)
    {
        // AlarmPayload bir record olduğu için == bütün alanları karşılaştırır.
        bool isRepeated = _lastAlarmMessageByDevice.GetValueOrDefault(deviceId) == payload;
        _lastAlarmMessageByDevice[deviceId] = payload;
        return isRepeated;
    }

    /// <summary>
    /// Ardışık iki telemetri mesajının seq değerlerini karşılaştırır; paket kaybını ve cihazın yeniden başladığını loglar.
    /// Yeni değer bir öncekinden küçükse cihaz yeniden başlamıştır. Birden fazla artmışsa arada paket kaybolmuştur.
    /// Cihaz yeniden başlamışsa ondan önceki son ölçümü, başlamamışsa boş döndürür.
    /// </summary>
    private TelemetryRow? CheckSequence(TelemetryRow row)
    {
        if (row.Seq is not long currentSeq)
        {
            return null;
        }

        TelemetryRow? previousRow = _lastTelemetryByDevice.GetValueOrDefault(row.DeviceId);
        _lastTelemetryByDevice[row.DeviceId] = row;
        if (previousRow?.Seq is not long previousSeq)
        {
            return null;
        }

        if (currentSeq < previousSeq)
        {
            logger.LogInformation(
                "Cihaz yeniden başlamış: {DeviceId}. seq {PreviousSeq} değerinden {CurrentSeq} değerine düştü.",
                row.DeviceId, previousSeq, currentSeq);
            return previousRow;
        }

        if (currentSeq > previousSeq + 1)
        {
            logger.LogWarning(
                "Telemetri paketi kaybı: {DeviceId}. {MissingCount} paket eksik (seq {PreviousSeq} sonrası {CurrentSeq} geldi).",
                row.DeviceId, currentSeq - previousSeq - 1, previousSeq, currentSeq);
        }

        return null;
    }

    /// <summary>
    /// Bitiş mesajı artık gelmeyecek alarmları kapatır. Cihaz süren alarmlarını ve henüz göndermediği mesajları yalnızca
    /// RAM'de tutar; alarm sürerken yeniden başlarsa o alarmın bittiğini hiç bildirmez. İki denetim yapılır:
    /// 1. seq küçüldüyse cihaz yeniden başlamıştır. Bundan önce başlamış alarmlar hemen kapatılır.
    /// 2. Cihaz AlarmEndGracePeriodMs boyunca "alarm" durumu bildirmediyse süren alarmı yoktur. Bu denetim, seq değerinin
    ///    yetmediği durumlar içindir: sunucu da yeniden başlamıştır ve önceki seq değerini bilmiyordur, cihaz yeniden
    ///    başlamadan önce çok kısa çalıştığı için seq küçülmemiştir ya da bitiş mesajı sunucu kapalıyken gönderilmiştir.
    /// </summary>
    private async Task CloseAlarmsWithLostEndAsync(
        TelemetryRow row, TelemetryRow? lastRowBeforeRestart, CancellationToken cancellationToken)
    {
        if (lastRowBeforeRestart is not null)
        {
            // Yeniden başlayan cihazın yeni alarmı ilk ölçümden önce gelmiş olabilir. O alarm, yeniden başlamadan önceki son
            // ölçümden sonra başladığı için kapatılmaz. Son ölçümle aynı anda başlayan alarm ise eskidir; +1 onu da kapsar.
            await CloseWithUnknownEndAsync(
                row.DeviceId, alarmType: null, startedBeforeMs: lastRowBeforeRestart.Ts + 1, closedAtMs: row.Ts,
                reason: "cihaz yeniden başladı", cancellationToken);
        }

        if (row.State == TelemetryStates.Alarm)
        {
            _noAlarmSinceByDevice.TryRemove(row.DeviceId, out _);
            return;
        }

        long noAlarmSinceMs = _noAlarmSinceByDevice.GetOrAdd(row.DeviceId, row.Ts);
        if (row.Ts - noAlarmSinceMs < AlarmEndGracePeriodMs)
        {
            return;
        }

        // Bağlantı koptuğunda saklanan eski ölçümler sonradan gelir ve kopukluk sırasında başlayan alarmdan öncesine ait
        // olabilir. Bu yüzden yalnızca ölçümden en az bekleme süresi kadar önce başlamış alarmlar kapatılır.
        await CloseWithUnknownEndAsync(
            row.DeviceId, alarmType: null, startedBeforeMs: row.Ts - AlarmEndGracePeriodMs, closedAtMs: row.Ts,
            reason: "cihaz artık alarm bildirmiyor", cancellationToken);
    }

    /// <summary>Koşullara uyan açık sensör alarmlarını "bitişi bilinmiyor" olarak kapatır, loglar ve canlı akışa gönderir.</summary>
    private async Task CloseWithUnknownEndAsync(
        string deviceId, string? alarmType, long startedBeforeMs, long closedAtMs, string reason, CancellationToken cancellationToken)
    {
        IReadOnlyList<AlarmRow> closedAlarms = await alarms.CloseWithUnknownEndAsync(
            deviceId, alarmType, startedBeforeMs, closedAtMs, cancellationToken);

        foreach (AlarmRow closedAlarm in closedAlarms)
        {
            logger.LogWarning(
                "Alarm, bitiş mesajı gelmeden kapatıldı: {DeviceId} {AlarmType}. Sebep: {Reason}.",
                deviceId, closedAlarm.Type, reason);
            liveHub.Publish(LiveEventTypes.Alarm, deviceId, closedAlarm);
        }
    }

    /// <summary>
    /// Arızalı sensörler değiştiğinde bir log satırı yazar. Telemetri saniyede bir geldiği için arıza sürerken
    /// her mesajda yeniden yazılmaz.
    /// </summary>
    private void LogSensorFaultChange(string deviceId, IReadOnlyList<string> sensorFaults)
    {
        // Sıralama ve tekrarlar atılır; aynı sensörlerin farklı sırayla gelmesi değişiklik sayılmaz.
        string faults = string.Join(", ", sensorFaults.Distinct().Order());
        string previousFaults = _lastSensorFaultsByDevice.GetValueOrDefault(deviceId, "");
        if (faults == previousFaults)
        {
            return;
        }

        _lastSensorFaultsByDevice[deviceId] = faults;
        if (faults == "")
        {
            logger.LogInformation("Sensör arızası bitti: {DeviceId}. Bütün sensörler ölçüm veriyor.", deviceId);
        }
        else
        {
            logger.LogWarning("Sensör arızası: {DeviceId} {SensorFaults}. Bu sensörden ölçüm gelmiyor.", deviceId, faults);
        }
    }

    private void LogRejected(IncomingMessage message, string reason)
    {
        logger.LogWarning(
            "Geçersiz mesaj reddedildi: {DeviceId} {Kind}. Sebep: {Reason}",
            message.DeviceId, message.Kind, reason);
    }
}
