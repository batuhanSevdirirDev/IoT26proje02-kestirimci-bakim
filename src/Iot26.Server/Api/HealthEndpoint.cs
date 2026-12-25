using Iot26.Server.Data;
using Iot26.Server.Ingest;
using Iot26.Server.Mqtt;
using Microsoft.EntityFrameworkCore;

namespace Iot26.Server.Api;

/// <summary>GET /api/health: MQTT bağlantısı, veritabanı erişimi ve kuyruk dolduğu için atılan mesaj sayısı.</summary>
public static class HealthEndpoint
{
    public sealed record HealthResponse(bool MqttConnected, bool DbOk, long DroppedMessages);

    public static IEndpointRouteBuilder MapHealthEndpoint(this IEndpointRouteBuilder api)
    {
        api.MapGet("/health", GetHealthAsync);
        return api;
    }

    private static async Task<IResult> GetHealthAsync(
        IMqttConnectionState mqtt,
        IDbContextFactory<IotDbContext> contextFactory,
        IngestQueue queue,
        CancellationToken cancellationToken)
    {
        // CanConnectAsync veritabanına bağlanmayı dener; bağlanamazsa istisna fırlatmaz, false döndürür.
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);
        bool dbOk = await db.Database.CanConnectAsync(cancellationToken);

        return Results.Ok(new HealthResponse(mqtt.IsConnected, dbOk, queue.DroppedCount));
    }
}
