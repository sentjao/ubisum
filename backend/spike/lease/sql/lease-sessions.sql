-- Ubisum spike 57: every replica's lease session and what it holds on the lease's key 42, as pg_locks shows it
-- (what each replica's heartbeat looks at for itself). A replica's name is its session's application_name.
--
-- Run (PowerShell, in backend\spike\lease):
--   docker cp sql\lease-sessions.sql ubi-pg18:/tmp/lease-sessions.sql
--   docker exec ubi-pg18 psql -U postgres -X -f /tmp/lease-sessions.sql
--
-- Kill one replica's lease session only (the process lives on and must notice by itself):
--   docker exec ubi-pg18 psql -U postgres -X -c "SELECT pg_terminate_backend(<PID>)"

SELECT a.application_name AS replica,
       a.pid,
       coalesce(string_agg(l.mode, ' + ' ORDER BY l.mode), '-') AS key_42,
       a.backend_start
FROM pg_stat_activity a
LEFT JOIN pg_locks l
       ON l.pid = a.pid
      AND l.locktype = 'advisory'
      AND l.database = a.datid
      AND l.classid = 0
      AND l.objid = 42
      AND l.objsubid = 1
      AND l.granted
WHERE a.backend_type = 'client backend'
  AND a.pid <> pg_backend_pid()
  AND a.datname = current_database()
GROUP BY a.application_name, a.pid, a.backend_start
ORDER BY a.application_name, a.pid;
