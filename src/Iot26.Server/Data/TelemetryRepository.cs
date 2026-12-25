using Iot26.Server.Data.Entities;
using Microsoft.EntityFrameworkCore;

namespace Iot26.Server.Data;

/// <summary>Tek bir telemetri ölçümü. API'den ve canlı akıştan bu biçimde döner.</summary>
public sealed record TelemetryRow
{
    public string DeviceId { get; init; } = "";

    /// <summary>Ölçüm zamanı, epoch ms. Dakikalık ortalamada o dakikanın başlangıcıdır.</summary>
    public long Ts { get; init; }

    public long? Seq { get; init; }

    // Üç ölçümden biri boşsa sensör arızalıydı ve ölçüm yapılamadı.
    // Dakikalık ortalamada boş değer, o dakikada hiç geçerli ölçüm olmadığını gösterir.
    public double? VibRmsG { get; init; }
    public double? CurrentMa { get; init; }
    public double? TempC { get; init; }

    public int? Pwm { get; init; }

    /// <summary>Cihazın durumu. Dakikalık ortalamada tek bir duruma indirgenemediği için boş döner.</summary>
    public string? State { get; init; }
}

/// <summary>Bir ölçümün belirli bir süre içindeki en düşük, ortalama ve en yüksek değeri.</summary>
public sealed record ValueSummary(double Min, double Avg, double Max);

/// <summary>Geçmiş grafiğindeki bir nokta: art arda gelen ölçümlerin özeti.</summary>
public sealed record TelemetrySummaryRow
{
    /// <summary>Özetlenen ilk ölçümün zamanı, epoch ms.</summary>
    public long Ts { get; init; }

    /// <summary>
    /// Özetlenen son ölçümün zamanı, epoch ms. Bu an ile bir sonraki noktanın Ts değeri arasındaki fark, cihazdan ne kadar
    /// süre veri gelmediğini gösterir.
    /// </summary>
    public long LastTs { get; init; }

    // Sensör bu süre boyunca arızalıysa özeti boştur.
    public ValueSummary? VibRmsG { get; init; }
    public ValueSummary? CurrentMa { get; init; }
    public ValueSummary? TempC { get; init; }
}

/// <summary>telemetry tablosuna erişim.</summary>
public sealed class TelemetryRepository(IDbContextFactory<IotDbContext> contextFactory)
{
    private const long MillisecondsPerMinute = 60_000;

    public async Task InsertAsync(TelemetryRow row, CancellationToken cancellationToken)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        db.Telemetry.Add(new TelemetryRecord
        {
            DeviceId = row.DeviceId,
            Ts = row.Ts,
            Seq = row.Seq,
            VibRmsG = row.VibRmsG,
            CurrentMa = row.CurrentMa,
            TempC = row.TempC,
            Pwm = row.Pwm,
            // Veritabanına yalnızca IngestService yazar ve durum alanı orada doğrulanmıştır; boş gelmez.
            State = row.State ?? "",
        });
        await db.SaveChangesAsync(cancellationToken);
    }

    /// <summary>
    /// Verilen zaman aralığındaki ölçümleri eskiden yeniye sıralı döndürür.
    /// Aralıkta limitten fazla ölçüm varsa en yeni olanlar döner, çünkü panel son durumu göstermek ister.
    /// </summary>
    public async Task<IReadOnlyList<TelemetryRow>> GetRangeAsync(
        string deviceId, long fromMs, long toMs, int limit, CancellationToken cancellationToken)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        // Aynı ts değerine sahip iki satır olabilir; sıranın her seferinde aynı çıkması için id de sıralamaya eklenir.
        List<TelemetryRecord> newestFirst = await db.Telemetry
            .AsNoTracking()
            .Where(t => t.DeviceId == deviceId && t.Ts >= fromMs && t.Ts <= toMs)
            .OrderByDescending(t => t.Ts)
            .ThenByDescending(t => t.Id)
            .Take(limit)
            .ToListAsync(cancellationToken);

        // Sorgu en yeniden eskiye getirdi; grafik için eskiden yeniye çevrilir.
        newestFirst.Reverse();
        return newestFirst.Select(ToRow).ToList();
    }

    /// <summary>
    /// Uzun aralıklar için ölçümleri dakika dakika ortalar. Her satır bir dakikayı temsil eder.
    /// t.Ts / 60000 tam sayı bölmesidir; aynı dakikaya düşen bütün ölçümler aynı dakika numarasını alır.
    /// </summary>
    public async Task<IReadOnlyList<TelemetryRow>> GetMinuteAveragesAsync(
        string deviceId, long fromMs, long toMs, int limit, CancellationToken cancellationToken)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        var newestFirst = await db.Telemetry
            .AsNoTracking()
            .Where(t => t.DeviceId == deviceId && t.Ts >= fromMs && t.Ts <= toMs)
            .GroupBy(t => t.Ts / MillisecondsPerMinute)
            .Select(minute => new
            {
                MinuteNumber = minute.Key,
                // Üç ölçüm ve pwm boş olabilir. Ortalama yalnızca dolu değerlerden alınır; hepsi boşsa sonuç da boştur.
                VibRmsG = minute.Average(t => t.VibRmsG),
                CurrentMa = minute.Average(t => t.CurrentMa),
                TempC = minute.Average(t => t.TempC),
                Pwm = minute.Average(t => t.Pwm),
            })
            .OrderByDescending(minute => minute.MinuteNumber)
            .Take(limit)
            .ToListAsync(cancellationToken);

        newestFirst.Reverse();
        return newestFirst.Select(minute => new TelemetryRow
        {
            DeviceId = deviceId,
            Ts = minute.MinuteNumber * MillisecondsPerMinute,
            Seq = null,
            VibRmsG = minute.VibRmsG,
            CurrentMa = minute.CurrentMa,
            TempC = minute.TempC,
            // Ortalama PWM tam sayıya yuvarlanır. AwayFromZero, 0,5'i yukarı yuvarlar (SQLite'ın ROUND işlevi gibi);
            // .NET'in varsayılanı 0,5'i en yakın çift sayıya yuvarlar.
            Pwm = minute.Pwm is double pwm ? (int)Math.Round(pwm, MidpointRounding.AwayFromZero) : null,
            State = null,
        }).ToList();
    }

    /// <summary>
    /// Verilen aralıktaki ölçümleri bucketMs uzunluğundaki dilimlere ayırır ve her dilim için tek bir özet döndürür.
    /// Ortalamanın yanında en düşük ve en yüksek değer de döner; yalnızca ortalama dönseydi birkaç saniye süren bir alarmın
    /// tepe değeri uzun aralıkta kaybolurdu. Ölçüm olmayan dilim için satır dönmez.
    /// </summary>
    public async Task<IReadOnlyList<TelemetrySummaryRow>> GetSummariesAsync(
        string deviceId, long fromMs, long toMs, long bucketMs, CancellationToken cancellationToken)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        // Boş ölçümler (arızalı sensör) SQL'de Min, Average ve Max hesabına katılmaz; dilimin hepsi boşsa sonuç da boştur.
        var buckets = await db.Telemetry
            .AsNoTracking()
            .Where(t => t.DeviceId == deviceId && t.Ts >= fromMs && t.Ts <= toMs)
            .GroupBy(t => t.Ts / bucketMs)
            .Select(bucket => new
            {
                Ts = bucket.Min(t => t.Ts),
                LastTs = bucket.Max(t => t.Ts),
                VibMin = bucket.Min(t => t.VibRmsG),
                VibAvg = bucket.Average(t => t.VibRmsG),
                VibMax = bucket.Max(t => t.VibRmsG),
                CurrentMin = bucket.Min(t => t.CurrentMa),
                CurrentAvg = bucket.Average(t => t.CurrentMa),
                CurrentMax = bucket.Max(t => t.CurrentMa),
                TempMin = bucket.Min(t => t.TempC),
                TempAvg = bucket.Average(t => t.TempC),
                TempMax = bucket.Max(t => t.TempC),
            })
            .OrderBy(bucket => bucket.Ts)
            .ToListAsync(cancellationToken);

        return buckets.Select(bucket => new TelemetrySummaryRow
        {
            Ts = bucket.Ts,
            LastTs = bucket.LastTs,
            VibRmsG = ToSummary(bucket.VibMin, bucket.VibAvg, bucket.VibMax),
            CurrentMa = ToSummary(bucket.CurrentMin, bucket.CurrentAvg, bucket.CurrentMax),
            TempC = ToSummary(bucket.TempMin, bucket.TempAvg, bucket.TempMax),
        }).ToList();
    }

    public async Task<TelemetryRow?> GetLatestAsync(string deviceId, CancellationToken cancellationToken)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        TelemetryRecord? latest = await db.Telemetry
            .AsNoTracking()
            .Where(t => t.DeviceId == deviceId)
            .OrderByDescending(t => t.Ts)
            .ThenByDescending(t => t.Id)
            .FirstOrDefaultAsync(cancellationToken);

        return latest is null ? null : ToRow(latest);
    }

    /// <summary>Verilen zamandan eski bütün ölçümleri tek bir DELETE komutuyla siler ve silinen satır sayısını döndürür.</summary>
    public async Task<int> DeleteOlderThanAsync(long cutoffMs, CancellationToken cancellationToken)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        return await db.Telemetry
            .Where(t => t.Ts < cutoffMs)
            .ExecuteDeleteAsync(cancellationToken);
    }

    private static ValueSummary? ToSummary(double? min, double? avg, double? max)
        => min is double minValue && avg is double avgValue && max is double maxValue
            ? new ValueSummary(minValue, avgValue, maxValue)
            : null;

    private static TelemetryRow ToRow(TelemetryRecord record) => new()
    {
        DeviceId = record.DeviceId,
        Ts = record.Ts,
        Seq = record.Seq,
        VibRmsG = record.VibRmsG,
        CurrentMa = record.CurrentMa,
        TempC = record.TempC,
        Pwm = record.Pwm,
        State = record.State,
    };
}
