using JasperFx;
using Ubisum.Spike.Wolverine.Capabilities;

// The host of two capabilities as a console only for JasperFx's commands: Ubisum.Spike.Wolverine.Capabilities codegen
// write - the handlers' code pre-generated into Internal/Generated (Kernel spec 1.7, the generated code). The host is never
// started; its databases and its Service Bus are placeholders - generating the handlers' code reads only the configuration.
const string placeholderBus = "Endpoint=sb://localhost;SharedAccessKeyName=RootManageSharedAccessKey;SharedAccessKey=SAS_KEY_VALUE;UseDevelopmentEmulator=true;";
using var configured = CapabilitiesHost.Build(
    CapabilitiesHost.Databases.On("Host=localhost", "codegen"),
    new CapabilityLogs(TimeProvider.System),
    new CapabilitiesHost.ServiceBus(placeholderBus, placeholderBus, "codegen"));
return await configured.RunJasperFxCommands(args);
