using System.Globalization;
using System.Text.Json;

namespace Ubisum.Kernel.Wire.Tests;

/// <summary>
/// The computed <c>Id</c>s (Kernel spec 2.4, 2.5). <c>Samples/ids.v1.json</c> was written by an independent
/// implementation (Python's <c>uuid.uuid5</c>) and is never edited: each kind's namespace and each vector are frozen.
/// </summary>
public class IdsTests
{
    private static readonly OriginKind[] _kindsWithANamespace =
        Enum.GetValues<OriginKind>().Where(kind => kind != OriginKind.Unknown).ToArray();

    [Fact]
    public void The_RFC_9562_vector_is_computed()
    {
        var dns = Guid.Parse("6ba7b810-9dad-11d1-80b4-00c04fd430c8");

        Assert.Equal(Guid.Parse("2ed6657d-e927-568b-95e1-2665a8aea6a2"), MessageId.Create(dns, "www.example.com").Value);
    }

    [Fact]
    public void Every_committed_vector_gives_its_Id() =>
        Assert.All(Sample().Vectors, vector => Assert.Equal(vector.Id, Compute(vector.Kind, vector.Parts)));

    [Fact]
    public void Every_kind_has_its_committed_namespace()
    {
        var namespaces = Sample().Namespaces;

        Assert.Equal(_kindsWithANamespace.Order(), namespaces.Keys.Order());
        Assert.All(_kindsWithANamespace, kind => Assert.Equal(namespaces[kind], Ids.NamespaceOf(kind)));
    }

    [Fact]
    public void Every_kind_has_a_vector() =>
        Assert.Equal(_kindsWithANamespace.Order(), Sample().Vectors.Select(vector => vector.Kind).Distinct().Order());

    [Fact]
    public void No_two_kinds_share_a_namespace() =>
        Assert.Distinct(_kindsWithANamespace.Select(Ids.NamespaceOf));

    [Fact]
    public void Unknown_has_no_namespace() =>
        Assert.Throws<ArgumentOutOfRangeException>(() => Ids.NamespaceOf(OriginKind.Unknown));

    [Fact]
    public void Every_Id_is_version_5_with_the_RFC_variant() =>
        Assert.All(Sample().Vectors, vector =>
        {
            var id = Compute(vector.Kind, vector.Parts);
            Assert.Equal(5, id.Version);
            Assert.Equal(0b1000, id.Variant & 0b1100);
        });

    [Theory]
    [InlineData("a|b", "c", "a", "b|c")]
    [InlineData("x\\", "|y", "x|\\", "y")]
    public void A_separator_inside_a_part_never_joins_two_inputs(string issuer1, string uid1, string issuer2, string uid2) =>
        Assert.NotEqual(Ids.FirstSignIn(issuer1, uid1), Ids.FirstSignIn(issuer2, uid2));

    [Fact]
    public void The_same_input_gives_the_same_Id() =>
        Assert.Equal(Ids.OwnerAction(Guid.Empty, "key"), Ids.OwnerAction(Guid.Empty, "key"));

    [Fact]
    public void The_same_name_under_another_kind_gives_another_Id() =>
        Assert.NotEqual(Ids.DeviceBatch(Guid.Empty, 1), Ids.DeviceItem(Guid.Empty, 1));

    [Fact]
    public void A_null_string_part_is_refused_by_its_name()
    {
        Assert.Equal("uid", Assert.Throws<ArgumentNullException>(() => Ids.FirstSignIn("issuer", null!)).ParamName);
        Assert.Equal("type",
            Assert.Throws<ArgumentNullException>(() => Ids.DeviceFacts(Guid.Empty, 1, null!, "")).ParamName);
    }

    [Theory]
    [InlineData("", "uid", "issuer")]
    [InlineData("issuer", "", "uid")]
    public void A_first_sign_in_with_an_empty_issuer_or_UID_is_refused(string issuer, string uid, string refused) =>
        Assert.Equal(refused, Assert.Throws<ArgumentException>(() => Ids.FirstSignIn(issuer, uid)).ParamName);

    [Fact]
    public void A_login_with_an_empty_UID_is_refused() =>
        Assert.Equal("uid", Assert.Throws<ArgumentException>(() => Actor.Login.Of("issuer", "")).ParamName);

    [Fact]
    public void A_negative_ordinal_is_refused() =>
        Assert.Equal("ordinal",
            Assert.Throws<ArgumentOutOfRangeException>(() => Ids.Derived(TestIds.Id("0f8fad5b-d9cb-469f-a165-70867728950e"), "incident", "T", -1)).ParamName);

    [Fact]
    public void A_first_sign_in_s_login_is_its_computed_Id_not_the_UID()
    {
        var login = Actor.Login.Of("https://securetoken.google.com/ubisum", "kZ3pQ9xY2bM4nR7tV1wA8cE5dF6g");

        Assert.Equal(Ids.FirstSignIn("https://securetoken.google.com/ubisum", "kZ3pQ9xY2bM4nR7tV1wA8cE5dF6g").Value, login.Id);
    }

    private static Guid Compute(OriginKind kind, string[] parts) => ComputeId(kind, parts).Value;

    private static MessageId ComputeId(OriginKind kind, string[] parts) => kind switch
    {
        OriginKind.DeviceBatch => Ids.DeviceBatch(Guid.Parse(parts[0]), Number(parts[1])),
        OriginKind.DeviceItem => Ids.DeviceItem(Guid.Parse(parts[0]), Number(parts[1])),
        OriginKind.DeviceFacts => Ids.DeviceFacts(Guid.Parse(parts[0]), Number(parts[1]), parts[2], parts[3]),
        OriginKind.OwnerAction => Ids.OwnerAction(Guid.Parse(parts[0]), parts[1]),
        OriginKind.FirstSignIn => Ids.FirstSignIn(parts[0], parts[1]),
        OriginKind.TimerFire => Ids.TimerFire(Guid.Parse(parts[0])),
        OriginKind.Derived => Ids.Derived(TestIds.Id(parts[0]), parts[1], parts[2], (int)Number(parts[3])),
        _ => throw new ArgumentOutOfRangeException(nameof(kind), kind, "No vector for this kind."),
    };

    private static uint Number(string part) => uint.Parse(part, NumberStyles.None, CultureInfo.InvariantCulture);

    private static IdVectors Sample() =>
        JsonSerializer.Deserialize<IdVectors>(
            File.ReadAllText(Path.Combine(AppContext.BaseDirectory, "Samples", "ids.v1.json")),
            WireJson.StrictForSamples)!;

    private sealed record IdVectors(Dictionary<OriginKind, Guid> Namespaces, IdVector[] Vectors);

    private sealed record IdVector(OriginKind Kind, string[] Parts, Guid Id);
}
