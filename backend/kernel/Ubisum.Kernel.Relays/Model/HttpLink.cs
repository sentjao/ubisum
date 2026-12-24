using Microsoft.AspNetCore.Http;
using Microsoft.Extensions.Logging;
using Orleans;
using Ubisum.Kernel.Lease;

namespace Ubisum.Kernel.Relays;

/// <summary>One HTTP link as a capability declared it (Kernel spec 1.10).</summary>
/// <param name="Capability">The name of the capability that declared it.</param>
/// <param name="Path">Its path, without <c>/internal</c>.</param>
/// <param name="Current">The version of the body's form the receiver knows (6.6).</param>
/// <param name="Body">The contract type of the body.</param>
/// <param name="MakeRelay">Makes the link's one relay, which its route holds for the process's life.</param>
internal sealed record HttpLink(string Capability, string Path, int Current, Type Body, MakeHttpRelay MakeRelay);

/// <summary>Makes a link's <see cref="HttpRelay{TBody,TGrain,TAnswer}"/>, with its types closed where the link was declared.</summary>
internal delegate RequestDelegate MakeHttpRelay(ICapabilityAdmission admission, IGrainFactory grains, ILogger log);
