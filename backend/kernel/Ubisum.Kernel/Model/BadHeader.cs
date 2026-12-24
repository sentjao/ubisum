using System.Diagnostics;

namespace Ubisum.Kernel;

/// <summary>One header the envelope could not be read from: its name and what is wrong, never its value.</summary>
public sealed record BadHeader(string Name, HeaderProblem Problem)
{
    /// <summary>As it stands in the exception's message: <c>ubi-actor is malformed</c>.</summary>
    public override string ToString() => Problem switch
    {
        HeaderProblem.Missing => $"{Name} is missing",
        HeaderProblem.Malformed => $"{Name} is malformed",
        _ => throw new UnreachableException(),
    };
}
