namespace Ubisum.Kernel.Hosting;

/// <summary>
/// Which capability a host refuses to add (Kernel spec 1.9; the author, 19.12): the same capability a second time, and
/// a second capability of a name already added — a name is a database, its roles, a section and a lease, never shared.
/// Two capabilities that name one marker have one name, so they are refused here too, before Storage sees the marker.
/// </summary>
internal static class HostCapabilities
{
    /// <summary>Why <paramref name="next"/> cannot be added beside <paramref name="added"/>, or null when it can.</summary>
    public static string? FindRefusal(IEnumerable<Capability> added, Capability next)
    {
        var sameName = added.FirstOrDefault(capability => capability.Name == next.Name);
        return sameName switch
        {
            null => null,
            _ when sameName.GetType() == next.GetType() =>
                $"The capability {next.GetType().Name} is added twice: a host adds each capability once " +
                "(Kernel spec 1.9)",
            _ =>
                $"The capabilities {sameName.GetType().Name} and {next.GetType().Name} have one name, \"{next.Name}\", " +
                "which their markers declare: a capability's name is its own database, roles, section and lease " +
                "(Kernel spec 1.9)",
        };
    }
}
