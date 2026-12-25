namespace Ubisum.Kernel.Protobuf;

/// <summary>
/// One bound of the .proto broken by one value of a message (Kernel spec 6.9). It never holds the value: a violation
/// goes to the logs and to a support task.
/// </summary>
/// <param name="Path">The value's path from the message's root by the .proto's names: <c>items[2].heartbeat.counters</c>.</param>
/// <param name="Rule">The broken bound as the .proto writes it: <c>repeated.max_items = 64</c>.</param>
public sealed record SizeViolation(string Path, string Rule);
