namespace Ubisum.Kernel;

/// <summary>A part of an input quarantined while the rest is handled (Kernel spec 4.9).</summary>
public sealed record QuarantinedPart
{
    internal QuarantinedPart(string path, string reason)
    {
        Path = Require.Text(path, nameof(path));
        Reason = Require.Text(reason, nameof(reason));
    }

    /// <summary>The part's path in the original received envelope's coordinates, such as <c>items[4]</c>.</summary>
    public string Path { get; }

    /// <summary>A diagnostic for the support task (e.g. "seq after INCIDENT_CLOSED 12").</summary>
    public string Reason { get; }
}
