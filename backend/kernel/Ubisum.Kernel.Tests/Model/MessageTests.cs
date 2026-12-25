using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Tests;

/// <summary>The message and its envelope (Kernel spec 2.1, 2.2).</summary>
public sealed class MessageTests
{
    private static readonly Guid _deviceId = new("3f2a9c1e-7b4d-4e8a-9c21-5d6f0a1b2c3d");
    private static readonly MessageId _batchId = Ids.DeviceBatch(_deviceId, 1042);
    private static readonly DateTimeOffset _received = new(2026, 12, 6, 9, 15, 30, 123, TimeSpan.Zero);
    private static readonly Actor _device = new Actor.Device(_deviceId);

    private sealed record Heartbeat(int Battery);

    private static Message<Heartbeat> Origin() => new(_batchId, _batchId, _batchId, _received, _device, new Heartbeat(87));

    private static Message<Heartbeat> Derived()
    {
        var id = Ids.Derived(_batchId, "device-connectivity", typeof(Heartbeat).FullName!, 0);
        return new Message<Heartbeat>(id, _batchId, _batchId, _received, _device, new Heartbeat(87));
    }

    [Fact]
    public void An_origin_is_its_own_cause() => Assert.True(Origin().IsOrigin);

    [Fact]
    public void A_derived_message_is_not_an_origin() => Assert.False(Derived().IsOrigin);

    [Fact]
    public void Every_instance_is_a_message_of_its_body()
    {
        Message message = Origin();

        var typed = Assert.IsType<Message<Heartbeat>>(message);
        Assert.Equal(87, typed.Body.Battery);
    }

    [Fact]
    public void Nothing_is_parked_by_default() => Assert.Empty(Origin().ParkedParts);

    [Fact]
    public void Only_an_owner_action_carries_a_request_hash() => Assert.Null(Origin().RequestHash);

    [Fact]
    public void A_copy_keeps_the_request_hash_and_the_parked_parts()
    {
        var hash = new byte[32];
        var parked = Origin() with { RequestHash = hash, ParkedParts = ["items[2]"] };

        var copy = parked with { Body = new Heartbeat(86) };

        Assert.Same(hash, copy.RequestHash);
        Assert.Equal(["items[2]"], copy.ParkedParts);
    }

    [Fact]
    public void ReceivedAt_off_UTC_is_refused()
    {
        var local = new DateTimeOffset(2026, 12, 6, 11, 15, 30, TimeSpan.FromHours(2));

        Assert.Throws<ArgumentException>(() => new Message<Heartbeat>(_batchId, _batchId, _batchId, local, _device, new Heartbeat(87)));
    }

    [Fact]
    public void ReceivedAt_off_UTC_is_refused_in_a_copy_too()
    {
        var local = new DateTimeOffset(2026, 12, 6, 11, 15, 30, TimeSpan.FromHours(2));

        Assert.Throws<ArgumentException>(() => Origin() with { ReceivedAt = local });
    }

    [Fact]
    public void A_missing_actor_is_refused() =>
        Assert.Throws<ArgumentNullException>(() => new Message<Heartbeat>(_batchId, _batchId, _batchId, _received, null!, new Heartbeat(87)));

    [Fact]
    public void A_missing_id_is_refused_in_a_copy_too() =>
        Assert.Throws<ArgumentNullException>(() => Origin() with { CausationId = null! });
}
