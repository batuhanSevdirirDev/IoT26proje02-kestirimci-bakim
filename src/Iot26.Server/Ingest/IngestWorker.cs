using Iot26.Server.Mqtt;

namespace Iot26.Server.Ingest;

/// <summary>
/// IngestQueue kuyruğundaki mesajları sırayla okur ve IngestService'e verir.
/// Tek bir mesajda oluşan hata loglanır ve sonraki mesaja geçilir; servis durmaz.
/// </summary>
public sealed class IngestWorker(IngestQueue queue, IngestService ingestService, ILogger<IngestWorker> logger) : BackgroundService
{
    protected override async Task ExecuteAsync(CancellationToken stoppingToken)
    {
        try
        {
            await foreach (IncomingMessage message in queue.Reader.ReadAllAsync(stoppingToken))
            {
                try
                {
                    await ingestService.HandleAsync(message, stoppingToken);
                }
                catch (OperationCanceledException) when (stoppingToken.IsCancellationRequested)
                {
                    throw;
                }
                catch (Exception ex)
                {
                    logger.LogError(ex, "Mesaj işlenirken hata oluştu: {DeviceId} {Kind}", message.DeviceId, message.Kind);
                }
            }
        }
        catch (OperationCanceledException) when (stoppingToken.IsCancellationRequested)
        {
            // Uygulama kapanıyor. Bu beklenen bir durumdur.
        }
    }
}
