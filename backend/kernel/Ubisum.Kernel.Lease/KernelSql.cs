namespace Ubisum.Kernel.Lease;

/// <summary>The Kernel's SQL texts, embedded in this assembly as written (Kernel spec 4.11; LF on every checkout).</summary>
internal static class KernelSql
{
    public static string Read(string fileName)
    {
        var name = $"{typeof(KernelSql).Namespace}.Sql.{fileName}";
        using var stream = typeof(KernelSql).Assembly.GetManifestResourceStream(name)
            ?? throw new InvalidOperationException($"{name} is not embedded - a bug");
        using var reader = new StreamReader(stream);
        return reader.ReadToEnd();
    }
}
