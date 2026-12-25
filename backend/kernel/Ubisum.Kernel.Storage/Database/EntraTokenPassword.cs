using Azure.Core;
using Npgsql;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// The Entra token as the password, taken at each physical opening by Npgsql's password provider (Kernel spec 5.7; the
/// author, 19.12: "per opening rather than per time"). Each call asks the credential, which answers from its cache, so
/// no interval is ours to choose. Both ways: Marten has synchronous APIs. The token is never logged.
/// </summary>
public sealed class EntraTokenPassword(TokenCredential credential)
{
    private static readonly TokenRequestContext _request = new([DataSourcePlan.EntraTokenScope]);

    /// <summary>Sets this as the data source's password provider.</summary>
    public NpgsqlDataSourceBuilder ProvideTo(NpgsqlDataSourceBuilder builder) =>
        builder.UsePasswordProvider(Take, TakeAsync);

    /// <summary>For an opening by <see cref="NpgsqlConnection.Open"/>.</summary>
    public string Take(NpgsqlConnectionStringBuilder settings) =>
        credential.GetToken(_request, CancellationToken.None).Token;

    /// <summary>For an opening by <see cref="NpgsqlConnection.OpenAsync(CancellationToken)"/>.</summary>
    public async ValueTask<string> TakeAsync(NpgsqlConnectionStringBuilder settings, CancellationToken cancellationToken) =>
        (await credential.GetTokenAsync(_request, cancellationToken)).Token;
}
