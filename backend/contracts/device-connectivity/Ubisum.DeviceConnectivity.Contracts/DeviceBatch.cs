using Ubisum.Kernel.Annotations;

namespace Ubisum.DeviceConnectivity.Contracts;

/// <summary>
/// A device's batch, as the Gateway hands it to Device connectivity once it has checked its signature (HLD 6.3; the
/// author, 27.12). When it was received and its <c>Id</c> are in the message's envelope.
/// </summary>
/// <param name="DeviceId">Whose batch: the key of the device's grain, known without opening the batch.</param>
/// <param name="SignedBatch">
/// The whole COSE_Sign1 message, byte for byte as received: the device's signature is over these bytes, and Evidence
/// keeps them (HLD 9.8). Personal data: a batch says where the device was.
/// </param>
public sealed record DeviceBatch(Guid? DeviceId, [property: PersonalData] byte[]? SignedBatch);

/// <summary>The versions of <see cref="DeviceBatch"/>'s form (Kernel spec 6.6).</summary>
public static class DeviceBatchVersions
{
    /// <summary>The form the class above has.</summary>
    public const int Current = 1;
}
