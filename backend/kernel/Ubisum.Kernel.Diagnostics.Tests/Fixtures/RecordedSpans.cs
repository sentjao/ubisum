using System.Collections.Concurrent;
using System.Diagnostics;
using OpenTelemetry;

namespace Ubisum.Kernel.Diagnostics.Tests;

/// <summary>What an exporter would get: every span that ended recorded, in place of an exporter.</summary>
internal sealed class RecordedSpans : BaseProcessor<Activity>
{
    private readonly ConcurrentQueue<Activity> _ended = new();

    public IReadOnlyList<Activity> Ended =>
        [.. _ended];

    public override void OnEnd(Activity data) =>
        _ended.Enqueue(data);
}
