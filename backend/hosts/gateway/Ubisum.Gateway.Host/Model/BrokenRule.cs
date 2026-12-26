namespace Ubisum.Gateway.Host;

/// <summary>
/// One rule of the device's contract that a reply breaks. It never holds the field's value: it goes to the logs.
/// </summary>
/// <param name="Field">The field's path by the .proto's names: <c>fault_ack.fault_ids[2]</c>.</param>
/// <param name="Rule">What the rule asks, or what is wrong: <c>bytes.len = 16</c>, <c>missing or 0</c>.</param>
internal sealed record BrokenRule(string Field, string Rule);
