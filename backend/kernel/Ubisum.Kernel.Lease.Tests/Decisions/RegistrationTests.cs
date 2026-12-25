namespace Ubisum.Kernel.Lease.Tests;

/// <summary>The start's decisions on the generation (Kernel spec 4.11, "The generation", items 2 and 4).</summary>
public sealed class RegistrationTests
{
    private static readonly OwnGeneration _own = new(Stamps.Own, "core--own", "core--own", "1.0.0");

    [Fact]
    public void A_revision_our_Bicep_made_is_not_foreign() =>
        Assert.Null(Registration.FindForeignRevision(_own));

    [Fact]
    public void A_revision_created_outside_our_Bicep_is_foreign() =>
        Assert.Equal(
            "this revision is core--x7f3a, not core--own (KERNEL_REVISION): a revision created outside our Bicep; " +
            "it registers nothing and never becomes ready",
            Registration.FindForeignRevision(_own with { PlatformRevision = "core--x7f3a" }));

    [Fact]
    public void The_first_generation_starts() =>
        Assert.Null(Registration.FindRefusal(_own, "core--own", current: null));

    [Theory]
    [InlineData(GenerationState.Activating)]
    [InlineData(GenerationState.Active)]
    public void Its_own_current_generation_starts_again(GenerationState state) =>
        Assert.Null(Registration.FindRefusal(_own, "core--own", new CurrentGeneration(Stamps.Own, state)));

    [Fact]
    public void A_generation_newer_than_the_current_one_starts() =>
        Assert.Null(Registration.FindRefusal(
            _own,
            "core--own",
            new CurrentGeneration(Stamps.Older, GenerationState.Active)));

    [Fact]
    public void A_stamp_registered_to_another_revision_is_refused() =>
        Assert.Equal(
            $"the stamp {Stamps.Own} is registered to the revision core--other, not to core--own",
            Registration.FindRefusal(_own, "core--other", current: null));

    [Fact]
    public void A_generation_older_than_the_current_one_is_refused() =>
        Assert.Equal(
            $"the stamp {Stamps.Own} is older than the current generation {Stamps.Newer}",
            Registration.FindRefusal(_own, "core--own", new CurrentGeneration(Stamps.Newer, GenerationState.Active)));

    [Fact]
    public void Under_the_migration_lock_no_current_generation_lets_the_migration_go_on() =>
        Assert.Null(Registration.FindNewerGeneration(_own, current: null));

    [Fact]
    public void Under_the_migration_lock_an_older_current_generation_lets_the_migration_go_on() =>
        Assert.Null(Registration.FindNewerGeneration(_own, new CurrentGeneration(Stamps.Older, GenerationState.Active)));

    [Theory]
    [InlineData(GenerationState.Activating)]
    [InlineData(GenerationState.Active)]
    public void Under_the_migration_lock_its_own_current_generation_lets_the_migration_go_on(GenerationState state) =>
        Assert.Null(Registration.FindNewerGeneration(_own, new CurrentGeneration(Stamps.Own, state)));

    [Theory]
    [InlineData(GenerationState.Activating)]
    [InlineData(GenerationState.Active)]
    public void Under_the_migration_lock_a_newer_current_generation_changes_nothing(GenerationState state) =>
        Assert.Equal(
            $"a newer generation is current ({Stamps.Newer} {state}): the stamp {Stamps.Own} changes nothing in the schema",
            Registration.FindNewerGeneration(_own, new CurrentGeneration(Stamps.Newer, state)));
}
