using System.Net;
using Ubisum.Kernel.Testing;

namespace Ubisum.Core.Host.Tests;

/// <summary>The Core starts from its own <c>Program.cs</c> (plan row 1.23c).</summary>
public sealed class CoreStartTests(PostgreSqlServer server)
{
    /// <summary>
    /// Ready means that the whole start is done (Kernel spec 10.4): the generation registered in the capability's
    /// database, the migration, the silo.
    /// </summary>
    [Fact]
    public async Task The_core_starts_is_ready_and_answers_an_unknown_internal_route_by_503()
    {
        await server.CreateCapabilityAsync("device-connectivity");
        await using var core = new CoreHost(server);
        using var caller = core.CreateClient();

        using var ready = await caller.GetAsync("/ready", TestContext.Current.CancellationToken);
        using var alive = await caller.GetAsync("/alive", TestContext.Current.CancellationToken);
        using var unknown = await caller.PostAsync("/internal/unknown", null, TestContext.Current.CancellationToken);

        Assert.Equal(HttpStatusCode.OK, ready.StatusCode);
        Assert.Equal(HttpStatusCode.OK, alive.StatusCode);
        Assert.Equal(HttpStatusCode.ServiceUnavailable, unknown.StatusCode);
    }
}
