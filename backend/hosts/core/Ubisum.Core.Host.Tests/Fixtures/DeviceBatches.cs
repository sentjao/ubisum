using System.Security.Cryptography;
using System.Security.Cryptography.Cose;
using Google.Protobuf;
using Ubisum.Device.Protocol.V1;
using Ubisum.DeviceConnectivity.Contracts;
using Ubisum.Kernel;
using Ubisum.Kernel.Wire;

namespace Ubisum.Core.Host.Tests;

/// <summary>
/// A test's batches, as the Gateway hands them to the Core. Signed as a device signs (HLD 6.3), but by a key of the run:
/// the Core does not check the signature again. Not the protocol's samples, whose one device the tests would share.
/// </summary>
internal static class DeviceBatches
{
    private static readonly ECDsa _key = ECDsa.Create(ECCurve.NamedCurves.nistP256);

    private static readonly DateTimeOffset _receivedAt = new(2026, 12, 27, 15, 30, 0, TimeSpan.Zero);

    public static Message<DeviceBatch> Of(Guid device, uint batchId, params Item[] items)
    {
        var batch = new Batch
        {
            V = 1,
            DeviceId = ByteString.CopyFrom(device.ToBigEndianBytes()),
            BatchId = batchId,
            Items = { items },
        };
        var id = Ids.DeviceBatch(device, batchId);
        return new Message<DeviceBatch>(
            id,
            id,
            id,
            _receivedAt,
            new Actor.Device(device),
            new DeviceBatch(device, Sign(batch)));
    }

    private static byte[] Sign(Batch batch) =>
        CoseSign1Message.SignEmbedded(batch.ToByteArray(), new CoseSigner(_key, HashAlgorithmName.SHA256));
}
