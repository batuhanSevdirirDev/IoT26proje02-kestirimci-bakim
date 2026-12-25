using Microsoft.EntityFrameworkCore;
using Microsoft.EntityFrameworkCore.Design;

namespace Iot26.Server.Data;

/// <summary>
/// Yalnızca "dotnet ef migrations add" komutu kullanır. Araç bu sınıf olmasaydı IotDbContext nesnesini oluşturmak için
/// Program.cs'i çalıştırırdı; o da MQTT şifresi gibi ayarları isterdi. Migration üretmek için veritabanına bağlanılmaz,
/// bu yüzden buradaki dosya adı yalnızca biçim içindir.
/// </summary>
public sealed class IotDbContextDesignTimeFactory : IDesignTimeDbContextFactory<IotDbContext>
{
    public IotDbContext CreateDbContext(string[] args)
    {
        var options = new DbContextOptionsBuilder<IotDbContext>();
        IotDatabase.Configure(options, IotDatabase.BuildConnectionString("design-time.db"));
        return new IotDbContext(options.Options);
    }
}
