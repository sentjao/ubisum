using FluentValidation;
using Google.Protobuf;
using Ubisum.Kernel.Protobuf;

namespace Ubisum.Gateway.Host;

/// <summary>The .proto's size bounds as one FluentValidation rule, never typed again in a validator (HLD 14.2).</summary>
internal static class SizeBoundsExtensions
{
    public static void KeepsTheSizeBounds<T>(
        this IRuleBuilderInitial<T, T> message,
        ProtoSizeValidator sizes)
        where T : IMessage =>
        message.Custom((value, context) =>
            sizes
                .Validate(value)
                .ToList()
                .ForEach(violation => context.AddFailure(violation.Path, violation.Rule)));
}
