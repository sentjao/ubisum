using System.Collections.Concurrent;
using System.Diagnostics;
using System.Globalization;
using System.Runtime.InteropServices;

namespace Ubisum.Spike.Wolverine.Scenarios;

/// <summary>One stdout line of a replica process, with the test's clock.</summary>
public sealed record ProcessLine(DateTimeOffset At, string Text);

/// <summary>
/// A replica of the spike's capability in its own process (<c>Ubisum.Spike.Wolverine</c>'s Program), the active
/// generation - so that a scenario can kill it, as a host dies: no stop, no drain, its connections cut.
/// </summary>
public sealed class ReplicaProcess : IDisposable
{
    private readonly Process _process;
    private readonly ConcurrentQueue<ProcessLine> _lines = new();

    private ReplicaProcess(Process process)
    {
        _process = process;
        _process.OutputDataReceived += (_, line) => Keep(line.Data);
        _process.ErrorDataReceived += (_, line) => Keep(line.Data is null ? null : "ERR " + line.Data);
    }

    public IReadOnlyList<ProcessLine> Lines => [.. _lines];

    /// <summary>Started with <c>dotnet exec</c> on the replica's assembly beside the scenarios'.</summary>
    public static ReplicaProcess Start(string connectionString, string schema, string node, string mode = "Balanced") =>
        Start("Ubisum.Spike.Wolverine.dll", connectionString, schema, node, mode);

    /// <summary>
    /// A replica of the host of two capabilities (<c>Ubisum.Spike.Wolverine.Capabilities</c>'s Program, its
    /// <c>replica</c> mode): Incident's handling held around its commit (<c>CommitHold</c>).
    /// </summary>
    public static ReplicaProcess StartCapabilities(params string[] arguments) =>
        Start("Ubisum.Spike.Wolverine.Capabilities.dll", ["replica", .. arguments]);

    private static ReplicaProcess Start(string assemblyName, params string[] arguments)
    {
        var assembly = Path.Combine(AppContext.BaseDirectory, assemblyName);
        var start = new ProcessStartInfo("dotnet")
        {
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            UseShellExecute = false,
        };
        foreach (var argument in new[] { "exec", assembly }.Concat(arguments))
        {
            start.ArgumentList.Add(argument);
        }

        var replica = new ReplicaProcess(Process.Start(start) ?? throw new InvalidOperationException("the replica did not start"));
        replica._process.BeginOutputReadLine();
        replica._process.BeginErrorReadLine();
        return replica;
    }

    /// <summary>Whether the process has ended.</summary>
    public bool HasExited => _process.HasExited;

    /// <summary>The first line that matches, waited for.</summary>
    public async Task<ProcessLine> LineAsync(Func<string, bool> match, TimeSpan patience)
    {
        var deadline = DateTimeOffset.UtcNow + patience;
        while (true)
        {
            var line = _lines.FirstOrDefault(l => match(l.Text));
            if (line is not null)
            {
                return line;
            }

            if (DateTimeOffset.UtcNow > deadline || _process.HasExited)
            {
                throw new TimeoutException($"no such line within {patience.TotalSeconds:0} s; the last: {string.Join(" | ", _lines.TakeLast(5).Select(l => l.Text))}");
            }

            await Task.Delay(TimeSpan.FromMilliseconds(50), CancellationToken.None);
        }
    }

    /// <summary>
    /// Stopped by the operating system: alive, its sockets open and its kernel still answering TCP, the process itself
    /// answering nothing - as a frozen process, or a host whose connections nobody has closed yet. On Linux (CI) SIGSTOP;
    /// on Windows (the author's machine, 01.12: "kill" is not there) every thread suspended (<c>NtSuspendProcess</c>).
    /// </summary>
    public DateTimeOffset Freeze()
    {
        if (OperatingSystem.IsWindows())
        {
            var status = NtSuspendProcess(_process.Handle);
            if (status != 0)
            {
                throw new InvalidOperationException($"NtSuspendProcess failed: 0x{status:X8}");
            }
        }
        else
        {
            using var stop = Process.Start("kill", ["-STOP", _process.Id.ToString(CultureInfo.InvariantCulture)])
                ?? throw new InvalidOperationException("kill did not start");
            stop.WaitForExit();
        }

        return DateTimeOffset.UtcNow;
    }

    /// <summary>Killed at once, as a host dies.</summary>
    public DateTimeOffset Kill()
    {
        _process.Kill(entireProcessTree: true);
        _process.WaitForExit();
        return DateTimeOffset.UtcNow;
    }

    public void Dispose()
    {
        if (!_process.HasExited)
        {
            _process.Kill(entireProcessTree: true);
        }

        _process.Dispose();
    }

    /// <summary>Windows' own suspension of a whole process (ntdll), the counterpart of SIGSTOP.</summary>
    [DllImport("ntdll.dll")]
    private static extern int NtSuspendProcess(IntPtr processHandle);

    private void Keep(string? text)
    {
        if (text is not null)
        {
            _lines.Enqueue(new ProcessLine(DateTimeOffset.UtcNow, text));
        }
    }
}
