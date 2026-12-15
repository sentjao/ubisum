using System.Text.RegularExpressions;

namespace Ubisum.Kernel.Lease;

/// <summary>
/// One of a capability's PostgreSQL roles (Kernel spec 5.7): <c>id_&lt;capability&gt;</c> or
/// <c>id_&lt;capability&gt;_ddl</c>, the capability's <c>-</c> written <c>_</c>. A plain identifier — lower-case letters,
/// digits and <c>_</c> — so its one <see cref="Name"/> goes as it is into DDL and <c>GRANT</c>, a parameter's value and a
/// connection string's user (the author, 15.12).
/// </summary>
public sealed partial record PgRole
{
    /// <summary>PostgreSQL's 63 (NAMEDATALEN − 1) less <c>id_</c> and <c>_ddl</c>: a longer name would be cut silently.</summary>
    public const int MaxCapabilityLength = 56;

    private PgRole(RoleType type, string name)
    {
        Type = type;
        Name = name;
    }

    public RoleType Type { get; }

    public string Name { get; }

    /// <param name="capability">The capability's name as in its IDs (2.5): <c>incident</c>, <c>device-telemetry</c>.</param>
    public static PgRole Create(string capability, RoleType type)
    {
        ArgumentNullException.ThrowIfNull(capability);
        if (!CapabilityName().IsMatch(capability) || capability.Length > MaxCapabilityLength)
        {
            throw new ArgumentException(
                $"\"{capability}\" is not a capability's name: [a-z][a-z0-9-]*, at most {MaxCapabilityLength} characters (Kernel spec 5.7)",
                nameof(capability));
        }

        var stem = "id_" + capability.Replace('-', '_');
        return type switch
        {
            RoleType.RuntimeRole => new PgRole(type, stem),
            RoleType.DdlRole => new PgRole(type, stem + "_ddl"),
            _ => throw new ArgumentOutOfRangeException(nameof(type), type, "not a role type"),
        };
    }

    public override string ToString() => Name;

    [GeneratedRegex("^[a-z][a-z0-9-]*$")]
    private static partial Regex CapabilityName();
}
