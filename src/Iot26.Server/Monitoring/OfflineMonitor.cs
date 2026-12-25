using Iot26.Server.Ingest;
using Iot26.Server.Options;
using Microsoft.Extensions.Options;

namespace Iot26.Server.Monitoring;

/// <summary>
/// İki saniyede bir, sessiz kalan çevrimiçi cihazları arar ve onları çevrimdışı yapar.
///
/// Normalde cihaz koptuğunda broker cihazın son vasiyet mesajını ("offline") yayınlar. Ama broker bunu ancak
/// cihazın canlılık süresi (keep-alive) dolunca fark eder ve bu gecikebilir. Ayrıca cihaz bağlantıyı düzgün kapatırsa
/// son vasiyet mesajı hiç gönderilmez. Bu servis bu durumlar için yedek denetimdir.
/// </summary>
public sealed class OfflineMonitor(
    DeviceStatusTracker statusTracker,
    IOptions<MonitorOptions> options,
    TimeProvider timeProvider,
    ILogger<OfflineMonitor> logger) : BackgroundService
{
    public static readonly TimeSpan CheckInterval = TimeSpan.FromSeconds(2);

    protected override async Task ExecuteAsync(CancellationToken stoppingToken)
    {
        using var timer = new PeriodicTimer(CheckInterval, timeProvider);
        try
        {
            while (await timer.WaitForNextTickAsync(stoppingToken))
            {
                try
                {
                    await CheckOnceAsync(stoppingToken);
                }
                catch (Exception ex) when (!stoppingToken.IsCancellationRequested)
                {
                    logger.LogError(ex, "Çevrimdışı denetimi sırasında hata oluştu.");
                }
            }
        }
        catch (OperationCanceledException) when (stoppingToken.IsCancellationRequested)
        {
            // Uygulama kapanıyor. Bu beklenen bir durumdur.
        }
    }

    /// <summary>Tek bir denetim turu. Testler zamanlayıcıyı beklemeden bu işlevi doğrudan çağırır.</summary>
    public Task<int> CheckOnceAsync(CancellationToken cancellationToken)
    {
        long nowMs = timeProvider.GetUtcNow().ToUnixTimeMilliseconds();
        long silentBeforeMs = nowMs - options.Value.OfflineAfterSeconds * 1000L;
        return statusTracker.MarkSilentDevicesOfflineAsync(silentBeforeMs, cancellationToken);
    }
}
