namespace Ubisum.DeviceConnectivity;

/// <summary>
/// Item numbers of one device that follow each other without a hole, both ends included (HLD 6.8). A single number is
/// a range whose first and last are equal.
/// </summary>
public readonly record struct SeqRange(uint First, uint Last)
{
    public static SeqRange Of(uint seq) =>
        new(seq, seq);

    public bool Contains(uint seq) =>
        First <= seq && seq <= Last;
}
