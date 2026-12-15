using System.Security.Cryptography;
using System.Text;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>The generation history's SQL as text (Kernel spec 4.11, "The generation", item 3).</summary>
public sealed class GenerationHistorySqlTests
{
    /// <summary>
    /// The table's definition is frozen like the wire (1.4): one definition for every release, additive changes only.
    /// A change here is deliberate: an addition appended at the file's end updates the hash; anything else is refused.
    /// </summary>
    [Fact]
    public void The_SQL_is_frozen()
    {
        var hash = Convert.ToHexStringLower(SHA256.HashData(Encoding.UTF8.GetBytes(GenerationHistorySchema.Sql)));

        Assert.True(
            hash == "0b8e01a30a480235702f7440e6725122b588738e5db41828dc64c3bec32a0921",
            $"kernel_generations.sql changed (SHA-256 {hash}). It is frozen like the wire (Kernel spec 4.11, \"The " +
            "generation\", item 3): the CREATE TABLE is never edited; an addition is an ALTER TABLE ... ADD COLUMN IF NOT " +
            "EXISTS or a CREATE INDEX IF NOT EXISTS appended at the end of the file, and then this hash is updated in the same PR.");
    }

    [Fact]
    public void The_SQL_is_read_with_LF_only() =>
        Assert.DoesNotContain('\r', GenerationHistorySchema.Sql);
}
