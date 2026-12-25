using Microsoft.EntityFrameworkCore;

namespace Iot26.Server.Data;

/// <summary>
/// Uygulama açılırken veritabanı şemasını migration'larla kurar ya da günceller.
/// Diğer arka plan servislerinden önce kaydedilir. .NET arka plan servislerini kayıt sırasıyla
/// ve bir öncekinin StartAsync işlemi bitince başlattığı için, tablolar hazır olmadan hiçbir servis veritabanına yazmaz.
/// </summary>
public sealed class DatabaseInitializer(IDbContextFactory<IotDbContext> contextFactory, ILogger<DatabaseInitializer> logger)
    : IHostedService
{
    public async Task StartAsync(CancellationToken cancellationToken)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        // Migrations klasöründeki, bu veritabanına henüz uygulanmamış bütün migration'ları sırayla uygular.
        // Boş bir dosyada bütün tabloları oluşturur; güncel bir veritabanında hiçbir şey yapmaz.
        await db.Database.MigrateAsync(cancellationToken);

        // WAL kipinde bir bağlantı yazarken diğerleri okumaya devam edebilir.
        // Bu ayar veritabanı dosyasına kaydedilir; her bağlantıda tekrar yapmak gerekmez.
        await db.Database.ExecuteSqlRawAsync("PRAGMA journal_mode=WAL;", cancellationToken);

        logger.LogInformation("Veritabanı hazır: {DatabasePath}", db.Database.GetDbConnection().DataSource);
    }

    public Task StopAsync(CancellationToken cancellationToken) => Task.CompletedTask;
}
