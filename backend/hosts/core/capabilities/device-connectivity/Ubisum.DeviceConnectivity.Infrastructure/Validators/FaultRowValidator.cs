using FluentValidation;
using Ubisum.Device.Protocol.V1;

namespace Ubisum.DeviceConnectivity.Infrastructure;

/// <summary>
/// What a FAULT_REPORT's row cannot do without (HLD 6.5). Its detail is not here: without it the row is still good. A kind
/// this version does not know is a kind too.
/// </summary>
internal sealed class FaultRowValidator : AbstractValidator<FaultRow>
{
    public FaultRowValidator()
    {
        RuleFor(row => row.FaultId)
            .NotEqual(0u)
            .OverridePropertyName("fault_id")
            .WithMessage("missing or 0");
        RuleFor(row => row.HasKind)
            .Equal(true)
            .OverridePropertyName("kind")
            .WithMessage("missing");
        RuleFor(row => row.HasCount)
            .Equal(true)
            .OverridePropertyName("count")
            .WithMessage("missing");
    }
}
