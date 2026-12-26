using FluentValidation;
using Ubisum.Device.Protocol.V1;
using Ubisum.Kernel.Protobuf;

namespace Ubisum.Gateway.Host;

/// <summary>
/// The reply's <c>fault_ack</c>, when it has one (HLD 6.6): only an acknowledgement carries it, and the device takes it
/// whole or not at all. Left out, it costs nothing but a repeat: the device sends the same lines again.
/// </summary>
internal sealed class FaultAckValidator : AbstractValidator<Reply>
{
    public FaultAckValidator(ProtoSizeValidator sizes)
    {
        RuleFor(reply => reply.FaultAck)
            .Null()
            .When(reply => !reply.HasAckBatch)
            .OverridePropertyName("fault_ack")
            .WithMessage("without ack_batch");
        RuleFor(reply => reply.FaultAck)
            .SetValidator(new ContentValidator(sizes))
            .OverridePropertyName("fault_ack");
    }

    private sealed class ContentValidator : AbstractValidator<FaultAck>
    {
        public ContentValidator(ProtoSizeValidator sizes)
        {
            RuleFor(faultAck => faultAck.RecordId)
                .NotEqual(0u)
                .OverridePropertyName("record_id")
                .WithMessage("missing or 0");
            RuleFor(faultAck => faultAck.FaultIds)
                .NotEmpty()
                .OverridePropertyName("fault_ids")
                .WithMessage("empty");
            RuleForEach(faultAck => faultAck.FaultIds)
                .NotEqual(0u)
                .OverridePropertyName("fault_ids")
                .WithMessage("0");
            RuleFor(faultAck => faultAck)
                .KeepsTheSizeBounds(sizes);
        }
    }
}
