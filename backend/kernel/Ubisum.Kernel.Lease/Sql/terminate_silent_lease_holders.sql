-- The reaper (Kernel spec 4.11, "The reaper"; 5.7, the roles step).
-- A candidate's first action in every round: every process that holds the lease's key and has been silent for
-- longer than `silence` - the freshest state_change across all its sessions, by the server's clock - has every one
-- of its sessions ended, so that the next try finds the lock free and a woken process cannot write.
--
-- The lease's key is the bigint 0x5542_4953_4C45_4153 ("UBISLEAS"): pg_locks shows it as classid 0x55424953
-- (1430407507), objid 0x4C454153 (1279607123), objsubid 1. Frozen like the wire (4.11, the lease, item 2).
--
-- FROZEN: this text is never edited. Every running version - old replicas in a rolling deploy, a rollback - calls
-- the function the database holds. A change, a space included, is a new function
-- kernel.terminate_silent_lease_holders_v2 beside this one (the author, 29.11). A unit test pins this file's hash.
--
-- Created by the roles step (ReaperFunction.EnsureAsync, as the DDL role) only if absent; if present, left as it is
-- (the author, 15.12).

CREATE FUNCTION kernel.terminate_silent_lease_holders(silence interval, me text)
RETURNS TABLE (application_name text, pid integer, outcome text)
LANGUAGE plpgsql
SECURITY INVOKER
AS $body$
DECLARE
    cutoff    timestamptz := pg_catalog.clock_timestamp() - silence;
    victims   integer[];
    names     text[];
    signalled boolean[] := '{}';
    i         integer;
BEGIN
    -- Every session of each silent process holding the key, in this database; never the caller's own process.
    -- Only the caller's own role's sessions: another role's session may be neither seen in full nor ended - one
    -- with a holder's Application Name (its process's DDL connection) would fail pg_terminate_backend, and with it
    -- every round (the author, 15.12). MATERIALIZED: one read of pg_stat_activity for both uses.
    WITH sessions AS MATERIALIZED (
        SELECT a.datid, a.pid, a.application_name, a.state_change
          FROM pg_catalog.pg_stat_activity AS a
         WHERE a.datname = pg_catalog.current_database()
           AND a.usename = CURRENT_USER
           AND a.application_name <> ''
           AND a.application_name <> me
           AND a.application_name <> pg_catalog.current_setting('application_name')
           AND a.state_change IS NOT NULL
    ), silent_holders AS (
        -- A process holds the key if any of its sessions does (a session in two modes has two rows: count, not
        -- one row each); it is silent if the freshest state_change of all its sessions is older than the cutoff.
        SELECT s.application_name
          FROM sessions AS s
          LEFT JOIN pg_catalog.pg_locks AS l
            ON l.pid = s.pid
           AND l.database = s.datid
           AND l.locktype = 'advisory'
           AND l.granted
           AND l.classid = 1430407507
           AND l.objid = 1279607123
           AND l.objsubid = 1
         GROUP BY s.application_name
        HAVING pg_catalog.count(l.pid) > 0
           AND pg_catalog.max(s.state_change) < cutoff
    )
    SELECT pg_catalog.array_agg(s.pid ORDER BY s.pid), pg_catalog.array_agg(s.application_name ORDER BY s.pid)
      INTO victims, names
      FROM sessions AS s
      JOIN silent_holders AS h ON h.application_name = s.application_name;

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
