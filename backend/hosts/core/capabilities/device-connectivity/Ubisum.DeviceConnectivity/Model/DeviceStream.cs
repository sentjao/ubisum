namespace Ubisum.DeviceConnectivity;

/// <summary>
/// The state of the device's own stream (HLD 9.5): nothing yet. The stream's first event comes with slice 2 (the author,
/// 27.12); until then every batch finds the stream empty.
/// </summary>
public sealed record DeviceState;

/// <summary>An event of the device's own stream: none yet, as for <see cref="DeviceState"/>.</summary>
public abstract record DeviceEvent;
