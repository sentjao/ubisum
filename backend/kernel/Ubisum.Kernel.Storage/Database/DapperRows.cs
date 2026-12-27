using System.Data;
using Dapper;
using Npgsql;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// The Kernel's one call of Dapper (Kernel spec 5.1), which makes rows of a query's columns. Dapper's settings belong to
/// the whole process, so they are set here, once, before the first call.
/// </summary>
internal static class DapperRows
{
    static DapperRows()
    {
        DefaultTypeMap.MatchNamesWithUnderscores = true;   // device_id is the row's DeviceId
        SqlMapper.AddTypeHandler(new TimestampHandler());
        SqlMapper.AddTypeHandler(new LongArrayHandler());
    }

    public static async Task<IReadOnlyList<TRow>> ReadAsync<TRow>(
        NpgsqlTransaction transaction,
        string sql,
        object parameters,
        CancellationToken cancellationToken)
    {
        var command = new CommandDefinition(sql, parameters, transaction, cancellationToken: cancellationToken);
        var rows = await transaction.Connection!.QueryAsync<TRow>(command);
        return rows.AsList();
    }

    /// <summary>Npgsql gives a <c>timestamptz</c> as a UTC <see cref="DateTime"/>, and Dapper does not convert it.</summary>
    private sealed class TimestampHandler : SqlMapper.TypeHandler<DateTimeOffset>
    {
        public override DateTimeOffset Parse(object value) =>
            new((DateTime)value);

        public override void SetValue(IDbDataParameter parameter, DateTimeOffset value) =>
            parameter.Value = value;
    }

    /// <summary>Npgsql calls a <c>bigint[]</c> column an <see cref="Array"/>, which Dapper finds in no constructor.</summary>
    private sealed class LongArrayHandler : SqlMapper.TypeHandler<long[]>
    {
        public override long[] Parse(object value) =>
            (long[])value;

        public override void SetValue(IDbDataParameter parameter, long[]? value) =>
            parameter.Value = value;
    }
}
