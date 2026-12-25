using System.Reflection;
using System.Text.Json;
using System.Text.Json.Serialization;
using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Tests;

/// <summary>
/// The answer's JSON (Kernel spec 2.8 path 3, item 5): every case against its committed line, both ways. The file in
/// Samples/ is never edited; a new case gets a new file beside it.
/// </summary>
public sealed class HandlingResultJsonTests
{
    private static readonly HandlingResult[] _everyCase =
    [
        new HandlingResult.Done(),
        new HandlingResult.AlreadyDone(),
        new HandlingResult.AlreadySo("already_open"),
        new HandlingResult.Rejected("no_device"),
        new HandlingResult.Quarantined("a reading from the future"),
        new HandlingResult.KeyReused("Ubisum.Incident.Contracts.OwnerDecision"),
    ];

    [Fact]
    public void Each_case_gives_exactly_its_committed_line() =>
        Assert.Equal(Sample(), _everyCase.Select(answer => JsonSerializer.Serialize(answer, WireJson.Options)));

    [Fact]
    public void The_committed_lines_read_strictly_give_the_cases_back() =>
        Assert.Equal(_everyCase, Sample().Select(line => JsonSerializer.Deserialize<HandlingResult>(line, WireJson.StrictForSamples)));

    /// <summary>A case without its attribute compiles and fails only when it is first sent.</summary>
    [Fact]
    public void Every_case_is_listed_on_the_type_and_tested_here()
    {
        var cases = typeof(HandlingResult).GetNestedTypes().ToHashSet();

        Assert.Equal(cases, typeof(HandlingResult).GetCustomAttributes<JsonDerivedTypeAttribute>().Select(listed => listed.DerivedType).ToHashSet());
        Assert.Equal(cases, _everyCase.Select(answer => answer.GetType()).ToHashSet());
    }

    [Theory]
    [InlineData("""{"result":"postponed"}""", typeof(JsonException))]
    [InlineData("""{"code":"no_device"}""", typeof(NotSupportedException))]
    public void An_unknown_case_and_an_absent_one_are_refused_never_guessed(string json, Type refusal) =>
        Assert.Throws(refusal, () => JsonSerializer.Deserialize<HandlingResult>(json, WireJson.Options));

    private static List<string> Sample()
    {
        using var file = JsonDocument.Parse(File.ReadAllText(Path.Combine(AppContext.BaseDirectory, "Samples", "handling-result.v1.json")));
        return [.. file.RootElement.EnumerateArray().Select(line => line.GetRawText())];
    }
}
