using Ubisum.Kernel.Testing;

// One PostgreSQL 18 for this project's whole run, given to the test classes that ask for it in their constructor.
[assembly: AssemblyFixture(typeof(PostgreSqlServer))]
