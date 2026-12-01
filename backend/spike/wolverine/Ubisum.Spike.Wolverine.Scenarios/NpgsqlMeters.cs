using System.Collections.Concurrent;
using System.Diagnostics.Metrics;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>
/// Npgsql's own meters (npgsql.org/doc/diagnostics/metrics.html), listened to in the scenario's process: per instrument
/// and its tags (the pool among them), the running total of a counter's or an up-down counter's changes and the highest
/// it reached; for any other instrument the largest value seen. A pool held to a ceiling shows its waits here.
/// </summary>
public sealed class NpgsqlMeters : IDisposable
{
    private readonly MeterListener _listener = new();
    private readonly ConcurrentDictionary<string, (double Total, double Highest)> _values = new();

    public NpgsqlMeters()
    {
        _listener.InstrumentPublished = (instrument, listener) =>
        {
            if (instrument.Meter.Name.StartsWith("Npgsql", StringComparison.Ordinal))
            {
                listener.EnableMeasurementEvents(instrument);
            }
        };
        _listener.SetMeasurementEventCallback<long>((instrument, value, tags, _) => Record(instrument, value, tags));
        _listener.SetMeasurementEventCallback<int>((instrument, value, tags, _) => Record(instrument, value, tags));
        _listener.SetMeasurementEventCallback<double>((instrument, value, tags, _) => Record(instrument, value, tags));
        _listener.Start();
    }

    /// <summary>Every instrument seen, with its tags: the total and the highest value.</summary>
    public IReadOnlyList<string> Report()
    {
        _listener.RecordObservableInstruments();
        return [.. _values
            .OrderBy(value => value.Key, StringComparer.Ordinal)
            .Select(value => $"{value.Key}: total {value.Value.Total}, highest {value.Value.Highest}")];
    }

    public void Dispose() => _listener.Dispose();

    private void Record(Instrument instrument, double value, ReadOnlySpan<KeyValuePair<string, object?>> tags)
    {
        var named = new List<string>();
        foreach (var tag in tags)
        {
            named.Add($"{tag.Key}={tag.Value}");
        }

        var key = $"{instrument.Name} [{string.Join(", ", named)}]";
        var accumulates = instrument is Counter<long> or Counter<int> or UpDownCounter<long> or UpDownCounter<int>;
        _values.AddOrUpdate(
            key,
            _ => (value, value),
            (_, old) =>
            {
                var total = accumulates ? old.Total + value : value;
                return (total, Math.Max(old.Highest, accumulates ? total : value));
            });
    }
}
