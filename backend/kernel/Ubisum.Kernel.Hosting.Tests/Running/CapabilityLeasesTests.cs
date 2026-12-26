using Azure.Core;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Diagnostics.HealthChecks;
using Microsoft.Extensions.Logging;
using Moq;
using Ubisum.Kernel.Lease;
using Ubisum.Kernel.Storage;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>
/// The host's leases in a real Generic Host on PostgreSQL 18 (Kernel spec 4.11, the lease; 11.1 item 1; plan row
/// 1.12a): the start step, the order the host gives it, the refusals, the one token, the handover between hosts; the
/// capability's gate along the way (plan row 1.13), and the host's readiness (10.4; plan row 1.15). The exit codes are <see cref="CapabilityLeasesExitTests"/>.
/// </summary>
public sealed class CapabilityLeasesTests(PostgreSqlServer server)
{
    [Fact]
    public async Task One_host_registers_its_generation_leads_activates_and_opens_its_gate()
    {
        var database = await server.CreateCapabilityAsync("one-host");
        TestHost? running = null;
        bool? openDuringTheSteps = null;
        await using var host = TestHost.Of<OneHost>(server, Stamps.Own, before: FirstThenSteps<OneHost>.With(_ => { }, LookAtTheGate));
        running = host;

        await host.StartAsync();
        await host.GateOf<IOneHostStore>().WaitAsync(TestContext.Current.CancellationToken).Bounded();

        Assert.False(openDuringTheSteps);
        Assert.True(host.GateOf<IOneHostStore>().IsOpen);
        Assert.Equal("Active", await database.StateOfAsync(Stamps.Own));
        Assert.Equal(["ShareLock"], await database.AdvisoryLocksAsync());
        Assert.Equal(
            [4302, 4320, 4141, 4180, 4331, 4181],   // step 0 (1.12c) between Activating and Active
            host.Log.Lines.Where(line => line.EventId is >= 4100 and < 4400 && line.Level == LogLevel.Information)
                .Select(line => line.EventId));

        Task LookAtTheGate()
        {
            openDuringTheSteps = running!.GateOf<IOneHostStore>().IsOpen;
            return Task.CompletedTask;
        }
    }

    [Fact]
    public async Task A_stale_replicas_gate_never_opens_and_its_stop_refuses_the_waiting_reader()
    {
        var database = await server.CreateCapabilityAsync("stale-replica");
        await using var host = TestHost.Of<StaleReplica>(
            server,
            Stamps.Own,
            before: builder => builder.Services.AddHostedService(_ => new OnStart(() => database.RecordAsync(Stamps.Newer, "Active"))));

        await host.StartAsync();
        var reader = host.GateOf<IStaleReplicaStore>().WaitAsync(TestContext.Current.CancellationToken);
        await host.Log.WaitForAsync(line => line.EventId == 4144);

        Assert.False(host.GateOf<IStaleReplicaStore>().IsOpen);
        Assert.False(reader.IsCompleted);
        await host.StopAsync();
        await Assert.ThrowsAsync<CapabilityNotAdmittedException>(() => reader.Bounded());
    }

    [Fact]
    public async Task The_start_step_precedes_every_services_start_whatever_the_order_of_registration()
    {
        var database = await server.CreateCapabilityAsync("start-order");
        var probe = new StartProbe(database, Stamps.Own);
        await using var host = TestHost.Of<StartOrder>(
            server,
            Stamps.Own,
            before: builder => builder.Services.AddHostedService(_ => probe));

        await host.StartAsync();

        Assert.True(probe.Started);
        Assert.Equal("Registered", probe.StateAtStart);
    }

    [Fact]
    public async Task A_foreign_revision_fails_the_start_having_registered_nothing()
    {
        var database = await server.CreateCapabilityAsync("foreign-revision");
        var probe = new StartProbe(database, Stamps.Own);
        await using var host = TestHost.Of<ForeignRevision>(
            server,
            Stamps.Own,
            before: builder => builder.Services.AddHostedService(_ => probe),
            settings: (GenerationSettings.PlatformRevision, "core--abc1234"));

        var refused = await Assert.ThrowsAsync<StartRefusedException>(host.StartAsync);

        Assert.StartsWith("this revision is core--abc1234, not core--g20261216t0700000000000z", refused.Message, StringComparison.Ordinal);
        Assert.False(probe.Started);
        Assert.Empty(await database.StampsAsync());
        Assert.Contains(host.Log.Lines, line => line is { EventId: 4300, Level: LogLevel.Critical });
    }

    [Fact]
    public async Task An_older_stamp_fails_the_start_and_leaves_nothing_open()
    {
        var database = await server.CreateCapabilityAsync("older-stamp");
        await database.RecordAsync(Stamps.Newer, "Active");
        var probe = new StartProbe(database, Stamps.Own);
        await using var host = TestHost.Of<OlderStamp>(
            server,
            Stamps.Own,
            before: builder => builder.Services.AddHostedService(_ => probe));

        var refused = await Assert.ThrowsAsync<StartRefusedException>(host.StartAsync);

        Assert.Equal($"the stamp {Stamps.Own} is older than the current generation {Stamps.Newer}", refused.Message);
        Assert.False(probe.Started);
        Assert.Contains(host.Log.Lines, line => line is { EventId: 4301, Level: LogLevel.Critical });
        Assert.Equal(HealthStatus.Unhealthy, await host.ReadinessAsync());   // a failed start step: never ready
        await database.WaitUntilNoSessionAsync();
    }

    [Fact]
    public async Task In_the_EntraToken_mode_the_lease_asks_the_credential_once_at_start()
    {
        await server.CreateCapabilityAsync("entra-lease");
        var credential = new Mock<TokenCredential>(MockBehavior.Strict);
        credential
            .Setup(c => c.GetTokenAsync(
                It.Is<TokenRequestContext>(request => request.Scopes.SequenceEqual(new[] { DataSourcePlan.EntraTokenScope })),
                It.IsAny<CancellationToken>()))
            .ReturnsAsync(new AccessToken(PostgreSqlServer.Password, DateTimeOffset.UtcNow.AddHours(1)));
        var credentials = new Mock<IDatabaseCredentials>(MockBehavior.Strict);
        credentials.Setup(c => c.For("client-entra")).Returns(credential.Object);
        credentials.Setup(c => c.For("client-entra-ddl")).Returns(Credentials.Giving(PostgreSqlServer.Password).Object);
        await using var host = TestHost.Of<EntraLease>(
            server,
            Stamps.Own,
            before: builder => builder.Services.AddSingleton(credentials.Object),
            settings:
            [
                (TestHost.DatabaseKey("entra-lease", "Authentication"), null),
                (TestHost.DatabaseKey("entra-lease", "Password"), null),
                (TestHost.DatabaseKey("entra-lease", "ClientId"), "client-entra"),
                (TestHost.DatabaseKey("entra-lease", "Ddl:Password"), null),
                (TestHost.DatabaseKey("entra-lease", "Ddl:ClientId"), "client-entra-ddl"),
            ]);

        await host.StartAsync();
        await host.Log.WaitUntilAdmittedAsync();

        credential.Verify(c => c.GetTokenAsync(It.IsAny<TokenRequestContext>(), It.IsAny<CancellationToken>()), Times.Once);
        credential.VerifyNoOtherCalls();
    }

    [Fact]
    public async Task Two_hosts_of_a_generation_are_admitted_and_a_newer_one_takes_over_after_they_stop()
    {
        var database = await server.CreateCapabilityAsync("handover");
        await using var a = TestHost.Of<Handover>(server, Stamps.Own);
        await using var b = TestHost.Of<Handover>(server, Stamps.Own);
        await using var newer = TestHost.Of<Handover>(server, Stamps.Newer);

        await a.StartAsync();
        await a.Log.WaitUntilAdmittedAsync();
        await b.StartAsync();
        await b.Log.WaitUntilAdmittedAsync();
        Assert.Equal(["ShareLock", "ShareLock"], await database.AdvisoryLocksAsync());

        await newer.StartAsync();
        await newer.Log.WaitForAsync(line => line.EventId == 4145);   // waiting: the older generation holds
        var reader = newer.GateOf<IHandoverStore>().WaitAsync(TestContext.Current.CancellationToken);
        Assert.False(newer.Log.IsAdmitted);
        Assert.False(newer.GateOf<IHandoverStore>().IsOpen);
        Assert.False(reader.IsCompleted);
        Assert.Equal(HealthStatus.Healthy, await newer.ReadinessAsync());   // a standby: ready without the lease
        Assert.Equal("Registered", await database.StateOfAsync(Stamps.Newer));

        await a.StopAsync();
        await b.StopAsync();
        await reader.Bounded();

        Assert.True(newer.GateOf<IHandoverStore>().IsOpen);
        Assert.False(a.GateOf<IHandoverStore>().IsOpen);
        Assert.Equal("Superseded", await database.StateOfAsync(Stamps.Own));
        Assert.Equal("Active", await database.StateOfAsync(Stamps.Newer));
        Assert.Contains(newer.Log.Lines, line => line.EventId == 4141 && line.Text.Contains("LeadTheTakeover", StringComparison.Ordinal));
    }
}
