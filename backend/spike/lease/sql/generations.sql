-- Ubisum spike 57: the generation history (Kernel spec 4.11, "The generation", item 3; 5.7, the roles step).
-- One row per deployment of a capability; every decision of the candidate loop is made on what is read
-- from this table under a lock. In production the roles step creates it under the DDL role; in the spike
-- it runs as postgres.
--
-- Run (PowerShell, in backend\spike\lease):
--   docker cp sql\generations.sql ubi-pg18:/tmp/generations.sql
--   docker exec ubi-pg18 psql -U postgres -X -q -f /tmp/generations.sql
--
-- Safe to run again (IF NOT EXISTS).

CREATE SCHEMA IF NOT EXISTS kernel;

CREATE TABLE IF NOT EXISTS kernel.kernel_generations (
    -- KERNEL_GENERATION, 'yyyyMMddTHHmmssfffffffZ': fixed width, so text order = time order ("newer" = greater).
    stamp               text        PRIMARY KEY CHECK (stamp ~ '^[0-9]{8}T[0-9]{13}Z$'),
    -- KERNEL_REVISION / CONTAINER_APP_REVISION.
    revision            text        NOT NULL,
    -- The image tag: an older tag after a newer one shows a rollback.
    app_version         text        NOT NULL,
    state               text        NOT NULL CHECK (state IN ('Registered', 'Activating', 'Active', 'Superseded')),
    registered_at       timestamptz NOT NULL DEFAULT now(),
    ready_at            timestamptz,
    first_activating_at timestamptz,
    active_at           timestamptz,
    superseded_at       timestamptz
);

-- At most one current generation (Activating or Active) - the rule made mechanical: the older one becomes
-- Superseded in the same transaction in which the newer one records Activating; a bug that leaves two
-- current rows fails here instead of passing silently.
CREATE UNIQUE INDEX IF NOT EXISTS kernel_generations_one_current
    ON kernel.kernel_generations ((true))
    WHERE state IN ('Activating', 'Active');
