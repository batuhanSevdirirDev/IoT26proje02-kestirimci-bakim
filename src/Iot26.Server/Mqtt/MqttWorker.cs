using System.Buffers;
using System.Text;
using Iot26.Contracts;
using Iot26.Server.Ingest;
using Iot26.Server.Options;
using Microsoft.Extensions.Options;
using MQTTnet;
using MQTTnet.Protocol;

namespace Iot26.Server.Mqtt;

/// <summary>
/// Mosquitto ile bağlantıyı kuran ve açık tutan arka plan servisi.
///
/// Yeniden bağlanma yalnızca ExecuteAsync içindeki döngüde yapılır. Döngü her saniye bağlantıyı denetler,
/// bağlantı yoksa yeniden bağlanır ve konulara yeniden abone olur. Bağlantı koptuğunda tetiklenen
/// DisconnectedAsync olayı yalnızca log yazar. Yeniden bağlanma olayın içinde yapılsaydı aynı anda iki bağlanma
/// denemesi başlayabilirdi ve olay kendini tekrar tekrar tetikleyebilirdi.
///
/// Gelen mesajlar burada işlenmez. Konu ayrıştırılır, içerik kopyalanır ve mesaj IngestQueue kuyruğuna bırakılır.
/// </summary>
public sealed class MqttWorker(
    IMqttClient client,
    IngestQueue queue,
    IOptions<MqttOptions> options,
    TimeProvider timeProvider,
    ILogger<MqttWorker> logger) : BackgroundService
{
    private static readonly TimeSpan InitialRetryDelay = TimeSpan.FromSeconds(1);
    private static readonly TimeSpan MaxRetryDelay = TimeSpan.FromSeconds(30);
    private static readonly TimeSpan ConnectionCheckInterval = TimeSpan.FromSeconds(1);
    private static readonly TimeSpan KeepAlivePeriod = TimeSpan.FromSeconds(15);
    private static readonly TimeSpan ConnectTimeout = TimeSpan.FromSeconds(10);

    private readonly MqttOptions _options = options.Value;

    protected override async Task ExecuteAsync(CancellationToken stoppingToken)
    {
        client.ApplicationMessageReceivedAsync += OnMessageReceivedAsync;
        client.DisconnectedAsync += OnDisconnectedAsync;

        MqttClientOptions clientOptions = BuildClientOptions();
        TimeSpan retryDelay = InitialRetryDelay;

        try
        {
            while (!stoppingToken.IsCancellationRequested)
            {
                if (!client.IsConnected)
                {
                    try
                    {
                        await ConnectAndSubscribeAsync(clientOptions, stoppingToken);
                        logger.LogInformation("MQTT bağlandı: {Host}:{Port}", _options.Host, _options.Port);
                        retryDelay = InitialRetryDelay;
                    }
                    catch (Exception ex) when (!stoppingToken.IsCancellationRequested)
                    {
                        logger.LogWarning(
                            "MQTT'ye bağlanılamadı ({Reason}). {RetryDelaySeconds} sn sonra tekrar denenecek.",
                            ex.Message, retryDelay.TotalSeconds);

                        await Task.Delay(retryDelay, timeProvider, stoppingToken);

                        // Her başarısız denemede bekleme ikiye katlanır, en fazla 30 saniye olur.
                        retryDelay = TimeSpan.FromSeconds(Math.Min(retryDelay.TotalSeconds * 2, MaxRetryDelay.TotalSeconds));
                        continue;
                    }
                }

                await Task.Delay(ConnectionCheckInterval, timeProvider, stoppingToken);
            }
        }
        catch (OperationCanceledException) when (stoppingToken.IsCancellationRequested)
        {
            // Uygulama kapanıyor. Bu beklenen bir durumdur.
        }
    }

    public override async Task StopAsync(CancellationToken cancellationToken)
    {
        // Önce bağlantı döngüsü durdurulur. Sıra ters olsaydı, bağlantıyı kapattıktan sonra döngü
        // bağlantının koptuğunu görüp yeniden bağlanabilirdi.
        await base.StopAsync(cancellationToken);

        if (!client.IsConnected)
        {
            return;
        }

        try
        {
            // Düzgün kapanışta broker son vasiyet mesajını göndermez, bu yüzden "offline" burada elle yayınlanır.
            await PublishServerStatusAsync(StatusValues.Offline, cancellationToken);

            MqttClientDisconnectOptions disconnectOptions = new MqttClientDisconnectOptionsBuilder()
                .WithReason(MqttClientDisconnectOptionsReason.NormalDisconnection)
                .Build();
            await client.DisconnectAsync(disconnectOptions, cancellationToken);
            logger.LogInformation("MQTT bağlantısı kapatıldı.");
        }
        catch (Exception ex)
        {
            logger.LogWarning(ex, "MQTT bağlantısı kapatılırken hata oluştu.");
        }
    }

    private MqttClientOptions BuildClientOptions()
    {
        return new MqttClientOptionsBuilder()
            .WithTcpServer(_options.Host, _options.Port)
            .WithCredentials(_options.Username, _options.Password)
            .WithClientId(_options.ClientId)
            // Temiz oturum: broker eski abonelikleri hatırlamaz. Bu yüzden her bağlantıdan sonra yeniden abone olunur.
            .WithCleanSession(true)
            .WithKeepAlivePeriod(KeepAlivePeriod)
            .WithTimeout(ConnectTimeout)
            // Son vasiyet mesajı: sunucu düzgün kapanmadan bağlantısı koparsa broker bu konuya "offline" yazar.
            .WithWillTopic(Topics.ServerStatus)
            .WithWillPayload(Encoding.UTF8.GetBytes(StatusValues.Offline))
            .WithWillQualityOfServiceLevel(MqttQualityOfServiceLevel.AtLeastOnce)
            .WithWillRetain(true)
            .Build();
    }

    private async Task ConnectAndSubscribeAsync(MqttClientOptions clientOptions, CancellationToken cancellationToken)
    {
        // Kimlik bilgisi yanlışsa ConnectAsync istisna fırlatır; döngü bunu başarısız deneme olarak sayar.
        await client.ConnectAsync(clientOptions, cancellationToken);

        try
        {
            await SubscribeAsync(cancellationToken);
            await PublishServerStatusAsync(StatusValues.Online, cancellationToken);
        }
        catch
        {
            // Bağlantı kuruldu ama abonelik başarısız olduysa bağlantı kapatılır. Kapatılmazsa döngü
            // client.IsConnected değerini true görür ve abonelik olmadan hiç mesaj almadan beklemeye devam eder.
            await DisconnectQuietlyAsync();
            throw;
        }
    }

    private async Task SubscribeAsync(CancellationToken cancellationToken)
    {
        var builder = new MqttClientSubscribeOptionsBuilder();
        foreach (string topicFilter in Topics.ServerSubscriptions)
        {
            builder.WithTopicFilter(filter => filter
                .WithTopic(topicFilter)
                .WithQualityOfServiceLevel(MqttQualityOfServiceLevel.AtLeastOnce));
        }

        MqttClientSubscribeResult result = await client.SubscribeAsync(builder.Build(), cancellationToken);

        // Broker her konu filtresi için ayrı bir sonuç kodu döndürür. 128 ve üstü kodlar reddedildiğini gösterir.
        foreach (MqttClientSubscribeResultItem item in result.Items)
        {
            if ((int)item.ResultCode >= 128)
            {
                throw new InvalidOperationException(
                    $"Abonelik reddedildi: {item.TopicFilter.Topic} ({item.ResultCode})");
            }
        }

        logger.LogInformation("MQTT konularına abone olundu: {Topics}", string.Join(", ", Topics.ServerSubscriptions));
    }

    private async Task PublishServerStatusAsync(string status, CancellationToken cancellationToken)
    {
        MqttApplicationMessage message = new MqttApplicationMessageBuilder()
            .WithTopic(Topics.ServerStatus)
            .WithPayload(status)
            .WithQualityOfServiceLevel(MqttQualityOfServiceLevel.AtLeastOnce)
            .WithRetainFlag(true)
            .Build();

        MqttClientPublishResult result = await client.PublishAsync(message, cancellationToken);
        if (!result.IsSuccess)
        {
            throw new InvalidOperationException($"Sunucu durumu yayınlanamadı: {result.ReasonCode}");
        }
    }

    private async Task DisconnectQuietlyAsync()
    {
        try
        {
            if (client.IsConnected)
            {
                await client.DisconnectAsync(new MqttClientDisconnectOptionsBuilder().Build(), CancellationToken.None);
            }
        }
        catch (Exception ex)
        {
            logger.LogDebug(ex, "Bağlantı kapatılırken hata oluştu; yok sayıldı.");
        }
    }

    /// <summary>
    /// Broker bir mesaj ilettiğinde MQTTnet bu işlevi çağırır. İşlev hızlı dönmelidir: MQTTnet bir sonraki mesajı
    /// ancak bu işlev bitince okur. Bu yüzden burada veritabanına yazılmaz. Hiçbir istisna dışarı çıkmaz.
    /// </summary>
    private Task OnMessageReceivedAsync(MqttApplicationMessageReceivedEventArgs eventArgs)
    {
        try
        {
            string topic = eventArgs.ApplicationMessage.Topic;

            // "iot26/p02/+/status" filtresi sunucunun kendi durum konusunu da kapsar. Bu mesaj cihaz mesajı değildir.
            if (topic == Topics.ServerStatus)
            {
                return Task.CompletedTask;
            }

            if (!Topics.TryParse(topic, out string? deviceId, out MessageKind kind))
            {
                logger.LogWarning("Tanınmayan konu ya da geçersiz cihaz kimliği, mesaj atlandı: {Topic}", topic);
                return Task.CompletedTask;
            }

            // MQTTnet içeriği kendi tamponunda tutar ve bu işlev bitince tamponu yeniden kullanabilir.
            // Bu yüzden içerik yeni bir diziye kopyalanır.
            byte[] payload = eventArgs.ApplicationMessage.Payload.ToArray();

            var incoming = new IncomingMessage(deviceId, kind, payload, timeProvider.GetUtcNow());
            queue.Writer.TryWrite(incoming);
        }
        catch (Exception ex)
        {
            logger.LogError(ex, "Gelen MQTT mesajı kuyruğa alınamadı.");
        }

        return Task.CompletedTask;
    }

    private Task OnDisconnectedAsync(MqttClientDisconnectedEventArgs eventArgs)
    {
        // Bağlanma denemesi başarısız olduğunda da bu olay tetiklenir. Yalnızca kurulu bir bağlantı koptuğunda log yazılır;
        // başarısız denemeleri bağlantı döngüsü zaten logluyor.
        if (eventArgs.ClientWasConnected)
        {
            logger.LogWarning(
                "MQTT bağlantısı koptu ({Reason}). Bağlantı döngüsü yeniden bağlanacak.",
                eventArgs.Reason);
        }

        return Task.CompletedTask;
    }
}
