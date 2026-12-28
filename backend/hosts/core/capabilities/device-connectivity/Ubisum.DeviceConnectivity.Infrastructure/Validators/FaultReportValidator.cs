using FluentValidation;
using Ubisum.Device.Protocol.V1;

namespace Ubisum.DeviceConnectivity.Infrastructure;

/// <summary>
/// What a FAULT_REPORT cannot do without (HLD 6.5, 6.6): the number of its fault record, by which its lines are stored
/// and acknowledged, and a line. To be asked once its bad parts are left out.
/// </summary>
internal sealed class FaultReportValidator : AbstractValidator<FaultReport>
{
    public FaultReportValidator()
    {
        RuleFor(report => report.RecordId)
            .NotEqual(0u)
            .OverridePropertyName("fault_report.record_id")
            .WithMessage("missing or 0");
        RuleFor(report => report)
            .Must(HasLine)
            .OverridePropertyName("fault_report")
            .WithMessage("without a good line");
    }

    private static bool HasLine(FaultReport report) =>
        report.Rows.Count > 0 || report.Accumulators is not null || report.Degraded is not null;
}
