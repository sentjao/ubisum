using Npgsql;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>A process's lease session: its connection, under the runtime role, with the process's identity.</summary>
internal sealed class LeaseProcess(NpgsqlConnection connection, ProcessIdentity identity, ListLogger log) : IAsyncDisposable
{
    public ProcessIdentity Identity => identity;

    public ListLogger Log => log;

    public LeaseSession Lease { get; } = new(connection, identity, log);

    public static async Task<LeaseProcess> OpenAsync(TestCapability capability, string replica)
    {
        var identity = ProcessIdentity.Of("cap", (uint)Random.Shared.Next(), replica);
        return new LeaseProcess(await capability.OpenAsProcessAsync(identity.Value), identity, new ListLogger());
    }

    public async ValueTask DisposeAsync()
    {
        await Lease.EndAsync();
        await connection.DisposeAsync();
    }
}
