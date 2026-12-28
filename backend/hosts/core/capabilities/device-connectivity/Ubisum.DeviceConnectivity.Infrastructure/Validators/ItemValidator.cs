using FluentValidation;
using Ubisum.Device.Protocol.V1;

namespace Ubisum.DeviceConnectivity.Infrastructure;

/// <summary>
/// An item's header, the same for every type (HLD 6.5): its number, its body and the incident it belongs to. An item that
/// breaks a rule cannot be processed. A field that is not set reads as 0. The rules of a type's own fields come with the
/// code that handles the type: only its purpose says which of them it needs.
/// </summary>
internal sealed class ItemValidator : AbstractValidator<Item>
{
    public ItemValidator()
    {
        RuleFor(item => item.Seq)
            .NotEqual(0u)
            .OverridePropertyName("seq")
            .WithMessage("missing or 0");
        RuleFor(item => item.BodyCase)
            .NotEqual(Item.BodyOneofCase.None)
            .OverridePropertyName("body")
            .WithMessage("missing, or of a type the protocol does not have");
        RuleFor(item => item.IncidentId)
            .Must((item, incidentId) => incidentId > 0 && incidentId <= item.Seq)
            .When(item => item.HasIncidentId)
            .OverridePropertyName("incident_id")
            .WithMessage("0, or above the item's own seq");
        RuleFor(item => item.HasIncidentId)
            .Equal(true)
            .When(item => IsOfAnIncident(item) == true)
            .OverridePropertyName("incident_id")
            .WithMessage("missing in an incident");
        RuleFor(item => item.HasIncidentId)
            .Equal(false)
            .When(item => IsOfAnIncident(item) == false)
            .OverridePropertyName("incident_id")
            .WithMessage("set outside an incident");
    }

    /// <summary>
    /// Whether the item was made in an incident, by its type, and for a status report by the state it names. Null when
    /// the item does not say: an ACK or a NACK has the number by the state after the command, and in the other types
    /// nobody reads it.
    /// </summary>
    private static bool? IsOfAnIncident(Item item) =>
        item.BodyCase switch
        {
            Item.BodyOneofCase.IncidentStart => true,
            Item.BodyOneofCase.IncidentClosed => true,
            Item.BodyOneofCase.Position => true,
            Item.BodyOneofCase.Tamper => true,
            Item.BodyOneofCase.Heartbeat => IsInIncident(item.Heartbeat),
            Item.BodyOneofCase.BatteryDead => IsInIncident(item.BatteryDead),
            Item.BodyOneofCase.Hello => IsInIncident(item.Hello.Report),
            _ => null,
        };

    /// <summary>Null when the report does not name its state.</summary>
    private static bool? IsInIncident(StatusReport? report) =>
        report is null or { State: MachineState.Unspecified }
            ? null
            : report.State == MachineState.Incident;
}
