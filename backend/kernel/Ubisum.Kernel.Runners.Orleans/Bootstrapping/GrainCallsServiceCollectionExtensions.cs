using System.Text.Json;
using Microsoft.Extensions.DependencyInjection;
using Orleans.Serialization;
using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Runners.Orleans;

/// <summary>Registers how a grain call travels (Kernel spec 2.8 path 2).</summary>
public static class GrainCallsServiceCollectionExtensions
{
    /// <summary>
    /// The bodies and the answer as JSON with the one configuration, <see cref="WireJson.Options"/>, and every exception
    /// whole: its type, message, stack and inner exceptions, though not its class's own properties. Once per host, however
    /// often it is asked for; beside <c>UseOrleans</c>, in any order.
    /// </summary>
    public static IServiceCollection AddGrainCalls(this IServiceCollection services)
    {
        ArgumentNullException.ThrowIfNull(services);
        if (services.Any(service => service.ImplementationType == typeof(HandlingResultTypeFilter)))
        {
            return services;
        }

        services.AddSerializer(serializer => serializer
            .AddJsonSerializer(JsonCarried.IsContract, WireJson.Options)
            .AddJsonSerializer(JsonCarried.IsHandlingResult, WireJson.Options));
        services.Configure<JsonCodecOptions>(UseWireEncoder);
        services.AddSingleton<ITypeFilter, HandlingResultTypeFilter>();
        services.Configure<ExceptionSerializationOptions>(options => options.SupportedExceptionTypeFilter = _ => true);
        return services;
    }

    /// <summary>Orleans makes the writer itself, so the encoder is given to it too: the options' own would not be used.</summary>
    private static void UseWireEncoder(JsonCodecOptions options) =>
        options.WriterOptions = new JsonWriterOptions { Encoder = WireJson.Options.Encoder };
}
