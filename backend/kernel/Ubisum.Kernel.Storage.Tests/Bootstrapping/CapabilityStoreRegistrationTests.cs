using Marten;
using Microsoft.Extensions.DependencyInjection;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>A capability's store under its marker, on PostgreSQL 18 (Kernel spec 5.6, item 1).</summary>
public sealed class CapabilityStoreRegistrationTests(PostgreSqlServer server)
{
    [Fact]
    public async Task Each_capability_stores_in_its_own_database()
    {
        var first = await server.CreateCapabilityAsync();
        var second = await server.CreateCapabilityAsync();
        await CreateNotesTableAsync(first);
        await CreateNotesTableAsync(second);
        await using var provider = new ServiceCollection()
            .AddCapabilityStore<IFirstStore>(first, server.SectionFor(first))
            .AddCapabilityStore<ISecondStore>(second, server.SectionFor(second))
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
        var capability = await server.CreateCapabilityAsync();
        await using var provider = new ServiceCollection()
            .AddCapabilityStore<IFirstStore>(capability, server.SectionFor(capability))
            .BuildServiceProvider();

        await using var session = provider.GetRequiredService<IFirstStore>().LightweightSession();
        session.Store(new Note(Guid.NewGuid(), "no table"));

        var refused = await Assert.ThrowsAnyAsync<Exception>(
            () => session.SaveChangesAsync(TestContext.Current.CancellationToken));
        Assert.Equal("42P01", FindPostgresException(refused)?.SqlState);   // undefined_table: Marten created nothing
    }

    private static Npgsql.PostgresException? FindPostgresException(Exception? exception) =>
        exception switch
        {
            null => null,
            Npgsql.PostgresException postgres => postgres,
            _ => FindPostgresException(exception.InnerException),
        };

    [Fact]
    public void A_marker_named_twice_is_refused()
    {
        var services = new ServiceCollection().AddCapabilityStore<IFirstStore>("incident", Sections.WithPassword());

        var refused = Assert.Throws<InvalidOperationException>(
            () => services.AddCapabilityStore<IFirstStore>("evidence", Sections.WithPassword()));

        Assert.Contains("IFirstStore is registered twice", refused.Message, StringComparison.Ordinal);
    }

    [Fact]
    public void The_Entra_token_is_refused_at_registration_until_it_is_supported()
    {
        var refused = Assert.Throws<InvalidDatabaseSettingsException>(
            () => new ServiceCollection().AddCapabilityStore<IFirstStore>(
                "incident", Sections.Of(("Server", "pg"), ("ClientId", "c-1"))));

        Assert.Contains("not supported yet", refused.Message, StringComparison.Ordinal);
    }

    [Fact]
    public void A_section_that_cannot_be_used_is_refused_at_registration()
    {
        Assert.Throws<InvalidDatabaseSettingsException>(
            () => new ServiceCollection().AddCapabilityStore<IFirstStore>("incident", Sections.Of(("Server", "pg"))));
    }

    /// <summary>The test's stand-in for the start's migration (plan row 1.12): the table made as the database's owner.</summary>
    private async Task CreateNotesTableAsync(string capability)
    {
        var database = DatabaseSettings.Read(capability, server.SectionFor(capability));
        using var store = DocumentStore.For(options =>
        {
            options.Connection(DataSourcePlan.PooledConnectionString(database));
            options.Schema.For<Note>();
        });
        await store.Storage.ApplyAllConfiguredChangesToDatabaseAsync();
    }

    private static async Task<Note?> LoadAsync(IDocumentStore store, Guid id)
    {
        await using var session = store.QuerySession();
        return await session.LoadAsync<Note>(id, TestContext.Current.CancellationToken);
    }
}
