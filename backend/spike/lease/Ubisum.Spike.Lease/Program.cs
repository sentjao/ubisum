using Npgsql;

// Spike 57, step 2a: the toolchain and one connection with the lease's settings (Kernel spec 4.11, item 2):
// a connection of its own, not pooled (Pooling=false), direct to the server, in autocommit.
// The local spike container only (ubi-pg18, port 55432); another server: pass its connection string as the first argument.
var connectionString = args.Length > 0
    ? args[0]
    : "Host=127.0.0.1;Port=55432;Username=postgres;Password=spike;Database=postgres;Pooling=false";

await using var connection = new NpgsqlConnection(connectionString);
await connection.OpenAsync();

await using var command = new NpgsqlCommand("SELECT version(), pg_backend_pid()", connection);
await using var reader = await command.ExecuteReaderAsync();
await reader.ReadAsync();

Console.WriteLine($"Server:      {reader.GetString(0)}");
Console.WriteLine($"Session PID: {reader.GetInt32(1)}");
