using System.Threading.Channels;
using Iot26.Server.Mqtt;

namespace Iot26.Server.Ingest;

/// <summary>
/// MqttWorker ile IngestWorker arasındaki sınırlı kapasiteli kuyruk.
/// MqttWorker mesajı buraya bırakır ve hemen döner; veritabanına yazma işini IngestWorker kendi hızında yapar.
/// Böylece veritabanı yavaşlasa bile MQTT bağlantısı tıkanmaz.
/// </summary>
public sealed class IngestQueue
{
    public const int Capacity = 10_000;

    private readonly Channel<IncomingMessage> _channel;
    private long _droppedCount;

    public IngestQueue()
    {
        var options = new BoundedChannelOptions(Capacity)
        {
            // Kuyruk doluysa en eski mesaj atılır, yeni mesaj eklenir. Canlı izlemede yeni veri eskisinden değerlidir.
            FullMode = BoundedChannelFullMode.DropOldest,
            SingleReader = true,
        };

        // Kuyruk dolup bir mesaj atıldığında bu işlev çağrılır ve sayaç bir artar. Sayaç /api/health'te görünür.
        _channel = Channel.CreateBounded<IncomingMessage>(options, _ => Interlocked.Increment(ref _droppedCount));
    }

    public ChannelWriter<IncomingMessage> Writer => _channel.Writer;
    public ChannelReader<IncomingMessage> Reader => _channel.Reader;

    /// <summary>Kuyruk dolduğu için atılan mesaj sayısı.</summary>
    public long DroppedCount => Interlocked.Read(ref _droppedCount);
}
