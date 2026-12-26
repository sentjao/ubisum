using Google.Protobuf;

namespace Ubisum.Gateway.Host;

/// <summary>
/// The batch a reply answers: what every reply repeats, so that the device knows the reply is about this batch of its
/// own (HLD 6.6, BF-24).
/// </summary>
/// <param name="Version">
/// The batch's own <c>v</c>, also when we do not support it; our own version when the batch has none (HLD 6.7).
/// </param>
/// <param name="DeviceId">
/// The batch's <c>kid</c>, not the <c>device_id</c> inside it: when the two differ, the real sender must recognise its
/// refusal (HLD 6.6).
/// </param>
/// <param name="BatchId">The batch's number, <c>batch_id</c>.</param>
/// <param name="Digest">The first 16 bytes of the SHA-256 over the batch's header, payload and signature (HLD 6.6).</param>
internal sealed record AnsweredBatch(
    uint Version,
    Guid DeviceId,
    uint BatchId,
    ByteString Digest);
