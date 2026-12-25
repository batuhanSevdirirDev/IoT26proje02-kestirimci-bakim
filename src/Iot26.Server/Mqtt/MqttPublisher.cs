using System.Security.Cryptography;
using System.Text.Json;
using Iot26.Contracts;
using Iot26.Server.Data;
using MQTTnet;
using MQTTnet.Protocol;

namespace Iot26.Server.Mqtt;

/// <summary>Cihaza komut gönderen arayüz. API testlerinde sahte bir sürümüyle değiştirilir.</summary>
public interface IMqttPublisher
{
    /// <summary>Komutu kaydeder, cihaza gönderir ve komut kimliğini döndürür.</summary>
    /// <exception cref="MqttNotConnectedException">MQTT bağlantısı yoksa.</exception>
    Task<string> PublishCommandAsync(
        string deviceId, string cmd, IReadOnlyDictionary<string, double>? parameters, CancellationToken cancellationToken);
}

/// <summary>MQTT bağlantısı yokken komut gönderilmeye çalışıldığında fırlatılır. API bunu 503 yanıtına çevirir.</summary>
public sealed class MqttNotConnectedException() : Exception("MQTT bağlantısı yok, komut gönderilemedi.");

/// <summary>
/// Komutları MqttWorker ile aynı IMqttClient nesnesi üzerinden yayınlar.
/// Aynı anda gelen iki komut SemaphoreSlim ile sıraya sokulur; komutlar cihaza geldikleri sırayla gider.
/// </summary>
public sealed class MqttPublisher(
    IMqttClient client,
    CommandRepository commands,
    TimeProvider timeProvider,
    ILogger<MqttPublisher> logger) : IMqttPublisher, IDisposable
{
    private readonly SemaphoreSlim _publishLock = new(1, 1);

    public async Task<string> PublishCommandAsync(
        string deviceId, string cmd, IReadOnlyDictionary<string, double>? parameters, CancellationToken cancellationToken)
    {
        await _publishLock.WaitAsync(cancellationToken);
        try
        {
            if (!client.IsConnected)
            {
                throw new MqttNotConnectedException();
            }

            var payload = new CommandPayload
            {
                Id = NewCommandId(),
                Cmd = cmd,
                Params = parameters,
            };

            // Önce veritabanına yazılır, sonra gönderilir. Gönderim başarısız olsa bile hangi komutun denendiği kayıtta kalır.
            await commands.InsertAsync(new CommandRow
            {
                Id = payload.Id,
                DeviceId = deviceId,
                Ts = timeProvider.GetUtcNow().ToUnixTimeMilliseconds(),
                Cmd = cmd,
                ParamsJson = parameters is null ? null : JsonSerializer.Serialize(parameters, Json.Options),
            }, cancellationToken);

            MqttApplicationMessage message = new MqttApplicationMessageBuilder()
                .WithTopic(Topics.Build(deviceId, MessageKind.Command))
                .WithPayload(JsonSerializer.SerializeToUtf8Bytes(payload, Json.Options))
                .WithQualityOfServiceLevel(MqttQualityOfServiceLevel.AtLeastOnce)
                .WithRetainFlag(false)
                .Build();

            MqttClientPublishResult result = await client.PublishAsync(message, cancellationToken);
            if (!result.IsSuccess)
            {
                throw new InvalidOperationException($"Komut yayınlanamadı: {result.ReasonCode}");
            }

            logger.LogInformation("Komut gönderildi: {DeviceId} {Cmd} {CommandId}", deviceId, cmd, payload.Id);
            return payload.Id;
        }
        finally
        {
            _publishLock.Release();
        }
    }

    public void Dispose() => _publishLock.Dispose();

    /// <summary>"c-" ve ardından 8 küçük harfli onaltılık karakter. Örnek: c-8f2a01bc.</summary>
    private static string NewCommandId() => "c-" + RandomNumberGenerator.GetHexString(8, lowercase: true);
}
