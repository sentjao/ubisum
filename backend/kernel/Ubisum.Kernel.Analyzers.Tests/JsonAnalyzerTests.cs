namespace Ubisum.Kernel.Analyzers.Tests;

/// <summary>UBI0001, JSON only through <c>WireJson</c> (rule 6, Kernel spec 1.4 item 2; the author, 05.12: "Yes C").</summary>
public class JsonAnalyzerTests : AnalyzerTests<JsonAnalyzer>
{
    [Fact]
    public Task A_new_JsonSerializerOptions_is_refused_in_every_form() =>
        Verify("""
            using System.Text.Json;

            class C
            {
                JsonSerializerOptions Plain() => {|#0:new JsonSerializerOptions()|};
                JsonSerializerOptions TargetTyped() => {|#1:new()|};
                JsonSerializerOptions WithDefaults() => {|#2:new JsonSerializerOptions(JsonSerializerDefaults.Web)|};
                JsonSerializerOptions Copy(JsonSerializerOptions other) => {|#3:new JsonSerializerOptions(other)|};
            }
            """,
            Error(0, "new JsonSerializerOptions"),
            Error(1, "new JsonSerializerOptions"),
            Error(2, "new JsonSerializerOptions"),
            Error(3, "new JsonSerializerOptions"));

    [Fact]
    public Task A_ready_instance_is_refused() =>
        Verify("""
            using System.Text.Json;

            class C
            {
                JsonSerializerOptions Default() => {|#0:JsonSerializerOptions.Default|};
                JsonSerializerOptions Web() => {|#1:JsonSerializerOptions.Web|};
                JsonSerializerOptions Strict() => {|#2:JsonSerializerOptions.Strict|};
            }
            """,
            Error(0, "JsonSerializerOptions.Default"),
            Error(1, "JsonSerializerOptions.Web"),
            Error(2, "JsonSerializerOptions.Strict"));

    [Fact]
    public Task A_JsonSerializer_call_without_options_is_refused() =>
        Verify("""
            using System.Text.Json;
            using static System.Text.Json.JsonSerializer;

            class C
            {
                string Left(object value) => {|#0:JsonSerializer.Serialize(value)|};
                string Null(object value) => {|#1:JsonSerializer.Serialize(value, (JsonSerializerOptions?)null)|};
                string Default(object value) => {|#2:JsonSerializer.Serialize(value, options: default)|};
                int Read(string json) => {|#3:JsonSerializer.Deserialize<int>(json)|};
                string Static(object value) => {|#4:Serialize(value)|};
            }
            """,
            Error(0, "JsonSerializer.Serialize without options"),
            Error(1, "JsonSerializer.Serialize without options"),
            Error(2, "JsonSerializer.Serialize without options"),
            Error(3, "JsonSerializer.Deserialize without options"),
            Error(4, "JsonSerializer.Serialize without options"));

    [Fact]
    public Task A_call_with_given_options_passes() =>
        Verify("""
            using System.Text.Json;

            class C
            {
                string Write(object value, JsonSerializerOptions wire) => JsonSerializer.Serialize(value, wire);
                int Read(string json, JsonSerializerOptions wire) => JsonSerializer.Deserialize<int>(json, options: wire);
            }
            """);

    [Fact]
    public Task An_HTTP_JSON_call_without_options_is_refused() =>
        Verify("""
            using System.Net.Http;
            using System.Net.Http.Json;
            using System.Threading.Tasks;

            class C
            {
                Task<int> Get(HttpClient client) => {|#0:client.GetFromJsonAsync<int>("devices/1")|};
                Task<HttpResponseMessage> Post(HttpClient client) => {|#1:client.PostAsJsonAsync("devices", 1)|};
                Task<int> Read(HttpContent content) => {|#2:content.ReadFromJsonAsync<int>()|};
                HttpContent Create() => {|#3:JsonContent.Create(1)|};
            }
            """,
            Error(0, "HttpClientJsonExtensions.GetFromJsonAsync without options"),
            Error(1, "HttpClientJsonExtensions.PostAsJsonAsync without options"),
            Error(2, "HttpContentJsonExtensions.ReadFromJsonAsync without options"),
            Error(3, "JsonContent.Create without options"));

    [Fact]
    public Task An_HTTP_JSON_call_with_given_options_passes() =>
        Verify("""
            using System.Net.Http;
            using System.Net.Http.Json;
            using System.Text.Json;
            using System.Threading.Tasks;

            class C
            {
                Task<int> Get(HttpClient client, JsonSerializerOptions wire) => client.GetFromJsonAsync<int>("devices/1", wire);
                Task<HttpResponseMessage> Post(HttpClient client, JsonSerializerOptions wire) => client.PostAsJsonAsync("devices", 1, wire);
                Task<int> Read(HttpContent content, JsonSerializerOptions wire) => content.ReadFromJsonAsync<int>(wire);
                HttpContent Create(JsonSerializerOptions wire) => JsonContent.Create(1, options: wire);
            }
            """);

    /// <summary>ASP.NET Core's: without options they take the app's, which the host sets by WireJson.Apply (6.4).</summary>
    [Fact]
    public Task A_same_named_method_of_another_type_passes() =>
        Verify("""
            using System.Text.Json;
            using System.Threading.Tasks;

            namespace Microsoft.AspNetCore.Http
            {
                class HttpResponse;

                static class HttpResponseJsonExtensions
                {
                    public static Task WriteAsJsonAsync<T>(this HttpResponse response, T value, JsonSerializerOptions? options = null) =>
                        Task.CompletedTask;
                }

                class C
                {
                    Task Write(HttpResponse response) => response.WriteAsJsonAsync(1);
                }
            }
            """);

    [Fact]
    public Task The_wire_s_home_is_not_checked() =>
        VerifyIn("Ubisum.Kernel.Wire", """
            using System.Text.Json;

            class C
            {
                JsonSerializerOptions Create() => new JsonSerializerOptions(JsonSerializerOptions.Default);
                string Write(object value) => JsonSerializer.Serialize(value);
            }
            """);

    [Fact]
    public Task Another_Kernel_assembly_is_checked() =>
        VerifyIn("Ubisum.Kernel.Edge", """
            using System.Text.Json;

            class C
            {
                JsonSerializerOptions Create() => {|#0:new JsonSerializerOptions()|};
            }
            """,
            Error(0, "new JsonSerializerOptions"));
}
