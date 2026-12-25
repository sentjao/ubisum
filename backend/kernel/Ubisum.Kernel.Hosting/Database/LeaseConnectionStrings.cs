using System.Diagnostics;
using Azure.Core;
using Npgsql;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// The lease's connection string, before the lease's own settings over it (Kernel spec 5.7; the author, 19.12): the
/// capability's database under its runtime role, as its data source has it. In the EntraToken mode with <b>one token,
/// taken at start</b>, as its password: the lease's connection is opened once in a process's life (its loss is fatal),
/// its retries are bounded by the start probe (minutes), and a token lives for hours. So <c>Ubisum.Kernel.Lease</c>
/// knows nothing of tokens. The token is never logged.
/// </summary>
/// <param name="credentials">The capability's identity's credential: Azure's, or a test's.</param>
internal sealed class LeaseConnectionStrings(IDatabaseCredentials credentials)
{
    private static readonly TokenRequestContext _request = new([DataSourcePlan.EntraTokenScope]);

    /// <summary>The capability's runtime connection string; in the EntraToken mode the credential is asked once here.</summary>
    public async Task<string> ForAsync(CapabilityDatabase database, CancellationToken cancellationToken)
    {
        var configured = DataSourcePlan.ConnectionString(database);
        switch (database.Authentication)
        {
            case DatabaseAuthenticationMode.Password:
                return configured;

            case DatabaseAuthenticationMode.EntraToken:
                var token = await credentials.For(database.ClientId!).GetTokenAsync(_request, cancellationToken);
                return new NpgsqlConnectionStringBuilder(configured) { Password = token.Token }.ConnectionString;

            default:
                throw new UnreachableException();
        }
    }
}
