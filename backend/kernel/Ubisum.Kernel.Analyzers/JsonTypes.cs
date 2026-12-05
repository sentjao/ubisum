using System.Collections.Immutable;
using Microsoft.CodeAnalysis;

namespace Ubisum.Kernel.Analyzers;

/// <summary>The JSON types UBI0001 looks for, found once per compilation (Kernel spec 1.4 item 2, 6.4).</summary>
internal sealed class JsonTypes
{
    private readonly ImmutableArray<INamedTypeSymbol> _settingsCarriers;
    private readonly ImmutableArray<INamedTypeSymbol> _defaulting;

    private JsonTypes(
        INamedTypeSymbol options,
        ImmutableArray<INamedTypeSymbol> settingsCarriers,
        ImmutableArray<INamedTypeSymbol> defaulting)
    {
        Options = options;
        _settingsCarriers = settingsCarriers;
        _defaulting = defaulting;
    }

    public INamedTypeSymbol Options { get; }

    /// <summary>None when the compilation has no System.Text.Json: then there is nothing to check.</summary>
    public static JsonTypes? Find(Compilation compilation) =>
        compilation.GetTypeByMetadataName("System.Text.Json.JsonSerializerOptions") is { } options
            ? new JsonTypes(
                options,
                Found(compilation,
                    "System.Text.Json.Serialization.Metadata.JsonTypeInfo",
                    "System.Text.Json.Serialization.Metadata.JsonTypeInfo`1",
                    "System.Text.Json.Serialization.JsonSerializerContext"),
                Found(compilation,
                    "System.Text.Json.JsonSerializer",
                    "System.Net.Http.Json.HttpClientJsonExtensions",
                    "System.Net.Http.Json.HttpContentJsonExtensions",
                    "System.Net.Http.Json.JsonContent"))
            : null;

    public bool IsOptions(ITypeSymbol? type) => SymbolEqualityComparer.Default.Equals(type, Options);

    /// <summary>A <c>JsonTypeInfo</c>, a <c>JsonTypeInfo&lt;T&gt;</c> or a context: it carries settings of its own.</summary>
    public bool CarriesSettings(ITypeSymbol type) =>
        _settingsCarriers.Any(carrier => SymbolEqualityComparer.Default.Equals(type.OriginalDefinition, carrier));

    /// <summary>
    /// <c>JsonSerializer</c> and <c>System.Net.Http.Json</c>: their overloads without options take settings of their own,
    /// <c>JsonSerializerOptions.Default</c> and <c>.Web</c>.
    /// </summary>
    public bool Defaults(INamedTypeSymbol type) =>
        _defaulting.Any(defaulting => SymbolEqualityComparer.Default.Equals(type, defaulting));

    private static ImmutableArray<INamedTypeSymbol> Found(Compilation compilation, params string[] names) =>
        [.. names.Select(compilation.GetTypeByMetadataName).OfType<INamedTypeSymbol>()];
}
