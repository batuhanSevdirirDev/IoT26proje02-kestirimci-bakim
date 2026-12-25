using System.Net;
using System.Net.Http.Json;
using System.Text;
using System.Text.Json;
using Iot26.Contracts;
using Iot26.Server.Api;
using Iot26.Server.Ingest;
using Iot26.Server.Live;
using Iot26.Server.Mqtt;
using Microsoft.Extensions.DependencyInjection;

namespace Iot26.Server.Tests;

/// <summary>
/// REST ve SSE uç noktaları. Her test kendi sunucusunu ve kendi veritabanını açar.
/// Cihaz verisi MQTT yerine IngestService üzerinden doğrudan eklenir.
/// </summary>
public class ApiTests
{
    private const string DeviceId = "esp32-01";

    [Fact]
    public async Task Health_ReportsMqttDatabaseAndDroppedMessages()
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();

        JsonElement health = await client.GetFromJsonAsync<JsonElement>("/api/health");

        Assert.True(health.GetProperty("mqtt_connected").GetBoolean());
        Assert.True(health.GetProperty("db_ok").GetBoolean());
        Assert.Equal(0, health.GetProperty("dropped_messages").GetInt64());
    }

    [Fact]
    public async Task Root_ServesDashboardPage()
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();

        HttpResponseMessage response = await client.GetAsync("/");

        Assert.Equal(HttpStatusCode.OK, response.StatusCode);
        Assert.Equal("text/html", response.Content.Headers.ContentType?.MediaType);
    }

    [Fact]
    public async Task Devices_ListsDeviceWithStatusLastTelemetryAndCalib()
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();
        await SendAsync(factory, MessageKind.Telemetry, """{"vib_rms_g":0.04,"current_ma":181,"temp_c":30.5,"pwm":60,"state":"normal"}""");
        await SendAsync(factory, MessageKind.Calib, """{"vib":{"threshold":0.047},"current":{"threshold":189.3},"temp":{"threshold":50}}""");

        JsonElement devices = await client.GetFromJsonAsync<JsonElement>("/api/devices");

        JsonElement device = Assert.Single(devices.EnumerateArray());
        Assert.Equal(DeviceId, device.GetProperty("id").GetString());
        Assert.Equal("online", device.GetProperty("status").GetString());
        Assert.Equal(181, device.GetProperty("last_telemetry").GetProperty("current_ma").GetDouble());
        Assert.Equal(0.047, device.GetProperty("calib").GetProperty("vib").GetProperty("threshold").GetDouble());
    }

    [Theory]
    [InlineData("/api/devices/unknown-1/telemetry")]
    [InlineData("/api/devices/unknown-1/alarms")]
    public async Task UnknownDevice_Returns404ProblemDetails(string url)
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();

        HttpResponseMessage response = await client.GetAsync(url);

        Assert.Equal(HttpStatusCode.NotFound, response.StatusCode);
        Assert.Equal("application/problem+json", response.Content.Headers.ContentType?.MediaType);
    }

    [Fact]
    public async Task Telemetry_DefaultsToLastTenMinutes_OldestFirst()
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();
        long now = DateTimeOffset.UtcNow.ToUnixTimeMilliseconds();

        // Biri 20 dakika önce (aralık dışında), ikisi son 10 dakika içinde.
        await SendTelemetryAtAsync(factory, now - 20 * 60_000, currentMa: 100);
        await SendTelemetryAtAsync(factory, now - 5 * 60_000, currentMa: 150);
        await SendTelemetryAtAsync(factory, now - 1 * 60_000, currentMa: 160);

        JsonElement rows = await client.GetFromJsonAsync<JsonElement>($"/api/devices/{DeviceId}/telemetry");

        double[] currents = rows.EnumerateArray().Select(row => row.GetProperty("current_ma").GetDouble()).ToArray();
        Assert.Equal([150.0, 160.0], currents);
    }

    [Fact]
    public async Task Telemetry_WithLimit_ReturnsNewestRows()
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();
        long now = DateTimeOffset.UtcNow.ToUnixTimeMilliseconds();
        for (int index = 0; index < 5; index++)
        {
            await SendTelemetryAtAsync(factory, now - (5 - index) * 1000, currentMa: 170 + index);
        }

        JsonElement rows = await client.GetFromJsonAsync<JsonElement>($"/api/devices/{DeviceId}/telemetry?limit=2");

        double[] currents = rows.EnumerateArray().Select(row => row.GetProperty("current_ma").GetDouble()).ToArray();
        Assert.Equal([173.0, 174.0], currents);
    }

    [Fact]
    public async Task Telemetry_LongerThanSixHours_ReturnsMinuteAverages()
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();

        // Aynı dakikaya düşen iki ölçüm tek bir satırda ortalanır.
        long minuteStart = (DateTimeOffset.UtcNow.ToUnixTimeMilliseconds() / 60_000 - 10) * 60_000;
        await SendTelemetryAtAsync(factory, minuteStart + 1_000, currentMa: 100);
        await SendTelemetryAtAsync(factory, minuteStart + 2_000, currentMa: 200);
        long from = minuteStart - 7 * 3_600_000L;
        long to = minuteStart + 60_000;

        JsonElement rows = await client.GetFromJsonAsync<JsonElement>($"/api/devices/{DeviceId}/telemetry?from={from}&to={to}");

        JsonElement row = Assert.Single(rows.EnumerateArray());
        Assert.Equal(150, row.GetProperty("current_ma").GetDouble());
        Assert.Equal(minuteStart, row.GetProperty("ts").GetInt64());
        Assert.Equal(JsonValueKind.Null, row.GetProperty("state").ValueKind);
    }

    [Fact]
    public async Task FaultySensor_IsReturnedAsNull_InTelemetryAndDeviceList()
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();
        await SendAsync(factory, MessageKind.Telemetry,
            """{"current_ma":181,"temp_c":30.5,"pwm":60,"state":"normal","sensor_faults":["vibration"]}""");

        JsonElement rows = await client.GetFromJsonAsync<JsonElement>($"/api/devices/{DeviceId}/telemetry");
        JsonElement devices = await client.GetFromJsonAsync<JsonElement>("/api/devices");

        // Alan yanıtta her zaman vardır; panel arızayı değerin null olmasından anlar.
        JsonElement row = Assert.Single(rows.EnumerateArray());
        Assert.Equal(JsonValueKind.Null, row.GetProperty("vib_rms_g").ValueKind);
        Assert.Equal(181, row.GetProperty("current_ma").GetDouble());
        JsonElement lastTelemetry = Assert.Single(devices.EnumerateArray()).GetProperty("last_telemetry");
        Assert.Equal(JsonValueKind.Null, lastTelemetry.GetProperty("vib_rms_g").ValueKind);
        Assert.Equal(30.5, lastTelemetry.GetProperty("temp_c").GetDouble());
    }

    [Theory]
    [InlineData("?from=2000&to=1000")]
    [InlineData("?limit=0")]
    public async Task Telemetry_InvalidQuery_Returns400(string query)
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();
        await SendAsync(factory, MessageKind.Status, "online");

        HttpResponseMessage response = await client.GetAsync($"/api/devices/{DeviceId}/telemetry{query}");

        Assert.Equal(HttpStatusCode.BadRequest, response.StatusCode);
    }

    [Fact]
    public async Task Alarms_ListsNewestFirst_AndActiveFilterWorks()
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();
        await SendAsync(factory, MessageKind.Alarm, """{"ts":1766052000000,"type":"current","event":"start","value":240,"threshold":189}""");
        await SendAsync(factory, MessageKind.Alarm, """{"ts":1766052060000,"type":"current","event":"end","value":180,"threshold":189}""");
        await SendAsync(factory, MessageKind.Alarm, """{"ts":1766052120000,"type":"vibration","event":"start","value":0.3,"threshold":0.05}""");

        JsonElement all = await client.GetFromJsonAsync<JsonElement>($"/api/devices/{DeviceId}/alarms");
        JsonElement active = await client.GetFromJsonAsync<JsonElement>($"/api/devices/{DeviceId}/alarms?active=true");

        Assert.Equal(["vibration", "current"], all.EnumerateArray().Select(alarm => alarm.GetProperty("type").GetString()));
        JsonElement onlyActive = Assert.Single(active.EnumerateArray());
        Assert.Equal("vibration", onlyActive.GetProperty("type").GetString());
        Assert.Equal(JsonValueKind.Null, onlyActive.GetProperty("ended_at").ValueKind);
        Assert.All(all.EnumerateArray(), alarm => Assert.False(alarm.GetProperty("end_unknown").GetBoolean()));
    }

    [Fact]
    public async Task Alarms_TimeRange_ReturnsOnlyOverlappingAlarms()
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();
        const long minute = 60_000;
        const long start = 1766052000000;
        // 1. dakikada bitmiş, 5. dakikadan 7. dakikaya süren ve 9. dakikada başlayıp hâlâ açık olan üç alarm.
        await SendAsync(factory, MessageKind.Alarm, $$"""{"ts":{{start}},"type":"vibration","event":"start","value":0.3,"threshold":0.1}""");
        await SendAsync(factory, MessageKind.Alarm, $$"""{"ts":{{start + minute}},"type":"vibration","event":"end","value":0.05,"threshold":0.1}""");
        await SendAsync(factory, MessageKind.Alarm, $$"""{"ts":{{start + 5 * minute}},"type":"current","event":"start","value":240,"threshold":189}""");
        await SendAsync(factory, MessageKind.Alarm, $$"""{"ts":{{start + 7 * minute}},"type":"current","event":"end","value":180,"threshold":189}""");
        await SendAsync(factory, MessageKind.Alarm, $$"""{"ts":{{start + 9 * minute}},"type":"temperature","event":"start","value":51,"threshold":50}""");

        async Task<string[]> TypesAsync(long fromMinute, long toMinute) => (await client.GetFromJsonAsync<JsonElement>(
                $"/api/devices/{DeviceId}/alarms?from={start + fromMinute * minute}&to={start + toMinute * minute}"))
            .EnumerateArray().Select(alarm => alarm.GetProperty("type").GetString()!).ToArray();

        Assert.Equal(["temperature", "current", "vibration"], await TypesAsync(0, 20));
        Assert.Empty(await TypesAsync(2, 4));
        Assert.Equal(["current"], await TypesAsync(6, 8));              // aralık alarmın ortasında başlıyor
        Assert.Equal(["temperature"], await TypesAsync(10, 12));        // açık alarm sonraki aralıklara da girer
        Assert.Equal(HttpStatusCode.BadRequest,
            (await client.GetAsync($"/api/devices/{DeviceId}/alarms?from=2000&to=1000")).StatusCode);
    }

    // ---------- geçmiş ----------
    // Ölçümler yakın bir tarihle gönderilir. Sunucu açılışta 7 günden eski ölçümleri siler; eski tarihli bir ölçüm test
    // onu okumadan silinebilirdi.

    [Theory]
    [InlineData(5 * 60, 1)]
    [InlineData(12 * 60, 1)]             // 720 saniye: ölçümlerin kendisi
    [InlineData(12 * 60 + 1, 2)]
    [InlineData(3600, 5)]
    [InlineData(6 * 3600, 30)]
    [InlineData(24 * 3600, 120)]
    [InlineData(7 * 24 * 3600, 900)]
    [InlineData(3650L * 24 * 3600, 86400)]
    public void HistoryBucket_KeepsPointCountLimited(long rangeSeconds, long expectedBucketSeconds)
    {
        Assert.Equal(expectedBucketSeconds * 1000, DeviceEndpoints.ChooseHistoryBucketMs(rangeSeconds * 1000));
    }

    [Fact]
    public async Task History_ShortRange_ReturnsEveryMeasurement()
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();
        long start = DateTimeOffset.UtcNow.AddHours(-1).ToUnixTimeMilliseconds() / 1000 * 1000 + 250;
        await SendAsync(factory, MessageKind.Telemetry, $$"""{"ts":{{start}},"vib_rms_g":0.04,"current_ma":180,"temp_c":30,"state":"normal"}""");
        await SendAsync(factory, MessageKind.Telemetry, $$"""{"ts":{{start + 1000}},"current_ma":182,"temp_c":30.5,"state":"normal","sensor_faults":["vibration"]}""");
        await SendAsync(factory, MessageKind.Telemetry, $$"""{"ts":{{start + 60_000}},"vib_rms_g":0.06,"current_ma":184,"temp_c":31,"state":"normal"}""");

        JsonElement history = await client.GetFromJsonAsync<JsonElement>(
            $"/api/devices/{DeviceId}/history?from={start - 1000}&to={start + 30_000}");

        // Üçüncü ölçüm aralığın dışında. Tek ölçümlük dilimde en düşük, ortalama ve en yüksek değer aynıdır.
        Assert.Equal(1000, history.GetProperty("bucket_ms").GetInt64());
        JsonElement[] rows = history.GetProperty("rows").EnumerateArray().ToArray();
        Assert.Equal([start, start + 1000], rows.Select(row => row.GetProperty("ts").GetInt64()));
        Assert.Equal([start, start + 1000], rows.Select(row => row.GetProperty("last_ts").GetInt64()));
        JsonElement vibration = rows[0].GetProperty("vib_rms_g");
        Assert.Equal([0.04, 0.04, 0.04], new[] { "min", "avg", "max" }.Select(name => vibration.GetProperty(name).GetDouble()));
        Assert.Equal(JsonValueKind.Null, rows[1].GetProperty("vib_rms_g").ValueKind);   // sensör arızalıydı
        Assert.Equal(182, rows[1].GetProperty("current_ma").GetProperty("avg").GetDouble());
    }

    [Fact]
    public async Task History_LongRange_CoversWholeRange_AndKeepsPeaks()
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();
        const long hour = 3_600_000;
        const long bucket = 15 * 60_000;
        long start = DateTimeOffset.UtcNow.AddDays(-6).ToUnixTimeMilliseconds() / bucket * bucket;   // bir dilimin başı
        // İlk dilimde üç ölçüm var; biri kısa bir sıçrama. Son ölçüm beş gün sonra.
        await SendAsync(factory, MessageKind.Telemetry, $$"""{"ts":{{start}},"vib_rms_g":0.04,"current_ma":180,"temp_c":30,"state":"normal"}""");
        await SendAsync(factory, MessageKind.Telemetry, $$"""{"ts":{{start + 1000}},"vib_rms_g":0.59,"current_ma":240,"temp_c":30,"state":"alarm"}""");
        await SendAsync(factory, MessageKind.Telemetry, $$"""{"ts":{{start + 2000}},"vib_rms_g":0.06,"current_ma":180,"temp_c":33,"state":"normal"}""");
        await SendAsync(factory, MessageKind.Telemetry, $$"""{"ts":{{start + 120 * hour}},"vib_rms_g":0.05,"current_ma":190,"temp_c":31,"state":"normal"}""");

        JsonElement history = await client.GetFromJsonAsync<JsonElement>(
            $"/api/devices/{DeviceId}/history?from={start - hour}&to={start + 167 * hour}");

        Assert.Equal(bucket, history.GetProperty("bucket_ms").GetInt64());
        JsonElement[] rows = history.GetProperty("rows").EnumerateArray().ToArray();
        Assert.Equal(2, rows.Length);
        Assert.Equal(start, rows[0].GetProperty("ts").GetInt64());
        Assert.Equal(start + 2000, rows[0].GetProperty("last_ts").GetInt64());
        Assert.Equal(start + 120 * hour, rows[1].GetProperty("ts").GetInt64());
        JsonElement vibration = rows[0].GetProperty("vib_rms_g");
        Assert.Equal(0.04, vibration.GetProperty("min").GetDouble());
        Assert.Equal(0.23, vibration.GetProperty("avg").GetDouble(), 6);
        Assert.Equal(0.59, vibration.GetProperty("max").GetDouble());
        Assert.Equal(31, rows[0].GetProperty("temp_c").GetProperty("avg").GetDouble(), 6);
    }

    [Theory]
    [InlineData("")]
    [InlineData("?from=1000")]
    [InlineData("?to=1000")]
    [InlineData("?from=1000&to=1000")]
    [InlineData("?from=2000&to=1000")]
    public async Task History_InvalidQuery_Returns400(string query)
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();
        await SendAsync(factory, MessageKind.Status, "online");

        Assert.Equal(HttpStatusCode.BadRequest, (await client.GetAsync($"/api/devices/{DeviceId}/history{query}")).StatusCode);
        Assert.Equal(HttpStatusCode.NotFound, (await client.GetAsync($"/api/devices/yok-boyle-cihaz/history{query}")).StatusCode);
    }

    [Fact]
    public async Task Alarms_AfterDeviceRestart_AreMarkedAsEndUnknown()
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();
        await SendAsync(factory, MessageKind.Telemetry, """{"seq":90,"ts":1766052000000,"vib_rms_g":0.3,"current_ma":180,"temp_c":30,"state":"alarm"}""");
        await SendAsync(factory, MessageKind.Alarm, """{"ts":1766052000000,"type":"vibration","event":"start","value":0.3,"threshold":0.05}""");
        await SendAsync(factory, MessageKind.Telemetry, """{"seq":4,"ts":1766052030000,"vib_rms_g":0.04,"current_ma":180,"temp_c":30,"state":"normal"}""");

        JsonElement all = await client.GetFromJsonAsync<JsonElement>($"/api/devices/{DeviceId}/alarms");
        JsonElement active = await client.GetFromJsonAsync<JsonElement>($"/api/devices/{DeviceId}/alarms?active=true");

        JsonElement alarm = Assert.Single(all.EnumerateArray());
        Assert.True(alarm.GetProperty("end_unknown").GetBoolean());
        Assert.Equal(1766052030000, alarm.GetProperty("ended_at").GetInt64());
        Assert.Empty(active.EnumerateArray());
    }

    [Theory]
    [InlineData("""{"cmd":"calibrate"}""", "calibrate", null, null)]
    [InlineData("""{"cmd":"set_pwm","params":{"pwm":80}}""", "set_pwm", "pwm", 80.0)]
    [InlineData("""{"cmd":"set_threshold","params":{"temp":45.5}}""", "set_threshold", "temp", 45.5)]
    public async Task Command_Valid_Returns202_AndIsPublished(string body, string expectedCmd, string? paramName, double? paramValue)
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();
        await SendAsync(factory, MessageKind.Status, "online");

        HttpResponseMessage response = await PostJsonAsync(client, $"/api/devices/{DeviceId}/commands", body);

        Assert.Equal(HttpStatusCode.Accepted, response.StatusCode);
        JsonElement accepted = await response.Content.ReadFromJsonAsync<JsonElement>();
        Assert.StartsWith("c-", accepted.GetProperty("id").GetString());

        var sent = Assert.Single(factory.Publisher.Sent);
        Assert.Equal(DeviceId, sent.DeviceId);
        Assert.Equal(expectedCmd, sent.Cmd);
        if (paramName is null)
        {
            Assert.Null(sent.Parameters);
        }
        else
        {
            Assert.Equal(paramValue, sent.Parameters![paramName]);
        }
    }

    [Theory]
    [InlineData("""{"cmd":"reboot"}""")]                                   // izin verilmeyen komut
    [InlineData("""{}""")]                                                 // komut adı yok
    [InlineData("""{"cmd":"calibrate","params":{"x":1}}""")]               // calibrate parametre almaz
    [InlineData("""{"cmd":"set_pwm"}""")]                                  // parametre eksik
    [InlineData("""{"cmd":"set_pwm","params":{"pwm":101}}""")]             // aralık dışı
    [InlineData("""{"cmd":"set_pwm","params":{"pwm":-1}}""")]
    [InlineData("""{"cmd":"set_pwm","params":{"pwm":50.5}}""")]            // tam sayı değil
    [InlineData("""{"cmd":"set_pwm","params":{"pwm":"80"}}""")]            // sayı değil
    [InlineData("""{"cmd":"set_threshold","params":{"temp":19.9}}""")]     // 20'nin altında
    [InlineData("""{"cmd":"set_threshold","params":{"temp":100.1}}""")]    // 100'ün üstünde
    [InlineData("""{"cmd":"set_threshold","params":{"temp":"45"}}""")]     // sayı değil
    [InlineData("""{"cmd":"set_threshold","params":{"temp":45,"pwm":3}}""")] // fazladan parametre
    public async Task Command_Invalid_Returns400_AndNothingIsPublished(string body)
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();
        await SendAsync(factory, MessageKind.Status, "online");

        HttpResponseMessage response = await PostJsonAsync(client, $"/api/devices/{DeviceId}/commands", body);

        Assert.Equal(HttpStatusCode.BadRequest, response.StatusCode);
        Assert.Empty(factory.Publisher.Sent);
    }

    [Fact]
    public async Task Command_ForUnknownDevice_Returns404()
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();

        HttpResponseMessage response = await PostJsonAsync(client, "/api/devices/unknown-1/commands", """{"cmd":"calibrate"}""");

        Assert.Equal(HttpStatusCode.NotFound, response.StatusCode);
    }

    [Fact]
    public async Task Command_WhenMqttIsDisconnected_Returns503()
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();
        await SendAsync(factory, MessageKind.Status, "online");
        factory.Publisher.IsConnected = false;

        HttpResponseMessage response = await PostJsonAsync(client, $"/api/devices/{DeviceId}/commands", """{"cmd":"calibrate"}""");

        Assert.Equal(HttpStatusCode.ServiceUnavailable, response.StatusCode);
    }

    [Fact]
    public async Task Stream_SendsPublishedEventsAsServerSentEvents()
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();
        using var timeout = new CancellationTokenSource(TimeSpan.FromSeconds(10));

        // ResponseHeadersRead: yanıtın bitmesini beklemeden başlıklar gelince dönülür. SSE yanıtı hiç bitmez.
        using HttpResponseMessage response = await client.GetAsync("/api/stream", HttpCompletionOption.ResponseHeadersRead, timeout.Token);
        Assert.Equal("text/event-stream", response.Content.Headers.ContentType?.MediaType);

        using var reader = new StreamReader(await response.Content.ReadAsStreamAsync(timeout.Token));

        // İlk satır sunucunun aboneliği kurduğunu gösterir. Olay bundan sonra yayınlanır.
        Assert.Equal(": connected", await reader.ReadLineAsync(timeout.Token));
        Assert.Equal("", await reader.ReadLineAsync(timeout.Token));

        factory.Services.GetRequiredService<LiveHub>().Publish(LiveEventTypes.Status, DeviceId, new StatusEventData("online"));

        Assert.Equal("event: status", await reader.ReadLineAsync(timeout.Token));
        string? dataLine = await reader.ReadLineAsync(timeout.Token);
        Assert.Equal("""data: {"device_id":"esp32-01","data":{"status":"online"}}""", dataLine);
    }

    [Fact]
    public async Task Stream_FaultySensor_IsSentAsNull()
    {
        using var factory = new ApiTestFactory();
        using HttpClient client = factory.CreateClient();
        using var timeout = new CancellationTokenSource(TimeSpan.FromSeconds(10));
        using HttpResponseMessage response = await client.GetAsync("/api/stream", HttpCompletionOption.ResponseHeadersRead, timeout.Token);
        using var reader = new StreamReader(await response.Content.ReadAsStreamAsync(timeout.Token));
        Assert.Equal(": connected", await reader.ReadLineAsync(timeout.Token));

        await SendAsync(factory, MessageKind.Telemetry,
            """{"vib_rms_g":0.04,"current_ma":181,"state":"normal","sensor_faults":["temperature"]}""");

        // Cihaz ilk kez görüldüğü için önce "status" olayı gelir; "telemetry" olayına kadar okunur.
        while (await reader.ReadLineAsync(timeout.Token) != "event: telemetry")
        {
        }

        string dataLine = (await reader.ReadLineAsync(timeout.Token))!;
        using JsonDocument message = JsonDocument.Parse(dataLine["data: ".Length..]);
        JsonElement row = message.RootElement.GetProperty("data");
        Assert.Equal(JsonValueKind.Null, row.GetProperty("temp_c").ValueKind);
        Assert.Equal(0.04, row.GetProperty("vib_rms_g").GetDouble());
    }

    // ---------- yardımcılar ----------

    private static Task<IngestResult> SendAsync(ApiTestFactory factory, MessageKind kind, string payload)
    {
        IngestService ingest = factory.Services.GetRequiredService<IngestService>();
        var message = new IncomingMessage(DeviceId, kind, Encoding.UTF8.GetBytes(payload), DateTimeOffset.UtcNow);
        return ingest.HandleAsync(message, CancellationToken.None);
    }

    private static async Task SendTelemetryAtAsync(ApiTestFactory factory, long ts, double currentMa)
    {
        IngestResult result = await SendAsync(factory, MessageKind.Telemetry,
            FormattableString.Invariant($$"""{"ts":{{ts}},"vib_rms_g":0.04,"current_ma":{{currentMa}},"temp_c":30,"state":"normal"}"""));
        Assert.Equal(IngestResult.Accepted, result);
    }

    private static Task<HttpResponseMessage> PostJsonAsync(HttpClient client, string url, string json)
        => client.PostAsync(url, new StringContent(json, Encoding.UTF8, "application/json"));
}
