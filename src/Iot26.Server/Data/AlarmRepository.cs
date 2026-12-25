using Iot26.Contracts;
using Iot26.Server.Data.Entities;
using Microsoft.EntityFrameworkCore;

namespace Iot26.Server.Data;

/// <summary>alarms tablosundaki bir satır, uygulamanın geri kalanına (API, canlı akış) verilen biçimiyle.</summary>
public sealed record AlarmRow
{
    public long Id { get; init; }
    public string DeviceId { get; init; } = "";

    /// <summary>"vibration", "current" ya da "temperature".</summary>
    public string Type { get; init; } = "";

    public long StartedAt { get; init; }

    /// <summary>Boşsa alarm hâlâ devam ediyor.</summary>
    public long? EndedAt { get; init; }

    /// <summary>
    /// true ise cihaz alarmın bittiğini bildirmedi ve gerçek bitiş zamanı bilinmiyor.
    /// EndedAt bu durumda sunucunun kaydı kapattığı andır.
    /// </summary>
    public bool EndUnknown { get; init; }

    public double? PeakValue { get; init; }
    public double? Threshold { get; init; }
}

/// <summary>
/// alarms tablosuna erişim.
/// Kural: aynı cihaz ve aynı tür için aynı anda yalnızca bir açık (ended_at boş) alarm bulunur.
/// Bu kuralı veritabanındaki benzersiz kısmi indeks (IotDbContext.OpenAlarmUniqueIndexName) sağlar.
/// </summary>
public sealed class AlarmRepository(IDbContextFactory<IotDbContext> contextFactory)
{
    /// <summary>
    /// Aynı cihaz ve tür için açık alarm yoksa yeni bir alarm açar.
    /// Açık alarm varsa yenisini açmaz; verilen değer kayıtlı tepe değerinden büyükse yalnızca tepe değerini günceller.
    /// Açık alarmı ve bu çağrıda yeni açılıp açılmadığını döndürür.
    /// </summary>
    public async Task<(AlarmRow Alarm, bool Created)> OpenOrRaisePeakAsync(
        string deviceId, string type, long startedAtMs, double? value, double? threshold, CancellationToken cancellationToken)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        // Alarmları yalnızca IngestService değiştirir ve o da mesajları birer birer işler. Bu yüzden okuma ile yazma arasında
        // başka bir iş alarm açamaz ya da kapatamaz. ux_alarm_open indeksi ikinci bir açık alarmı yine de engeller.
        Alarm? openAlarm = await OpenAlarm(db, deviceId, type).SingleOrDefaultAsync(cancellationToken);
        if (openAlarm is null)
        {
            var newAlarm = new Alarm
            {
                DeviceId = deviceId,
                Type = type,
                StartedAt = startedAtMs,
                PeakValue = value,
                Threshold = threshold,
            };
            db.Alarms.Add(newAlarm);
            await db.SaveChangesAsync(cancellationToken);
            return (ToRow(newAlarm), true);
        }

        if (value is double newValue && (openAlarm.PeakValue is null || openAlarm.PeakValue < newValue))
        {
            openAlarm.PeakValue = newValue;
            await db.SaveChangesAsync(cancellationToken);
        }

        return (ToRow(openAlarm), false);
    }

    /// <summary>
    /// Açık alarmı kapatır ve kapatılan alarmı döndürür. Açık alarm yoksa boş döner.
    /// Bitiş zamanı başlangıçtan önce olamaz. Başlangıç cihaz saatinden, bitiş sunucu saatinden gelebilir
    /// ve iki saat arasındaki küçük fark yüzünden eksi süreli alarm oluşmasın diye büyük olan seçilir.
    /// </summary>
    public async Task<AlarmRow?> CloseOpenAsync(string deviceId, string type, long endedAtMs, CancellationToken cancellationToken)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        // 1. Açık alarmın kimliğini bul.
        long? openAlarmId = await OpenAlarm(db, deviceId, type)
            .Select(a => (long?)a.Id)
            .FirstOrDefaultAsync(cancellationToken);
        if (openAlarmId is null)
        {
            return null;
        }

        // 2. O alarmı kapat. "Hâlâ açık" koşulu aynı UPDATE komutundadır; arada başka bir iş kapattıysa hiçbir satır değişmez.
        // EF Core üçlü ifadeyi SQL'de CASE WHEN olarak yazar.
        int closedRows = await db.Alarms
            .Where(a => a.Id == openAlarmId && a.EndedAt == null)
            .ExecuteUpdateAsync(setters => setters
                .SetProperty(a => a.EndedAt, a => (long?)(a.StartedAt > endedAtMs ? a.StartedAt : endedAtMs)),
                cancellationToken);
        if (closedRows == 0)
        {
            return null;
        }

        // 3. Kapatılan alarmı okuyup döndür.
        Alarm closedAlarm = await db.Alarms.AsNoTracking().SingleAsync(a => a.Id == openAlarmId, cancellationToken);
        return ToRow(closedAlarm);
    }

    /// <summary>
    /// Bitiş mesajı gelmeyecek alarmları kapatır ve kapatılan alarmları döndürür. Gerçek bitiş zamanı bilinmediği için
    /// end_unknown sütunu işaretlenir.
    /// </summary>
    /// <param name="type">Yalnızca bu türdeki alarm kapatılır. Boşsa cihazın bütün açık alarmlarına bakılır.</param>
    /// <param name="startedBeforeMs">Yalnızca bu andan önce başlamış alarmlar kapatılır.</param>
    /// <param name="closedAtMs">ended_at sütununa yazılacak an. Başlangıçtan önceyse yerine başlangıç yazılır.</param>
    public async Task<IReadOnlyList<AlarmRow>> CloseWithUnknownEndAsync(
        string deviceId, string? type, long startedBeforeMs, long closedAtMs, CancellationToken cancellationToken)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        IQueryable<Alarm> query = db.Alarms.Where(a =>
            a.DeviceId == deviceId && a.EndedAt == null && a.StartedAt < startedBeforeMs);
        if (type is not null)
        {
            query = query.Where(a => a.Type == type);
        }

        // OpenOrRaisePeakAsync işlevindeki sebeple, okuma ile yazma arasında başka bir iş bu satırları değiştiremez.
        List<Alarm> alarms = await query.ToListAsync(cancellationToken);
        foreach (Alarm alarm in alarms)
        {
            alarm.EndedAt = Math.Max(alarm.StartedAt, closedAtMs);
            alarm.EndUnknown = true;
        }

        await db.SaveChangesAsync(cancellationToken);
        return alarms.Select(ToRow).ToList();
    }

    /// <summary>
    /// Cihazın açık titreşim, akım ve sıcaklık alarmlarının tepe değerlerini yeni ölçümle günceller.
    /// Her alarm türü kendi ölçümüyle karşılaştırılır: titreşim alarmı vib_rms_g ile, akım alarmı current_ma ile,
    /// sıcaklık alarmı temp_c ile. Yalnızca yeni ölçüm eski tepe değerinden büyükse yazılır. Güncellenen alarm sayısını döndürür.
    /// Boş ölçüm, sensörün arızalı olduğunu gösterir; o türün alarmına dokunulmaz.
    /// </summary>
    public async Task<int> RaisePeaksFromTelemetryAsync(
        string deviceId, double? vibRmsG, double? currentMa, double? tempC, CancellationToken cancellationToken)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        int raised = 0;
        raised += await RaisePeakAsync(db, deviceId, AlarmTypes.Vibration, vibRmsG, cancellationToken);
        raised += await RaisePeakAsync(db, deviceId, AlarmTypes.Current, currentMa, cancellationToken);
        raised += await RaisePeakAsync(db, deviceId, AlarmTypes.Temperature, tempC, cancellationToken);
        return raised;
    }

    /// <summary>
    /// Cihazın alarmlarını yeniden eskiye sıralı döndürür. activeOnly true ise yalnızca açık alarmlar döner.
    /// fromMs ve toMs verilirse yalnızca bir kısmı bile o zaman aralığına denk gelen alarmlar döner.
    /// </summary>
    public async Task<IReadOnlyList<AlarmRow>> ListAsync(
        string deviceId, bool activeOnly, int limit, CancellationToken cancellationToken, long? fromMs = null, long? toMs = null)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        IQueryable<Alarm> query = db.Alarms.AsNoTracking().Where(a => a.DeviceId == deviceId);
        if (activeOnly)
        {
            query = query.Where(a => a.EndedAt == null);
        }

        if (fromMs is not null)
        {
            query = query.Where(a => a.EndedAt == null || a.EndedAt >= fromMs);
        }

        if (toMs is not null)
        {
            query = query.Where(a => a.StartedAt <= toMs);
        }

        List<Alarm> alarms = await query
            .OrderByDescending(a => a.StartedAt)
            .ThenByDescending(a => a.Id)
            .Take(limit)
            .ToListAsync(cancellationToken);

        return alarms.Select(ToRow).ToList();
    }

    /// <summary>Cihazın verilen türdeki açık alarmını seçen sorgu. Kural gereği en fazla bir satır döner.</summary>
    private static IQueryable<Alarm> OpenAlarm(IotDbContext db, string deviceId, string type)
        => db.Alarms.Where(a => a.DeviceId == deviceId && a.Type == type && a.EndedAt == null);

    /// <summary>Tek bir türün açık alarmının tepe değerini, yeni değer daha büyükse günceller. Değer boşsa hiçbir şey yapmaz.</summary>
    private static Task<int> RaisePeakAsync(
        IotDbContext db, string deviceId, string type, double? value, CancellationToken cancellationToken)
    {
        if (value is not double newValue)
        {
            return Task.FromResult(0);
        }

        return OpenAlarm(db, deviceId, type)
            .Where(a => a.PeakValue == null || a.PeakValue < newValue)
            .ExecuteUpdateAsync(setters => setters.SetProperty(a => a.PeakValue, newValue), cancellationToken);
    }

    private static AlarmRow ToRow(Alarm alarm) => new()
    {
        Id = alarm.Id,
        DeviceId = alarm.DeviceId,
        Type = alarm.Type,
        StartedAt = alarm.StartedAt,
        EndedAt = alarm.EndedAt,
        EndUnknown = alarm.EndUnknown,
        PeakValue = alarm.PeakValue,
        Threshold = alarm.Threshold,
    };
}
