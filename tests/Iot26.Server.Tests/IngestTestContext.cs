using System.Text;
using System.Text.Json;
using Iot26.Contracts;
using Iot26.Server.Data;
using Iot26.Server.Ingest;
using Iot26.Server.Live;
using Iot26.Server.Monitoring;
using Iot26.Server.Mqtt;
using Iot26.Server.Options;
using Microsoft.Data.Sqlite;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging.Abstractions;
using Microsoft.Extensions.Time.Testing;
using MsOptions = Microsoft.Extensions.Options.Options;

namespace Iot26.Server.Tests;

/// <summary>
/// IngestService testleri için hazır ortam: geçici bir SQLite dosyası, elle ilerletilen bir saat ve gerçek servisler.
/// MQTT yoktur; mesajlar IngestService.HandleAsync işlevine doğrudan verilir.
/// Test bitince veritabanı dosyası silinir.
/// </summary>
public sealed class IngestTestContext : IAsyncDisposable
{
    /// <summary>Testlerin başladığı sabit an. Saat yalnızca test Advance çağırınca ilerler.</summary>
    public static readonly DateTimeOffset StartTime = new(2026, 12, 18, 10, 0, 0, TimeSpan.Zero);

    private readonly string _databasePath;
    private readonly ServiceProvider _services;

    private IngestTestContext(string databasePath, int offlineAfterSeconds)
    {
        _databasePath = databasePath;
        Time = new FakeTimeProvider(StartTime);

        // DbContext üreteci uygulamadakiyle aynı yoldan (AddDbContextFactory ve IotDatabase.Configure) oluşturulur;
        // tek fark veritabanı dosyasının geçici klasörde olmasıdır.
        _services = new ServiceCollection()
            .AddDbContextFactory<IotDbContext>(options =>
                IotDatabase.Configure(options, IotDatabase.BuildConnectionString(databasePath)))
            .BuildServiceProvider();
        ContextFactory = _services.GetRequiredService<IDbContextFactory<IotDbContext>>();

        Devices = new DeviceRepository(ContextFactory);
        Telemetry = new TelemetryRepository(ContextFactory);
        Alarms = new AlarmRepository(ContextFactory);
        LiveHub = new LiveHub();
        StatusTracker = new DeviceStatusTracker(Devices, LiveHub, NullLogger<DeviceStatusTracker>.Instance);
        Ingest = new IngestService(Devices, Telemetry, Alarms, StatusTracker, LiveHub, IngestLog);
        OfflineMonitor = new OfflineMonitor(
            StatusTracker,
            MsOptions.Create(new MonitorOptions { OfflineAfterSeconds = offlineAfterSeconds }),
            Time,
            NullLogger<OfflineMonitor>.Instance);
        RetentionWorker = new RetentionWorker(
            Telemetry,
            MsOptions.Create(new StorageOptions { DbPath = databasePath, RetentionDays = 7 }),
            Time,
            NullLogger<RetentionWorker>.Instance);
    }

    public FakeTimeProvider Time { get; }

    /// <summary>Testlerin veritabanına doğrudan bakabilmesi için (örneğin benzersiz indeks testi).</summary>
    public IDbContextFactory<IotDbContext> ContextFactory { get; }
    public DeviceRepository Devices { get; }
    public TelemetryRepository Telemetry { get; }
    public AlarmRepository Alarms { get; }
    public LiveHub LiveHub { get; }
    public DeviceStatusTracker StatusTracker { get; }
    public IngestService Ingest { get; }

    /// <summary>IngestService'in yazdığı log satırları.</summary>
    public RecordingLogger<IngestService> IngestLog { get; } = new();
    public OfflineMonitor OfflineMonitor { get; }
    public RetentionWorker RetentionWorker { get; }

    /// <summary>Şu anki sahte saat, epoch ms.</summary>
    public long NowMs => Time.GetUtcNow().ToUnixTimeMilliseconds();

    public static async Task<IngestTestContext> CreateAsync(int offlineAfterSeconds = 10)
    {
        string path = Path.Combine(Path.GetTempPath(), $"iot26-test-{Guid.NewGuid():N}.db");
        var context = new IngestTestContext(path, offlineAfterSeconds);

        // Şema, uygulamanın açılışta kullandığı servisle kurulur. Böylece her test migration'ı da çalıştırmış olur.
        var initializer = new DatabaseInitializer(context.ContextFactory, NullLogger<DatabaseInitializer>.Instance);
        await initializer.StartAsync(CancellationToken.None);
        return context;
    }

    /// <summary>Verilen konu türü ve içerikle, sahte saatin şu anında alınmış bir mesajı işler.</summary>
    public Task<IngestResult> SendAsync(string deviceId, MessageKind kind, string payload)
    {
        var message = new IncomingMessage(deviceId, kind, Encoding.UTF8.GetBytes(payload), Time.GetUtcNow());
        return Ingest.HandleAsync(message, CancellationToken.None);
    }

    /// <summary>Geçerli bir telemetri mesajı gönderir. ts verilmezse mesajda zaman damgası olmaz ve alış zamanı kullanılır.</summary>
    public Task<IngestResult> SendTelemetryAsync(
        string deviceId, double vibRmsG = 0.035, double currentMa = 180, double tempC = 30, string state = "normal",
        long? seq = null, long? ts = null)
    {
        string seqField = seq is null ? "" : $"\"seq\":{seq},";
        string tsField = ts is null ? "" : $"\"ts\":{ts},";
        string json = FormattableString.Invariant(
            $$"""{{{seqField}}{{tsField}}"vib_rms_g":{{vibRmsG}},"current_ma":{{currentMa}},"temp_c":{{tempC}},"pwm":60,"state":"{{state}}"}""");
        return SendAsync(deviceId, MessageKind.Telemetry, json);
    }

    /// <summary>
    /// Adı verilen sensörler arızalıyken cihazın gönderdiği telemetriyi gönderir: arızalı sensörün değeri mesajda yoktur,
    /// adı sensor_faults listesindedir. Diğer sensörlerin değerleri titreşim 0,035 g, akım 180 mA, sıcaklık 30 °C'dir.
    /// </summary>
    public Task<IngestResult> SendTelemetryWithFaultsAsync(string deviceId, params string[] faultySensors)
    {
        var fields = new Dictionary<string, object> { ["pwm"] = 60, ["state"] = "normal", ["sensor_faults"] = faultySensors };
        if (!faultySensors.Contains(SensorNames.Vibration)) { fields["vib_rms_g"] = 0.035; }
        if (!faultySensors.Contains(SensorNames.Current)) { fields["current_ma"] = 180; }
        if (!faultySensors.Contains(SensorNames.Temperature)) { fields["temp_c"] = 30; }
        return SendAsync(deviceId, MessageKind.Telemetry, JsonSerializer.Serialize(fields));
    }

    /// <summary>Alarm mesajı gönderir. ts verilmezse mesajda zaman damgası olmaz ve alış zamanı kullanılır.</summary>
    public Task<IngestResult> SendAlarmAsync(
        string deviceId, string type, string alarmEvent, double value, double threshold, long? ts = null)
    {
        string tsField = ts is null ? "" : $"\"ts\":{ts},";
        string json = FormattableString.Invariant(
            $$"""{{{tsField}}"type":"{{type}}","event":"{{alarmEvent}}","value":{{value}},"threshold":{{threshold}}}""");
        return SendAsync(deviceId, MessageKind.Alarm, json);
    }

    /// <summary>Cihazın bütün alarmları, yeniden eskiye sıralı.</summary>
    public Task<IReadOnlyList<AlarmRow>> GetAllAlarmsAsync(string deviceId)
        => Alarms.ListAsync(deviceId, activeOnly: false, limit: 50, CancellationToken.None);

    /// <summary>Cihazın kapanmamış alarmları.</summary>
    public Task<IReadOnlyList<AlarmRow>> GetActiveAlarmsAsync(string deviceId)
        => Alarms.ListAsync(deviceId, activeOnly: true, limit: 50, CancellationToken.None);

    public async ValueTask DisposeAsync()
    {
        await _services.DisposeAsync();

        // Bağlantı havuzu dosyayı açık tutar; silmeden önce havuz boşaltılır.
        SqliteConnection.ClearAllPools();
        foreach (string file in new[] { _databasePath, _databasePath + "-wal", _databasePath + "-shm" })
        {
            try
            {
                File.Delete(file);
            }
            catch (IOException)
            {
                // Geçici klasördeki dosya silinemezse testin sonucu etkilenmez.
            }
        }
    }
}
