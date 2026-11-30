using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Ubisum.Spike.Wolverine;

// A replica of the spike's capability as its own process, the active generation - its gate opened at once - so that a
// scenario can kill it (spike 58, step 2: "one A replica dead", a process killed mid-handover). The composition root
// (1.7). Usage: Ubisum.Spike.Wolverine <connectionString> <schema> <node>. Every event is one stdout line:
// "LOG <level> <category>: <text>", "STARTED <number>" (a slow handler began - it never ends here), "HANDLED <number> <attempt>".
if (args.Length != 3)
{
    Console.Error.WriteLine("usage: Ubisum.Spike.Wolverine <connectionString> <schema> <node>");
    return 2;
}

var logs = new StdoutLogs(Console.Out);
using var host = SpikeHost.Build(args[0], args[1], args[2], logs);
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
