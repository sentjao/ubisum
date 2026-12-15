-- The reaper (Kernel spec 4.11, "The reaper"; 5.7, the roles step).
-- A candidate's first action in every round: every process that holds the lease's key and has been silent for
-- longer than `silence` - the freshest state_change across all its sessions, by the server's clock - has every one
-- of its sessions ended, so that the next try finds the lock free and a woken process cannot write.
--
-- The lease's key is the bigint 0x5542_4953_4C45_4153 ("UBISLEAS"): pg_locks shows it as classid 0x55424953
-- (1430407507), objid 0x4C454153 (1279607123), objsubid 1. Frozen like the wire (4.11, the lease, item 2).
--
-- FROZEN. The roles step compares this function's body in the database with this text byte by byte, and a unit
-- test pins this file's hash: a change, a space included, is a new function
-- kernel.terminate_silent_lease_holders_v2 beside this one - never an edit of this one (the author, 29.11).
--
-- Created by the roles step (ReaperFunction.EnsureAsync, as the DDL role), never by hand.

CREATE FUNCTION kernel.terminate_silent_lease_holders(silence interval, me text)
RETURNS TABLE (application_name text, pid integer, outcome text)
LANGUAGE plpgsql
SECURITY INVOKER
AS $body$
DECLARE
    victims   integer[];
    names     text[];
    signalled boolean[] := '{}';
    i         integer;
BEGIN
    -- Every session of each silent process holding the key, in this database; never the caller's own process.
    -- A session whose state_change the caller may not see (another role's) gives no sign of life and is never
    -- chosen: max() ignores it, and a process with nothing visible is not compared at all.
    SELECT pg_catalog.array_agg(s.pid ORDER BY s.pid), pg_catalog.array_agg(s.application_name ORDER BY s.pid)
      INTO victims, names
      FROM pg_catalog.pg_stat_activity AS s
      -- DISTINCT: a session holding the key in two modes (its own locks stack) has two rows in pg_locks.
      JOIN (SELECT DISTINCT h.application_name
              FROM pg_catalog.pg_locks AS l
              JOIN pg_catalog.pg_stat_activity AS h ON h.pid = l.pid
             WHERE l.locktype = 'advisory'
               AND l.database = h.datid
               AND l.classid = 1430407507 AND l.objid = 1279607123 AND l.objsubid = 1
               AND l.granted
               AND h.application_name <> '') AS holder
        ON holder.application_name = s.application_name
      JOIN (SELECT p.application_name
              FROM pg_catalog.pg_stat_activity AS p
             WHERE p.datname = pg_catalog.current_database()
             GROUP BY p.application_name
            HAVING pg_catalog.max(p.state_change) < pg_catalog.clock_timestamp() - silence) AS silent
        ON silent.application_name = s.application_name
     WHERE s.datname = pg_catalog.current_database()
       AND s.application_name <> me;

    IF victims IS NULL THEN
        RETURN;
    END IF;

    -- First the signal to every session, so that they end together ...
    FOR i IN 1 .. pg_catalog.array_length(victims, 1) LOOP
        signalled := signalled || pg_catalog.pg_terminate_backend(victims[i]);
    END LOOP;

    -- ... then the wait for each, up to 1 s, so that the caller's next try finds the lock free.
    FOR i IN 1 .. pg_catalog.array_length(victims, 1) LOOP
        application_name := names[i];
        pid := victims[i];
        IF NOT signalled[i] THEN
            outcome := 'already gone';
        ELSIF pg_catalog.pg_terminate_backend(victims[i], 1000) THEN
            outcome := 'terminated';
        ELSE
            -- false: gone before the wait looked (a fast exit), or still there after 1 s - a fresh look tells
            -- which (pg_stat_activity is a snapshot per transaction until cleared).
            PERFORM pg_catalog.pg_stat_clear_snapshot();
            outcome := CASE WHEN EXISTS (SELECT 1 FROM pg_catalog.pg_stat_activity AS a WHERE a.pid = victims[i])
                            THEN 'not gone yet' ELSE 'terminated' END;
        END IF;
        RETURN NEXT;
    END LOOP;
END
$body$;
