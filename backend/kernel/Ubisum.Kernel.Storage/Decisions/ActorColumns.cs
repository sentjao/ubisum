using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// The actor in the processed table's two columns (Kernel spec 4.5): its kind as <c>ubi-actor</c> writes it — the
/// prefix of <see cref="UbiHeaderFormat.FormatActor"/> — and its GUID, none for <c>system</c>.
/// </summary>
internal static class ActorColumns
{
    public static (string Type, Guid? Id) Of(Actor actor)
    {
        ArgumentNullException.ThrowIfNull(actor);
        return actor switch
        {
            Actor.Person person => ("person", person.Id),
            Actor.Staff staff => ("staff", staff.Id),
            Actor.Device device => ("device", device.Id),
            Actor.Login login => ("login", login.Id),
            Actor.System => ("system", null),
            _ => throw new ArgumentOutOfRangeException(nameof(actor), actor, "Not an actor kind of Kernel spec 2.3."),
        };
    }
}
