using System.Collections.Concurrent;
using System.Threading.Channels;

namespace Iot26.Server.Live;

/// <summary>Canlı akışa gönderilen bir olay.</summary>
/// <param name="Type">LiveEventTypes içindeki değerlerden biri. SSE'de "event:" satırına yazılır.</param>
/// <param name="DeviceId">Olayın ait olduğu cihaz.</param>
/// <param name="Data">Olayın içeriği. JSON'a çevrilip "data:" satırına yazılır.</param>
public sealed record LiveEvent(string Type, string DeviceId, object Data);

public static class LiveEventTypes
{
    public const string Telemetry = "telemetry";
    public const string Alarm = "alarm";
    public const string Status = "status";
    public const string Calib = "calib";
}

/// <summary>
/// Canlı olayları, /api/stream adresine bağlı her tarayıcıya dağıtır.
/// Her bağlı tarayıcının kendine ait 100 olaylık bir kuyruğu vardır. Bir tarayıcı yavaş okursa
/// yalnızca kendi kuyruğundaki en eski olaylar atılır; diğer tarayıcılar ve veri kaydı bundan etkilenmez.
/// </summary>
public sealed class LiveHub
{
    public const int SubscriberQueueCapacity = 100;

    private readonly ConcurrentDictionary<Guid, Channel<LiveEvent>> _subscribers = new();

    public int SubscriberCount => _subscribers.Count;

    /// <summary>Yeni bir dinleyici kaydeder. Dinleyici işi bitince aynı kimlikle Unsubscribe çağırmalıdır.</summary>
    public (Guid Id, ChannelReader<LiveEvent> Reader) Subscribe()
    {
        var channel = Channel.CreateBounded<LiveEvent>(new BoundedChannelOptions(SubscriberQueueCapacity)
        {
            FullMode = BoundedChannelFullMode.DropOldest,
            SingleReader = true,
        });

        Guid id = Guid.NewGuid();
        _subscribers[id] = channel;
        return (id, channel.Reader);
    }

    public void Unsubscribe(Guid id)
    {
        if (_subscribers.TryRemove(id, out Channel<LiveEvent>? channel))
        {
            channel.Writer.TryComplete();
        }
    }

    /// <summary>Olayı bütün dinleyicilere bırakır. Hiç beklemez; çağıran işlem bir tarayıcı yüzünden yavaşlamaz.</summary>
    public void Publish(string type, string deviceId, object data)
    {
        var liveEvent = new LiveEvent(type, deviceId, data);
        foreach (Channel<LiveEvent> channel in _subscribers.Values)
        {
            channel.Writer.TryWrite(liveEvent);
        }
    }
}
