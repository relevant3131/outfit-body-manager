-- Outfit & Body Manager community server: the D1 (SQLite) database.
-- Apply with: npx wrangler d1 execute obm-community --remote --file=schema.sql

CREATE TABLE IF NOT EXISTS users (
  id TEXT PRIMARY KEY,            -- the Discord user id
  name TEXT NOT NULL,             -- their Discord display name when they last signed in
  avatar TEXT NOT NULL DEFAULT '',
  banned INTEGER NOT NULL DEFAULT 0,
  created INTEGER NOT NULL
);

CREATE TABLE IF NOT EXISTS sessions (
  token_hash TEXT PRIMARY KEY,    -- SHA-256 of the token the app holds (the token itself is never stored)
  user_id TEXT NOT NULL,
  created INTEGER NOT NULL,
  expires INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS sessions_user ON sessions(user_id);

CREATE TABLE IF NOT EXISTS logins (
  state TEXT PRIMARY KEY,         -- a sign-in in progress (10 minutes)
  port INTEGER NOT NULL,
  nonce TEXT NOT NULL,
  created INTEGER NOT NULL
);

CREATE TABLE IF NOT EXISTS posts (
  id TEXT PRIMARY KEY,
  user_id TEXT NOT NULL,
  kind TEXT NOT NULL,             -- outfits, bodies or both
  name TEXT NOT NULL,
  who TEXT NOT NULL DEFAULT '',
  description TEXT NOT NULL DEFAULT '',
  code TEXT NOT NULL,             -- the share code, checked before it was saved
  signature TEXT NOT NULL,        -- the same outfit or body under another name has the same signature
  pieces INTEGER NOT NULL DEFAULT 0,
  created INTEGER NOT NULL,
  downloads INTEGER NOT NULL DEFAULT 0,
  hidden INTEGER NOT NULL DEFAULT 0 -- 1: taken out of the list by reports, until an admin restores it
);
CREATE INDEX IF NOT EXISTS posts_list ON posts(hidden, kind, created);
CREATE INDEX IF NOT EXISTS posts_user ON posts(user_id);
CREATE UNIQUE INDEX IF NOT EXISTS posts_signature ON posts(signature);

CREATE TABLE IF NOT EXISTS reports (
  post_id TEXT NOT NULL,
  user_id TEXT NOT NULL,
  reason TEXT NOT NULL DEFAULT '',
  created INTEGER NOT NULL,
  PRIMARY KEY (post_id, user_id)
);
