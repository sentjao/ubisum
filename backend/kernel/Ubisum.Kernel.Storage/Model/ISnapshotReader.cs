using System.Diagnostics.CodeAnalysis;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// Reads table rows in the runner's snapshot (Kernel spec 5.3; the author, 27.12), so the rows a decision is made on
/// and its stream's events are of one moment. The runner gives it to the capability's load class, which has no other
/// way to the database.
/// </summary>
public interface ISnapshotReader
{
    /// <summary>
    /// The query's rows, in the order its SQL gives them. The query's columns are the row's constructor parameters, in
    /// their order, <c>device_id</c> for <c>DeviceId</c> (or an alias, <c>as</c>).
    /// </summary>
    /// <typeparam name="TRow">The row, a positional record; it need not be a declared table's.</typeparam>
    /// <param name="sql">
    /// The SQL, with <c>@name</c> for each parameter. A constant, so no value is ever put into its text: anything else
    /// does not compile (CA1857).
    /// </param>
    /// <param name="parameters">
    /// Its properties are the SQL's parameters: <c>new { deviceId }</c> for <c>@deviceId</c>.
    /// </param>
    /// <param name="cancellationToken">The input's handling budget.</param>
    /// <exception cref="InvalidOperationException">
    /// The row has a parameterless constructor, or the query's columns are not its constructor's parameters.
    /// </exception>
    Task<IReadOnlyList<TRow>> ReadAsync<TRow>(
        [ConstantExpected] string sql,
        object parameters,
        CancellationToken cancellationToken);
}
