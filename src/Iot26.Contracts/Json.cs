using System.Text.Json;
using System.Text.Json.Serialization;

namespace Iot26.Contracts;

/// <summary>MQTT mesajlarının JSON'a çevrilmesinde ve JSON'dan okunmasında kullanılan ortak ayarlar.</summary>
public static class Json
{
    public static readonly JsonSerializerOptions Options = CreateOptions();

    private static JsonSerializerOptions CreateOptions()
    {
        var options = new JsonSerializerOptions
        {
            // C# tarafındaki VibRmsG özelliği JSON'da "vib_rms_g" olarak yazılır ve okunur.
            PropertyNamingPolicy = JsonNamingPolicy.SnakeCaseLower,

            // Değeri olmayan alanlar JSON'a hiç yazılmaz. Örnek: parametresiz komutta "params" alanı çıkmaz.
            DefaultIgnoreCondition = JsonIgnoreCondition.WhenWritingNull,

            // Tırnak içindeki sayılar ("31.6") kabul edilmez. Yanlış tipteki alan mesajın reddedilmesine yol açar.
            NumberHandling = JsonNumberHandling.Strict,
        };

        // Ayarlar bundan sonra değiştirilemez. Programın bir yerinde yanlışlıkla değiştirilmesi böylece engellenir.
        options.MakeReadOnly(populateMissingResolver: true);
        return options;
    }
}
