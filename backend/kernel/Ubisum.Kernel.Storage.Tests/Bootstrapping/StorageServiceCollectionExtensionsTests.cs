using Marten;
using Microsoft.Extensions.DependencyInjection;
using Npgsql;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>A capability's store under its marker, on PostgreSQL 18 (Kernel spec 5.6, item 1).</summary>
public sealed class StorageServiceCollectionExtensionsTests(PostgreSqlServer server)
{
    [Fact]
    public async Task Each_capability_stores_in_its_own_database()
    {
        await server.CreateCapabilityAsync<IFirstStore>();
        await server.CreateCapabilityAsync<ISecondStore>();
        await CreateNotesTableAsync<IFirstStore>();
        await CreateNotesTableAsync<ISecondStore>();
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
        await server.CreateCapabilityAsync<IEmptyStore>();
        await using var provider = new ServiceCollection()
            .AddCapabilityStore<IEmptyStore>(server.Section())
            .BuildServiceProvider();
        await using var session = provider.GetRequiredService<IEmptyStore>().LightweightSession();
        session.Store(new Note(Guid.NewGuid(), "no table"));

        var refused = await Assert.ThrowsAnyAsync<Exception>(
            () => session.SaveChangesAsync(TestContext.Current.CancellationToken));

        Assert.Equal("42P01", FindPostgresException(refused)?.SqlState);   // undefined_table: Marten created nothing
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
    public void The_Entra_token_is_refused_at_registration_until_it_is_supported()
    {
        var refused = Assert.Throws<InvalidDatabaseSettingsException>(
            () => new ServiceCollection().AddCapabilityStore<IFirstStore>(
                Sections.Of(("Server", "pg"), ("ClientId", "c-1"))));

        Assert.Contains("not supported yet", refused.Message, StringComparison.Ordinal);
    }

    /// <summary>The test's stand-in for the start's migration (plan row 1.12): the table made as the database's owner.</summary>
    private async Task CreateNotesTableAsync<TStore>()
        where TStore : ICapabilityStore
    {
        var database = DatabaseSettings.Read(TStore.Capability, server.Section());
        using var store = DocumentStore.For(options =>
        {
            options.Connection(DataSourcePlan.ConnectionString(database));
            options.Schema.For<Note>();
        });
        await store.Storage.ApplyAllConfiguredChangesToDatabaseAsync();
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
