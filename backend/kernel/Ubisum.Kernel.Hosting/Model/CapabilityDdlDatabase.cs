using Ubisum.Kernel.Lease;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// A capability's database under its DDL role (Kernel spec 5.7, 11.1; the author, 20.12): the runtime's server, port,
/// database and authentication mode, and the DDL identity's own credential from the sub-section <c>Ddl</c> of the
/// database section — <c>Capabilities:&lt;key&gt;:Database:Ddl:ClientId</c> or <c>…:Ddl:Password</c>. Read by
/// <see cref="DdlSettings.Read"/>, only by Hosting: capability code has no way to it. Not a record: its text never shows
/// the password.
/// </summary>
internal sealed class CapabilityDdlDatabase
{
    /// <summary>The runtime's database: one server and one mode for both roles.</summary>
    public required CapabilityDatabase Runtime { get; init; }

    /// <summary>The sub-section's configuration path, named in every refusal.</summary>
    public required string Path { get; init; }

    /// <summary>The DDL identity's client id, for <see cref="DatabaseAuthenticationMode.EntraToken"/>; otherwise null.</summary>
    public string? ClientId { get; init; }

    /// <summary>The DDL role's password, for <see cref="DatabaseAuthenticationMode.Password"/>; otherwise null.</summary>
    public string? Password { get; init; }

    public DatabaseAuthenticationMode Authentication => Runtime.Authentication;

    /// <summary>The capability's DDL role: <c>id_&lt;capability&gt;_ddl</c> (5.7), the owner of its database's objects.</summary>
    public PgRole Role => PgRole.Create(Runtime.Capability, RoleType.DdlRole);

    public override string ToString() =>
        $"{Path}: {Runtime.Server}:{Runtime.Port}, {Runtime.DatabaseName} as {Role}, {Authentication}";
}
