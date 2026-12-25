using Iot26.Contracts;

namespace Iot26.Server.Mqtt;

/// <summary>
/// MQTT'den gelen ve konusu ayrıştırılmış bir mesaj.
/// Payload ham bayt olarak saklanır; JSON'a çevirme ve doğrulama işini IngestService yapar.
/// </summary>
/// <param name="DeviceId">Konudan okunan cihaz kimliği.</param>
/// <param name="Kind">Konunun son seviyesinden okunan mesaj türü.</param>
/// <param name="Payload">Mesajın içeriği. MQTTnet'in iç tamponuna bağlı kalmasın diye kopyalanmış bir dizidir.</param>
/// <param name="ReceivedAt">Sunucunun mesajı aldığı an.</param>
public sealed record IncomingMessage(string DeviceId, MessageKind Kind, byte[] Payload, DateTimeOffset ReceivedAt);
