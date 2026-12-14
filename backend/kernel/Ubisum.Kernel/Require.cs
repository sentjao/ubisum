namespace Ubisum.Kernel;

/// <summary>The decision model's argument checks; pure.</summary>
internal static class Require
{
    public static TValue NotNull<TValue>(TValue value) where TValue : class =>
        value ?? throw new ArgumentNullException(nameof(value));

    public static string Text(string value, string name) =>
        !string.IsNullOrWhiteSpace(value) ? value : throw new ArgumentException($"The {name} is never empty.", name);

    public static IReadOnlyList<TItem> NoNulls<TItem>(IReadOnlyList<TItem> items, string name) =>
        items.All(item => item is not null) ? items : throw new ArgumentException("No item is null.", name);
}
