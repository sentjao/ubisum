namespace Ubisum.DeviceConnectivity;

/// <summary>What a batch's item numbers come to against the numbers the device has already sent.</summary>
/// <param name="New">
/// The numbers never processed before, each once, in the batch's order: only their items are processed. Empty when the
/// whole batch is a repeat.
/// </param>
/// <param name="Processed">
/// The device's processed numbers with the new ones among them: in rising order, no two ranges overlap or touch.
/// </param>
public sealed record TakenSeqs(
    IReadOnlyList<uint> New,
    IReadOnlyList<SeqRange> Processed);
