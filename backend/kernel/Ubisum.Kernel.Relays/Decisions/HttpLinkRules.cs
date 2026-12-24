namespace Ubisum.Kernel.Relays;

/// <summary>Which links a host refuses to start with (Kernel spec 1.10, 6.6; the author, 23.12); pure.</summary>
internal static class HttpLinkRules
{
    /// <summary>The route group of every internal endpoint (9.2).</summary>
    public const string InternalPrefix = "/internal";

    /// <summary>Why the host cannot start with <paramref name="links"/>, of all its capabilities, or null when it can.</summary>
    public static string? FindRefusal(IReadOnlyCollection<HttpLink> links) =>
        links.Select(FindRefusal).FirstOrDefault(refusal => refusal is not null) ?? FindEqualPaths(links);

    private static string? FindRefusal(HttpLink link) => FindBadPath(link) ?? FindBadVersion(link);

    /// <summary>
    /// A path is fixed words, <c>/device/batch</c>: with <c>/internal</c> written in it, it would be there twice, and
    /// nothing of the message goes in a path.
    /// </summary>
    private static string? FindBadPath(HttpLink link)
    {
        var isFixedWords = link.Path.StartsWith('/') && link.Path.Length > 1 && !link.Path.EndsWith('/')
                           && link.Path.IndexOfAny(['{', '}', '*', '?']) < 0;
        if (!isFixedWords)
        {
            return $"{Named(link)}: a path is fixed words after a \"/\", as \"/device/batch\" (Kernel spec 1.10)";
        }

        return $"{link.Path}/".StartsWith($"{InternalPrefix}/", StringComparison.OrdinalIgnoreCase)
            ? $"{Named(link)}: a path is written without \"{InternalPrefix}\", which the Kernel adds (Kernel spec 1.10)"
            : null;
    }

    /// <summary>
    /// Every version below <c>Current</c> needs its <c>Up</c> step, or an older sender's body would be read in silence as
    /// the current one (6.6). No step can be registered yet - they come with slice 2 - so only 1 starts.
    /// </summary>
    private static string? FindBadVersion(HttpLink link) => link.Current switch
    {
        1 => null,
        < 1 => $"{Named(link)}: the current version of {link.Body.Name} is {link.Current}; versions go from 1 (Kernel spec 6.6)",
        _ => $"{Named(link)}: the current version of {link.Body.Name} is {link.Current}, and version 1 has no Up step (Kernel spec 6.6)",
    };

    /// <summary>Two links of one path, as the routing compares paths: without regard to case.</summary>
    private static string? FindEqualPaths(IEnumerable<HttpLink> links)
    {
        var equal = links.GroupBy(link => link.Path, StringComparer.OrdinalIgnoreCase).FirstOrDefault(group => group.Count() > 1);
        return equal is null
            ? null
            : $"Two links have one path, \"{equal.Key}\", in {string.Join(" and ", equal.Select(link => link.Capability).Distinct())}: " +
              "a path leads to one grain's method (Kernel spec 1.10)";
    }

    private static string Named(HttpLink link) => $"The link \"{link.Path}\" of {link.Capability}";
}
