using Ubisum.Kernel.Testing;
using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Runners.Tests;

/// <summary>The tests' inputs, each with its own <c>Id</c>.</summary>
internal static class Inputs
{
    public static Message<Counted> Fact(int by)
    {
        var id = Ids.TimerFire(Guid.NewGuid());
        return new(id, id, id, DateTimeOffset.UnixEpoch, Actor.System.Instance, new Counted(by));
    }
}
