namespace Ubisum.Kernel.Relays;

/// <summary>Whether the host has mapped its relays' routes: one per host, set by its line, read by <see cref="RelayRoutesCheck"/>.</summary>
internal sealed class RelayRoutes
{
    public bool AreMapped { get; private set; }

    /// <exception cref="InvalidOperationException">The line is there twice: every route would be ambiguous.</exception>
    public void SetMapped()
    {
        if (AreMapped)
        {
            throw new InvalidOperationException("app.MapKernelRelays() is called twice: a host maps its relays once (Kernel spec 1.10)");
        }

        AreMapped = true;
    }
}
