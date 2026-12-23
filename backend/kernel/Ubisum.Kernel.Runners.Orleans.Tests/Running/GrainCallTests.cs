using System.Net;
using System.Net.Sockets;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;
using Orleans;
using Orleans.Hosting;

namespace Ubisum.Kernel.Runners.Orleans.Tests;

/// <summary>One call through a grain on a real silo, there and back (Kernel spec 2.8 path 2).</summary>
public sealed class GrainCallTests
{
    [Fact]
    public async Task A_message_goes_in_and_its_answer_or_exception_comes_back()
    {
        using var host = Silo();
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

    private static IHost Silo()
    {
        var builder = Host.CreateEmptyApplicationBuilder(null);
        builder.Logging.SetMinimumLevel(LogLevel.Warning);
        builder.Services.AddSingleton<ReceivedMessages>().AddGrainCalls();
        builder.UseOrleans(silo => silo.UseLocalhostClustering(FreePort(), FreePort()));
        return builder.Build();
    }

    private static int FreePort()
    {
        using var listener = new TcpListener(IPAddress.Loopback, 0);
        listener.Start();
        return ((IPEndPoint)listener.LocalEndpoint).Port;
    }
}
