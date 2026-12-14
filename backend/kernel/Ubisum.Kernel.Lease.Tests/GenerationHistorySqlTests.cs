using System.Security.Cryptography;
using System.Text;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>The generation history's SQL as text (Kernel spec 4.11, "The generation", item 3).</summary>
public sealed class GenerationHistorySqlTests
{
    /// <summary>
    /// The table's definition is frozen like the wire (1.4): one definition for every release, additive changes only.
    /// A change here is deliberate: an additive one updates the hash; anything else is refused.
    /// </summary>
    [Fact]
    public void The_SQL_is_frozen()
    {
        var hash = Convert.ToHexStringLower(SHA256.HashData(Encoding.UTF8.GetBytes(GenerationHistorySchema.Sql)));

        Assert.True(
            hash == "904afd66e5bc983b0b7b6da4eb3f5157a84d1df46f78229c7499f5fbf84b4f12",
            $"kernel_generations.sql changed (SHA-256 {hash}). It is frozen like the wire (Kernel spec 4.11, \"The " +
            "generation\", item 3): only an additive change is allowed - a new nullable column, a new index - and then " +
            "this hash is updated in the same PR.");
    }

    [Fact]
    public void The_SQL_is_read_with_LF_only() =>
        Assert.DoesNotContain('\r', GenerationHistorySchema.Sql);
}
