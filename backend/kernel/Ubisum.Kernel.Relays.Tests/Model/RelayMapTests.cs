using Ubisum.Sample.Contracts;

namespace Ubisum.Kernel.Relays.Tests;

/// <summary>What a link keeps of its declaration, and the one declaration refused at once (Kernel spec 1.10).</summary>
public sealed class RelayMapTests
{
    private readonly RelayMap _relays = new("doors");

    [Fact]
    public void Both_forms_give_a_link_of_the_capability()
    {
        _relays.Http<DoorReported, IDoorGrain>(
            path: "/doors/report", current: 1, key: m => m.Body.DeviceId, call: (grain, m) => grain.ReportAsync(m));
        _relays.Http<DoorReported, IDoorGrain, DoorReading>(
            path: "/doors/ask", current: 1, key: m => m.Body.DeviceId, call: (grain, m) => grain.LastReadingAsync(m));

        Assert.Equal(
            [("doors", "/doors/report", 1, typeof(DoorReported)), ("doors", "/doors/ask", 1, typeof(DoorReported))],
            _relays.HttpLinks.Select(link => (link.Capability, link.Path, link.Current, link.Body)));
    }

    /// <summary>It compiles, and a reused key would go out as 200.</summary>
    [Fact]
    public void A_handling_result_is_no_answer_of_its_own()
    {
        var refused = Assert.Throws<InvalidOperationException>(() => _relays.Http<DoorReported, IDoorGrain, HandlingResult>(
            path: "/doors/report", current: 1, key: m => m.Body.DeviceId, call: (grain, m) => grain.ReportAsync(m)));

        Assert.Equal(
            "The link /doors/report of doors names HandlingResult as an answer of its own; " +
            "a grain that answers a HandlingResult is declared by Http<TBody, TGrain> (Kernel spec 1.10)",
            refused.Message);
    }
}
