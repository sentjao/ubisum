using Marten;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Ubisum.Kernel.Storage;
using Weasel.Core;
using Weasel.Postgresql;
using Weasel.Postgresql.Functions;
using Weasel.Postgresql.Tables;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>
/// The start's migration's test model (row 1.12b, point 6; the author, 20.12): a release of a capability is its store's
/// objects — Marten's own and the Kernel's processed table — plus the test's table, sequence and function in a schema of
/// their own, and, where a test asks, one Marten document type. Each call builds new models: a host owns its own.
/// </summary>
internal static class MigrationModel
{
    /// <summary>Not <c>public</c>: the schemas' usage is covered only by a schema the start creates.</summary>
    public const string Schema = "migr_test";

    /// <summary>The model's objects added to <typeparamref name="TStore"/>'s, as a line above <c>AddCapability</c>.</summary>
    public static Action<HostApplicationBuilder> Release<TStore>(params ISchemaObject[] objects)
        where TStore : class, ICapabilityStore =>
        builder => builder.Services.ConfigureMarten<TStore>(options => options.Storage.ExtendedSchemaObjects.AddRange(objects));

    /// <summary>As <see cref="Release{TStore}"/>, with the document type <see cref="Gadget"/>.</summary>
    public static Action<HostApplicationBuilder> ReleaseWithDocument<TStore>(params ISchemaObject[] objects)
        where TStore : class, ICapabilityStore =>
        builder => builder.Services.ConfigureMarten<TStore>(options =>
        {
            options.Storage.ExtendedSchemaObjects.AddRange(objects);
            options.Schema.For<Gadget>();
        });

    /// <summary><c>migr_test.widgets (id uuid primary key, name text)</c>, and what the test changes in it.</summary>
    public static Table Widgets(Action<Table>? change = null)
    {
        var table = new Table($"{Schema}.widgets");
        table.AddColumn("id", "uuid").AsPrimaryKey();
        table.AddColumn("name", "text");
        change?.Invoke(table);
        return table;
    }

    public static Sequence WidgetNumbers() => new($"{Schema}.widget_numbers");

    /// <summary>
    /// <c>migr_test.widget_count()</c>, returning <paramref name="result"/>. Written as <c>pg_get_functiondef</c> writes
    /// it back: Weasel compares the two bodies canonicalized, and another layout would be a changed function at every
    /// start.
    /// </summary>
    public static Function WidgetCount(int result) =>
        Function.ForSql(
            $"""
            CREATE OR REPLACE FUNCTION {Schema}.widget_count()
             RETURNS integer
             LANGUAGE sql
            AS $function$ SELECT {result} $function$;
            """);
}

/// <summary>The test's Marten document.</summary>
public sealed class Gadget
{
    public Guid Id { get; set; }

    public string Name { get; set; } = "";
}
