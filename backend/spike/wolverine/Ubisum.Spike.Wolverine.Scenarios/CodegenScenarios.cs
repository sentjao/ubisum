using System.Diagnostics;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Wolverine;
using Wolverine.Runtime;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>
/// Spike 58, point (5) - the handlers' code pre-generated (the author, 30.11: "like protobuf and like SVC utils"). In the
/// build that compiled it in (CI: "codegen write", then <c>-p:CodegenMode=Static</c>) Wolverine loads the handler from
/// this assembly and compiles nothing at runtime, so the first message of a process costs what any other does. Measured
/// before (TypeLoadMode.Dynamic, its default): the first <c>Ping</c> of a process 1.3-1.5 s here, 1.3-2.6 s on the
/// author's machine - Roslyn compiling the handler's adaptor at its first use.
/// </summary>
[Collection(SpikeDatabaseCollection.Name)]
public sealed class CodegenScenarios(SpikeDatabase database, ITestOutputHelper output)
{
    [Fact]
    public async Task InTheStaticBuildTheFirstMessageOfAProcessCompilesNothing()
    {
        Assert.SkipUnless(SpikeHost.PreGeneratedCode, "only in the build with the pre-generated code (CI: -p:CodegenMode=Static)");
        using var a = SpikeHost.Build(database.ConnectionString, database.NewSchema(), "A");
        await a.StartAsync(CancellationToken.None);
        await a.Services.GetRequiredService<ListenerGate>().OpenAsync();

        var sent = Stopwatch.StartNew();
        await a.Services.GetRequiredService<IMessageBus>().PublishAsync(new Ping(1));
        var log = a.Services.GetRequiredService<HandledLog>();
        while (log.Handled.Count < 1 && sent.Elapsed < TimeSpan.FromSeconds(10))
        {
            await Task.Delay(TimeSpan.FromMilliseconds(5), CancellationToken.None);
        }

        var handler = ((WolverineRuntime)a.Services.GetRequiredService<IWolverineRuntime>()).Handlers.HandlerFor(typeof(Ping))!.GetType();
        output.WriteLine($"the first Ping handled {sent.ElapsedMilliseconds} ms after its send, by {handler.FullName} from {handler.Assembly.GetName().Name}");
        Assert.Single(log.Handled);
        Assert.Equal(typeof(Ping).Assembly, handler.Assembly);
        Assert.InRange(sent.Elapsed, TimeSpan.Zero, TimeSpan.FromMilliseconds(500));
    }
}
