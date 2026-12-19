// Outfit & Body Manager community server: a Cloudflare Worker with a D1 database (schema.sql).
//
// Players browse what others published, take a copy into their own library, and publish their own outfits, body types
// and outfit + body sets. Publishing, reporting and deleting need a Discord sign-in, and only members of the project's
// Discord server can sign in. Browsing needs nothing.
//
// Sign-in from the desktop app: the app listens on 127.0.0.1:<port> and opens
//   /auth/login?port=<port>&nonce=<nonce>          -> Discord's sign-in page (scopes: identify, guilds.members.read)
//   /auth/callback?code=..&state=..                <- Discord, then -> http://127.0.0.1:<port>/callback?nonce=..&token=..
// The token is the app's key (Authorization: Bearer <token>); the server keeps only its SHA-256, for 30 days.
//
// Settings (wrangler.toml [vars]): PUBLIC_URL, DISCORD_CLIENT_ID, DISCORD_GUILD_ID, DISCORD_INVITE, ADMIN_IDS
// Secret (wrangler secret put): DISCORD_CLIENT_SECRET
import { CodeError, cleanName, decodeCode, signatureOf } from "./codes.js";

const DAY = 86400;
const SESSION_DAYS = 30;
const POSTS_PER_DAY = 20;
const REPORTS_TO_HIDE = 3;
const PAGE = 30;
const MAX_DESCRIPTION = 300;
const DISCORD_API = "https://discord.com/api/v10";

const now = () => Math.floor(Date.now() / 1000);
const json = (data, status = 200) =>
  new Response(JSON.stringify(data), { status, headers: { "content-type": "application/json; charset=utf-8", "cache-control": "no-store" } });
const fail = (status, error, message) => json({ error, message }, status);

function randomHex(bytes) {
  const b = new Uint8Array(bytes);
  crypto.getRandomValues(b);
  return [...b].map((x) => x.toString(16).padStart(2, "0")).join("");
}
async function sha256(text) {
  const h = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(text));
  return [...new Uint8Array(h)].map((x) => x.toString(16).padStart(2, "0")).join("");
}
function admins(env) {
  return new Set(String(env.ADMIN_IDS || "").split(/[\s,]+/).filter(Boolean));
}
function settingsMissing(env) {
  return ["PUBLIC_URL", "DISCORD_CLIENT_ID", "DISCORD_CLIENT_SECRET", "DISCORD_GUILD_ID"].filter((k) => !env[k]);
}
function cleanText(text, max) {
  if (text == null) return "";
  if (typeof text !== "string") throw new CodeError("the description isn't text");
  const t = [...text.replace(/\r\n?/g, "\n")].filter((c) => c === "\n" || !/[\p{Cc}\p{Cf}]/u.test(c)).join("").trim();
  if ([...t].length > max) throw new CodeError(`the description is longer than ${max} characters`);
  if (/(:\/\/|www\.|discord\.gg|discord\.com\/invite)/i.test(t)) throw new CodeError("links aren't allowed in a description");
  return t;
}
function postOut(row, me) {
  return {
    id: row.id,
    kind: row.kind,
    name: row.name,
    who: row.who,
    description: row.description,
    pieces: row.pieces,
    created: row.created,
    downloads: row.downloads,
    author: { id: row.user_id, name: row.author_name ?? "", avatar: row.author_avatar ?? "" },
    mine: !!me && me.id === row.user_id,
    ...(row.hidden ? { hidden: true } : {}),
  };
}
const htmlPage = (title, text) =>
  new Response(
    `<!doctype html><meta charset="utf-8"><title>${title}</title><body style="font-family:Segoe UI,sans-serif;background:#0f1115;color:#e8ebf2;` +
      `display:grid;place-items:center;height:90vh"><div style="max-width:480px"><h2>${title}</h2><p>${text}</p></div>`,
    { headers: { "content-type": "text/html; charset=utf-8" } },
  );

async function currentUser(request, env) {
  const auth = request.headers.get("authorization") || "";
  const m = /^Bearer ([0-9a-f]{64})$/.exec(auth);
  if (!m) return null;
  const row = await env.DB.prepare(
    "SELECT u.id, u.name, u.avatar, u.banned FROM sessions s JOIN users u ON u.id = s.user_id WHERE s.token_hash = ? AND s.expires > ?",
  )
    .bind(await sha256(m[1]), now())
    .first();
  if (!row || row.banned) return null;
  return { id: row.id, name: row.name, avatar: row.avatar, admin: admins(env).has(row.id) };
}

// ---- sign-in -------------------------------------------------------------------------------------------------------
async function authLogin(url, env) {
  const port = Number(url.searchParams.get("port"));
  const nonce = url.searchParams.get("nonce") || "";
  if (!Number.isInteger(port) || port < 1024 || port > 65535 || !/^[A-Za-z0-9]{16,64}$/.test(nonce))
    return htmlPage("Sign-in didn't start", "Start it from the Outfit &amp; Body Manager app.");
  const state = randomHex(16);
  await env.DB.prepare("DELETE FROM logins WHERE created < ?").bind(now() - 600).run();
  await env.DB.prepare("INSERT INTO logins (state, port, nonce, created) VALUES (?, ?, ?, ?)").bind(state, port, nonce, now()).run();
  const q = new URLSearchParams({
    client_id: env.DISCORD_CLIENT_ID,
    response_type: "code",
    redirect_uri: `${env.PUBLIC_URL}/auth/callback`,
    scope: "identify guilds.members.read",
    state,
    prompt: "none",
  });
  return Response.redirect(`https://discord.com/oauth2/authorize?${q}`, 302);
}

async function authCallback(url, env) {
  const state = url.searchParams.get("state") || "";
  const login = await env.DB.prepare("SELECT port, nonce, created FROM logins WHERE state = ?").bind(state).first();
  if (!login || login.created < now() - 600) return htmlPage("Sign-in expired", "Start it again from the app.");
  await env.DB.prepare("DELETE FROM logins WHERE state = ?").bind(state).run();
  const back = (params) => Response.redirect(`http://127.0.0.1:${login.port}/callback?${new URLSearchParams({ nonce: login.nonce, ...params })}`, 302);
  const code = url.searchParams.get("code");
  if (!code) return back({ error: "cancelled" });
  const tok = await fetch(`${DISCORD_API}/oauth2/token`, {
    method: "POST",
    headers: { "content-type": "application/x-www-form-urlencoded" },
    body: new URLSearchParams({
      grant_type: "authorization_code",
      code,
      redirect_uri: `${env.PUBLIC_URL}/auth/callback`,
      client_id: env.DISCORD_CLIENT_ID,
      client_secret: env.DISCORD_CLIENT_SECRET,
    }),
  });
  if (!tok.ok) return back({ error: "discord" });
  const { access_token } = await tok.json();
  const headers = { authorization: `Bearer ${access_token}` };
  const meRes = await fetch(`${DISCORD_API}/users/@me`, { headers });
  if (!meRes.ok) return back({ error: "discord" });
  const me = await meRes.json();
  const member = await fetch(`${DISCORD_API}/users/@me/guilds/${env.DISCORD_GUILD_ID}/member`, { headers });
  if (member.status === 404) return back({ error: "not_member" });
  if (!member.ok) return back({ error: "discord" });
  const m = await member.json();
  const name = cleanName(String(m.nick || me.global_name || me.username || "player"));
  const avatar = me.avatar ? `https://cdn.discordapp.com/avatars/${me.id}/${me.avatar}.png?size=64` : "";
  const existing = await env.DB.prepare("SELECT banned FROM users WHERE id = ?").bind(me.id).first();
  if (existing?.banned) return back({ error: "banned" });
  await env.DB.prepare(
    "INSERT INTO users (id, name, avatar, created) VALUES (?, ?, ?, ?) ON CONFLICT(id) DO UPDATE SET name = excluded.name, avatar = excluded.avatar",
  )
    .bind(me.id, name, avatar, now())
    .run();
  const token = randomHex(32);
  await env.DB.prepare("DELETE FROM sessions WHERE expires < ?").bind(now()).run();
  await env.DB.prepare("INSERT INTO sessions (token_hash, user_id, created, expires) VALUES (?, ?, ?, ?)")
    .bind(await sha256(token), me.id, now(), now() + SESSION_DAYS * DAY)
    .run();
  return back({ token });
}

// ---- the library ---------------------------------------------------------------------------------------------------
const POST_COLS =
  "p.id, p.user_id, p.kind, p.name, p.who, p.description, p.pieces, p.created, p.downloads, p.hidden, u.name AS author_name, u.avatar AS author_avatar";

async function listPosts(url, env, me) {
  const where = ["p.hidden = 0", "u.banned = 0"];
  const args = [];
  const kind = url.searchParams.get("kind");
  if (kind) {
    if (!["outfits", "bodies", "both"].includes(kind)) return fail(400, "bad_kind", "kind is outfits, bodies or both");
    where.push("p.kind = ?"), args.push(kind);
  }
  const who = url.searchParams.get("who");
  if (who) {
    if (!["jason", "lucia"].includes(who)) return fail(400, "bad_who", "who is jason or lucia");
    where.push("(p.who = ? OR p.who = '')"), args.push(who);
  }
  const q = (url.searchParams.get("q") || "").trim().slice(0, 60);
  if (q) where.push("(p.name LIKE ? ESCAPE '\\' OR p.description LIKE ? ESCAPE '\\' OR u.name LIKE ? ESCAPE '\\')"), args.push(...Array(3).fill(`%${q.replace(/[\\%_]/g, "\\$&")}%`));
  const author = url.searchParams.get("author");
  if (author) where.push("p.user_id = ?"), args.push(author);
  const sort = url.searchParams.get("sort") === "popular" ? "p.downloads DESC, p.created DESC, p.rowid DESC" : "p.created DESC, p.rowid DESC";
  const page = Math.max(1, Math.min(1000, Number(url.searchParams.get("page")) || 1));
  const { results } = await env.DB.prepare(
    `SELECT ${POST_COLS} FROM posts p JOIN users u ON u.id = p.user_id WHERE ${where.join(" AND ")} ORDER BY ${sort} LIMIT ? OFFSET ?`,
  )
    .bind(...args, PAGE + 1, (page - 1) * PAGE)
    .all();
  return json({ posts: results.slice(0, PAGE).map((r) => postOut(r, me)), more: results.length > PAGE, page });
}

async function getPost(id, env, me) {
  const row = await env.DB.prepare(`SELECT ${POST_COLS}, p.code, u.banned FROM posts p JOIN users u ON u.id = p.user_id WHERE p.id = ?`).bind(id).first();
  const allowed = me && (me.admin || me.id === row?.user_id);
  if (!row || ((row.hidden || row.banned) && !allowed)) return fail(404, "not_found", "That post isn't there any more.");
  await env.DB.prepare("UPDATE posts SET downloads = downloads + 1 WHERE id = ?").bind(id).run();
  return json({ ...postOut(row, me), code: row.code });
}

async function publish(request, env, me) {
  let body;
  try {
    body = await request.json();
  } catch {
    return fail(400, "bad_request", "Send JSON: {code, description}.");
  }
  let item, description;
  try {
    item = await decodeCode(body?.code);
    description = cleanText(body?.description, MAX_DESCRIPTION);
    if (body?.name != null) item.name = cleanName(body.name);
  } catch (e) {
    if (e instanceof CodeError) return fail(400, "bad_code", e.message);
    throw e;
  }
  const today = await env.DB.prepare("SELECT COUNT(*) AS n FROM posts WHERE user_id = ? AND created > ?").bind(me.id, now() - DAY).first();
  if ((today?.n || 0) >= POSTS_PER_DAY) return fail(429, "too_many", `You can publish ${POSTS_PER_DAY} a day. Try again tomorrow.`);
  const signature = await signatureOf(item);
  const same = await env.DB.prepare("SELECT id, name FROM posts WHERE signature = ?").bind(signature).first();
  if (same) return fail(409, "already_published", `It's already in the library as "${same.name}".`);
  const id = randomHex(8);
  const pieces = item.outfit ? item.outfit.split(",").length : 0;
  await env.DB.prepare(
    "INSERT INTO posts (id, user_id, kind, name, who, description, code, signature, pieces, created) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
  )
    .bind(id, me.id, item.kind, item.name, item.who, description, item.code, signature, pieces, now())
    .run();
  const row = await env.DB.prepare(`SELECT ${POST_COLS} FROM posts p JOIN users u ON u.id = p.user_id WHERE p.id = ?`).bind(id).first();
  return json(postOut(row, me), 201);
}

async function deletePost(id, env, me) {
  const row = await env.DB.prepare("SELECT user_id FROM posts WHERE id = ?").bind(id).first();
  if (!row) return fail(404, "not_found", "That post isn't there any more.");
  if (row.user_id !== me.id && !me.admin) return fail(403, "not_yours", "You can only delete your own posts.");
  await env.DB.batch([env.DB.prepare("DELETE FROM posts WHERE id = ?").bind(id), env.DB.prepare("DELETE FROM reports WHERE post_id = ?").bind(id)]);
  return json({ deleted: id });
}

async function report(id, request, env, me) {
  let body = {};
  try {
    body = await request.json();
  } catch {}
  let reason;
  try {
    reason = cleanText(body?.reason ?? "", 200);
  } catch (e) {
    return fail(400, "bad_reason", e.message);
  }
  const row = await env.DB.prepare("SELECT user_id FROM posts WHERE id = ?").bind(id).first();
  if (!row) return fail(404, "not_found", "That post isn't there any more.");
  if (row.user_id === me.id) return fail(400, "own_post", "That's your own post: delete it instead.");
  await env.DB.prepare("INSERT OR IGNORE INTO reports (post_id, user_id, reason, created) VALUES (?, ?, ?, ?)").bind(id, me.id, reason, now()).run();
  const n = await env.DB.prepare("SELECT COUNT(*) AS n FROM reports WHERE post_id = ?").bind(id).first();
  if ((n?.n || 0) >= REPORTS_TO_HIDE) await env.DB.prepare("UPDATE posts SET hidden = 1 WHERE id = ?").bind(id).run();
  return json({ reported: id });
}

// ---- admins --------------------------------------------------------------------------------------------------------
async function adminReports(env) {
  const { results } = await env.DB.prepare(
    `SELECT ${POST_COLS}, COUNT(r.user_id) AS reports, GROUP_CONCAT(r.reason, ' | ') AS reasons FROM posts p JOIN users u ON u.id = p.user_id ` +
      "JOIN reports r ON r.post_id = p.id GROUP BY p.id ORDER BY p.hidden DESC, reports DESC LIMIT 100",
  ).all();
  return json({ posts: results.map((r) => ({ ...postOut(r, null), reports: r.reports, reasons: r.reasons || "" })) });
}
async function adminRestore(id, env) {
  await env.DB.batch([env.DB.prepare("UPDATE posts SET hidden = 0 WHERE id = ?").bind(id), env.DB.prepare("DELETE FROM reports WHERE post_id = ?").bind(id)]);
  return json({ restored: id });
}
async function adminBan(userId, request, env) {
  let body = {};
  try {
    body = await request.json();
  } catch {}
  const banned = body?.banned === false ? 0 : 1;
  await env.DB.prepare("UPDATE users SET banned = ? WHERE id = ?").bind(banned, userId).run();
  if (banned) await env.DB.prepare("DELETE FROM sessions WHERE user_id = ?").bind(userId).run();
  return json({ user: userId, banned: !!banned });
}

// ---- routes --------------------------------------------------------------------------------------------------------
async function route(request, env) {
  const url = new URL(request.url);
  const path = url.pathname.replace(/\/+$/, "") || "/";
  const method = request.method;
  if (path === "/" || path === "/api") return json({ name: "Outfit & Body Manager community", ok: true, setup: settingsMissing(env).length === 0 });
  if (settingsMissing(env).length) return fail(503, "not_set_up", `The server isn't set up yet (missing: ${settingsMissing(env).join(", ")}).`);
  if (path === "/auth/login" && method === "GET") return authLogin(url, env);
  if (path === "/auth/callback" && method === "GET") return authCallback(url, env);

  const me = await currentUser(request, env);
  const need = () => (me ? null : fail(401, "sign_in", "Sign in with Discord first."));
  if (path === "/auth/logout" && method === "POST") {
    const m = /^Bearer ([0-9a-f]{64})$/.exec(request.headers.get("authorization") || "");
    if (m) await env.DB.prepare("DELETE FROM sessions WHERE token_hash = ?").bind(await sha256(m[1])).run();
    return json({ signed_out: true });
  }
  if (path === "/api/me" && method === "GET") return need() || json({ user: me });
  if (path === "/api/me/posts" && method === "GET") {
    if (!me) return need();
    const { results } = await env.DB.prepare(`SELECT ${POST_COLS} FROM posts p JOIN users u ON u.id = p.user_id WHERE p.user_id = ? ORDER BY p.created DESC, p.rowid DESC LIMIT 200`)
      .bind(me.id)
      .all();
    return json({ posts: results.map((r) => postOut(r, me)) });
  }
  if (path === "/api/posts" && method === "GET") return listPosts(url, env, me);
  if (path === "/api/posts" && method === "POST") return need() || publish(request, env, me);
  let m = /^\/api\/posts\/([0-9a-f]{16})$/.exec(path);
  if (m && method === "GET") return getPost(m[1], env, me);
  if (m && method === "DELETE") return need() || deletePost(m[1], env, me);
  m = /^\/api\/posts\/([0-9a-f]{16})\/report$/.exec(path);
  if (m && method === "POST") return need() || report(m[1], request, env, me);
  if (path.startsWith("/api/admin/")) {
    if (!me) return need();
    if (!me.admin) return fail(403, "not_admin", "Only admins can do that.");
    if (path === "/api/admin/reports" && method === "GET") return adminReports(env);
    m = /^\/api\/admin\/posts\/([0-9a-f]{16})\/restore$/.exec(path);
    if (m && method === "POST") return adminRestore(m[1], env);
    m = /^\/api\/admin\/users\/(\d{5,25})\/ban$/.exec(path);
    if (m && method === "POST") return adminBan(m[1], request, env);
  }
  return fail(404, "no_such_path", "Nothing here.");
}

export default {
  async fetch(request, env) {
    try {
      return await route(request, env);
    } catch (e) {
      console.error(e);
      return fail(500, "server_error", "Something went wrong on the server.");
    }
  },
};
