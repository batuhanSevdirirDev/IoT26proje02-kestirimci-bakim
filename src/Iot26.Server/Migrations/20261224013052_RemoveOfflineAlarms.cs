using Microsoft.EntityFrameworkCore.Migrations;

#nullable disable

namespace Iot26.Server.Migrations
{
    /// <summary>
    /// "offline" türündeki alarmları siler. Cihazın çevrimdışı olması artık alarm olarak kaydedilmez; bu türü kapatacak kod da
    /// kalmadığı için eski satırlar sonsuza kadar açık görünürdü. Tablonun yapısı değişmez.
    /// </summary>
    public partial class RemoveOfflineAlarms : Migration
    {
        /// <inheritdoc />
        protected override void Up(MigrationBuilder migrationBuilder)
        {
            migrationBuilder.Sql("DELETE FROM alarms WHERE type = 'offline';");
        }

        /// <inheritdoc />
        protected override void Down(MigrationBuilder migrationBuilder)
        {
            // Silinen satırlar geri getirilemez.
        }
    }
}
