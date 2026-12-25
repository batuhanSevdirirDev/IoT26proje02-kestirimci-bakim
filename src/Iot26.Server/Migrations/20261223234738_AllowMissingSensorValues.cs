using Microsoft.EntityFrameworkCore.Migrations;

#nullable disable

namespace Iot26.Server.Migrations
{
    /// <summary>
    /// telemetry tablosundaki üç ölçüm sütunu boş değer kabul eder. Boş değer, sensörün o anda arızalı olduğunu gösterir.
    /// SQLite var olan bir sütunun bu özelliğini değiştiremez. EF Core bu yüzden tabloyu yeni tanımla baştan kurar,
    /// bütün satırları ona kopyalar ve eski tabloyu siler.
    /// </summary>
    public partial class AllowMissingSensorValues : Migration
    {
        /// <inheritdoc />
        protected override void Up(MigrationBuilder migrationBuilder)
        {
            migrationBuilder.AlterColumn<double>(
                name: "vib_rms_g",
                table: "telemetry",
                type: "REAL",
                nullable: true,
                oldClrType: typeof(double),
                oldType: "REAL");

            migrationBuilder.AlterColumn<double>(
                name: "temp_c",
                table: "telemetry",
                type: "REAL",
                nullable: true,
                oldClrType: typeof(double),
                oldType: "REAL");

            migrationBuilder.AlterColumn<double>(
                name: "current_ma",
                table: "telemetry",
                type: "REAL",
                nullable: true,
                oldClrType: typeof(double),
                oldType: "REAL");
        }

        /// <inheritdoc />
        protected override void Down(MigrationBuilder migrationBuilder)
        {
            migrationBuilder.AlterColumn<double>(
                name: "vib_rms_g",
                table: "telemetry",
                type: "REAL",
                nullable: false,
                defaultValue: 0.0,
                oldClrType: typeof(double),
                oldType: "REAL",
                oldNullable: true);

            migrationBuilder.AlterColumn<double>(
                name: "temp_c",
                table: "telemetry",
                type: "REAL",
                nullable: false,
                defaultValue: 0.0,
                oldClrType: typeof(double),
                oldType: "REAL",
                oldNullable: true);

            migrationBuilder.AlterColumn<double>(
                name: "current_ma",
                table: "telemetry",
                type: "REAL",
                nullable: false,
                defaultValue: 0.0,
                oldClrType: typeof(double),
                oldType: "REAL",
                oldNullable: true);
        }
    }
}
