using System.Globalization;
using JasperFx;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Ubisum.Spike.Wolverine.Capabilities;
using Ubisum.Spike.Wolverine;
using Ubisum.Spike.Wolverine.Capabilities.Incident;
using Wolverine;

// The host of two capabilities as a console: for JasperFx's commands, and as a replica a scenario can kill.
// "codegen write" - the handlers' code pre-generated into Internal/Generated (Kernel spec 1.7, the generated code). The host
// is never started; its databases and its Service Bus are placeholders - generating the handlers' code reads only the
// configuration.
if (args is not ["replica", ..])
{
    const string placeholderBus = "Endpoint=sb://localhost;SharedAccessKeyName=RootManageSharedAccessKey;SharedAccessKey=SAS_KEY_VALUE;UseDevelopmentEmulator=true;";
    using var configured = CapabilitiesHost.Build(
        CapabilitiesHost.Databases.On("Host=localhost", "codegen"),
        new CapabilityLogs(TimeProvider.System),
        new CapabilitiesHost.ServiceBus(placeholderBus, placeholderBus, "codegen"));
    return await configured.RunJasperFxCommands(args);
}

// A replica of the host whose Incident's handling is held around its commit (spike 58, items (1) and (2); CommitHold):
// Incident's gate opened, Evidence's left closed; the incidents reported one by one, as its edge would. Usage:
// replica <hostDb> <incidentDb> <evidenceDb> <busConnection> <busManagement> <topic> <holds> <staleNodeSeconds|default>,
// where <holds> is "<number>:<BeforeCommit|AfterCommit>[,...]". Its stdout: "OPEN", then "HELD <number> <phase>" for
// each hold - and it stays there until the scenario kills it.
if (args.Length != 9)
{
    Console.Error.WriteLine("usage: replica <hostDb> <incidentDb> <evidenceDb> <busConnection> <busManagement> <topic> <holds> <staleNodeSeconds|default>");
    return 2;
}

var holds = args[7].Split(',').Select(hold => hold.Split(':')).ToDictionary(
    hold => int.Parse(hold[0], CultureInfo.InvariantCulture), hold => Enum.Parse<CommitHold.Phase>(hold[1]));
TimeSpan? staleNodeTimeout = args[8] == "default" ? null : TimeSpan.FromSeconds(int.Parse(args[8], CultureInfo.InvariantCulture));
using var host = CapabilitiesHost.Build(
    new CapabilitiesHost.Databases(args[1], args[2], args[3]),
    new CapabilityLogs(TimeProvider.System),
    new CapabilitiesHost.ServiceBus(args[4], args[5], args[6]),
    commitHold: new CommitHold(holds, (number, phase) => Report($"HELD {number} {phase}")),
    staleNodeTimeout: staleNodeTimeout);
await host.StartAsync();
await host.Services.GetRequiredService<Gates>().For(CapabilitiesHost.IncidentQueue).OpenAsync();
Report("OPEN");
foreach (var number in holds.Keys)
{
    await host.Services.GetRequiredService<IMessageBus>().PublishAsync(new IncidentReported(number));
}

await Task.Delay(Timeout.Infinite);
return 0;

static void Report(string line)
{
    Console.Out.WriteLine(line);
    Console.Out.Flush();
}
