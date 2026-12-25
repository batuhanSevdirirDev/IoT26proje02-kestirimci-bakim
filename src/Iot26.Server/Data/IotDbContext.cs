using Iot26.Server.Data.Entities;
using Microsoft.EntityFrameworkCore;

namespace Iot26.Server.Data;

/// <summary>
/// Veritabanının EF Core tanımı: dört tablo, sütun adları ve indeksler.
///
/// Tablo ve sütun adları şartnamedeki şemayla birebir aynı tutulur (snake_case). Bu yüzden her ad burada
/// HasColumnName ile açıkça yazıldı; ad dönüştüren bir ek paket kullanılmadı.
///
/// DbContext aynı anda iki iş tarafından kullanılamaz. Uygulamadaki veritabanı sınıfları tek nesne olarak çalıştığı ve
/// aynı anda birden fazla yerden çağrıldığı için bu sınıf doğrudan değil, IDbContextFactory üzerinden kullanılır:
/// her işlem kendi IotDbContext nesnesini oluşturur ve iş bitince atar.
/// </summary>
public sealed class IotDbContext(DbContextOptions<IotDbContext> options) : DbContext(options)
{
    /// <summary>Aynı cihaz ve aynı tür için aynı anda tek açık alarm bulunmasını veritabanı düzeyinde sağlayan indeksin adı.</summary>
    public const string OpenAlarmUniqueIndexName = "ux_alarm_open";

    public DbSet<Device> Devices => Set<Device>();
    public DbSet<TelemetryRecord> Telemetry => Set<TelemetryRecord>();
    public DbSet<Alarm> Alarms => Set<Alarm>();
    public DbSet<CommandRecord> Commands => Set<CommandRecord>();

    protected override void OnModelCreating(ModelBuilder modelBuilder)
    {
        modelBuilder.Entity<Device>(device =>
        {
            device.ToTable("devices");
            device.HasKey(d => d.Id);

            // Kimliği cihaz kendisi verir; veritabanı üretmez.
            device.Property(d => d.Id).HasColumnName("id").ValueGeneratedNever();
            device.Property(d => d.FirstSeen).HasColumnName("first_seen");
            device.Property(d => d.LastSeen).HasColumnName("last_seen");
            device.Property(d => d.Status).HasColumnName("status").HasDefaultValue(DeviceStatuses.Unknown);
            device.Property(d => d.CalibJson).HasColumnName("calib_json");
        });

        modelBuilder.Entity<TelemetryRecord>(telemetry =>
        {
            telemetry.ToTable("telemetry");
            telemetry.HasKey(t => t.Id);

            telemetry.Property(t => t.Id).HasColumnName("id");
            telemetry.Property(t => t.DeviceId).HasColumnName("device_id");
            telemetry.Property(t => t.Ts).HasColumnName("ts");
            telemetry.Property(t => t.Seq).HasColumnName("seq");
            telemetry.Property(t => t.VibRmsG).HasColumnName("vib_rms_g");
            telemetry.Property(t => t.CurrentMa).HasColumnName("current_ma");
            telemetry.Property(t => t.TempC).HasColumnName("temp_c");
            telemetry.Property(t => t.Pwm).HasColumnName("pwm");
            telemetry.Property(t => t.State).HasColumnName("state");

            // Grafik sorguları bir cihazın belirli bir zaman aralığını okur.
            telemetry.HasIndex(t => new { t.DeviceId, t.Ts }).HasDatabaseName("ix_tel_dev_ts");
        });

        modelBuilder.Entity<Alarm>(alarm =>
        {
            alarm.ToTable("alarms");
            alarm.HasKey(a => a.Id);

            alarm.Property(a => a.Id).HasColumnName("id");
            alarm.Property(a => a.DeviceId).HasColumnName("device_id");
            alarm.Property(a => a.Type).HasColumnName("type");
            alarm.Property(a => a.StartedAt).HasColumnName("started_at");
            alarm.Property(a => a.EndedAt).HasColumnName("ended_at");
            alarm.Property(a => a.EndUnknown).HasColumnName("end_unknown");
            alarm.Property(a => a.PeakValue).HasColumnName("peak_value");
            alarm.Property(a => a.Threshold).HasColumnName("threshold");

            alarm.HasIndex(a => new { a.DeviceId, a.StartedAt }).HasDatabaseName("ix_alarm_dev");

            // Kural: aynı cihaz ve aynı tür için aynı anda yalnızca bir açık alarm bulunur.
            // Bu indeks yalnızca ended_at boş olan satırları kapsar (SQLite'ta "kısmi indeks"). Kapanmış alarmlar
            // indekse girmez; bu yüzden aynı türde istendiği kadar kapanmış alarm olabilir ama ikinci bir açık alarm
            // eklenmek istenirse SQLite eklemeyi reddeder.
            alarm.HasIndex(a => new { a.DeviceId, a.Type })
                .IsUnique()
                .HasFilter("ended_at IS NULL")
                .HasDatabaseName(OpenAlarmUniqueIndexName);
        });

        modelBuilder.Entity<CommandRecord>(command =>
        {
            command.ToTable("commands");
            command.HasKey(c => c.Id);

            command.Property(c => c.Id).HasColumnName("id").ValueGeneratedNever();
            command.Property(c => c.DeviceId).HasColumnName("device_id");
            command.Property(c => c.Ts).HasColumnName("ts");
            command.Property(c => c.Cmd).HasColumnName("cmd");
            command.Property(c => c.ParamsJson).HasColumnName("params_json");
        });
    }
}
