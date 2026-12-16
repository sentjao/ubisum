using Npgsql;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// The replica's reads and writes of <c>kernel.kernel_generations</c>, on the lease's own session (Kernel spec 4.11,
/// "The generation", items 3–4; the lease, item 3). An interface, so that the candidate loop is unit-tested against a
/// mock (1.7). The registration and the writes of <c>Activating</c> and <c>Active</c> come with the activation (row 1.7).
/// </summary>
public interface IGenerationHistory
{
    /// <summary>The current generation: the newest row Activating or Active; null when there is none.</summary>
    Task<CurrentGeneration?> ReadCurrentAsync(CancellationToken cancellationToken);
}

/// <summary>
/// <see cref="IGenerationHistory"/> on the lease's session: every statement through its one door
/// (<see cref="LeaseSession.CallAsync{T}"/>), so that a failed one ends the session like any other failed call on it.
/// </summary>
public sealed class GenerationHistory(LeaseSession lease) : IGenerationHistory
{
    public Task<CurrentGeneration?> ReadCurrentAsync(CancellationToken cancellationToken) =>
        lease.CallAsync(
            async (connection, token) =>
            {
                await using var command = new NpgsqlCommand(
                    """
                    SELECT stamp, state
                      FROM kernel.kernel_generations
                     WHERE state IN ('Activating', 'Active')
                     ORDER BY stamp DESC
                     LIMIT 1
                    """,
                    connection);
                await using var reader = await command.ExecuteReaderAsync(token);
                if (!await reader.ReadAsync(token))
                {
                    return null;
                }

                var stamp = GenerationStamp.Parse(reader.GetString(reader.GetOrdinal("stamp")));
                var state = Enum.Parse<GenerationState>(reader.GetString(reader.GetOrdinal("state")));
                return new CurrentGeneration(stamp, state);
            },
            cancellationToken);
}
