using Microsoft.CodeAnalysis;

namespace Ubisum.Kernel.Analyzers;

/// <summary>
/// Rule 6, the wire stays in <c>Wire</c> (Kernel spec 1.11, 1.4 item 2): one diagnostic per check, so that a
/// <c>#pragma warning disable</c> allows exactly one thing. Errors, on by default; <c>Ubisum.Kernel.Wire</c>, the
/// wire's home, is not checked.
/// </summary>
internal static class WireDiagnostics
{
    private const string _category = "Ubisum.Wire";

    public static readonly DiagnosticDescriptor JsonNotThroughWireJson = new(
        id: "UBI0001",
        title: "JSON only through WireJson (rule 6)",
        messageFormat: "{0} uses JSON settings other than WireJson's: pass WireJson.Options, or put them on a library's own options with WireJson.Apply",
        category: _category,
        defaultSeverity: DiagnosticSeverity.Error,
        isEnabledByDefault: true,
        description: "Every JSON our code or our libraries write or read uses the one configuration, WireJson (Kernel spec 6.2-6.4). A JSON that is not the wire, such as a log, is allowed by '#pragma warning disable UBI0001' with its reason.");

    public static readonly DiagnosticDescriptor UbiNameByHand = new(
        id: "UBI0002",
        title: "A ubi-* name only through UbiHeaders (rule 6)",
        messageFormat: "\"{0}\" writes a ubi-* name by hand: use UbiHeaders",
        category: _category,
        defaultSeverity: DiagnosticSeverity.Error,
        isEnabledByDefault: true,
        description: "The ubi-* header and message-property names are written only in Wire's UbiHeaders (Kernel spec 2.8). They compare case-insensitively, so a literal starting with ubi- in any case is found.");

    public static readonly DiagnosticDescriptor GuidBytesNotThroughWire = new(
        id: "UBI0003",
        title: "A GUID's bytes only through GuidBytesExtensions (rule 6)",
        messageFormat: "{0} converts a GUID to or from bytes: use ToBigEndianBytes() or ToBigEndianGuid(), the RFC 9562 order of the wire",
        category: _category,
        defaultSeverity: DiagnosticSeverity.Error,
        isEnabledByDefault: true,
        description: "A GUID's 16 bytes on the wire are in RFC 9562 order (Kernel spec 2.9); .NET's own methods use Microsoft's layout unless told otherwise. The Kernel converts only in Wire, so every Guid byte method and constructor is refused here, with bigEndian or without.");

    public static readonly DiagnosticDescriptor FromStorageOutsideKernel = new(
        id: "UBI0004",
        title: "MessageId.FromStorage only in the Kernel (rule 6)",
        messageFormat: "MessageId.FromStorage turns a GUID into an Id, which only the Kernel's own assemblies do: compute the Id by Ids, or parse its text by MessageId.TryParse",
        category: _category,
        defaultSeverity: DiagnosticSeverity.Error,
        isEnabledByDefault: true,
        description: "FromStorage is for an Id the Kernel itself stored as a GUID - the Orleans surrogate, a pending input's parent_id (Kernel spec 2.4). It is allowed only in the Kernel's own assemblies, Ubisum.Kernel.*.");
}
