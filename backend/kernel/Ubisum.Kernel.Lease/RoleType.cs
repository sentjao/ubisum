namespace Ubisum.Kernel.Lease;

/// <summary>A capability's two PostgreSQL roles (Kernel spec 5.7).</summary>
public enum RoleType
{
    /// <summary>DML only: the runners, the readers, the jobs, the lease's connection — <c>id_&lt;capability&gt;</c>.</summary>
    RuntimeRole = 1,

    /// <summary>The owner of the database and of every object in it: the Kernel's DDL — <c>id_&lt;capability&gt;_ddl</c>.</summary>
    DdlRole = 2,
}
