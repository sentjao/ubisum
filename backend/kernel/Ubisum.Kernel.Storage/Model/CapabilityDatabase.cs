using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// A capability's database, as its configuration section gives it (Kernel spec 5.6 item 5, 5.7, 5.11), read by
/// <see cref="DatabaseSettings.Read"/>. The database's and the role's names are not configured: they follow from the
/// capability's name by one rule (5.7). Not a record: its text never shows the password.
/// </summary>
public sealed class CapabilityDatabase
{
    /// <summary>The capability's name as in its IDs (2.5): <c>incident</c>, <c>device-telemetry</c>.</summary>
    public required string Capability { get; init; }

    /// <summary>The section's configuration path, named in every refusal.</summary>
    public required string Path { get; init; }

    /// <summary>The server's host name: the environment's one PostgreSQL server (HLD 9.1).</summary>
    public required string Server { get; init; }

    /// <summary>Where the units of work go: 5432 in the POC, PgBouncer's 6432 from the pilot (5.11).</summary>
    public required int PooledPort { get; init; }

    /// <summary>PostgreSQL itself, past PgBouncer: always 5432 (5.11).</summary>
    public required int DirectPort { get; init; }

    public required DatabaseAuthentication Authentication { get; init; }

    /// <summary>The identity's client id, for <see cref="DatabaseAuthentication.EntraToken"/>; otherwise null.</summary>
    public string? ClientId { get; init; }

    /// <summary>The password, for <see cref="DatabaseAuthentication.Password"/>; otherwise null.</summary>
    public string? Password { get; init; }

    /// <summary>The capability's database: <c>ubisum_&lt;capability&gt;</c>, <c>-</c> written <c>_</c> (5.7).</summary>
    public string DatabaseName => "ubisum_" + Capability.Replace('-', '_');

    /// <summary>The runtime role every data source of this package signs in as: <c>id_&lt;capability&gt;</c> (5.7).</summary>
    public PgRole RuntimeRole => PgRole.Create(Capability, RoleType.RuntimeRole);

    public override string ToString() =>
        $"{Path}: {Server}, pooled {PooledPort}, direct {DirectPort}, {DatabaseName} as {RuntimeRole}, {Authentication}";
}
