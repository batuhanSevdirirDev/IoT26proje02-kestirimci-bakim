using Iot26.Contracts;
using Iot26.Server.Data;
using Iot26.Server.Live;

namespace Iot26.Server.Ingest;

/// <summary>
/// Cihazın çevrimiçi/çevrimdışı durumunu değiştiren işlemler. Yeni durum veritabanına yazılır ve canlı akışa gönderilir.
/// Bu işlemleri hem IngestService (cihazdan ya da brokerdan gelen durum mesajı) hem OfflineMonitor
/// (sessiz kalan cihaz) kullandığı için tek bir sınıfta toplandı.
///
/// Çevrimdışı olmak alarm olarak kaydedilmez. Alarm, bir ölçümün eşiği aştığını gösterir. Cihazdan ne zaman veri gelmediği
/// ise telemetry tablosundaki ölçümlerin arasındaki boşluktan bulunur.
/// </summary>
public sealed class DeviceStatusTracker(DeviceRepository devices, LiveHub liveHub, ILogger<DeviceStatusTracker> logger)
{
    public async Task SetOnlineAsync(string deviceId, long atMs, CancellationToken cancellationToken)
    {
        await devices.SetOnlineAsync(deviceId, atMs, cancellationToken);
        PublishStatus(deviceId, StatusValues.Online);
        logger.LogInformation("Cihaz çevrimiçi: {DeviceId}", deviceId);
    }

    /// <param name="atMs">Durumun değiştiği an. Cihaz tabloda yoksa ilk görülme zamanı olarak kullanılır.</param>
    public async Task SetOfflineAsync(string deviceId, long atMs, CancellationToken cancellationToken)
    {
        await devices.SetOfflineAsync(deviceId, atMs, cancellationToken);
        PublishStatus(deviceId, StatusValues.Offline);
    }

    /// <summary>
    /// Son mesajı verilen sınırdan eski olan çevrimiçi cihazları çevrimdışı yapar.
    /// OfflineMonitor tarafından düzenli aralıklarla çağrılır. Çevrimdışı yapılan cihaz sayısını döndürür.
    /// </summary>
    public async Task<int> MarkSilentDevicesOfflineAsync(long silentBeforeMs, CancellationToken cancellationToken)
    {
        IReadOnlyList<DeviceRow> silentDevices = await devices.GetSilentOnlineDevicesAsync(silentBeforeMs, cancellationToken);
        int markedCount = 0;

        foreach (DeviceRow device in silentDevices)
        {
            // Liste alındıktan sonra cihazdan yeni mesaj gelmiş olabilir. TrySetOfflineIfSilentAsync koşulu yeniden
            // denetler ve cihaz artık sessiz değilse hiçbir şey değiştirmeden false döner.
            bool changed = await devices.TrySetOfflineIfSilentAsync(device.Id, silentBeforeMs, cancellationToken);
            if (!changed)
            {
                continue;
            }

            logger.LogWarning(
                "Cihaz sessiz kaldı, çevrimdışı sayıldı: {DeviceId}. Son mesaj: {LastSeen}",
                device.Id, DateTimeOffset.FromUnixTimeMilliseconds(device.LastSeen));
            PublishStatus(device.Id, StatusValues.Offline);
            markedCount++;
        }

        return markedCount;
    }

    private void PublishStatus(string deviceId, string status)
        => liveHub.Publish(LiveEventTypes.Status, deviceId, new StatusEventData(status));
}

/// <summary>Canlı akıştaki "status" olayının içeriği.</summary>
public sealed record StatusEventData(string Status);
