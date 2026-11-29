-- Ubisum spike 57: an empty generation history before a scenario.
--   docker cp sql\reset.sql ubi-pg18:/tmp/reset.sql
--   docker exec ubi-pg18 psql -U postgres -d lease -X -q -f /tmp/reset.sql
TRUNCATE kernel.kernel_generations;
