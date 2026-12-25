using Iot26.Contracts;
using Iot26.Server.Data.Entities;
using Microsoft.EntityFrameworkCore;

namespace Iot26.Server.Data;

/// <summary>devices tablosundaki bir satır, uygulamanın geri kalanına verilen biçimiyle.</summary>
public sealed record DeviceRow
{
    public string Id { get; init; } = "";
    public long FirstSeen { get; init; }

    /// <summary>Cihazdan son mesajın sunucuya ulaştığı an (sunucu saati, epoch ms).</summary>
    public long LastSeen { get; init; }

    /// <summary>"online", "offline" ya da henüz durum mesajı gelmediyse "unknown".</summary>
    public string Status { get; init; } = "";

    public string? CalibJson { get; init; }
}

/// <summary>
/// devices tablosuna erişim.
/// last_seen her zaman sunucunun mesajı aldığı andır, cihazın gönderdiği ts değeri değildir.
/// Çevrimdışı denetimi bu değeri sunucu saatiyle karşılaştırır; cihaz saati yanlışsa bile denetim doğru çalışır.
///
/// EF Core'da "satır varsa güncelle, yoksa ekle" işini tek komutta yapan bir karşılık yoktur.
/// Bu sınıftaki dört yazma işlevi bunu UpdateOrInsertAsync ile üç adımda yapar (ayrıntı o işlevin açıklamasında).
/// </summary>
public sealed class DeviceRepository(IDbContextFactory<IotDbContext> contextFactory)
{
    /// <summary>
    /// Cihazı görüldü olarak işaretler. Cihaz tabloda yoksa ekler.
    /// Cihazın güncel durumunu döndürür, böylece çağıran taraf cihazın çevrimiçi olup olmadığını ayrıca sormak zorunda kalmaz.
    /// </summary>
    public async Task<string> MarkSeenAsync(string deviceId, long seenAtMs, CancellationToken cancellationToken)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        await UpdateOrInsertAsync(
            db,
            deviceId,
            // last_seen yalnızca ileri gider: yeni değer eskisinden küçükse eskisi kalır.
            updateExisting: device => device.ExecuteUpdateAsync(setters => setters
                .SetProperty(d => d.LastSeen, d => d.LastSeen > seenAtMs ? d.LastSeen : seenAtMs),
                cancellationToken),
            createNew: () => new Device { Id = deviceId, FirstSeen = seenAtMs, LastSeen = seenAtMs },
            cancellationToken);

        return await db.Devices
            .Where(d => d.Id == deviceId)
            .Select(d => d.Status)
            .SingleAsync(cancellationToken);
    }

    /// <summary>Cihazı çevrimiçi yapar. Bu durum mesajını cihaz gönderdiği için last_seen de güncellenir.</summary>
    public async Task SetOnlineAsync(string deviceId, long atMs, CancellationToken cancellationToken)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        await UpdateOrInsertAsync(
            db,
            deviceId,
            updateExisting: device => device.ExecuteUpdateAsync(setters => setters
                .SetProperty(d => d.Status, StatusValues.Online)
                .SetProperty(d => d.LastSeen, d => d.LastSeen > atMs ? d.LastSeen : atMs),
                cancellationToken),
            createNew: () => new Device { Id = deviceId, FirstSeen = atMs, LastSeen = atMs, Status = StatusValues.Online },
            cancellationToken);
    }

    /// <summary>
    /// Cihazı çevrimdışı yapar. last_seen değiştirilmez, çünkü "offline" mesajını cihaz değil broker gönderir
    /// (cihazın bağlanırken bıraktığı son vasiyet mesajı) ya da sunucunun kendi denetimi bu kararı verir.
    /// </summary>
    public async Task SetOfflineAsync(string deviceId, long atMs, CancellationToken cancellationToken)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        await UpdateOrInsertAsync(
            db,
            deviceId,
            updateExisting: device => device.ExecuteUpdateAsync(setters => setters
                .SetProperty(d => d.Status, StatusValues.Offline),
                cancellationToken),
            createNew: () => new Device { Id = deviceId, FirstSeen = atMs, LastSeen = atMs, Status = StatusValues.Offline },
            cancellationToken);
    }

    /// <summary>
    /// Cihaz hâlâ "online" ise ve son mesajı verilen sınırdan eskiyse cihazı "offline" yapar.
    /// Koşul aynı UPDATE komutunun içinde denetlenir (ExecuteUpdateAsync tek bir SQL komutu üretir). Bu sayede denetim ile
    /// yazma arasında yeni bir telemetri gelirse cihaz yanlışlıkla çevrimdışı yapılmaz. Durum değiştiyse true döner.
    /// </summary>
    public async Task<bool> TrySetOfflineIfSilentAsync(string deviceId, long silentBeforeMs, CancellationToken cancellationToken)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        int changedRows = await db.Devices
            .Where(d => d.Id == deviceId && d.Status == StatusValues.Online && d.LastSeen < silentBeforeMs)
            .ExecuteUpdateAsync(setters => setters.SetProperty(d => d.Status, StatusValues.Offline), cancellationToken);

        return changedRows == 1;
    }

    /// <summary>Durumu "online" olan ama son mesajı verilen sınırdan eski olan cihazlar.</summary>
    public async Task<IReadOnlyList<DeviceRow>> GetSilentOnlineDevicesAsync(long silentBeforeMs, CancellationToken cancellationToken)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        List<Device> devices = await db.Devices
            .AsNoTracking()
            .Where(d => d.Status == StatusValues.Online && d.LastSeen < silentBeforeMs)
            .ToListAsync(cancellationToken);

        return devices.Select(ToRow).ToList();
    }

    /// <summary>Kalibrasyon sonucunu kaydeder. Kalibrasyon mesajını cihaz gönderdiği için last_seen de güncellenir.</summary>
    public async Task SetCalibAsync(string deviceId, string calibJson, long atMs, CancellationToken cancellationToken)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        await UpdateOrInsertAsync(
            db,
            deviceId,
            updateExisting: device => device.ExecuteUpdateAsync(setters => setters
                .SetProperty(d => d.CalibJson, calibJson)
                .SetProperty(d => d.LastSeen, d => d.LastSeen > atMs ? d.LastSeen : atMs),
                cancellationToken),
            createNew: () => new Device { Id = deviceId, FirstSeen = atMs, LastSeen = atMs, CalibJson = calibJson },
            cancellationToken);
    }

    public async Task<IReadOnlyList<DeviceRow>> GetAllAsync(CancellationToken cancellationToken)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        List<Device> devices = await db.Devices
            .AsNoTracking()
            .OrderBy(d => d.Id)
            .ToListAsync(cancellationToken);

        return devices.Select(ToRow).ToList();
    }

    public async Task<DeviceRow?> GetAsync(string deviceId, CancellationToken cancellationToken)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        Device? device = await db.Devices
            .AsNoTracking()
            .SingleOrDefaultAsync(d => d.Id == deviceId, cancellationToken);

        return device is null ? null : ToRow(device);
    }

    /// <summary>
    /// "Satır varsa güncelle, yoksa ekle" işlemi. Üç adımdan oluşur:
    ///   1. updateExisting ile cihazın satırı güncellenir. Bir satır değiştiyse iş biter.
    ///   2. Hiç satır değişmediyse cihaz tabloda yoktur; createNew ile oluşturulan satır eklenir.
    ///   3. 1. ve 2. adım arasında başka bir iş aynı cihazı eklediyse ekleme birincil anahtar yüzünden reddedilir.
    ///      Bu durumda satır artık vardır ve güncelleme bir kez daha yapılır.
    /// Birincil anahtar aynı kimlikle ikinci bir satırı engellediği için, adımlar ayrı komutlar olsa da cihaz iki kez eklenmez.
    /// </summary>
    private static async Task UpdateOrInsertAsync(
        IotDbContext db,
        string deviceId,
        Func<IQueryable<Device>, Task<int>> updateExisting,
        Func<Device> createNew,
        CancellationToken cancellationToken)
    {
        IQueryable<Device> thisDevice = db.Devices.Where(d => d.Id == deviceId);

        int updatedRows = await updateExisting(thisDevice);
        if (updatedRows == 1)
        {
            return;
        }

        Device newDevice = createNew();
        db.Devices.Add(newDevice);
        try
        {
            await db.SaveChangesAsync(cancellationToken);
        }
        catch (DbUpdateException exception) when (SqliteErrors.IsDuplicateRow(exception))
        {
            // Eklenemeyen nesne izlemeden çıkarılır; yoksa aynı DbContext ile yapılan sonraki kayıtlarda yeniden eklenmeye çalışılır.
            db.Entry(newDevice).State = EntityState.Detached;
            await updateExisting(thisDevice);
        }
    }

    private static DeviceRow ToRow(Device device) => new()
    {
        Id = device.Id,
        FirstSeen = device.FirstSeen,
        LastSeen = device.LastSeen,
        Status = device.Status,
        CalibJson = device.CalibJson,
    };
}
