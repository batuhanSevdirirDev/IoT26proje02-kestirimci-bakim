using Microsoft.Data.Sqlite;
using Microsoft.EntityFrameworkCore;

namespace Iot26.Server.Data;

/// <summary>EF Core'un SaveChanges sırasında fırlattığı hatanın SQLite'taki sebebini ayırt eder.</summary>
public static class SqliteErrors
{
    // SQLite'ın ayrıntılı hata kodları (https://www.sqlite.org/rescode.html).
    private const int ConstraintPrimaryKey = 1555; // SQLITE_CONSTRAINT_PRIMARYKEY: aynı birincil anahtarla ikinci satır
    private const int ConstraintUnique = 2067;     // SQLITE_CONSTRAINT_UNIQUE: benzersiz indeks ihlali

    /// <summary>
    /// Ekleme, birincil anahtar ya da benzersiz bir indeks yüzünden reddedildiyse true döner.
    /// Bu durumda eklenmek istenen satırın bir eşi veritabanında zaten vardır.
    /// </summary>
    public static bool IsDuplicateRow(DbUpdateException exception)
        => exception.InnerException is SqliteException sqliteException
           && sqliteException.SqliteExtendedErrorCode is ConstraintPrimaryKey or ConstraintUnique;
}
