using System.Security.Cryptography;
using System.Security.Cryptography.Cose;
using Google.Protobuf;
using Ubisum.Device.Protocol.V1;

namespace Ubisum.DeviceConnectivity.Infrastructure;

/// <summary>Takes a batch's items out of its signed message (HLD 6.3); pure.</summary>
internal static class SignedBatch
{
    private static readonly uint _itemTag =
        WireFormat.MakeTag(Batch.ItemsFieldNumber, WireFormat.WireType.LengthDelimited);

    /// <summary>
    /// The bytes of each item, not read yet: <c>Batch.Parser</c> would refuse the whole batch for one bad item. The
    /// signature is not checked again: only the Gateway reaches the Core, and it has checked it.
    /// </summary>
    /// <param name="signed">The COSE_Sign1 message, as the device sent it.</param>
    public static IReadOnlyList<ByteString> TakeItems(byte[] signed)
    {
        var payload = CoseMessage.DecodeSign1(signed).Content
            ?? throw new CryptographicException("The signed batch carries no payload.");
        var input = new CodedInputStream(payload.ToArray());
        var items = new List<ByteString>();
        uint tag;
        while ((tag = input.ReadTag()) != 0)
        {
            if (tag == _itemTag)
            {
                items.Add(input.ReadBytes());
            }
            else
            {
                input.SkipLastField();
            }
        }

        return items;
    }
}
