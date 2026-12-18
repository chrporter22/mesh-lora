-- mesh-lora Postgres init script.
--
-- Runs once at first boot of the `postgres` container (postgres:16-alpine),
-- via the docker-entrypoint-initdb.d mechanism. Subsequent boots do NOT
-- re-run this — Postgres only runs init scripts when the data directory
-- is empty.
--
-- NOTE on secrets: This file does NOT embed the admin user's bcrypt hash.
-- The hash is generated at container build time from WEB_ADMIN_PASSWORD
-- build arg (see infra/postgres/Dockerfile) and inserted via a separate
-- SQL file that's mounted read-only at runtime, never via this script.
-- This script is committed to git; the seed script is .gitignored.

CREATE EXTENSION IF NOT EXISTS pgcrypto;  -- for gen_random_uuid() in P3

-- users (P1, PRD §6 + §9)
CREATE TABLE users (
  id              BIGSERIAL PRIMARY KEY,
  username        TEXT UNIQUE NOT NULL,
  bcrypt_hash     TEXT NOT NULL,
  organization_id TEXT NOT NULL DEFAULT 'org_default',
  created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
  last_login_at   TIMESTAMPTZ,
  deleted_at      TIMESTAMPTZ
);
CREATE INDEX users_org_idx ON users (organization_id, deleted_at) WHERE deleted_at IS NULL;

ALTER TABLE users ENABLE ROW LEVEL SECURITY;
CREATE POLICY users_permissive ON users FOR ALL USING (true) WITH CHECK (true);

-- packets (P1, PRD §6)
CREATE TABLE packets (
  id              BIGSERIAL PRIMARY KEY,
  received_at     TIMESTAMPTZ NOT NULL DEFAULT NOW(),
  source_addr     BIGINT NOT NULL,
  dest_addr       BIGINT,
  channel_idx     SMALLINT NOT NULL DEFAULT 0,
  rssi            INTEGER,
  snr             REAL,
  freq_hz         REAL NOT NULL,
  spreading_factor SMALLINT NOT NULL,
  bandwidth_hz    INTEGER NOT NULL,
  coding_rate     REAL NOT NULL,
  airtime_ms      REAL NOT NULL,
  payload         JSONB NOT NULL,
  payload_bytes   BYTEA NOT NULL,
  crc_ok          BOOLEAN NOT NULL,
  decrypted_ok    BOOLEAN NOT NULL,
  deleted_at      TIMESTAMPTZ
);
CREATE INDEX packets_received_at_idx ON packets (received_at DESC) WHERE deleted_at IS NULL;
CREATE INDEX packets_source_received_idx ON packets (source_addr, received_at DESC) WHERE deleted_at IS NULL;

ALTER TABLE packets ENABLE ROW LEVEL SECURITY;
CREATE POLICY packets_permissive ON packets FOR ALL USING (true) WITH CHECK (true);

-- sensor_readings (P1)
CREATE TABLE sensor_readings (
  id                BIGSERIAL PRIMARY KEY,
  packet_id         BIGINT NOT NULL REFERENCES packets(id),
  temperature_c     REAL,
  humidity_pct      REAL,
  pressure_hpa      REAL,
  gas_resistance_ohms REAL,
  iaq               INTEGER,
  received_at       TIMESTAMPTZ NOT NULL DEFAULT NOW(),
  deleted_at        TIMESTAMPTZ
);

ALTER TABLE sensor_readings ENABLE ROW LEVEL SECURITY;
CREATE POLICY sensor_readings_permissive ON sensor_readings FOR ALL USING (true) WITH CHECK (true);

-- drift_scores (P2)
CREATE TABLE drift_scores (
  id              BIGSERIAL PRIMARY KEY,
  packet_id       BIGINT NOT NULL REFERENCES packets(id),
  received_at     TIMESTAMPTZ NOT NULL DEFAULT NOW(),
  t2_statistic    REAL NOT NULL,
  p_value         REAL NOT NULL,
  drift_label     TEXT NOT NULL CHECK (drift_label IN ('normal','drift_90','drift_95','drift_99')),
  risk_score      REAL NOT NULL,
  latency_ms      REAL NOT NULL,
  model_version   TEXT NOT NULL,
  deleted_at      TIMESTAMPTZ
);

ALTER TABLE drift_scores ENABLE ROW LEVEL SECURITY;
CREATE POLICY drift_scores_permissive ON drift_scores FOR ALL USING (true) WITH CHECK (true);

-- model_artifacts (P2)
CREATE TABLE model_artifacts (
  id              BIGSERIAL PRIMARY KEY,
  created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
  model_version   TEXT UNIQUE NOT NULL,
  status          TEXT NOT NULL CHECK (status IN ('shadow','champion','archived','failed')),
  tflite_blob     BYTEA,
  metrics         JSONB,
  train_window_start TIMESTAMPTZ,
  train_window_end   TIMESTAMPTZ,
  notes           TEXT,
  deleted_at      TIMESTAMPTZ
);

ALTER TABLE model_artifacts ENABLE ROW LEVEL SECURITY;
CREATE POLICY model_artifacts_permissive ON model_artifacts FOR ALL USING (true) WITH CHECK (true);

-- P3 tables (created empty in step 6; placeholder here so the init script
-- runs cleanly and the schema is documented):
--   incidents, notifications, agent_conversations
-- Per PRD §6 P3 section. Will be added when step 6 lands.
