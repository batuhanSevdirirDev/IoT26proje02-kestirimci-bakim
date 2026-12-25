using System.Data.Common;
using Microsoft.Data.Sqlite;
using Microsoft.EntityFrameworkCore;
using Microsoft.EntityFrameworkCore.Diagnostics;

namespace Iot26.Server.Data;

/// <summary>
/// Veritabanı bağlantısının ayarları. Uygulama (Program.cs), testler ve migration üreten araç
/// (IotDbContextDesignTimeFactory) aynı ayarları buradan alır.
/// </summary>
public static class IotDatabase
{
    private static readonly SqliteBusyTimeoutInterceptor BusyTimeoutInterceptor = new();

    /// <summary>
    /// Ayardaki yolu tam yola çevirir ve dosyanın klasörünü oluşturur.
    /// Göreli bir yol verilirse uygulamanın içerik klasörüne göre çözülür. Klasör yoksa SQLite dosyayı oluşturamaz.
    /// </summary>
    public static string ResolvePath(string dbPath, string contentRootPath)
    {
        string fullPath = Path.IsPathRooted(dbPath) ? dbPath : Path.Combine(contentRootPath, dbPath);

        string? directory = Path.GetDirectoryName(fullPath);
        if (!string.IsNullOrEmpty(directory))
        {
            Directory.CreateDirectory(directory);
        }

        return fullPath;
    }

    /// <summary>Bağlantı metni: Data Source=&lt;yol&gt;;Cache=Shared</summary>
    public static string BuildConnectionString(string fullPath) => new SqliteConnectionStringBuilder
    {
        DataSource = fullPath,
        Cache = SqliteCacheMode.Shared,
    }.ToString();

    /// <summary>EF Core'a SQLite kullanacağını ve her bağlantıda busy_timeout ayarlanacağını bildirir.</summary>
    public static void Configure(DbContextOptionsBuilder options, string connectionString)
    {
        options.UseSqlite(connectionString);
        options.AddInterceptors(BusyTimeoutInterceptor);

        // EF Core, reddedilen bir eklemeyi istisnayı fırlatmadan önce kendisi "hata" düzeyinde loglar.
        // Bu projede bazı eklemelerin reddedilmesi normal akıştır: alarm zaten açıksa benzersiz indeks yeni alarmı reddeder
        // ve kod bunu yakalayıp tepe değeri günceller. Bu iki olay "Debug" düzeyine indirilir, böylece loglarda yanlış hata görünmez.
        // Yakalanmayan gerçek bir veritabanı hatası yine kaybolmaz: istisna çağıran koda ulaşır ve orada loglanır.
        options.ConfigureWarnings(warnings => warnings.Log(
            (CoreEventId.SaveChangesFailed, LogLevel.Debug),
            (RelationalEventId.CommandError, LogLevel.Debug)));
    }

    /// <summary>
    /// EF Core her bağlantıyı açtıktan sonra bu sınıfı çağırır.
    /// busy_timeout her bağlantı için ayrı tutulan bir SQLite ayarıdır, bu yüzden her açılışta yeniden yapılır.
    /// Başka bir bağlantı o anda yazıyorsa bu bağlantı hata vermek yerine 5 saniyeye kadar bekler.
    /// </summary>
    private sealed class SqliteBusyTimeoutInterceptor : DbConnectionInterceptor
    {
        private const string BusyTimeoutSql = "PRAGMA busy_timeout=5000;";

        public override void ConnectionOpened(DbConnection connection, ConnectionEndEventData eventData)
        {
            using DbCommand command = connection.CreateCommand();
            command.CommandText = BusyTimeoutSql;
            command.ExecuteNonQuery();
        }

        public override async Task ConnectionOpenedAsync(
            DbConnection connection, ConnectionEndEventData eventData, CancellationToken cancellationToken = default)
        {
            await using DbCommand command = connection.CreateCommand();
            command.CommandText = BusyTimeoutSql;
            await command.ExecuteNonQueryAsync(cancellationToken);
        }
    }
}
