using JasperFx;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Ubisum.Spike.Wolverine;
using Wolverine;

// A replica of the spike's capability as its own process, the active generation - its gate opened at once - so that a
// scenario can kill it (spike 58, step 2: "one A replica dead", a process killed mid-handover). The composition root
// (1.7). Usage: Ubisum.Spike.Wolverine <connectionString> <schema> <node> [Balanced|Solo] (Solo only in spike 58, item (5)). Every event is one stdout line:
// "LOG <level> <category>: <text>", "STARTED <number>" (a slow handler began - it never ends here), "HANDLED <number> <attempt>".
// Or: Ubisum.Spike.Wolverine codegen write - the handlers' code pre-generated into Internal/Generated (below).
// "codegen write" and the other JasperFx commands (Kernel spec 1.7, the generated code): the same host, never started;
// its connection string, schema and node are placeholders - generating the handlers' code reads only the configuration.
if (args is ["codegen", ..])
{
    using var configured = SpikeHost.Build("Host=localhost;Database=codegen", "codegen", "codegen");
    return await configured.RunJasperFxCommands(args);
}

if (args.Length is not (3 or 4))
{
    Console.Error.WriteLine("usage: Ubisum.Spike.Wolverine <connectionString> <schema> <node> [Balanced|Solo]");
    return 2;
}

var logs = new StdoutLogs(Console.Out);
var mode = args.Length == 4 ? Enum.Parse<DurabilityMode>(args[3]) : DurabilityMode.Balanced;
using var host = SpikeHost.Build(args[0], args[1], args[2], logs, mode: mode);
await host.StartAsync();
await host.Services.GetRequiredService<ListenerGate>().OpenAsync();
logs.Write("OPEN");

var handled = host.Services.GetRequiredService<HandledLog>();
var reported = (Started: 0, Handled: 0);
while (true)
{
    var started = handled.StartedSlow;
    for (var i = reported.Started; i < started.Count; i++)
    {
        logs.Write($"STARTED {started[i].Number}");
    }

    var done = handled.Handled;
    for (var i = reported.Handled; i < done.Count; i++)
    {
        logs.Write($"HANDLED {done[i].Number} {done[i].Attempt}");
    }

    reported = (started.Count, done.Count);
    await Task.Delay(TimeSpan.FromMilliseconds(50));
}
