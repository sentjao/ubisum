using Marten;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// The base of a capability's store marker (Kernel spec 5.6, item 1). Each capability declares its own one-line marker
/// in its <c>.Infrastructure</c> project — <c>public interface IIncidentStore : ICapabilityStore;</c> — and names it in its
/// class. Marten registers a separate store only through an interface of its own (<c>AddMartenStore&lt;T&gt;()</c>
/// generates a class for it), and DI tells the stores apart by it. Not generic: the capability's own class already
/// names its marker, so a parameter for the capability would only repeat that link (the author, 19.12).
/// </summary>
public interface ICapabilityStore : IDocumentStore;
