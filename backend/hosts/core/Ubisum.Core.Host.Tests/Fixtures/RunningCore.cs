using System.Collections.Concurrent;
using System.Net.Http.Json;
using Microsoft.Extensions.Logging;
using Ubisum.Device.Protocol.V1;
using Ubisum.DeviceConnectivity.Contracts;
using Ubisum.Kernel;
using Ubisum.Kernel.Edge;
using Ubisum.Kernel.Testing;
using Ubisum.Kernel.Wire;

namespace Ubisum.Core.Host.Tests;

/// <summary>
/// One running Core and one database for the whole run (the author, 27.12). Nothing is cleaned between the tests: each
/// has a device of its own, from <see cref="NewDeviceAsync"/>, and looks only at that device's rows.
/// </summary>
public sealed class RunningCore : IAsyncLifetime
{
    private readonly PostgreSqlServer _server = new();

    private readonly WarningsLog _warnings = new();

    private CoreHost? _core;

    private TestDatabase? _database;

    /// <summary>Calls the Core over HTTP, in memory.</summary>
    public HttpClient Caller { get; private set; } = null!;

    private TestDatabase Database => _database!;

    public async ValueTask InitializeAsync()
    {
        await _server.InitializeAsync();
        _database = await _server.CreateCapabilityAsync("device-connectivity");
        await ExecuteAsync("create table test_devices (device_id uuid primary key)");
        _core = new CoreHost(_server, _warnings);
        Caller = _core.CreateClient();
    }

    public async ValueTask DisposeAsync()
    {
        Caller.Dispose();
        await _core!.DisposeAsync();
        await _server.DisposeAsync();
    }

    /// <summary>
    /// A device no other test has: its number is reserved in the tests' own table, and one already there is drawn again.
    /// Nothing is written to the Core's tables, so a device's first batch is a new device's.
    /// </summary>
    public async Task<Guid> NewDeviceAsync()
    {
        while (true)
        {
            var device = Guid.NewGuid();
            if (await ExecuteAsync($"insert into test_devices values ('{device}') on conflict do nothing") == 1)
            {
                return device;
            }
        }
    }

    /// <summary>Sends the Core a batch by its internal route, as the Gateway does.</summary>
    /// <returns>The answer's status and body.</returns>
    public async Task<(int Status, string Body)> SendAsync(Message<DeviceBatch> batch)
    {
        using var request = new HttpRequestMessage(HttpMethod.Post, "/internal/device/batch");
        request.Content = JsonContent.Create(batch.Body, options: WireJson.Options);
        request.Headers.SetEnvelope(batch, DeviceBatchVersions.Current);
        using var response = await Caller.SendAsync(request, TestContext.Current.CancellationToken);
        return ((int)response.StatusCode, await response.Content.ReadAsStringAsync(TestContext.Current.CancellationToken));
    }

    /// <summary>The device's row as PostgreSQL writes it, <c>{1,5}</c>; nothing without a row.</summary>
    public Task<List<string>> RangesOfAsync(Guid device) =>
        Database.ColumnAsync($"select ranges::text from processed_ranges where device_id = '{device}'");

    /// <summary>The contents of the device's FAULT_REPORT lines, by record and line number.</summary>
    public async Task<List<FaultReport>> FaultReportLinesOfAsync(Guid device)
    {
        var contents = await Database.ColumnAsync(
            $"select content::text from fault_report_lines where device_id = '{device}' "
            + "order by record_id, fault_id");
        return contents
            .Select(FaultReport.Parser.ParseJson)
            .ToList();
    }

    /// <summary>
    /// The device's quarantined items by their place in the batch: the place, the number if there is one, the reason and
    /// the content.
    /// </summary>
    public Task<List<string>> QuarantineOfAsync(Guid device) =>
        Database.ColumnAsync(
            "select concat_ws(' | ', item_index, seq, reason, content) from quarantined_items "
            + $"where device_id = '{device}' order by received_at, item_index");

    /// <summary>The Core's warnings that name the device.</summary>
    public IReadOnlyList<string> WarningsOf(Guid device) =>
        _warnings.Of(device);

    private async Task<int> ExecuteAsync(string sql)
    {
        await using var connection = await Database.OpenAsAdminAsync();
        await using var command = connection.CreateCommand();
        command.CommandText = sql;
        return await command.ExecuteNonQueryAsync(TestContext.Current.CancellationToken);
    }
}

/// <summary>Keeps the warnings of the whole run; a test finds its own by its device.</summary>
internal sealed class WarningsLog : ILoggerProvider, ILogger
{
    private readonly ConcurrentQueue<string> _lines = new();

    public IReadOnlyList<string> Of(Guid device) =>
        _lines
            .Where(line => line.Contains(device.ToString(), StringComparison.Ordinal))
            .ToList();

    public ILogger CreateLogger(string categoryName) => this;

    public IDisposable? BeginScope<TState>(TState state)
        where TState : notnull => null;

    public bool IsEnabled(LogLevel logLevel) =>
        logLevel == LogLevel.Warning;

    public void Log<TState>(
        LogLevel logLevel,
        EventId eventId,
        TState state,
        Exception? exception,
        Func<TState, Exception?, string> formatter)
    {
        if (IsEnabled(logLevel))
        {
            _lines.Enqueue(formatter(state, exception));
        }
    }

    public void Dispose()
    {
    }
}
