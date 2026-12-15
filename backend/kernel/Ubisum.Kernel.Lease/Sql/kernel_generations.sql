-- The generation history (Kernel spec 4.11, "The generation", item 3): one row per deployment of a capability.
-- Every decision of the candidate loop is made on what is read from this table under a lock. The roles step runs
-- this text in the capability's database under SET ROLE to its DDL role, so the DDL role owns what it creates (5.7).
-- Frozen like the wire (1.4): additive changes only, one definition for every release. Safe to run again.
-- The CREATE TABLE below is never edited: CREATE TABLE IF NOT EXISTS does nothing on an existing table, and nothing
-- else compares this table with the code (it is not Weasel's, 11.1). An addition is a statement appended at the end
-- of this file - ALTER TABLE kernel.kernel_generations ADD COLUMN IF NOT EXISTS ..., CREATE INDEX IF NOT EXISTS ... -
-- so that the one text is right on a new database and on an existing one (the author, 15.12).

CREATE SCHEMA IF NOT EXISTS kernel;

CREATE TABLE IF NOT EXISTS kernel.kernel_generations (
    -- KERNEL_GENERATION, 'yyyyMMddTHHmmssfffffffZ': fixed width, so the text's order is the time's ("newer" = greater).
    stamp               text        PRIMARY KEY CHECK (stamp ~ '^[0-9]{8}T[0-9]{13}Z$'),
    -- KERNEL_REVISION, equal to CONTAINER_APP_REVISION (item 2).
    revision            text        NOT NULL,
    -- The image tag: an older tag after a newer one shows a rollback.
    app_version         text        NOT NULL,
    state               text        NOT NULL CHECK (state IN ('Registered', 'Activating', 'Active', 'Superseded')),
    registered_at       timestamptz NOT NULL DEFAULT now(),
    ready_at            timestamptz,
    first_activating_at timestamptz,
    active_at           timestamptz,
    superseded_at       timestamptz,
    -- At most one current generation (Activating or Active), checked at the commit: the older one's Superseded and
    -- the newer one's Activating may be one UPDATE in any order of rows. A plain unique index is checked row by row
    -- and would pass or fail by the rows' physical order. Two current rows at a commit fail with 23P01.
    CONSTRAINT kernel_generations_one_current
        EXCLUDE USING btree ((true) WITH =) WHERE (state IN ('Activating', 'Active'))
        DEFERRABLE INITIALLY DEFERRED
);
