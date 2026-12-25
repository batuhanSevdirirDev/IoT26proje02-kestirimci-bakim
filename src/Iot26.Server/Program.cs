using System.Text.Json;
using Iot26.Server.Api;
using Iot26.Server.Data;
using Iot26.Server.Ingest;
using Iot26.Server.Live;
using Iot26.Server.Mqtt;
using Iot26.Server.Monitoring;
using Iot26.Server.Options;
using Microsoft.Extensions.Options;
using MQTTnet;

WebApplicationBuilder builder = WebApplication.CreateBuilder(args);

// Ayarlar: eksik ya da geçersiz bir ayar varsa uygulama açılışta durur ve hangi ayarın hatalı olduğunu yazar.
builder.Services.AddOptions<MqttOptions>().Bind(builder.Configuration.GetSection(MqttOptions.SectionName))
    .ValidateDataAnnotations().ValidateOnStart();
builder.Services.AddOptions<StorageOptions>().Bind(builder.Configuration.GetSection(StorageOptions.SectionName))
    .ValidateDataAnnotations().ValidateOnStart();
builder.Services.AddOptions<MonitorOptions>().Bind(builder.Configuration.GetSection(MonitorOptions.SectionName))
    .ValidateDataAnnotations().ValidateOnStart();

// API yanıtlarındaki alan adları da MQTT mesajları gibi snake_case yazılır (örnek: last_seen).
builder.Services.ConfigureHttpJsonOptions(options =>
    options.SerializerOptions.PropertyNamingPolicy = JsonNamingPolicy.SnakeCaseLower);
builder.Services.AddProblemDetails();

builder.Services.AddSingleton(TimeProvider.System);

// Veritabanı: EF Core. Her veritabanı işlemi bu üreteçten kendi IotDbContext nesnesini alır ve iş bitince atar.
// Bağlantı metni StorageOptions.DbPath ayarından üretilir; göreli yol uygulamanın içerik klasörüne göre çözülür.
builder.Services.AddDbContextFactory<IotDbContext>((services, options) =>
{
    StorageOptions storage = services.GetRequiredService<IOptions<StorageOptions>>().Value;
    string contentRoot = services.GetRequiredService<IHostEnvironment>().ContentRootPath;
    string databasePath = IotDatabase.ResolvePath(storage.DbPath, contentRoot);
    IotDatabase.Configure(options, IotDatabase.BuildConnectionString(databasePath));
});
builder.Services.AddSingleton<DeviceRepository>();
builder.Services.AddSingleton<TelemetryRepository>();
builder.Services.AddSingleton<AlarmRepository>();
builder.Services.AddSingleton<CommandRepository>();

// Mesaj işleme ve canlı yayın
builder.Services.AddSingleton<IngestQueue>();
builder.Services.AddSingleton<LiveHub>();
builder.Services.AddSingleton<DeviceStatusTracker>();
builder.Services.AddSingleton<IngestService>();

// MQTT: uygulamada tek bir istemci vardır. MqttWorker bağlantıyı yönetir, MqttPublisher aynı istemciyle komut yollar.
builder.Services.AddSingleton<IMqttClient>(_ => new MqttClientFactory().CreateMqttClient());
builder.Services.AddSingleton<IMqttConnectionState, MqttConnectionState>();
builder.Services.AddSingleton<IMqttPublisher, MqttPublisher>();

// Arka plan servisleri kayıt sırasıyla başlar. Şemayı kuran servis ilk sıradadır.
builder.Services.AddHostedService<DatabaseInitializer>();
builder.Services.AddHostedService<IngestWorker>();
builder.Services.AddHostedService<MqttWorker>();
builder.Services.AddHostedService<OfflineMonitor>();
builder.Services.AddHostedService<RetentionWorker>();

WebApplication app = builder.Build();

// "/" adresi wwwroot/index.html dosyasını döndürür.
app.UseDefaultFiles();
app.UseStaticFiles();

RouteGroupBuilder api = app.MapGroup("/api");
api.MapHealthEndpoint();
api.MapDeviceEndpoints();
api.MapStreamEndpoint();

app.Run();
