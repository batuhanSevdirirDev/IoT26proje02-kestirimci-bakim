using Iot26.Server.Data;
using Iot26.Server.Options;
using Microsoft.Extensions.Options;

namespace Iot26.Server.Monitoring;

/// <summary>
/// Saklama süresinden eski telemetri kayıtlarını siler. Uygulama açılınca bir kez, sonra saatte bir çalışır.
/// Alarmlar silinmez.
/// </summary>
public sealed class RetentionWorker(
    TelemetryRepository telemetry,
    IOptions<StorageOptions> options,
    TimeProvider timeProvider,
    ILogger<RetentionWorker> logger) : BackgroundService
{
    public static readonly TimeSpan CleanupInterval = TimeSpan.FromHours(1);

    protected override async Task ExecuteAsync(CancellationToken stoppingToken)
    {
        using var timer = new PeriodicTimer(CleanupInterval, timeProvider);
        try
        {
            // İlk temizlik açılışta yapılır. Uygulama uzun süre kapalı kaldıysa eski veri bir saat beklemeden silinir.
            do
            {
                try
                {
                    await CleanupOnceAsync(stoppingToken);
                }
                catch (Exception ex) when (!stoppingToken.IsCancellationRequested)
                {
                    logger.LogError(ex, "Eski telemetri silinirken hata oluştu.");
                }
            }
            while (await timer.WaitForNextTickAsync(stoppingToken));
        }
        catch (OperationCanceledException) when (stoppingToken.IsCancellationRequested)
        {
            // Uygulama kapanıyor. Bu beklenen bir durumdur.
        }
    }

    public async Task<int> CleanupOnceAsync(CancellationToken cancellationToken)
    {
        DateTimeOffset cutoff = timeProvider.GetUtcNow().AddDays(-options.Value.RetentionDays);
        int deletedRows = await telemetry.DeleteOlderThanAsync(cutoff.ToUnixTimeMilliseconds(), cancellationToken);
        logger.LogInformation(
            "Saklama temizliği: {DeletedRows} telemetri satırı silindi ({Cutoff} öncesi).", deletedRows, cutoff);
        return deletedRows;
    }
}
