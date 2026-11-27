-- Ubisum spike 57, scene 1: the two try-functions of the candidate loop (Kernel spec 4.11, item 3),
-- two sessions A and B1 driven in a fixed order from one psql session through dblink.
--
-- Run (PowerShell, in the folder of this file):
--   docker cp scene1.sql ubi-pg18:/tmp/scene1.sql
--   docker exec ubi-pg18 psql -U postgres -X -q -f /tmp/scene1.sql
--
-- A  = a replica of the old (current) generation
-- B1 = a replica of the new generation
-- The lease's key is 42. Every row of the result: what was run, in which session, what came back,
-- what was expected; the last line says whether every step was as expected.

\set ON_ERROR_STOP on
\if :{?conn}
\else
\set conn 'dbname=postgres user=postgres'
\endif

SET client_min_messages = warning;
CREATE EXTENSION IF NOT EXISTS dblink;

CREATE TEMP TABLE scene_pid(name text PRIMARY KEY, pid int);
CREATE TEMP TABLE scene_log(ord serial, step text, who text, command text, result text, expected text, ok text);

-- Runs one command in session p_who and records the result.
CREATE FUNCTION pg_temp.act(p_step text, p_who text, p_cmd text, p_expect text) RETURNS void
LANGUAGE plpgsql AS $f$
DECLARE r text;
BEGIN
  SELECT t.v INTO r FROM dblink(p_who, 'SELECT (' || p_cmd || ')::text') AS t(v text);
  INSERT INTO scene_log(step, who, command, result, expected, ok)
  VALUES (p_step, p_who, p_cmd, r, p_expect, CASE WHEN r = p_expect THEN 'ok' ELSE '<<< DIFFERENT' END);
END $f$;

-- Records who holds the key now, as pg_locks shows it (what the lease's heartbeat reads).
CREATE FUNCTION pg_temp.locks(p_step text, p_key bigint, p_expect text) RETURNS void
LANGUAGE plpgsql AS $f$
DECLARE r text;
BEGIN
  SELECT coalesce(string_agg(x.holder || ' ' || x.mode, ', ' ORDER BY x.holder, x.mode), 'none')
    INTO r
    FROM (SELECT coalesce(s.name, 'other pid ' || l.pid) AS holder, l.mode
            FROM pg_locks l LEFT JOIN scene_pid s ON s.pid = l.pid
           WHERE l.locktype = 'advisory'
             AND l.classid = (p_key >> 32)::oid
             AND l.objid = (p_key & 4294967295)::oid
             AND l.objsubid = 1
             AND l.granted) x;
  INSERT INTO scene_log(step, who, command, result, expected, ok)
  VALUES (p_step, '-', 'pg_locks for key ' || p_key, r, p_expect, CASE WHEN r = p_expect THEN 'ok' ELSE '<<< DIFFERENT' END);
END $f$;

\o /dev/null

-- 0. Nobody holds the key before we start (an old psql tab could).
SELECT pg_temp.locks('0', 42, 'none');
DO $d$
DECLARE r text := (SELECT result FROM scene_log WHERE step = '0');
BEGIN
  IF r <> 'none' THEN
    RAISE EXCEPTION 'The key 42 is already held (%). Quit the other psql sessions and run the scene again.', r;
  END IF;
END $d$;

-- 1. Two sessions.
SELECT dblink_connect('A',  :'conn');
SELECT dblink_connect('B1', :'conn');
INSERT INTO scene_pid SELECT 'A',  t.pid FROM dblink('A',  'SELECT pg_backend_pid()') AS t(pid int);
INSERT INTO scene_pid SELECT 'B1', t.pid FROM dblink('B1', 'SELECT pg_backend_pid()') AS t(pid int);

-- Scene 1: A inside, B1 tries to enter.
SELECT pg_temp.act('2',  'A',  'pg_try_advisory_lock_shared(42)', 'true');   -- A is the current generation: shared
SELECT pg_temp.act('3',  'B1', 'pg_try_advisory_lock(42)',        'false');  -- loop step 1: no exclusive while A is inside
SELECT pg_temp.act('4',  'B1', 'pg_try_advisory_lock_shared(42)', 'true');   -- loop step 2: shared is compatible with A's
SELECT pg_temp.act('5',  'B1', 'pg_advisory_unlock_shared(42)',   'true');   -- the row says "A is current, older": B1 leaves

-- Scene 2: what pg_locks shows; A leaves.
SELECT pg_temp.locks('6', 42, 'A ShareLock');
SELECT pg_temp.act('7',  'A',  'pg_advisory_unlock_shared(42)',   'true');   -- A leaves (after a proven drain)

-- Scene 3: B1 becomes the leader and makes the winner's switch.
SELECT pg_temp.act('8',  'B1', 'pg_try_advisory_lock(42)',        'true');   -- nobody inside: exclusive, B1 activates
SELECT pg_temp.locks('8a', 42, 'B1 ExclusiveLock');
SELECT pg_temp.act('9',  'B1', 'pg_try_advisory_lock_shared(42)', 'true');   -- switch, part 1: its own session never conflicts
SELECT pg_temp.locks('9a', 42, 'B1 ExclusiveLock, B1 ShareLock');
SELECT pg_temp.act('10', 'B1', 'pg_advisory_unlock(42)',          'true');   -- switch, part 2: only shared left, never without a lock
SELECT pg_temp.locks('10a', 42, 'B1 ShareLock');
SELECT pg_temp.act('11', 'A',  'pg_try_advisory_lock(42)',        'false');  -- a newcomer gets no exclusive while B1 is inside

-- Scene 4: B1's session ends; the server frees its lock.
SELECT dblink_disconnect('B1');
SELECT pg_sleep(0.5);                                                         -- the server process needs a moment to exit
INSERT INTO scene_log(step, who, command, result, expected, ok)
VALUES ('12', 'B1', 'session closed', '-', '-', 'ok');
SELECT pg_temp.locks('13', 42, 'none');
SELECT pg_temp.act('14', 'A',  'pg_try_advisory_lock(42)',        'true');   -- the key is free again
SELECT pg_temp.act('15', 'A',  'pg_advisory_unlock(42)',          'true');
SELECT dblink_disconnect('A');

\o
\pset footer off

SELECT name AS session, pid FROM scene_pid ORDER BY name;
SELECT step, who AS session, command, result, expected, ok FROM scene_log ORDER BY ord;
SELECT CASE WHEN count(*) FILTER (WHERE ok <> 'ok') = 0
            THEN 'ALL STEPS AS EXPECTED'
            ELSE count(*) FILTER (WHERE ok <> 'ok') || ' STEP(S) DIFFERENT' END AS verdict
  FROM scene_log;
