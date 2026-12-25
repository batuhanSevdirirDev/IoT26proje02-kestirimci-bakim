using Iot26.Contracts;
using Iot26.Server.Data;
using Iot26.Server.Data.Entities;
using Iot26.Server.Ingest;
using Iot26.Server.Live;
using Microsoft.EntityFrameworkCore;

namespace Iot26.Server.Tests;

/// <summary>
/// Gelen mesajlara uygulanan iş kuralları: telemetri kaydı, alarm açma/kapama, çevrimdışı takibi, kalibrasyon.
/// Her test kendi geçici veritabanını kullanır.
/// </summary>
public class IngestServiceTests
{
    private const string DeviceId = "esp32-01";

    // ---------- telemetri ----------

    [Fact]
    public async Task Telemetry_IsStored_AndDeviceBecomesOnline()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();

        IngestResult result = await context.SendTelemetryAsync(DeviceId, vibRmsG: 0.042, currentMa: 187.5, tempC: 31.6, seq: 7);

        Assert.Equal(IngestResult.Accepted, result);

        TelemetryRow? stored = await context.Telemetry.GetLatestAsync(DeviceId, CancellationToken.None);
        Assert.NotNull(stored);
        Assert.Equal(0.042, stored.VibRmsG);
        Assert.Equal(187.5, stored.CurrentMa);
        Assert.Equal(31.6, stored.TempC);
        Assert.Equal(60, stored.Pwm);
        Assert.Equal(7, stored.Seq);
        Assert.Equal("normal", stored.State);

        DeviceRow? device = await context.Devices.GetAsync(DeviceId, CancellationToken.None);
        Assert.NotNull(device);
        Assert.Equal(StatusValues.Online, device.Status);
        Assert.Equal(context.NowMs, device.FirstSeen);
        Assert.Equal(context.NowMs, device.LastSeen);
    }

    [Theory]
    [InlineData("")]                   // ts alanı yok
    [InlineData("\"ts\":0,")]          // ts = 0
    [InlineData("\"ts\":5000,")]       // NTP'siz ESP32: açılıştan beri 5 saniye, 1970 tarihine denk gelir
    public async Task Telemetry_WithMissingOrUntrustedTimestamp_UsesReceivedTime(string tsField)
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        string json = $$"""{{{tsField}}"vib_rms_g":0.04,"current_ma":180,"temp_c":30,"state":"normal"}""";

        await context.SendAsync(DeviceId, MessageKind.Telemetry, json);

        TelemetryRow? stored = await context.Telemetry.GetLatestAsync(DeviceId, CancellationToken.None);
        Assert.Equal(context.NowMs, stored!.Ts);
    }

    [Fact]
    public async Task Telemetry_WithTrustedTimestamp_KeepsDeviceTime()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        long deviceTime = context.NowMs - 1500; // cihaz saati sunucudan 1,5 saniye geride

        await context.SendAsync(DeviceId, MessageKind.Telemetry,
            $$"""{"ts":{{deviceTime}},"vib_rms_g":0.04,"current_ma":180,"temp_c":30,"state":"normal"}""");

        TelemetryRow? stored = await context.Telemetry.GetLatestAsync(DeviceId, CancellationToken.None);
        Assert.Equal(deviceTime, stored!.Ts);
    }

    [Fact]
    public async Task Telemetry_Invalid_IsRejected_AndNothingIsStored()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();

        IngestResult result = await context.SendAsync(DeviceId, MessageKind.Telemetry, "{bozuk json");

        Assert.Equal(IngestResult.Rejected, result);
        Assert.Null(await context.Telemetry.GetLatestAsync(DeviceId, CancellationToken.None));
        Assert.Null(await context.Devices.GetAsync(DeviceId, CancellationToken.None));
    }

    [Fact]
    public async Task Telemetry_IsPublishedToLiveSubscribers()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        (Guid subscriptionId, var reader) = context.LiveHub.Subscribe();

        await context.SendTelemetryAsync(DeviceId, vibRmsG: 0.05);

        // İlk telemetri cihazı çevrimiçi yaptığı için önce "status" olayı, sonra "telemetry" olayı gelir.
        var events = new List<LiveEvent>();
        while (reader.TryRead(out LiveEvent? liveEvent))
        {
            events.Add(liveEvent);
        }

        LiveEvent telemetryEvent = Assert.Single(events, e => e.Type == LiveEventTypes.Telemetry);
        Assert.Equal(DeviceId, telemetryEvent.DeviceId);
        Assert.Equal(0.05, Assert.IsType<TelemetryRow>(telemetryEvent.Data).VibRmsG);

        context.LiveHub.Unsubscribe(subscriptionId);
    }

    // ---------- telemetri: arızalı sensör ----------

    [Fact]
    public async Task Telemetry_WithFaultySensor_StoresOtherMeasurements_AndLeavesFaultyOneEmpty()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();

        IngestResult result = await context.SendTelemetryWithFaultsAsync(DeviceId, SensorNames.Vibration);

        Assert.Equal(IngestResult.Accepted, result);
        TelemetryRow? stored = await context.Telemetry.GetLatestAsync(DeviceId, CancellationToken.None);
        Assert.NotNull(stored);
        Assert.Null(stored.VibRmsG);
        Assert.Equal(180, stored.CurrentMa);
        Assert.Equal(30, stored.TempC);
    }

    [Fact]
    public async Task Telemetry_AfterSensorRecovers_StoresItsValueAgain()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();

        await context.SendTelemetryAsync(DeviceId, tempC: 30);
        context.Time.Advance(TimeSpan.FromSeconds(1));
        await context.SendTelemetryWithFaultsAsync(DeviceId, SensorNames.Temperature);
        context.Time.Advance(TimeSpan.FromSeconds(1));
        await context.SendTelemetryAsync(DeviceId, tempC: 31);

        IReadOnlyList<TelemetryRow> rows = await context.Telemetry.GetRangeAsync(DeviceId, 0, context.NowMs, 100, CancellationToken.None);
        Assert.Equal([30, null, 31], rows.Select(row => row.TempC));
    }

    [Fact]
    public async Task DeviceWhoseSensorNeverStarted_StaysOnline_WhileOtherSensorsKeepSending()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync(offlineAfterSeconds: 10);

        // Titreşim sensörü açılıştan beri hiç başlamadı. Cihaz 30 saniye boyunca yalnızca diğer iki ölçümü gönderiyor.
        for (int second = 0; second < 30; second++)
        {
            await context.SendTelemetryWithFaultsAsync(DeviceId, SensorNames.Vibration);
            context.Time.Advance(TimeSpan.FromSeconds(1));
            Assert.Equal(0, await context.OfflineMonitor.CheckOnceAsync(CancellationToken.None));
        }

        Assert.Equal(StatusValues.Online, (await context.Devices.GetAsync(DeviceId, CancellationToken.None))!.Status);
        Assert.Empty(await context.Alarms.ListAsync(DeviceId, activeOnly: false, limit: 50, CancellationToken.None));
        IReadOnlyList<TelemetryRow> rows = await context.Telemetry.GetRangeAsync(DeviceId, 0, context.NowMs, 100, CancellationToken.None);
        Assert.Equal(30, rows.Count);
        Assert.All(rows, row => Assert.Null(row.VibRmsG));
        Assert.All(rows, row => Assert.Equal(180, row.CurrentMa));
    }

    [Fact]
    public async Task Telemetry_WithFaultySensor_IsPublishedToLiveSubscribers_WithEmptyValue()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        await context.SendTelemetryAsync(DeviceId); // cihaz çevrimiçi olur; sonraki mesaj yalnızca "telemetry" olayı üretir
        (_, var reader) = context.LiveHub.Subscribe();

        await context.SendTelemetryWithFaultsAsync(DeviceId, SensorNames.Current);

        Assert.True(reader.TryRead(out LiveEvent? liveEvent));
        Assert.Equal(LiveEventTypes.Telemetry, liveEvent.Type);
        TelemetryRow row = Assert.IsType<TelemetryRow>(liveEvent.Data);
        Assert.Null(row.CurrentMa);
        Assert.Equal(0.035, row.VibRmsG);
    }

    [Fact]
    public async Task Telemetry_WithFaultySensor_LeavesItsOpenAlarmUnchanged_ButRaisesOthers()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.20, threshold: 0.12);
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Temperature, AlarmEvents.Start, value: 26, threshold: 25);

        // Titreşim sensörü alarm sürerken koptu. Eski cihaz yazılımı son değeri (0,9 g) göndermeye devam ediyor.
        await context.SendAsync(DeviceId, MessageKind.Telemetry,
            """{"vib_rms_g":0.9,"current_ma":180,"temp_c":27,"state":"alarm","sensor_faults":["vibration"]}""");

        IReadOnlyList<AlarmRow> open = await context.Alarms.ListAsync(DeviceId, activeOnly: true, limit: 50, CancellationToken.None);
        Assert.Equal(0.20, open.Single(alarm => alarm.Type == AlarmTypes.Vibration).PeakValue);
        Assert.Equal(27, open.Single(alarm => alarm.Type == AlarmTypes.Temperature).PeakValue);
    }

    [Fact]
    public async Task MinuteAverages_SkipEmptyValues_AndAreEmptyWhenWholeMinuteHasNoMeasurement()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync(); // saat 10:00:00

        // İlk dakika: iki geçerli ölçüm ve aralarında bir arıza. Ortalama yalnızca geçerli ölçümlerden alınmalı.
        await context.SendTelemetryAsync(DeviceId, currentMa: 100);
        await context.SendTelemetryWithFaultsAsync(DeviceId, SensorNames.Current);
        await context.SendTelemetryAsync(DeviceId, currentMa: 200);

        // İkinci dakika: akım sensörü bütün dakika arızalı.
        context.Time.Advance(TimeSpan.FromMinutes(1));
        await context.SendTelemetryWithFaultsAsync(DeviceId, SensorNames.Current);
        await context.SendTelemetryWithFaultsAsync(DeviceId, SensorNames.Current);

        IReadOnlyList<TelemetryRow> minutes = await context.Telemetry.GetMinuteAveragesAsync(
            DeviceId, 0, context.NowMs, 100, CancellationToken.None);

        Assert.Equal([150, null], minutes.Select(minute => minute.CurrentMa));
        Assert.Equal([30, 30], minutes.Select(minute => minute.TempC));
    }

    [Fact]
    public async Task SensorFault_IsLoggedOnlyWhenItChanges()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();

        await context.SendTelemetryAsync(DeviceId);
        for (int second = 0; second < 5; second++)
        {
            await context.SendTelemetryWithFaultsAsync(DeviceId, SensorNames.Vibration);
        }

        await context.SendTelemetryAsync(DeviceId);
        await context.SendTelemetryAsync(DeviceId);

        string[] messages = context.IngestLog.Entries.Select(entry => entry.Message)
            .Where(message => message.StartsWith("Sensör arızası", StringComparison.Ordinal)).ToArray();
        Assert.Equal(2, messages.Length);
        Assert.Contains("vibration", messages[0]);
        Assert.StartsWith("Sensör arızası bitti", messages[1]);
    }

    // ---------- alarm ----------

    [Fact]
    public async Task AlarmStart_Twice_KeepsSingleOpenAlarm_WithHighestPeak()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();

        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.20, threshold: 0.12);
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.31, threshold: 0.12);
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.25, threshold: 0.12);

        IReadOnlyList<AlarmRow> alarms = await context.Alarms.ListAsync(DeviceId, activeOnly: false, limit: 50, CancellationToken.None);
        AlarmRow alarm = Assert.Single(alarms);
        Assert.Equal(AlarmTypes.Vibration, alarm.Type);
        Assert.Null(alarm.EndedAt);
        Assert.Equal(0.31, alarm.PeakValue); // tepe değer yalnızca yükselir
        Assert.Equal(0.12, alarm.Threshold);
    }

    [Fact]
    public async Task AlarmStart_OfDifferentTypes_OpensSeparateAlarms()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();

        await context.SendAlarmAsync(DeviceId, AlarmTypes.Current, AlarmEvents.Start, value: 240, threshold: 189);
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Temperature, AlarmEvents.Start, value: 51, threshold: 50);

        IReadOnlyList<AlarmRow> open = await context.Alarms.ListAsync(DeviceId, activeOnly: true, limit: 50, CancellationToken.None);
        Assert.Equal(2, open.Count);
    }

    [Fact]
    public async Task AlarmEnd_ClosesOpenAlarm()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.3, threshold: 0.12);

        context.Time.Advance(TimeSpan.FromSeconds(30));
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.End, value: 0.04, threshold: 0.12);

        AlarmRow alarm = Assert.Single(await context.Alarms.ListAsync(DeviceId, activeOnly: false, limit: 50, CancellationToken.None));
        Assert.Equal(context.NowMs, alarm.EndedAt);
        Assert.Equal(30_000, alarm.EndedAt - alarm.StartedAt);
        Assert.Empty(await context.Alarms.ListAsync(DeviceId, activeOnly: true, limit: 50, CancellationToken.None));
    }

    [Fact]
    public async Task AlarmEnd_WithoutOpenAlarm_ChangesNothing()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();

        IngestResult result = await context.SendAlarmAsync(DeviceId, AlarmTypes.Current, AlarmEvents.End, value: 180, threshold: 189);

        Assert.Equal(IngestResult.Accepted, result);
        Assert.Empty(await context.Alarms.ListAsync(DeviceId, activeOnly: false, limit: 50, CancellationToken.None));
    }

    [Fact]
    public async Task AlarmStart_AfterEnd_OpensNewAlarm()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();

        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.3, threshold: 0.12);
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.End, value: 0.04, threshold: 0.12);
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.2, threshold: 0.12);

        IReadOnlyList<AlarmRow> alarms = await context.Alarms.ListAsync(DeviceId, activeOnly: false, limit: 50, CancellationToken.None);
        Assert.Equal(2, alarms.Count);
        Assert.Single(alarms, alarm => alarm.EndedAt is null);
    }

    [Fact]
    public async Task OpenAlarmUniqueIndex_RejectsSecondOpenAlarm_ButAllowsClosedOnes()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        await using IotDbContext db = await context.ContextFactory.CreateDbContextAsync();

        // Aynı cihaz ve türde iki kapanmış alarm ve bir açık alarm: indeks yalnızca açık alarmları kapsadığı için kabul edilir.
        db.Alarms.Add(new Alarm { DeviceId = DeviceId, Type = AlarmTypes.Vibration, StartedAt = 1_000, EndedAt = 2_000 });
        db.Alarms.Add(new Alarm { DeviceId = DeviceId, Type = AlarmTypes.Vibration, StartedAt = 3_000, EndedAt = 4_000 });
        db.Alarms.Add(new Alarm { DeviceId = DeviceId, Type = AlarmTypes.Vibration, StartedAt = 5_000 });
        await db.SaveChangesAsync();

        // Aynı cihaz ve türde ikinci açık alarm: veritabanı eklemeyi reddeder.
        db.Alarms.Add(new Alarm { DeviceId = DeviceId, Type = AlarmTypes.Vibration, StartedAt = 6_000 });
        DbUpdateException exception = await Assert.ThrowsAsync<DbUpdateException>(() => db.SaveChangesAsync());
        Assert.True(SqliteErrors.IsDuplicateRow(exception));

        IReadOnlyList<AlarmRow> open = await context.Alarms.ListAsync(DeviceId, activeOnly: true, limit: 50, CancellationToken.None);
        Assert.Equal(5_000, Assert.Single(open).StartedAt);
    }

    [Fact]
    public async Task Telemetry_DuringActiveAlarm_RaisesPeakOnlyForMatchingType()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.20, threshold: 0.12);
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Temperature, AlarmEvents.Start, value: 51, threshold: 50);

        await context.SendTelemetryAsync(DeviceId, vibRmsG: 0.45, tempC: 50.5); // titreşim tepe değeri geçer, sıcaklık geçmez

        IReadOnlyList<AlarmRow> open = await context.Alarms.ListAsync(DeviceId, activeOnly: true, limit: 50, CancellationToken.None);
        Assert.Equal(0.45, open.Single(alarm => alarm.Type == AlarmTypes.Vibration).PeakValue);
        Assert.Equal(51, open.Single(alarm => alarm.Type == AlarmTypes.Temperature).PeakValue);
    }

    [Fact]
    public async Task Telemetry_AfterAlarmEnded_DoesNotChangeClosedAlarm()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.20, threshold: 0.12);
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.End, value: 0.04, threshold: 0.12);

        await context.SendTelemetryAsync(DeviceId, vibRmsG: 0.9);

        AlarmRow alarm = Assert.Single(await context.Alarms.ListAsync(DeviceId, activeOnly: false, limit: 50, CancellationToken.None));
        Assert.Equal(0.20, alarm.PeakValue);
    }

    // ---------- alarm: bitiş mesajı gelmeyen alarmlar ----------

    [Fact]
    public async Task DeviceRestart_ClosesOldAlarms_WithUnknownEnd()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        await context.SendTelemetryAsync(DeviceId, vibRmsG: 0.30, currentMa: 240, state: "alarm", seq: 741);
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.30, threshold: 0.12);
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Current, AlarmEvents.Start, value: 240, threshold: 189);
        long startedAt = context.NowMs;
        (Guid subscriptionId, var reader) = context.LiveHub.Subscribe();

        // Kart 20 saniye sonra yeniden bağlanıyor. Ölçüm numarası baştan başladığı için 741'den 10'a düşüyor.
        context.Time.Advance(TimeSpan.FromSeconds(20));
        await context.SendTelemetryAsync(DeviceId, vibRmsG: 0.90, seq: 10);

        Assert.Empty(await context.GetActiveAlarmsAsync(DeviceId));
        IReadOnlyList<AlarmRow> closed = await context.GetAllAlarmsAsync(DeviceId);
        Assert.Equal(2, closed.Count);
        Assert.All(closed, alarm =>
        {
            Assert.True(alarm.EndUnknown);
            Assert.Equal(startedAt, alarm.StartedAt);
            Assert.Equal(context.NowMs, alarm.EndedAt);
        });

        // Yeniden başladıktan sonraki 0,90 g eski alarma ait değildir; tepe değeri değiştirmez.
        Assert.Equal(0.30, closed.Single(alarm => alarm.Type == AlarmTypes.Vibration).PeakValue);

        // Panel listesini bu olaylarla yeniler.
        var published = new List<AlarmRow>();
        while (reader.TryRead(out LiveEvent? liveEvent))
        {
            if (liveEvent.Type == LiveEventTypes.Alarm)
            {
                published.Add(Assert.IsType<AlarmRow>(liveEvent.Data));
            }
        }

        Assert.Equal(2, published.Count);
        Assert.All(published, alarm => Assert.True(alarm.EndUnknown));
        context.LiveHub.Unsubscribe(subscriptionId);
    }

    [Fact]
    public async Task DeviceRestart_KeepsAlarmThatStartedAfterRestart()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        await context.SendTelemetryAsync(DeviceId, state: "alarm", seq: 500);
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.30, threshold: 0.12);
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Current, AlarmEvents.Start, value: 240, threshold: 189);
        long oldStart = context.NowMs;

        // Titreşim arızası yeniden başlamadan sonra da sürüyor. Cihaz yeni alarmın mesajını ilk ölçümden önce gönderir.
        context.Time.Advance(TimeSpan.FromSeconds(20));
        long newStart = context.NowMs;
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.28, threshold: 0.12);
        context.Time.Advance(TimeSpan.FromSeconds(1));
        await context.SendTelemetryAsync(DeviceId, vibRmsG: 0.35, state: "alarm", seq: 12);

        AlarmRow active = Assert.Single(await context.GetActiveAlarmsAsync(DeviceId));
        Assert.Equal(AlarmTypes.Vibration, active.Type);
        Assert.Equal(newStart, active.StartedAt);
        Assert.Equal(0.35, active.PeakValue);
        Assert.False(active.EndUnknown);

        AlarmRow[] old = (await context.GetAllAlarmsAsync(DeviceId)).Where(alarm => alarm.StartedAt == oldStart).ToArray();
        Assert.Equal(2, old.Length);
        Assert.All(old, alarm => Assert.True(alarm.EndUnknown));
        Assert.Equal(0.30, old.Single(alarm => alarm.Type == AlarmTypes.Vibration).PeakValue);
    }

    [Fact]
    public async Task DeviceRestart_DoesNotTouchOtherDevices()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        const string otherDeviceId = "esp32-02";
        await context.SendTelemetryAsync(otherDeviceId, state: "alarm", seq: 700);
        await context.SendAlarmAsync(otherDeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.30, threshold: 0.12);
        await context.SendTelemetryAsync(DeviceId, seq: 600);

        context.Time.Advance(TimeSpan.FromSeconds(20));
        await context.SendTelemetryAsync(DeviceId, seq: 5);
        await context.SendTelemetryAsync(otherDeviceId, state: "alarm", seq: 720);

        Assert.False(Assert.Single(await context.GetActiveAlarmsAsync(otherDeviceId)).EndUnknown);
    }

    [Fact]
    public async Task AlarmStart_WithLaterStartTime_ClosesOldAlarm_AndOpensNewOne()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        long firstStart = context.NowMs;
        long secondStart = firstStart + 60_000;
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.30, threshold: 0.12, ts: firstStart);
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Current, AlarmEvents.Start, value: 240, threshold: 189, ts: firstStart);

        // İlk titreşim alarmının bitiş mesajı kayboldu; cihaz bir dakika sonra yeni bir titreşim alarmı bildiriyor.
        context.Time.Advance(TimeSpan.FromSeconds(60));
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.20, threshold: 0.12, ts: secondStart);

        IReadOnlyList<AlarmRow> alarms = await context.GetAllAlarmsAsync(DeviceId);
        Assert.Equal(3, alarms.Count);
        AlarmRow old = alarms.Single(alarm => alarm.Type == AlarmTypes.Vibration && alarm.StartedAt == firstStart);
        Assert.True(old.EndUnknown);
        Assert.Equal(secondStart, old.EndedAt);
        AlarmRow current = alarms.Single(alarm => alarm.Type == AlarmTypes.Vibration && alarm.StartedAt == secondStart);
        Assert.Null(current.EndedAt);
        Assert.Equal(0.20, current.PeakValue);

        // Akım alarmı ayrı bir alarmdır ve sürüyor olabilir; ona dokunulmaz.
        Assert.Null(alarms.Single(alarm => alarm.Type == AlarmTypes.Current).EndedAt);
    }

    [Fact]
    public async Task AlarmStart_DeliveredTwice_KeepsSingleAlarm()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        long startedAt = context.NowMs;

        // Broker onayı gecikirse cihaz aynı mesajı yeniden gönderir. İçerik ve zaman damgası aynıdır.
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.30, threshold: 0.12, ts: startedAt);
        context.Time.Advance(TimeSpan.FromSeconds(10));
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.30, threshold: 0.12, ts: startedAt);

        AlarmRow alarm = Assert.Single(await context.GetAllAlarmsAsync(DeviceId));
        Assert.Equal(startedAt, alarm.StartedAt);
        Assert.Null(alarm.EndedAt);
        Assert.False(alarm.EndUnknown);
    }

    [Fact]
    public async Task LostAlarmEnd_IsNoticed_WhenDeviceReportsNoAlarmForGracePeriod()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        await context.SendTelemetryAsync(DeviceId, state: "alarm", seq: 100);
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.30, threshold: 0.12);

        // Bitiş mesajı hiç gelmiyor. seq artmaya devam ettiği için cihazın yeniden başladığı da anlaşılmıyor.
        long graceSeconds = IngestService.AlarmEndGracePeriodMs / 1000;
        for (long second = 0; second < graceSeconds; second++)
        {
            context.Time.Advance(TimeSpan.FromSeconds(1));
            await context.SendTelemetryAsync(DeviceId, seq: 101 + second);
        }

        // İlk "normal" ölçümden bu yana bekleme süresi henüz dolmadı.
        Assert.Single(await context.GetActiveAlarmsAsync(DeviceId));

        context.Time.Advance(TimeSpan.FromSeconds(1));
        await context.SendTelemetryAsync(DeviceId, seq: 101 + graceSeconds);

        AlarmRow alarm = Assert.Single(await context.GetAllAlarmsAsync(DeviceId));
        Assert.True(alarm.EndUnknown);
        Assert.Equal(context.NowMs, alarm.EndedAt);
    }

    [Fact]
    public async Task AlarmEnd_ArrivingAfterNormalTelemetry_KeepsRealEndTime()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        await context.SendTelemetryAsync(DeviceId, state: "alarm");
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.30, threshold: 0.12);

        // Cihaz önce "normal" durumlu ölçümü, hemen ardından bitiş mesajını gönderir.
        context.Time.Advance(TimeSpan.FromSeconds(5));
        await context.SendTelemetryAsync(DeviceId);
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.End, value: 0.04, threshold: 0.12);
        long realEnd = context.NowMs;

        for (int second = 0; second < 30; second++)
        {
            context.Time.Advance(TimeSpan.FromSeconds(1));
            await context.SendTelemetryAsync(DeviceId);
        }

        AlarmRow alarm = Assert.Single(await context.GetAllAlarmsAsync(DeviceId));
        Assert.Equal(realEnd, alarm.EndedAt);
        Assert.False(alarm.EndUnknown);
    }

    [Fact]
    public async Task ActiveAlarm_StaysOpen_WhileDeviceKeepsReportingAlarm()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        await context.SendTelemetryAsync(DeviceId, state: "alarm", seq: 0);
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.30, threshold: 0.12);

        // İki dakika boyunca her 14 saniyede bir "alarm", arada "warning" bildiriliyor. Arada paket de kayboluyor (seq atlıyor).
        for (int second = 1; second <= 120; second++)
        {
            context.Time.Advance(TimeSpan.FromSeconds(1));
            await context.SendTelemetryAsync(DeviceId, state: second % 14 == 0 ? "alarm" : "warning", seq: second * 3);
        }

        Assert.Null(Assert.Single(await context.GetAllAlarmsAsync(DeviceId)).EndedAt);
    }

    [Fact]
    public async Task StoredTelemetry_FromBeforeAlarm_DoesNotCloseIt()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        long connectionLostAt = context.NowMs;
        await context.SendTelemetryAsync(DeviceId, seq: 0, ts: connectionLostAt);

        // Bağlantı 100 saniye kopuk kaldı; alarm 80. saniyede başladı ve sürüyor. Cihaz bağlanınca önce alarmı, sonra
        // sakladığı ölçümleri gönderir. Bu ölçümlerin ilk 80 saniyesinde durum "normal".
        context.Time.Advance(TimeSpan.FromSeconds(100));
        await context.SendAlarmAsync(
            DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.30, threshold: 0.12, ts: connectionLostAt + 80_000);
        for (int second = 1; second <= 100; second++)
        {
            await context.SendTelemetryAsync(
                DeviceId, state: second < 80 ? "normal" : "alarm", seq: second, ts: connectionLostAt + second * 1000);
        }

        AlarmRow alarm = Assert.Single(await context.GetAllAlarmsAsync(DeviceId));
        Assert.Null(alarm.EndedAt);
        Assert.False(alarm.EndUnknown);
    }

    [Fact]
    public async Task AlarmStart_WithoutDeviceTime_DeliveredTwice_KeepsSingleAlarm()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        await context.SendTelemetryAsync(DeviceId, state: "alarm", seq: 121);
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.5931, threshold: 0.1307, ts: context.NowMs);

        // 24 Aralık 2026'da kartta görülen sıra. Kart alarm sürerken yeniden başladı ve bağlanınca yeni alarmın mesajını iki
        // kez gönderdi. Saatini henüz bilmediği için ts değeri 0; sunucu iki mesaja iki ayrı alış zamanı yazar.
        context.Time.Advance(TimeSpan.FromSeconds(9));
        await context.SendAsync(DeviceId, MessageKind.Status, "offline");
        await context.SendAsync(DeviceId, MessageKind.Status, "online");
        long newStart = context.NowMs;
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.5114, threshold: 0.1307, ts: 0);
        context.Time.Advance(TimeSpan.FromMilliseconds(31));
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.5114, threshold: 0.1307, ts: 0);
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Current, AlarmEvents.Start, value: 262.1, threshold: 164.5, ts: 0);
        await context.SendTelemetryAsync(DeviceId, vibRmsG: 0.5132, currentMa: 258.3, state: "alarm", seq: 4);

        // Eski titreşim alarmı, yeni titreşim alarmı ve yeni akım alarmı. Tekrar gelen mesaj dördüncü bir kayıt açmaz.
        IReadOnlyList<AlarmRow> alarms = await context.GetAllAlarmsAsync(DeviceId);
        Assert.Equal(3, alarms.Count);
        Assert.Single(alarms, alarm => alarm.EndUnknown);
        AlarmRow active = Assert.Single(alarms, alarm => alarm.Type == AlarmTypes.Vibration && alarm.EndedAt is null);
        Assert.Equal(newStart, active.StartedAt);
    }

    [Fact]
    public async Task RepeatedAlarmMessage_IsRecognizedPerDevice()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();

        // İki ayrı cihaz aynı içerikte mesaj gönderirse ikincisi tekrar sayılmaz.
        await context.SendAlarmAsync("esp32-01", AlarmTypes.Vibration, AlarmEvents.Start, value: 0.30, threshold: 0.12, ts: 0);
        await context.SendAlarmAsync("esp32-02", AlarmTypes.Vibration, AlarmEvents.Start, value: 0.30, threshold: 0.12, ts: 0);

        Assert.Single(await context.GetActiveAlarmsAsync("esp32-01"));
        Assert.Single(await context.GetActiveAlarmsAsync("esp32-02"));
    }

    // ---------- durum ve çevrimdışı ----------

    [Fact]
    public async Task StatusMessages_ChangeDeviceStatus_AndNeverOpenAlarm()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        (Guid subscriptionId, var reader) = context.LiveHub.Subscribe();

        await context.SendAsync(DeviceId, MessageKind.Status, "online");
        Assert.Equal(StatusValues.Online, (await context.Devices.GetAsync(DeviceId, CancellationToken.None))!.Status);
        await context.SendAsync(DeviceId, MessageKind.Status, "offline");
        await context.SendAsync(DeviceId, MessageKind.Status, "offline");
        Assert.Equal(StatusValues.Offline, (await context.Devices.GetAsync(DeviceId, CancellationToken.None))!.Status);
        await context.SendAsync(DeviceId, MessageKind.Status, "online");
        Assert.Equal(StatusValues.Online, (await context.Devices.GetAsync(DeviceId, CancellationToken.None))!.Status);

        // Çevrimdışı olmak alarm değildir. Panel yeni durumu yalnızca bu "status" olaylarından öğrenir.
        Assert.Empty(await context.GetAllAlarmsAsync(DeviceId));
        var published = new List<LiveEvent>();
        while (reader.TryRead(out LiveEvent? liveEvent))
        {
            published.Add(liveEvent);
        }

        Assert.All(published, liveEvent => Assert.Equal(LiveEventTypes.Status, liveEvent.Type));
        Assert.Equal(["online", "offline", "offline", "online"],
            published.Select(liveEvent => Assert.IsType<StatusEventData>(liveEvent.Data).Status));
        context.LiveHub.Unsubscribe(subscriptionId);
    }

    [Fact]
    public async Task DeviceGoingOffline_LeavesActiveAlarmOpen()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync(offlineAfterSeconds: 10);
        await context.SendTelemetryAsync(DeviceId, state: "alarm", seq: 10);
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.Start, value: 0.30, threshold: 0.12, ts: context.NowMs);

        // Bağlantı koptuğunda alarmın bitip bitmediği bilinmez; kayıt açık kalır. Cihaz geri gelince bitişi bildirir.
        context.Time.Advance(TimeSpan.FromSeconds(30));
        await context.OfflineMonitor.CheckOnceAsync(CancellationToken.None);
        Assert.Null(Assert.Single(await context.GetAllAlarmsAsync(DeviceId)).EndedAt);

        long realEnd = context.NowMs - 12_000;
        await context.SendAlarmAsync(DeviceId, AlarmTypes.Vibration, AlarmEvents.End, value: 0.04, threshold: 0.12, ts: realEnd);
        AlarmRow alarm = Assert.Single(await context.GetAllAlarmsAsync(DeviceId));
        Assert.Equal(realEnd, alarm.EndedAt);
        Assert.False(alarm.EndUnknown);
    }

    [Fact]
    public async Task Status_InvalidText_IsRejected()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();

        IngestResult result = await context.SendAsync(DeviceId, MessageKind.Status, "maybe");

        Assert.Equal(IngestResult.Rejected, result);
        Assert.Null(await context.Devices.GetAsync(DeviceId, CancellationToken.None));
    }

    [Fact]
    public async Task OfflineMonitor_MarksSilentDeviceOffline_OnlyAfterTimeout()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync(offlineAfterSeconds: 10);
        await context.SendTelemetryAsync(DeviceId);
        long lastSeen = context.NowMs;
        (Guid subscriptionId, var reader) = context.LiveHub.Subscribe();

        // 9 saniye sessizlik: henüz sınır aşılmadı.
        context.Time.Advance(TimeSpan.FromSeconds(9));
        Assert.Equal(0, await context.OfflineMonitor.CheckOnceAsync(CancellationToken.None));
        Assert.Equal(StatusValues.Online, (await context.Devices.GetAsync(DeviceId, CancellationToken.None))!.Status);

        // 11 saniye sessizlik: cihaz çevrimdışı sayılır.
        context.Time.Advance(TimeSpan.FromSeconds(2));
        Assert.Equal(1, await context.OfflineMonitor.CheckOnceAsync(CancellationToken.None));

        DeviceRow device = (await context.Devices.GetAsync(DeviceId, CancellationToken.None))!;
        Assert.Equal(StatusValues.Offline, device.Status);
        Assert.Equal(lastSeen, device.LastSeen);
        Assert.Empty(await context.GetAllAlarmsAsync(DeviceId));

        // Panel cihazın sustuğunu bu olaydan öğrenir.
        Assert.True(reader.TryRead(out LiveEvent? liveEvent));
        Assert.Equal(LiveEventTypes.Status, liveEvent.Type);
        Assert.Equal(DeviceId, liveEvent.DeviceId);
        Assert.Equal(StatusValues.Offline, Assert.IsType<StatusEventData>(liveEvent.Data).Status);
        Assert.False(reader.TryRead(out _));
        context.LiveHub.Unsubscribe(subscriptionId);

        // Sonraki turlar aynı cihazı yeniden işlemez.
        context.Time.Advance(TimeSpan.FromSeconds(30));
        Assert.Equal(0, await context.OfflineMonitor.CheckOnceAsync(CancellationToken.None));
    }

    [Fact]
    public async Task OfflineMonitor_IgnoresDevicesThatAreNotOnline()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync(offlineAfterSeconds: 10);

        // Yalnızca kalibrasyon mesajı gelen cihazın durumu "unknown" kalır; denetim onu çevrimdışı yapmaz.
        await context.SendAsync(DeviceId, MessageKind.Calib,
            """{"vib":{"threshold":0.05},"current":{"threshold":190},"temp":{"threshold":50}}""");
        context.Time.Advance(TimeSpan.FromMinutes(5));

        Assert.Equal(0, await context.OfflineMonitor.CheckOnceAsync(CancellationToken.None));
        Assert.Equal("unknown", (await context.Devices.GetAsync(DeviceId, CancellationToken.None))!.Status);
    }

    [Fact]
    public async Task Telemetry_AfterOfflineDetection_BringsDeviceBackOnline()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync(offlineAfterSeconds: 10);
        await context.SendTelemetryAsync(DeviceId);
        context.Time.Advance(TimeSpan.FromSeconds(15));
        await context.OfflineMonitor.CheckOnceAsync(CancellationToken.None);

        // Cihaz yeniden bağlanmadan veri göndermeye devam ediyor (örneğin kısa bir ağ kesintisinden sonra).
        await context.SendTelemetryAsync(DeviceId);

        Assert.Equal(StatusValues.Online, (await context.Devices.GetAsync(DeviceId, CancellationToken.None))!.Status);
    }

    // ---------- kalibrasyon ----------

    [Fact]
    public async Task Calib_IsStoredOnDevice_WithoutUnknownFields()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();

        await context.SendAsync(DeviceId, MessageKind.Calib, """
            { "ts": 1734480000123,
              "vib":  {"mean": 0.035, "std": 0.004, "threshold": 0.047},
              "current": {"mean": 180.0, "std": 3.1, "threshold": 189.3},
              "temp": {"threshold": 50.0},
              "unknown_field": 1 }
            """);

        DeviceRow? device = await context.Devices.GetAsync(DeviceId, CancellationToken.None);
        Assert.NotNull(device?.CalibJson);
        Assert.Contains("\"threshold\":0.047", device.CalibJson);
        Assert.DoesNotContain("unknown_field", device.CalibJson);
    }

    // ---------- saklama süresi ----------

    [Fact]
    public async Task Retention_DeletesOnlyTelemetryOlderThanRetentionDays()
    {
        await using IngestTestContext context = await IngestTestContext.CreateAsync();
        await context.SendTelemetryAsync(DeviceId); // 8 gün sonra silinecek
        context.Time.Advance(TimeSpan.FromDays(2));
        await context.SendTelemetryAsync(DeviceId); // 6 gün eski kalacak

        context.Time.Advance(TimeSpan.FromDays(6));
        int deleted = await context.RetentionWorker.CleanupOnceAsync(CancellationToken.None);

        Assert.Equal(1, deleted);
        IReadOnlyList<TelemetryRow> remaining = await context.Telemetry.GetRangeAsync(
            DeviceId, 0, context.NowMs, 100, CancellationToken.None);
        Assert.Single(remaining);
    }
}
