using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Orleans;

namespace Ubisum.Kernel.Runners.Orleans.Tests;

/// <summary>One call through a grain on a real silo, there and back (Kernel spec 2.8 path 2).</summary>
public sealed class GrainCallTests
{
    [Fact]
    public async Task A_message_goes_in_and_its_answer_or_exception_comes_back()
    {
        using var host = LocalSilo.Build(services => services.AddSingleton<ReceivedMessages>());
        await host.StartAsync(TestContext.Current.CancellationToken);
        var grain = host.Services.GetRequiredService<IGrainFactory>().GetGrain<IDoorGrain>(Guid.NewGuid());

        var answer = await grain.AnswerWithNoteAsync(Messages.Full);
        var failure = await Assert.ThrowsAsync<TransientHandlingException>(() => grain.ThrowTransientAsync(Messages.Full));

        Assert.Equal(new HandlingResult.AlreadySo("дверь"), answer);
        var cause = Assert.IsType<TimeoutException>(failure.InnerException);
        Assert.Equal("the connection to the database timed out", cause.Message);
        var received = Assert.Single(host.Services.GetRequiredService<ReceivedMessages>().All);
        Messages.AssertSame(Messages.Full, received);
        Assert.NotSame(Messages.Full.Body, received.Body);
        await host.StopAsync(TestContext.Current.CancellationToken);
    }
}
