namespace Ubisum.Kernel.Wire;

/// <summary>
/// Who did it (Kernel spec 2.3). A closed hierarchy: the kind is the runtime type, so a system actor has no
/// <c>Id</c> and every other kind has one. Its wire form is <see cref="UbiHeaderFormat.FormatActor"/>.
/// </summary>
public abstract record Actor
{
    private Actor()
    {
    }

    /// <summary>An owner or a member, from the validated Firebase token (the App API).</summary>
    public sealed record Person(Guid Id) : Actor;

    /// <summary>Our staff, from Entra (the admin web).</summary>
    public sealed record Staff(Guid Id) : Actor;

    /// <summary>A tracker, from the verified batch's <c>kid</c> (the Gateway).</summary>
    public sealed record Device(Guid Id) : Actor;

    /// <summary>
    /// A first sign-in with no person yet; its <c>Id</c> is the UUIDv5 of issuer and UID (2.5). No public constructor,
    /// so no other GUID becomes a login.
    /// </summary>
    public sealed record Login : Actor
    {
        private Login(Guid id) => Id = id;

        public Guid Id { get; }

        /// <summary>The login of a validated token's issuer and UID — never the UID itself.</summary>
        public static Login Of(string issuer, string uid) => new(Ids.FirstSignIn(issuer, uid).Value);

        /// <summary>A login received in <c>ubi-actor</c>, taken as is — only the header parser calls it.</summary>
        internal static Login Received(Guid id) => new(id);
    }

    /// <summary>Timer fires and periodic jobs (the runner). One instance, no <c>Id</c>.</summary>
    public sealed record System : Actor
    {
        public static readonly System Instance = new();

        private System()
        {
        }
    }
}
