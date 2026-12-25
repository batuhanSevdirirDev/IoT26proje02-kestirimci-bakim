using Iot26.Server.Mqtt;
using Microsoft.AspNetCore.Hosting;
using Microsoft.AspNetCore.Mvc.Testing;
using Microsoft.Data.Sqlite;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.DependencyInjection.Extensions;
using Microsoft.Extensions.Hosting;

namespace Iot26.Server.Tests;

/// <summary>
/// API testleri için sunucuyu bellekte çalıştırır.
/// Gerçek uygulamadan farkları:
///   MqttWorker kaydedilmez, yani hiçbir broker'a bağlanılmaz.
///   IMqttPublisher yerine gönderilen komutları listeye yazan FakeMqttPublisher kullanılır.
///   Her test sunucusu kendi geçici veritabanı dosyasını kullanır.
/// </summary>
public sealed class ApiTestFactory : WebApplicationFactory<Program>
{
    private readonly string _databasePath = Path.Combine(Path.GetTempPath(), $"iot26-api-{Guid.NewGuid():N}.db");

    public FakeMqttPublisher Publisher { get; } = new();

    protected override void ConfigureWebHost(IWebHostBuilder builder)
    {
        builder.UseEnvironment("Testing");
        builder.UseSetting("Mqtt:Password", "test-password");
        builder.UseSetting("Storage:DbPath", _databasePath);

        builder.ConfigureServices(services =>
        {
            // MqttWorker bir arka plan servisi olarak kayıtlı. Kayıtlar arasından bulunup çıkarılır.
            ServiceDescriptor? mqttWorker = services.FirstOrDefault(descriptor =>
                descriptor.ServiceType == typeof(IHostedService) && descriptor.ImplementationType == typeof(MqttWorker));
            if (mqttWorker is not null)
            {
                services.Remove(mqttWorker);
            }

            services.RemoveAll<IMqttPublisher>();
            services.AddSingleton<IMqttPublisher>(Publisher);

            services.RemoveAll<IMqttConnectionState>();
            services.AddSingleton<IMqttConnectionState>(Publisher);
        });
    }

    protected override void Dispose(bool disposing)
    {
        base.Dispose(disposing);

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

/// <summary>
/// Komutu broker'a göndermek yerine listeye yazar. IsConnected false yapılırsa gerçek yayıncı gibi
/// MqttNotConnectedException fırlatır.
/// </summary>
public sealed class FakeMqttPublisher : IMqttPublisher, IMqttConnectionState
{
    private readonly List<(string DeviceId, string Cmd, IReadOnlyDictionary<string, double>? Parameters)> _sent = [];
    private int _commandCounter;

    public bool IsConnected { get; set; } = true;

    public IReadOnlyList<(string DeviceId, string Cmd, IReadOnlyDictionary<string, double>? Parameters)> Sent
    {
        get
        {
            lock (_sent)
            {
                return _sent.ToList();
            }
        }
    }

    public Task<string> PublishCommandAsync(
        string deviceId, string cmd, IReadOnlyDictionary<string, double>? parameters, CancellationToken cancellationToken)
    {
        if (!IsConnected)
        {
            throw new MqttNotConnectedException();
        }

        lock (_sent)
        {
            _sent.Add((deviceId, cmd, parameters));
        }

        int number = Interlocked.Increment(ref _commandCounter);
        return Task.FromResult($"c-{number:x8}");
    }
}
