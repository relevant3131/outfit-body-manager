// Test stand-ins: a D1 database over node:sqlite (the same SQL), and a fake Discord for the sign-in.
import { DatabaseSync } from "node:sqlite";
import { readFileSync } from "node:fs";

class Stmt {
  constructor(db, sql, args = []) {
    this.db = db;
    this.sql = sql;
    this.args = args;
  }
  bind(...args) {
    return new Stmt(this.db, this.sql, args);
  }
  _run() {
    const st = this.db.prepare(this.sql);
    return st;
  }
  async first() {
    return this._run().get(...this.args) ?? null;
  }
  async all() {
    return { results: this._run().all(...this.args) };
  }
  async run() {
    const r = this._run().run(...this.args);
    return { meta: { changes: Number(r.changes) } };
  }
}
export class D1 {
  constructor() {
    this.db = new DatabaseSync(":memory:");
    this.db.exec(readFileSync(new URL("../schema.sql", import.meta.url), "utf8"));
  }
  prepare(sql) {
    return new Stmt(this.db, sql);
  }
  async batch(stmts) {
    this.db.exec("BEGIN");
    try {
      const out = [];
      for (const s of stmts) out.push(await s.run());
      this.db.exec("COMMIT");
      return out;
    } catch (e) {
      this.db.exec("ROLLBACK");
      throw e;
    }
  }
}

// Discord: codes "code-<userid>" sign in that user; members lists who is in the server.
export function fakeDiscord(users, members) {
  const real = globalThis.fetch;
  globalThis.fetch = async (input, init = {}) => {
    const url = String(input instanceof Request ? input.url : input);
    if (!url.startsWith("https://discord.com/api/")) return real(input, init);
    const auth = new Headers(init.headers || {}).get("authorization") || "";
    const who = auth.replace("Bearer token-", "");
    if (url.endsWith("/oauth2/token")) {
      const code = new URLSearchParams(String(init.body)).get("code") || "";
      if (!code.startsWith("code-")) return new Response("{}", { status: 400 });
      return Response.json({ access_token: "token-" + code.slice(5), token_type: "Bearer" });
    }
    if (url.endsWith("/users/@me")) return users[who] ? Response.json(users[who]) : new Response("{}", { status: 401 });
    if (/\/users\/@me\/guilds\/\d+\/member$/.test(url))
      return members.has(who) ? Response.json({ nick: null }) : new Response('{"message":"Unknown Guild"}', { status: 404 });
    return new Response("{}", { status: 404 });
  };
  return () => (globalThis.fetch = real);
}

export function env(extra = {}) {
  return {
    DB: new D1(),
    PUBLIC_URL: "https://obm.example",
    DISCORD_CLIENT_ID: "123",
    DISCORD_CLIENT_SECRET: "secret",
    DISCORD_GUILD_ID: "999999",
    DISCORD_INVITE: "https://discord.gg/kd5SGZCt8M",
    ADMIN_IDS: "10001",
    ...extra,
  };
}

// A share code the way the desktop app makes it (version byte, zlib JSON, CRC32, base64url).
import { deflateSync, crc32 } from "node:zlib";
export function makeCode(prefix, payload) {
  const raw = Buffer.from(JSON.stringify(payload));
  const body = Buffer.concat([Buffer.from([1]), deflateSync(raw, { level: 9 })]);
  const crc = Buffer.alloc(4);
  crc.writeUInt32BE(crc32(body));
  return `${prefix}1-` + Buffer.concat([body, crc]).toString("base64url");
}
