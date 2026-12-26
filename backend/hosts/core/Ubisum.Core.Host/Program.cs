using Ubisum.DeviceConnectivity.Infrastructure;
using Ubisum.Kernel.Diagnostics;
using Ubisum.Kernel.Hosting;
using Ubisum.Kernel.Relays;
using Ubisum.Kernel.Runners.Orleans;

var builder = WebApplication.CreateBuilder(args);
builder.AddKernelTelemetry();

// One silo, its membership in the process's memory. In slice 2, before the first deployment, the membership
// moves to the host's own database (Kernel spec 5.8).
builder.UseOrleans(silo => silo.UseLocalhostClustering());
builder.Services.AddGrainCalls();

builder.AddCapability<DeviceConnectivity>();

var app = builder.Build();
app.MapKernelProbes();
app.MapKernelRelays();
app.Run();
