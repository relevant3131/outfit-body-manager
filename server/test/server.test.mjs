import test from "node:test";
import assert from "node:assert/strict";
import worker from "../src/index.js";
import { decodeCode } from "../src/codes.js";
import { env as makeEnv, fakeDiscord, makeCode } from "./harness.mjs";

const OUTFIT = { name: "Beach Day", who: "lucia", outfit: "12510F45,live:5FBE6413,=ADB206B7:F87BA513" };
const BODY = { name: "Athletic", who: "lucia", shape: { body: { hip_width: -40 }, size: 105, face: {}, fit: {}, bounce: {}, stand: true } };
const BOTH = { name: "Beach Look", who: "lucia", outfit: "12510F45", shape: { body: { belly: 20 }, size: 100 } };

const users = {
  10001: { id: "10001", username: "nate", global_name: "Nate", avatar: null },
  20002: { id: "20002", username: "sam", global_name: "Sam", avatar: "abc" },
  30003: { id: "30003", username: "kit", global_name: "Kit", avatar: null },
  40004: { id: "40004", username: "lee", global_name: "Lee", avatar: null },
  50005: { id: "50005", username: "outsider", global_name: null, avatar: null },
};
const members = new Set(["10001", "20002", "30003", "40004"]);

async function call(env, method, path, { token, body } = {}) {
  const headers = {};
  if (token) headers.authorization = `Bearer ${token}`;
  if (body !== undefined) headers["content-type"] = "application/json";
  const res = await worker.fetch(new Request("https://obm.example" + path, { method, headers, body: body === undefined ? undefined : JSON.stringify(body) }), env);
  const type = res.headers.get("content-type") || "";
  return { status: res.status, location: res.headers.get("location"), data: type.includes("json") ? await res.json() : await res.text() };
}

async function signIn(env, userId) {
  const start = await call(env, "GET", "/auth/login?port=50123&nonce=abcdefabcdefabcdef12");
  assert.equal(start.status, 302);
  const auth = new URL(start.location);
  assert.equal(auth.origin + auth.pathname, "https://discord.com/oauth2/authorize");
  assert.equal(auth.searchParams.get("scope"), "identify guilds.members.read");
  assert.equal(auth.searchParams.get("redirect_uri"), "https://obm.example/auth/callback");
  const state = auth.searchParams.get("state");
  const cb = await call(env, "GET", `/auth/callback?code=code-${userId}&state=${state}`);
  assert.equal(cb.status, 302);
  const back = new URL(cb.location);
  assert.equal(back.origin, "http://127.0.0.1:50123");
  assert.equal(back.searchParams.get("nonce"), "abcdefabcdefabcdef12");
  return back.searchParams;
}

test("codes are checked as the app checks them", async () => {
  const o = await decodeCode(makeCode("OUTFIT", OUTFIT));
  assert.equal(o.kind, "outfits");
  assert.equal(o.who, "lucia");
  const b = await decodeCode(makeCode("BOTH", BOTH));
  assert.equal(b.kind, "both");
  assert.equal(b.shape.size, 100);
  const good = makeCode("BODY", BODY);
  await assert.rejects(decodeCode(good.slice(0, -4) + "AAAA"), /copied wrong|isn't valid/);
  await assert.rejects(decodeCode("hello"), /isn't an outfit/);
  await assert.rejects(decodeCode(makeCode("OUTFIT", { ...OUTFIT, who: "" })), /Jason's or Lucia's/);
  await assert.rejects(decodeCode(makeCode("OUTFIT", { ...OUTFIT, outfit: "12510F45,bad piece\n" })), /piece 2/);
  await assert.rejects(decodeCode(makeCode("BODY", { ...BODY, shape: { body: { x: 9999 } } })), /isn't a number/);
  await assert.rejects(decodeCode(makeCode("BODY", { name: "x".repeat(10), shape: { size: 1000 } })), /bad size/);
  const zip = makeCode("OUTFIT", { ...OUTFIT, outfit: Array(1900).fill("12345678").join(",") + "," + "A".repeat(80) });
  await assert.rejects(decodeCode(zip + "x".repeat(20000)), /too long/);
});

test("sign-in: members only, banned users refused, tokens work and end", async () => {
  const env = makeEnv();
  const restore = fakeDiscord(users, members);
  try {
    const out = await signIn(env, "50005");
    assert.equal(out.get("error"), "not_member");
    const ok = await signIn(env, "20002");
    const token = ok.get("token");
    assert.match(token, /^[0-9a-f]{64}$/);
    const me = await call(env, "GET", "/api/me", { token });
    assert.equal(me.data.user.name, "Sam");
    assert.equal(me.data.user.admin, false);
    assert.equal((await call(env, "GET", "/api/me", { token: "f".repeat(64) })).status, 401);
    // the same state can't be used twice
    const start = await call(env, "GET", "/auth/login?port=50123&nonce=abcdefabcdefabcdef12");
    const state = new URL(start.location).searchParams.get("state");
    await call(env, "GET", `/auth/callback?code=code-30003&state=${state}`);
    assert.equal((await call(env, "GET", `/auth/callback?code=code-30003&state=${state}`)).status, 200); // the "expired" page
    assert.equal((await call(env, "POST", "/auth/logout", { token })).status, 200);
    assert.equal((await call(env, "GET", "/api/me", { token })).status, 401);
    assert.equal((await call(env, "GET", "/auth/login?port=80&nonce=short")).status, 200); // refused: a page, no redirect
  } finally {
    restore();
  }
});

test("publish, browse, get, report, delete, admin", async () => {
  const env = makeEnv();
  const restore = fakeDiscord(users, members);
  try {
    const sam = (await signIn(env, "20002")).get("token");
    const kit = (await signIn(env, "30003")).get("token");
    const lee = (await signIn(env, "40004")).get("token");
    const nate = (await signIn(env, "10001")).get("token");
    assert.equal((await call(env, "GET", "/api/me", { token: nate })).data.user.admin, true);

    assert.equal((await call(env, "POST", "/api/posts", { body: { code: makeCode("OUTFIT", OUTFIT) } })).status, 401);
    const p1 = await call(env, "POST", "/api/posts", { token: sam, body: { code: makeCode("OUTFIT", OUTFIT), description: "For the beach." } });
    assert.equal(p1.status, 201, JSON.stringify(p1.data));
    assert.equal(p1.data.kind, "outfits");
    assert.equal(p1.data.author.name, "Sam");
    assert.equal(p1.data.pieces, 3);
    const p2 = await call(env, "POST", "/api/posts", { token: sam, body: { code: makeCode("BODY", BODY) } });
    const p3 = await call(env, "POST", "/api/posts", { token: kit, body: { code: makeCode("BOTH", BOTH) } });
    assert.equal(p2.status, 201);
    assert.equal(p3.status, 201);
    // the same outfit again, under another name, by someone else: refused
    const dup = await call(env, "POST", "/api/posts", { token: kit, body: { code: makeCode("OUTFIT", { ...OUTFIT, name: "Copy" }) } });
    assert.equal(dup.status, 409);
    assert.match(dup.data.message, /Beach Day/);
    // bad codes and links
    assert.equal((await call(env, "POST", "/api/posts", { token: kit, body: { code: "BODY1-AAAA" } })).status, 400);
    const link = await call(env, "POST", "/api/posts", { token: kit, body: { code: makeCode("BODY", { ...BODY, name: "B2", shape: { size: 110 } }), description: "see https://x.y" } });
    assert.equal(link.status, 400);

    // browse
    const all = await call(env, "GET", "/api/posts");
    assert.equal(all.data.posts.length, 3);
    assert.equal(all.data.posts[0].name, "Beach Look"); // newest first
    assert.equal(all.data.posts.some((p) => "code" in p), false);
    assert.deepEqual((await call(env, "GET", "/api/posts?kind=bodies")).data.posts.map((p) => p.name), ["Athletic"]);
    assert.deepEqual((await call(env, "GET", "/api/posts?q=beach&kind=outfits")).data.posts.map((p) => p.name), ["Beach Day"]);
    assert.deepEqual((await call(env, "GET", "/api/posts?q=sam")).data.posts.length, 2);
    assert.equal((await call(env, "GET", "/api/posts?q=100%25")).data.posts.length, 0);
    // get: the code, counted
    const got = await call(env, "GET", `/api/posts/${p1.data.id}`);
    assert.equal(got.data.code, makeCode("OUTFIT", OUTFIT));
    assert.equal((await decodeCode(got.data.code)).name, "Beach Day");
    await call(env, "GET", `/api/posts/${p1.data.id}`);
    assert.equal((await call(env, "GET", "/api/posts?sort=popular")).data.posts[0].id, p1.data.id);

    // delete: only your own (or an admin)
    assert.equal((await call(env, "DELETE", `/api/posts/${p1.data.id}`, { token: kit })).status, 403);
    assert.equal((await call(env, "DELETE", `/api/posts/${p2.data.id}`, { token: sam })).status, 200);
    assert.equal((await call(env, "GET", `/api/posts/${p2.data.id}`)).status, 404);

    // reports: three people hide a post; your own can't be reported
    assert.equal((await call(env, "POST", `/api/posts/${p3.data.id}/report`, { token: kit, body: {} })).status, 400);
    for (const t of [sam, lee]) assert.equal((await call(env, "POST", `/api/posts/${p3.data.id}/report`, { token: t, body: { reason: "not an outfit" } })).status, 200);
    await call(env, "POST", `/api/posts/${p3.data.id}/report`, { token: sam, body: {} }); // twice by one person counts once
    assert.equal((await call(env, "GET", "/api/posts")).data.posts.length, 2);
    await call(env, "POST", `/api/posts/${p3.data.id}/report`, { token: nate, body: { reason: "spam" } });
    assert.deepEqual((await call(env, "GET", "/api/posts")).data.posts.map((p) => p.name), ["Beach Day"]);
    assert.equal((await call(env, "GET", `/api/posts/${p3.data.id}`)).status, 404);
    assert.equal((await call(env, "GET", `/api/posts/${p3.data.id}`, { token: kit })).status, 200); // still the owner's
    const mine = await call(env, "GET", "/api/me/posts", { token: kit });
    assert.equal(mine.data.posts[0].hidden, true);

    // admins: the reports, restore, ban, remove anything
    assert.equal((await call(env, "GET", "/api/admin/reports", { token: sam })).status, 403);
    const reports = await call(env, "GET", "/api/admin/reports", { token: nate });
    assert.equal(reports.data.posts[0].reports, 3);
    assert.match(reports.data.posts[0].reasons, /spam/);
    await call(env, "POST", `/api/admin/posts/${p3.data.id}/restore`, { token: nate });
    assert.equal((await call(env, "GET", "/api/posts")).data.posts.length, 2);
    await call(env, "POST", "/api/admin/users/30003/ban", { token: nate, body: { banned: true } });
    assert.equal((await call(env, "GET", "/api/me", { token: kit })).status, 401);
    assert.deepEqual((await call(env, "GET", "/api/posts")).data.posts.map((p) => p.name), ["Beach Day"]);
    assert.equal((await signIn(env, "30003")).get("error"), "banned");
    assert.equal((await call(env, "DELETE", `/api/posts/${p1.data.id}`, { token: nate })).status, 200);
    assert.equal((await call(env, "GET", "/api/posts")).data.posts.length, 0);
  } finally {
    restore();
  }
});

test("a day's limit, and a server that isn't set up says so", async () => {
  const env = makeEnv();
  const restore = fakeDiscord(users, members);
  try {
    const sam = (await signIn(env, "20002")).get("token");
    for (let i = 0; i < 20; i++)
      assert.equal((await call(env, "POST", "/api/posts", { token: sam, body: { code: makeCode("BODY", { name: `B${i}`, shape: { size: 60 + i } }) } })).status, 201);
    assert.equal((await call(env, "POST", "/api/posts", { token: sam, body: { code: makeCode("BODY", { name: "B20", shape: { size: 90 } }) } })).status, 429);
  } finally {
    restore();
  }
  const bare = makeEnv({ DISCORD_CLIENT_SECRET: "" });
  const r = await call(bare, "GET", "/api/posts");
  assert.equal(r.status, 503);
  assert.match(r.data.message, /DISCORD_CLIENT_SECRET/);
  assert.equal((await call(bare, "GET", "/")).data.setup, false);
});
