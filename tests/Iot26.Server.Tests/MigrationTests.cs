using Iot26.Server.Data;
using Iot26.Server.Data.Entities;
using Microsoft.Data.Sqlite;
using Microsoft.EntityFrameworkCore;
using Microsoft.EntityFrameworkCore.Infrastructure;
using Microsoft.EntityFrameworkCore.Migrations;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging.Abstractions;

namespace Iot26.Server.Tests;

/// <summary>
/// İçinde veri olan eski bir veritabanının güncellenmesi. Diğer testler boş bir veritabanıyla başladığı için
/// var olan satırların korunup korunmadığını yalnızca bu testler gösterir.
/// </summary>
public sealed class MigrationTests : IDisposable
{
    private readonly string _databasePath = Path.Combine(Path.GetTempPath(), $"iot26-migration-{Guid.NewGuid():N}.db");
    private readonly ServiceProvider _services;
    private readonly IDbContextFactory<IotDbContext> _contextFactory;

    public MigrationTests()
    {
        _services = new ServiceCollection()
            .AddDbContextFactory<IotDbContext>(options =>
                IotDatabase.Configure(options, IotDatabase.BuildConnectionString(_databasePath)))
            .BuildServiceProvider();
        _contextFactory = _services.GetRequiredService<IDbContextFactory<IotDbContext>>();
    }

    [Fact]
    public async Task AllowMissingSensorValues_KeepsExistingRows_AndThenAcceptsEmptyMeasurements()
    {
        const string insertEmptyVibration = """
            INSERT INTO telemetry (device_id, ts, seq, vib_rms_g, current_ma, temp_c, pwm, state)
            VALUES ('esp32-01', 3000, 3, NULL, 182.5, 30.75, 60, 'normal');
            """;

        // 1. Veritabanı ilk şemayla kurulur ve içine iki ölçüm yazılır. Bu şema boş ölçümü reddeder.
        await using (IotDbContext db = await _contextFactory.CreateDbContextAsync())
        {
            await db.GetService<IMigrator>().MigrateAsync("InitialCreate");
            await db.Database.ExecuteSqlRawAsync("""
                INSERT INTO telemetry (device_id, ts, seq, vib_rms_g, current_ma, temp_c, pwm, state)
                VALUES ('esp32-01', 1000, 1, 0.04, 180.5, 30.25, 60, 'normal'),
                       ('esp32-01', 2000, NULL, 0.05, 181.5, 30.5, NULL, 'warning');
                """);
            await Assert.ThrowsAsync<SqliteException>(() => db.Database.ExecuteSqlRawAsync(insertEmptyVibration));
        }

        // 2. Uygulamanın her açılışta çalıştırdığı servis eksik migration'ı uygular.
        var initializer = new DatabaseInitializer(_contextFactory, NullLogger<DatabaseInitializer>.Instance);
        await initializer.StartAsync(CancellationToken.None);

        await using (IotDbContext db = await _contextFactory.CreateDbContextAsync())
        {
            // 3. Eski satırlar kimlikleri ve bütün değerleriyle duruyor.
            List<TelemetryRecord> rows = await db.Telemetry.AsNoTracking().OrderBy(t => t.Id).ToListAsync();
            Assert.Equal([1L, 2L], rows.Select(t => t.Id));
            Assert.Equal([1000L, 2000L], rows.Select(t => t.Ts));
            Assert.Equal([1L, null], rows.Select(t => t.Seq));
            Assert.Equal([0.04, 0.05], rows.Select(t => t.VibRmsG));
            Assert.Equal([180.5, 181.5], rows.Select(t => t.CurrentMa));
            Assert.Equal([30.25, 30.5], rows.Select(t => t.TempC));
            Assert.Equal([60, null], rows.Select(t => t.Pwm));
            Assert.Equal(["normal", "warning"], rows.Select(t => t.State));

            // 4. Boş ölçüm artık yazılabiliyor ve satır numarası kaldığı yerden devam ediyor.
            await db.Database.ExecuteSqlRawAsync(insertEmptyVibration);
            TelemetryRecord added = await db.Telemetry.AsNoTracking().SingleAsync(t => t.Ts == 3000);
            Assert.Null(added.VibRmsG);
            Assert.Equal(182.5, added.CurrentMa);
            Assert.Equal(3, added.Id);

            // 5. Tablo baştan kurulurken grafik sorgularının kullandığı indeks kaybolmamış.
            int indexCount = await db.Database
                .SqlQuery<int>($"SELECT COUNT(*) AS Value FROM sqlite_master WHERE type = 'index' AND name = 'ix_tel_dev_ts'")
                .SingleAsync();
            Assert.Equal(1, indexCount);
        }
    }

    [Fact]
    public async Task AddAlarmEndUnknown_KeepsExistingAlarms_AndMarksThemAsKnown()
    {
        // 1. Sütunun olmadığı şemada biten bir alarm ve süren bir alarm yazılır.
        await using (IotDbContext db = await _contextFactory.CreateDbContextAsync())
        {
            await db.GetService<IMigrator>().MigrateAsync("AllowMissingSensorValues");
            await db.Database.ExecuteSqlRawAsync("""
                INSERT INTO alarms (device_id, type, started_at, ended_at, peak_value, threshold)
                VALUES ('esp32-01', 'vibration', 1000, 5000, 0.31, 0.12),
                       ('esp32-01', 'current', 6000, NULL, 240.5, 189.0);
                """);
        }

        // 2. Uygulamanın her açılışta çalıştırdığı servis eksik migration'ı uygular.
        var initializer = new DatabaseInitializer(_contextFactory, NullLogger<DatabaseInitializer>.Instance);
        await initializer.StartAsync(CancellationToken.None);

        await using (IotDbContext db = await _contextFactory.CreateDbContextAsync())
        {
            // 3. Eski satırlar aynı; ikisinin de bitişi "bilinmiyor" sayılmıyor.
            List<Alarm> alarms = await db.Alarms.AsNoTracking().OrderBy(a => a.Id).ToListAsync();
            Assert.Equal([1L, 2L], alarms.Select(a => a.Id));
            Assert.Equal([1000L, 6000L], alarms.Select(a => a.StartedAt));
            Assert.Equal([5000L, null], alarms.Select(a => a.EndedAt));
            Assert.Equal([0.31, 240.5], alarms.Select(a => a.PeakValue));
            Assert.Equal([0.12, 189.0], alarms.Select(a => a.Threshold));
            Assert.Equal([false, false], alarms.Select(a => a.EndUnknown));

            // 4. Aynı cihaz ve türde ikinci açık alarmı engelleyen indeks duruyor.
            db.Alarms.Add(new Alarm { DeviceId = "esp32-01", Type = "current", StartedAt = 7000 });
            DbUpdateException exception = await Assert.ThrowsAsync<DbUpdateException>(() => db.SaveChangesAsync());
            Assert.True(SqliteErrors.IsDuplicateRow(exception));
        }
    }

    [Fact]
    public async Task RemoveOfflineAlarms_DeletesOnlyOfflineAlarms()
    {
        await using (IotDbContext db = await _contextFactory.CreateDbContextAsync())
        {
            await db.GetService<IMigrator>().MigrateAsync("AddAlarmEndUnknown");
            await db.Database.ExecuteSqlRawAsync("""
                INSERT INTO alarms (device_id, type, started_at, ended_at, end_unknown, peak_value, threshold)
                VALUES ('esp32-01', 'offline', 1000, 2000, 0, NULL, NULL),
                       ('esp32-01', 'vibration', 3000, 4000, 1, 0.31, 0.12),
                       ('esp32-01', 'offline', 5000, NULL, 0, NULL, NULL),
                       ('esp32-01', 'temperature', 6000, NULL, 0, 51.5, 50.0);
                """);
        }

        var initializer = new DatabaseInitializer(_contextFactory, NullLogger<DatabaseInitializer>.Instance);
        await initializer.StartAsync(CancellationToken.None);

        await using (IotDbContext db = await _contextFactory.CreateDbContextAsync())
        {
            List<Alarm> alarms = await db.Alarms.AsNoTracking().OrderBy(a => a.Id).ToListAsync();
            Assert.Equal([2L, 4L], alarms.Select(a => a.Id));
            Assert.Equal(["vibration", "temperature"], alarms.Select(a => a.Type));
            Assert.Equal([4000L, null], alarms.Select(a => a.EndedAt));
            Assert.Equal([true, false], alarms.Select(a => a.EndUnknown));
            Assert.Equal([0.31, 51.5], alarms.Select(a => a.PeakValue));
        }
    }

    public void Dispose()
    {
        _services.Dispose();

        // Bağlantı havuzu dosyayı açık tutar; silmeden önce havuz boşaltılır.
        SqliteConnection.ClearAllPools();
        foreach (string file in new[] { _databasePath, _databasePath + "-wal", _databasePath + "-shm" })
        {
            try
            {
                File.Delete(file);
            }
            catch (IOException)
            {
                // Geçici klasördeki dosya silinemezse testin sonucu etkilenmez.
            }
        }
    }
}
