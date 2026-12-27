using Azure.Core;
using Marten;
using Microsoft.Extensions.DependencyInjection;
using Moq;
using Npgsql;
using Ubisum.Kernel.Testing;
using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>A capability's store under its marker, on PostgreSQL 18 (Kernel spec 5.6, item 1; 5.7).</summary>
public sealed class StorageServiceCollectionExtensionsTests(PostgreSqlServer server)
{
    [Fact]
    public async Task Each_capability_stores_in_its_own_database()
    {
        await server.CreateCapabilityAsync<IFirstStore>(DeclareNotes);
        await server.CreateCapabilityAsync<ISecondStore>(DeclareNotes);
        await using var provider = new ServiceCollection()
            .AddCapabilityStore<IFirstStore>(server.Section())
            .AddCapabilityStore<ISecondStore>(server.Section())
            .BuildServiceProvider();
        var note = new Note(Guid.NewGuid(), "only in the first");

        await using (var session = provider.GetRequiredService<IFirstStore>().LightweightSession())
        {
            session.Store(note);
            await session.SaveChangesAsync(TestContext.Current.CancellationToken);
        }

        Assert.Equal(note, await LoadAsync(provider.GetRequiredService<IFirstStore>(), note.Id));
        Assert.Null(await LoadAsync(provider.GetRequiredService<ISecondStore>(), note.Id));
    }

    [Fact]
    public async Task The_store_creates_no_schema_objects()
    {
        await server.CreateCapabilityAsync("empty-one");
        await using var provider = new ServiceCollection()
            .AddCapabilityStore<IEmptyStore>(server.Section())
            .BuildServiceProvider();
        await using var session = provider.GetRequiredService<IEmptyStore>().LightweightSession();
        session.Store(new Note(Guid.NewGuid(), "no table"));

        var refused = await Assert.ThrowsAnyAsync<Exception>(
            () => session.SaveChangesAsync(TestContext.Current.CancellationToken));

        Assert.Equal("42P01", FindPostgresException(refused)?.SqlState);   // undefined_table: Marten created nothing
    }

    /// <summary>
    /// The runner reads the stream of every input and confirms its version, whether the capability has events or not
    /// (Kernel spec 4.3). Marten alone makes no event tables for a store without an event type.
    /// </summary>
    [Fact]
    public async Task A_capability_without_events_has_the_event_tables_too()
    {
        await server.CreateCapabilityAsync<IEventlessStore>(_ => { });
        await using var provider = new ServiceCollection()
            .AddLogging()
            .AddCapabilityStore<IEventlessStore>(server.Section())
            .BuildServiceProvider();
        var id = Ids.DeviceBatch(Guid.NewGuid(), 1);
        var input = new Message<Note>(
            id,
            id,
            id,
            DateTimeOffset.UnixEpoch,
            new Actor.Device(Guid.NewGuid()),
            new Note(id.Value, "input"));

        var stream = await LoadStreamAsync(provider, Guid.NewGuid());
        var outcome = await provider
            .GetRequiredService<UnitOfWorkExecutor<IEventlessStore>>()
            .ExecuteAsync(
                input,
                (unitOfWork, _) =>
                {
                    unitOfWork.ConfirmVersion(stream.StreamId, stream.Version);
                    return Task.CompletedTask;
                },
                TestContext.Current.CancellationToken);

        Assert.Equal(0, stream.Version);
        Assert.Empty(stream.Events);
        Assert.IsType<CommitOutcome.Committed>(outcome);
    }

    [Fact]
    public async Task The_capabilitys_name_comes_from_its_marker()
    {
        await using var provider = new ServiceCollection()
            .AddCapabilityStore<IFirstStore>(Sections.WithPassword())
            .BuildServiceProvider();

        var dataSource = provider.GetRequiredKeyedService<CapabilityDataSources>(typeof(IFirstStore)).Pooled;
        var connection = new NpgsqlConnectionStringBuilder(dataSource.ConnectionString);
        Assert.Equal("ubisum_first", connection.Database);
        Assert.Equal("id_first", connection.Username);
    }

    [Fact]
    public void A_marker_named_twice_is_refused()
    {
        var services = new ServiceCollection().AddCapabilityStore<IFirstStore>(Sections.WithPassword());

        var refused = Assert.Throws<InvalidOperationException>(
            () => services.AddCapabilityStore<IFirstStore>(Sections.WithPassword()));

        Assert.Contains("IFirstStore is registered twice", refused.Message, StringComparison.Ordinal);
    }

    [Fact]
    public void A_row_type_with_two_tables_is_refused_in_two_capabilities_too()
    {
        var services = new ServiceCollection()
            .AddCapabilityStore<IFirstStore>(Sections.WithPassword(), DeclareRanges);

        var refused = Assert.Throws<InvalidOperationException>(
            () => services.AddCapabilityStore<ISecondStore>(Sections.WithPassword(), DeclareRanges));

        Assert.Contains("The row type RangeRow has two tables", refused.Message, StringComparison.Ordinal);
    }

    [Fact]
    public async Task A_capability_s_writers_are_of_its_own_tables_only()
    {
        await using var provider = new ServiceCollection()
            .AddCapabilityStore<IFirstStore>(Sections.WithPassword(), DeclareRanges)
            .AddCapabilityStore<ISecondStore>(Sections.WithPassword())
            .BuildServiceProvider();

        var writer = provider.GetRequiredService<TableWriters<IFirstStore>>().Of<RangeRow>();
        var refused = Assert.Throws<InvalidOperationException>(
            () => provider.GetRequiredService<TableWriters<ISecondStore>>().Of<RangeRow>());

        Assert.Same(provider.GetRequiredService<ITableWriter<RangeRow>>(), writer);
        Assert.Contains("second has no table of RangeRow", refused.Message, StringComparison.Ordinal);
    }

    [Fact]
    public async Task The_EntraToken_mode_signs_in_with_the_identitys_token()
    {
        await server.CreateCapabilityAsync<IEntraStore>(DeclareNotes);
        var credential = TokenCredentialGiving(PostgreSqlServer.Password);
        var credentials = new Mock<IDatabaseCredentials>();
        credentials.Setup(c => c.For("c-entra")).Returns(credential.Object);
        await using var provider = new ServiceCollection()
            .AddSingleton(credentials.Object)
            .AddCapabilityStore<IEntraStore>(server.EntraSection("c-entra"))
            .BuildServiceProvider();
        var note = new Note(Guid.NewGuid(), "signed in by a token");

        await using (var session = provider.GetRequiredService<IEntraStore>().LightweightSession())
        {
            session.Store(note);
            await session.SaveChangesAsync(TestContext.Current.CancellationToken);
        }

        Assert.Equal(note, await LoadAsync(provider.GetRequiredService<IEntraStore>(), note.Id));
        credential.Verify(
            c => c.GetTokenAsync(
                It.Is<TokenRequestContext>(request => request.Scopes.Single() == DataSourcePlan.EntraTokenScope),
                It.IsAny<CancellationToken>()),
            Times.AtLeastOnce);
    }

    [Fact]
    public async Task The_credentials_are_the_managed_identities_by_default()
    {
        await using var provider = new ServiceCollection()
            .AddCapabilityStore<IFirstStore>(Sections.WithPassword())
            .BuildServiceProvider();

        Assert.IsType<ManagedIdentityCredentials>(provider.GetRequiredService<IDatabaseCredentials>());
    }

    [Fact]
    public async Task Registered_credentials_are_kept()
    {
        var credentials = Mock.Of<IDatabaseCredentials>();
        await using var provider = new ServiceCollection()
            .AddSingleton(credentials)
            .AddCapabilityStore<IFirstStore>(Sections.WithPassword())
            .BuildServiceProvider();

        Assert.Same(credentials, provider.GetRequiredService<IDatabaseCredentials>());
    }

    private static Mock<TokenCredential> TokenCredentialGiving(string token)
    {
        var credential = new Mock<TokenCredential>();
        var accessToken = new AccessToken(token, DateTimeOffset.UtcNow.AddHours(1));
        credential
            .Setup(c => c.GetTokenAsync(It.IsAny<TokenRequestContext>(), It.IsAny<CancellationToken>()))
            .ReturnsAsync(accessToken);
        credential
            .Setup(c => c.GetToken(It.IsAny<TokenRequestContext>(), It.IsAny<CancellationToken>()))
            .Returns(accessToken);
        return credential;
    }

    private static void DeclareNotes(StoreOptions options) =>
        options.Schema.For<Note>();

    private static void DeclareRanges(StorageMap map) =>
        map.Table<RangeRow>("ranges", t => t.KeyColumn("device_id", row => row.DeviceId));

    private static async Task<LoadedStream> LoadStreamAsync(IServiceProvider provider, Guid streamId)
    {
        await using var snapshot = await provider
            .GetRequiredService<StateSnapshots<IEventlessStore>>()
            .OpenAsync(TestContext.Current.CancellationToken);
        return await snapshot.LoadStreamAsync(streamId, TestContext.Current.CancellationToken);
    }

    private static async Task<Note?> LoadAsync(IDocumentStore store, Guid id)
    {
        await using var session = store.QuerySession();
        return await session.LoadAsync<Note>(id, TestContext.Current.CancellationToken);
    }

    private static PostgresException? FindPostgresException(Exception? exception) =>
        exception switch
        {
            null => null,
            PostgresException postgres => postgres,
            _ => FindPostgresException(exception.InnerException),
        };
}
