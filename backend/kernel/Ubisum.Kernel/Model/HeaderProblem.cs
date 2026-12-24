namespace Ubisum.Kernel;

/// <summary>What is wrong with one of the envelope's headers (Kernel spec 2.8 path 3, item 4).</summary>
public enum HeaderProblem
{
    /// <summary>A required header is not there.</summary>
    Missing,

    /// <summary>Its value is not in the canonical form of its header, or the header is repeated, also with equal values.</summary>
    Malformed,
}
