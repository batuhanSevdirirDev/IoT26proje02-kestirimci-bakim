using Iot26.Server.Data.Entities;
using Microsoft.EntityFrameworkCore;

namespace Iot26.Server.Data;

/// <summary>commands tablosundaki bir satır: panelden cihaza gönderilen bir komutun kaydı.</summary>
public sealed record CommandRow
{
    public string Id { get; init; } = "";
    public string DeviceId { get; init; } = "";
    public long Ts { get; init; }
    public string Cmd { get; init; } = "";
    public string? ParamsJson { get; init; }
}

/// <summary>commands tablosuna erişim.</summary>
public sealed class CommandRepository(IDbContextFactory<IotDbContext> contextFactory)
{
    public async Task InsertAsync(CommandRow row, CancellationToken cancellationToken)
    {
        await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);

        db.Commands.Add(new CommandRecord
        {
            Id = row.Id,
            DeviceId = row.DeviceId,
            Ts = row.Ts,
            Cmd = row.Cmd,
            ParamsJson = row.ParamsJson,
        });
        await db.SaveChangesAsync(cancellationToken);
    }
}
