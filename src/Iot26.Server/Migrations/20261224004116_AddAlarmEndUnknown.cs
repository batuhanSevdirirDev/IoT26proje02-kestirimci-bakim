using Microsoft.EntityFrameworkCore.Migrations;

#nullable disable

namespace Iot26.Server.Migrations
{
    /// <summary>
    /// alarms tablosuna end_unknown sütununu ekler. 1 değeri, cihazın alarmın bittiğini bildirmediğini ve gerçek bitiş
    /// zamanının bilinmediğini gösterir. Var olan alarmlarda değer 0 olur.
    /// </summary>
    public partial class AddAlarmEndUnknown : Migration
    {
        /// <inheritdoc />
        protected override void Up(MigrationBuilder migrationBuilder)
        {
            migrationBuilder.AddColumn<bool>(
                name: "end_unknown",
                table: "alarms",
                type: "INTEGER",
                nullable: false,
                defaultValue: false);
        }

        /// <inheritdoc />
        protected override void Down(MigrationBuilder migrationBuilder)
        {
            migrationBuilder.DropColumn(
                name: "end_unknown",
                table: "alarms");
        }
    }
}
