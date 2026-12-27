using Ubisum.Core.Host.Tests;

// One Core on one PostgreSQL 18 for this project's whole run, given to the test classes that ask for it in their constructor.
[assembly: AssemblyFixture(typeof(RunningCore))]
