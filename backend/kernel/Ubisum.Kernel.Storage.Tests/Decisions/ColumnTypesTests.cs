namespace Ubisum.Kernel.Storage.Tests;

/// <summary>
/// A declared column's PostgreSQL type (Kernel spec 5.4): the Kernel's closed list, any other type refused.
/// </summary>
public sealed class ColumnTypesTests
{
    [Theory]
    [InlineData(typeof(bool), "boolean")]
    [InlineData(typeof(int), "integer")]
    [InlineData(typeof(long), "bigint")]
    [InlineData(typeof(double), "double precision")]
    [InlineData(typeof(string), "text")]
    [InlineData(typeof(Guid), "uuid")]
    [InlineData(typeof(DateTimeOffset), "timestamptz")]
    [InlineData(typeof(byte[]), "bytea")]
    [InlineData(typeof(long[]), "bigint[]")]
    [InlineData(typeof(int?), "integer")]
    public void A_type_of_the_list_has_its_column_type(Type type, string expected) =>
        Assert.Equal(expected, ColumnTypes.Of("a_column", type).Name);

    [Theory]
    [InlineData(typeof(DateTime))]
    [InlineData(typeof(DayOfWeek))]
    [InlineData(typeof(string[]))]
    public void Any_other_type_is_refused_by_the_column_s_name(Type type)
    {
        var refused = Assert.Throws<ArgumentException>(() => ColumnTypes.Of("a_column", type));

        Assert.StartsWith(
            $"The column a_column is a {type.Name}; a column can be Boolean, ",
            refused.Message,
            StringComparison.Ordinal);
    }
}
