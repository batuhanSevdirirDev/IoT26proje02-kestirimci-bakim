using System.Text.Json;
using Iot26.Server.Data;
using Iot26.Server.Mqtt;

namespace Iot26.Server.Api;

/// <summary>/api/devices altındaki uç noktalar.</summary>
public static class DeviceEndpoints
{
    public static readonly TimeSpan DefaultTelemetryWindow = TimeSpan.FromMinutes(10);

    /// <summary>İstenen aralık bundan uzunsa ölçümler dakika dakika ortalanarak döner.</summary>
    public static readonly TimeSpan MinuteAverageThreshold = TimeSpan.FromHours(6);

    public const int MaxTelemetryLimit = 5000;

    /// <summary>Geçmiş grafiği için dönen nokta sayısının yaklaşık üst sınırı. Dilim süresi buna göre seçilir.</summary>
    public const int MaxHistoryPoints = 720;

    // Geçmiş grafiğinde bir noktanın özetleyebileceği süreler, saniye. İlk değer cihazın ölçüm aralığıdır.
    private static readonly long[] HistoryBucketSeconds =
        [1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 900, 1800, 3600, 7200, 21600, 43200, 86400];

    public const int DefaultAlarmLimit = 50;
    public const int MaxAlarmLimit = 1000;

    public static IEndpointRouteBuilder MapDeviceEndpoints(this IEndpointRouteBuilder api)
    {
        api.MapGet("/devices", GetDevicesAsync);
        api.MapGet("/devices/{id}/telemetry", GetTelemetryAsync);
        api.MapGet("/devices/{id}/history", GetHistoryAsync);
        api.MapGet("/devices/{id}/alarms", GetAlarmsAsync);
        api.MapPost("/devices/{id}/commands", PostCommandAsync);
        return api;
    }

    /// <summary>GET /api/devices yanıtındaki bir cihaz.</summary>
    public sealed record DeviceResponse(
        string Id,
        string Status,
        long FirstSeen,
        long LastSeen,
        JsonElement? Calib,
        TelemetryRow? LastTelemetry);

    /// <summary>GET /api/devices/{id}/history yanıtı.</summary>
    /// <param name="BucketMs">Bir satırın özetlediği süre. 1000 ise her satır tek bir ölçümdür.</param>
    public sealed record HistoryResponse(long From, long To, long BucketMs, IReadOnlyList<TelemetrySummaryRow> Rows);

    /// <summary>POST /api/devices/{id}/commands başarılı olduğunda dönen gövde.</summary>
    public sealed record CommandAcceptedResponse(string Id);

    private static async Task<IResult> GetDevicesAsync(
        DeviceRepository devices, TelemetryRepository telemetry, CancellationToken cancellationToken)
    {
        IReadOnlyList<DeviceRow> rows = await devices.GetAllAsync(cancellationToken);
        var response = new List<DeviceResponse>(rows.Count);

        foreach (DeviceRow row in rows)
        {
            TelemetryRow? lastTelemetry = await telemetry.GetLatestAsync(row.Id, cancellationToken);
            response.Add(new DeviceResponse(row.Id, row.Status, row.FirstSeen, row.LastSeen, ParseCalib(row.CalibJson), lastTelemetry));
        }

        return Results.Ok(response);
    }

    private static async Task<IResult> GetTelemetryAsync(
        string id,
        long? from,
        long? to,
        int? limit,
        DeviceRepository devices,
        TelemetryRepository telemetry,
        TimeProvider timeProvider,
        CancellationToken cancellationToken)
    {
        if (await devices.GetAsync(id, cancellationToken) is null)
        {
            return DeviceNotFound(id);
        }

        // Varsayılan aralık: son 10 dakika.
        long toMs = to ?? timeProvider.GetUtcNow().ToUnixTimeMilliseconds();
        long fromMs = from ?? toMs - (long)DefaultTelemetryWindow.TotalMilliseconds;

        if (fromMs > toMs)
        {
            return BadRequest("'from' değeri 'to' değerinden büyük olamaz.");
        }

        if (limit is < 1)
        {
            return BadRequest("'limit' en az 1 olmalı.");
        }

        int effectiveLimit = Math.Min(limit ?? MaxTelemetryLimit, MaxTelemetryLimit);

        IReadOnlyList<TelemetryRow> rows = toMs - fromMs > (long)MinuteAverageThreshold.TotalMilliseconds
            ? await telemetry.GetMinuteAveragesAsync(id, fromMs, toMs, effectiveLimit, cancellationToken)
            : await telemetry.GetRangeAsync(id, fromMs, toMs, effectiveLimit, cancellationToken);

        return Results.Ok(rows);
    }

    /// <summary>
    /// Bir zaman aralığının grafiği. Aralık ne kadar uzun olursa olsun aralığın tamamı döner; uzun aralıkta her satır daha
    /// uzun bir süreyi özetler. Bunun için telemetry adresi kullanılamaz: orada satır sayısı sınırlıdır ve sınır aşılınca
    /// aralığın eski kısmı yanıtta yer almaz.
    /// </summary>
    private static async Task<IResult> GetHistoryAsync(
        string id,
        long? from,
        long? to,
        DeviceRepository devices,
        TelemetryRepository telemetry,
        CancellationToken cancellationToken)
    {
        if (await devices.GetAsync(id, cancellationToken) is null)
        {
            return DeviceNotFound(id);
        }

        if (from is not long fromMs || to is not long toMs)
        {
            return BadRequest("'from' ve 'to' verilmeli (epoch ms).");
        }

        if (fromMs >= toMs)
        {
            return BadRequest("'from' değeri 'to' değerinden küçük olmalı.");
        }

        long bucketMs = ChooseHistoryBucketMs(toMs - fromMs);
        IReadOnlyList<TelemetrySummaryRow> rows = await telemetry.GetSummariesAsync(id, fromMs, toMs, bucketMs, cancellationToken);
        return Results.Ok(new HistoryResponse(fromMs, toMs, bucketMs, rows));
    }

    /// <summary>Aralığı en fazla MaxHistoryPoints parçaya bölen en kısa dilim süresi, ms.</summary>
    public static long ChooseHistoryBucketMs(long rangeMs)
    {
        foreach (long seconds in HistoryBucketSeconds)
        {
            if (rangeMs <= seconds * 1000 * MaxHistoryPoints)
            {
                return seconds * 1000;
            }
        }

        return HistoryBucketSeconds[^1] * 1000;
    }

    private static async Task<IResult> GetAlarmsAsync(
        string id,
        bool? active,
        long? from,
        long? to,
        int? limit,
        DeviceRepository devices,
        AlarmRepository alarms,
        CancellationToken cancellationToken)
    {
        if (await devices.GetAsync(id, cancellationToken) is null)
        {
            return DeviceNotFound(id);
        }

        if (limit is < 1)
        {
            return BadRequest("'limit' en az 1 olmalı.");
        }

        if (from > to)
        {
            return BadRequest("'from' değeri 'to' değerinden büyük olamaz.");
        }

        int effectiveLimit = Math.Min(limit ?? DefaultAlarmLimit, MaxAlarmLimit);
        IReadOnlyList<AlarmRow> rows = await alarms.ListAsync(
            id, activeOnly: active == true, effectiveLimit, cancellationToken, from, to);
        return Results.Ok(rows);
    }

    private static async Task<IResult> PostCommandAsync(
        string id,
        CommandRequest request,
        DeviceRepository devices,
        IMqttPublisher publisher,
        ILoggerFactory loggerFactory,
        CancellationToken cancellationToken)
    {
        if (await devices.GetAsync(id, cancellationToken) is null)
        {
            return DeviceNotFound(id);
        }

        if (!CommandValidator.TryValidate(request, out string? cmd, out IReadOnlyDictionary<string, double>? parameters, out string? error))
        {
            return BadRequest(error);
        }

        try
        {
            string commandId = await publisher.PublishCommandAsync(id, cmd, parameters, cancellationToken);
            return Results.Json(new CommandAcceptedResponse(commandId), statusCode: StatusCodes.Status202Accepted);
        }
        catch (MqttNotConnectedException ex)
        {
            loggerFactory.CreateLogger(typeof(DeviceEndpoints)).LogWarning("Komut gönderilemedi, MQTT bağlı değil: {DeviceId} {Cmd}", id, cmd);
            return Results.Problem(
                statusCode: StatusCodes.Status503ServiceUnavailable,
                title: "MQTT bağlantısı yok",
                detail: ex.Message);
        }
    }

    private static JsonElement? ParseCalib(string? calibJson)
    {
        if (string.IsNullOrEmpty(calibJson))
        {
            return null;
        }

        try
        {
            using JsonDocument document = JsonDocument.Parse(calibJson);

            // Clone, değeri JsonDocument kapatıldıktan sonra da kullanılabilir hâle getirir.
            return document.RootElement.Clone();
        }
        catch (JsonException)
        {
            // IngestService yalnızca geçerli JSON yazar. Yine de bozuk bir kayıt bütün cihaz listesini bozmasın.
            return null;
        }
    }

    private static IResult DeviceNotFound(string id) => Results.Problem(
        statusCode: StatusCodes.Status404NotFound,
        title: "Cihaz bulunamadı",
        detail: $"'{id}' kimlikli cihaz kayıtlı değil.");

    private static IResult BadRequest(string detail) => Results.Problem(
        statusCode: StatusCodes.Status400BadRequest,
        title: "Geçersiz istek",
        detail: detail);
}
