using FluentValidation;
using Ubisum.Device.Protocol.V1;
using Ubisum.Kernel.Protobuf;

namespace Ubisum.Gateway.Host;

/// <summary>
/// The reply's core (HLD 6.6), without which the device takes nothing of the reply: the version, the device and the
/// batch it answers, exactly one outcome, and every size bound of the .proto. A field that is not set reads as 0.
/// </summary>
internal sealed class ReplyCoreValidator : AbstractValidator<Reply>
{
    public ReplyCoreValidator(ProtoSizeValidator sizes)
    {
        RuleFor(reply => reply.V)
            .NotEqual(0u)
            .OverridePropertyName("v")
            .WithMessage("missing or 0");
        RuleFor(reply => reply.HasDeviceId)
            .Equal(true)
            .OverridePropertyName("device_id")
            .WithMessage("missing");
        RuleFor(reply => reply.HasBatchDigest)
            .Equal(true)
            .OverridePropertyName("batch_digest")
            .WithMessage("missing");
        RuleFor(reply => reply)
            .Must(HaveOneOutcome)
            .OverridePropertyName("ack_batch, refused_batch, deferred_batch")
            .WithMessage("not exactly one of them");
        RuleFor(reply => reply.HasRefusalReason)
            .Equal(reply => reply.HasRefusedBatch)
            .OverridePropertyName("refusal_reason")
            .WithMessage("without refused_batch, or missing with it");
        RuleFor(reply => reply)
            .KeepsTheSizeBounds(sizes);
    }

    private static bool HaveOneOutcome(Reply reply)
    {
        bool[] outcomes = [reply.HasAckBatch, reply.HasRefusedBatch, reply.HasDeferredBatch];
        return outcomes.Count(isSet => isSet) == 1;
    }
}
