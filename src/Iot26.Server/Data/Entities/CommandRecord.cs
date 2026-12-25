namespace Iot26.Server.Data.Entities;

/// <summary>commands tablosunun EF Core karşılığı.</summary>
public sealed class CommandRecord
{
    /// <summary>"c-" ve 8 onaltılık karakter. Sunucu üretir.</summary>
    public string Id { get; set; } = "";

    public string DeviceId { get; set; } = "";
    public long Ts { get; set; }
    public string Cmd { get; set; } = "";
    public string? ParamsJson { get; set; }
}
