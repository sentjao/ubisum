using System.Security.Cryptography;
using System.Security.Cryptography.Cose;
using Ubisum.Device.Protocol.V1;

namespace Ubisum.DeviceConnectivity.Infrastructure;

/// <summary>Takes a batch out of its signed message (HLD 6.3); pure.</summary>
internal static class SignedBatch
{
    /// <summary>The signature is not checked again: only the Gateway reaches the Core, and it has checked it.</summary>
    /// <param name="signed">The COSE_Sign1 message, as the device sent it.</param>
    public static Batch Open(byte[] signed)
    {
        var payload = CoseMessage.DecodeSign1(signed).Content
            ?? throw new CryptographicException("The signed batch carries no payload.");
        return Batch.Parser.ParseFrom(payload.Span);
    }
}
