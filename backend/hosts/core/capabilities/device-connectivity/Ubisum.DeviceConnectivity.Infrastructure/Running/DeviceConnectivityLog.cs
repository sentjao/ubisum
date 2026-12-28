using Microsoft.Extensions.Logging;
using Ubisum.Device.Protocol.V1;

namespace Ubisum.DeviceConnectivity.Infrastructure;

/// <summary>
/// Device connectivity's log lines (Kernel spec 8.1 item 2), each its own <c>EventId</c> in 5000-5099. A method's name
/// ends with its level.
/// </summary>
internal static partial class DeviceConnectivityLog
{
    /// <summary>A valid item of a type this version has no code for (<see cref="ItemTypes"/>).</summary>
    [LoggerMessage(EventId = 5000, Level = LogLevel.Warning,
        Message = "The device {DeviceId} sent the item {Seq}, a {ItemType}, which this version does not handle; "
                  + "acknowledged, its content not kept")]
    public static partial void ItemNotHandledWarn(
        this ILogger log,
        Guid deviceId,
        uint seq,
        Item.BodyOneofCase itemType);

    /// <summary>
    /// A bad item: a bug of the firmware or of the protocol (HLD 6.5). In the place of a support task until Support is
    /// there. The reason names the fields and never their values.
    /// </summary>
    [LoggerMessage(EventId = 5001, Level = LogLevel.Warning,
        Message = "The device {DeviceId} sent the item {Seq}, number {ItemIndex} in its batch from 0, which cannot be "
                  + "processed ({Reason}); acknowledged and kept in the quarantine")]
    public static partial void ItemQuarantinedWarn(
        this ILogger log,
        Guid deviceId,
        uint seq,
        int itemIndex,
        string reason);

    /// <summary>
    /// Bad parts of a good item: a bug of the firmware too (HLD 6.5). In the place of a support task until Support is
    /// there; for a bad firmware version that task is Normal (HLD 4.18). It names the fields, and the value of none but
    /// the version.
    /// </summary>
    [LoggerMessage(EventId = 5002, Level = LogLevel.Warning,
        Message = "The device {DeviceId} sent the item {Seq}, number {ItemIndex} in its batch from 0, with bad parts "
                  + "({LeftOut}); the rest of the item is processed, and the item as it came is kept in the "
                  + "quarantine")]
    public static partial void PartsLeftOutWarn(
        this ILogger log,
        Guid deviceId,
        uint seq,
        int itemIndex,
        string leftOut);
}
