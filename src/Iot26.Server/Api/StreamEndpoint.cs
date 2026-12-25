using System.Text.Json;
using System.Threading.Channels;
using Iot26.Server.Live;
using Microsoft.Extensions.Options;
using HttpJsonOptions = Microsoft.AspNetCore.Http.Json.JsonOptions;

namespace Iot26.Server.Api;

/// <summary>
/// GET /api/stream: Server-Sent Events (SSE) ile canlı olay akışı.
///
/// SSE, tarayıcının açık tuttuğu tek bir HTTP yanıtıdır. Sunucu her olayı şu biçimde metin olarak yazar:
///   event: telemetry
///   data: {"device_id":"esp32-01","data":{...}}
///   (boş satır)
/// Tarayıcıdaki EventSource nesnesi her boş satırda bir olay üretir ve bağlantı koparsa kendisi yeniden bağlanır.
/// </summary>
public static class StreamEndpoint
{
    /// <summary>Bu süre boyunca hiç olay gelmezse bir yorum satırı yazılır, böylece aradaki vekil sunucular bağlantıyı kesmez.</summary>
    public static readonly TimeSpan PingInterval = TimeSpan.FromSeconds(15);

    /// <summary>"data:" satırına yazılan JSON nesnesi.</summary>
    public sealed record LiveEventBody(string DeviceId, object Data);

    public static IEndpointRouteBuilder MapStreamEndpoint(this IEndpointRouteBuilder api)
    {
        api.MapGet("/stream", StreamAsync);
        return api;
    }

    private static async Task StreamAsync(HttpContext context, LiveHub liveHub, IOptions<HttpJsonOptions> jsonOptions)
    {
        CancellationToken requestAborted = context.RequestAborted;
        JsonSerializerOptions serializerOptions = jsonOptions.Value.SerializerOptions;

        context.Response.Headers.ContentType = "text/event-stream";
        context.Response.Headers.CacheControl = "no-cache";
        // nginx gibi bir vekil sunucunun yanıtı biriktirmesini engeller; olaylar tarayıcıya hemen ulaşır.
        context.Response.Headers["X-Accel-Buffering"] = "no";

        (Guid subscriptionId, ChannelReader<LiveEvent> reader) = liveHub.Subscribe();
        try
        {
            // İlk satır hemen gönderilir. Tarayıcı bağlantının açıldığını olay beklemeden anlar.
            await context.Response.WriteAsync(": connected\n\n", requestAborted);
            await context.Response.Body.FlushAsync(requestAborted);

            while (!requestAborted.IsCancellationRequested)
            {
                bool hasEvent = await WaitForEventOrPingTimeoutAsync(reader, requestAborted);
                if (!hasEvent)
                {
                    // ":" ile başlayan satır SSE'de yorumdur. Tarayıcı onu olay saymaz.
                    await context.Response.WriteAsync(": ping\n\n", requestAborted);
                    await context.Response.Body.FlushAsync(requestAborted);
                    continue;
                }

                // Bekleyen bütün olaylar yazılır, sonra tek seferde gönderilir.
                while (reader.TryRead(out LiveEvent? liveEvent))
                {
                    string json = JsonSerializer.Serialize(new LiveEventBody(liveEvent.DeviceId, liveEvent.Data), serializerOptions);
                    await context.Response.WriteAsync($"event: {liveEvent.Type}\ndata: {json}\n\n", requestAborted);
                }

                await context.Response.Body.FlushAsync(requestAborted);
            }
        }
        catch (OperationCanceledException) when (requestAborted.IsCancellationRequested)
        {
            // Tarayıcı bağlantıyı kapattı. Bu beklenen bir durumdur.
        }
        finally
        {
            liveHub.Unsubscribe(subscriptionId);
        }
    }

    /// <summary>
    /// Kuyrukta okunacak olay varsa true döner. PingInterval süresince olay gelmezse false döner.
    /// Tarayıcı bağlantıyı kapatırsa OperationCanceledException fırlatır.
    /// </summary>
    private static async Task<bool> WaitForEventOrPingTimeoutAsync(ChannelReader<LiveEvent> reader, CancellationToken requestAborted)
    {
        using var timeout = CancellationTokenSource.CreateLinkedTokenSource(requestAborted);
        timeout.CancelAfter(PingInterval);
        try
        {
            return await reader.WaitToReadAsync(timeout.Token);
        }
        catch (OperationCanceledException) when (!requestAborted.IsCancellationRequested)
        {
            // Bekleme süresi doldu ama tarayıcı hâlâ bağlı.
            return false;
        }
    }
}
