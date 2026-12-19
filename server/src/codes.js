// Outfit & Body Manager community server - share codes, checked exactly as the desktop app checks them
// (app/omcore.py: decode / validate). A code is <PREFIX>1-<base64url of: version byte, zlib JSON, CRC32>.
// Nothing is saved that doesn't pass every check here.

export const KINDS = { OUTFIT: "outfits", BODY: "bodies", BOTH: "both" };
const MAX_NAME = 48, MAX_OUTFIT = 64 * 1024, MAX_CODE = 16000, MAX_DECODED = 128 * 1024;
const TOKEN_RE = /^[A-Za-z0-9:=._-]{1,80}$/;
const KEY_RE = /^[a-z0-9_]{1,40}$/;
const SHAPE_GROUPS = ["body", "face", "fit", "bounce"];

export class CodeError extends Error {}

let CRC_TABLE;
function crc32(bytes) {
  if (!CRC_TABLE) {
    CRC_TABLE = new Uint32Array(256);
    for (let n = 0; n < 256; n++) {
      let c = n;
      for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
      CRC_TABLE[n] = c >>> 0;
    }
  }
  let crc = 0xffffffff;
  for (const b of bytes) crc = CRC_TABLE[(crc ^ b) & 0xff] ^ (crc >>> 8);
  return (crc ^ 0xffffffff) >>> 0;
}

function fromBase64Url(text) {
  const b64 = text.replace(/-/g, "+").replace(/_/g, "/") + "=".repeat((4 - (text.length % 4)) % 4);
  let bin;
  try {
    bin = atob(b64);
  } catch {
    throw new CodeError("the code isn't valid (it was cut or changed)");
  }
  const out = new Uint8Array(bin.length);
  for (let i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
  return out;
}

async function inflate(bytes) {
  const stream = new Blob([bytes]).stream().pipeThrough(new DecompressionStream("deflate"));
  const reader = stream.getReader();
  const parts = [];
  let total = 0;
  try {
    for (;;) {
      const { value, done } = await reader.read();
      if (done) break;
      total += value.length;
      if (total > MAX_DECODED) {
        await reader.cancel();
        throw new CodeError("the code is too big");
      }
      parts.push(value);
    }
  } catch (e) {
    if (e instanceof CodeError) throw e;
    throw new CodeError("the code is damaged");
  }
  const out = new Uint8Array(total);
  let at = 0;
  for (const p of parts) out.set(p, at), (at += p.length);
  return out;
}

export function cleanName(name) {
  if (typeof name !== "string") throw new CodeError("the name isn't text");
  // printable only, like Python's str.isprintable(): no control or format characters, no line breaks
  const kept = [...name].filter((c) => !/[\p{Cc}\p{Cf}\p{Zl}\p{Zp}\p{Cs}\p{Co}\p{Cn}]/u.test(c) && (c === " " || !/\s/.test(c)));
  const out = [...kept.join("").trim()].slice(0, MAX_NAME).join("").trim();
  if (!out) throw new CodeError("the name is empty");
  return out;
}

function cleanOutfit(outfit) {
  if (typeof outfit !== "string" || !outfit || outfit.length > MAX_OUTFIT) throw new CodeError("not an outfit");
  const tokens = outfit.split(",").filter(Boolean);
  if (!tokens.length || tokens.length > 2000) throw new CodeError("not an outfit");
  tokens.forEach((t, i) => {
    if (!TOKEN_RE.test(t)) throw new CodeError(`piece ${i + 1} isn't one the menu knows`);
  });
  return tokens.join(",");
}

function isNumber(v) {
  return typeof v === "number" && Number.isFinite(v);
}

function cleanShape(shape) {
  if (!shape || typeof shape !== "object" || Array.isArray(shape)) throw new CodeError("the body shape isn't an object");
  const out = {};
  for (const g of SHAPE_GROUPS) {
    const vals = shape[g] ?? {};
    if (!vals || typeof vals !== "object" || Array.isArray(vals) || Object.keys(vals).length > 256) throw new CodeError(`body shape: bad ${g}`);
    const clean = {};
    for (const [k, v] of Object.entries(vals)) {
      if (!KEY_RE.test(k)) throw new CodeError(`body shape: bad key ${k}`);
      if (!isNumber(v) || v < -500 || v > 500) throw new CodeError(`body shape: ${g}.${k} isn't a number the menu takes`);
      clean[k] = Math.round(v * 1000) / 1000;
    }
    out[g] = clean;
  }
  const size = shape.size ?? 100;
  if (!isNumber(size) || size < 50 || size > 300) throw new CodeError("body shape: bad size");
  out.size = size;
  const stand = shape.stand ?? true;
  if (typeof stand !== "boolean") throw new CodeError("body shape: bad stand");
  out.stand = stand;
  if (shape.who === "jason" || shape.who === "lucia") out.who = shape.who;
  return out;
}

// -> {kind, name, who, outfit, shape, code} (code: the code as given, with spaces and line breaks taken out)
export async function decodeCode(raw) {
  if (typeof raw !== "string") throw new CodeError("no code");
  const code = raw.replace(/\s+/g, "");
  if (code.length > MAX_CODE) throw new CodeError("that's too long to be a code");
  const m = /^(OUTFIT|BODY|BOTH)(\d{1,3})-([A-Za-z0-9_-]+)$/.exec(code);
  if (!m) throw new CodeError("that isn't an outfit, body type or outfit + body code (OUTFIT1-, BODY1- or BOTH1-)");
  if (Number(m[2]) !== 1) throw new CodeError(`this code is from another version (v${m[2]})`);
  const blob = fromBase64Url(m[3]);
  if (blob.length < 6) throw new CodeError("the code is too short (was it cut off?)");
  const body = blob.subarray(0, blob.length - 4);
  const crc = new DataView(blob.buffer, blob.byteOffset + blob.length - 4, 4).getUint32(0, false);
  if (crc32(body) !== crc) throw new CodeError("the code was copied wrong (a part is missing or changed)");
  if (body[0] !== 1) throw new CodeError("the code's version doesn't match");
  let d;
  try {
    d = JSON.parse(new TextDecoder("utf-8", { fatal: true }).decode(await inflate(body.subarray(1))));
  } catch (e) {
    if (e instanceof CodeError) throw e;
    throw new CodeError("the code is damaged");
  }
  if (!d || typeof d !== "object" || Array.isArray(d)) throw new CodeError("the code is damaged");
  const kind = KINDS[m[1]];
  const who = d.who ?? "";
  if (!["jason", "lucia", ""].includes(who)) throw new CodeError("who is jason or lucia");
  const item = { kind, name: cleanName(d.name ?? ""), who, outfit: "", shape: {}, code };
  if (kind !== "bodies") {
    item.outfit = cleanOutfit(d.outfit);
    if (!who) throw new CodeError("an outfit is Jason's or Lucia's");
  }
  if (kind !== "outfits") item.shape = cleanShape(d.shape);
  return item;
}

// What makes two items the same whatever they're called (as the app's Item.signature), as a SHA-256 hex.
export async function signatureOf(item) {
  const shape = Object.fromEntries(Object.entries(item.shape).filter(([k]) => k !== "who").sort(([a], [b]) => (a < b ? -1 : 1)));
  const sortDeep = (v) =>
    v && typeof v === "object" && !Array.isArray(v) ? Object.fromEntries(Object.keys(v).sort().map((k) => [k, sortDeep(v[k])])) : v;
  const parts = [item.kind, item.kind === "bodies" ? "" : item.who, item.outfit.split(",").filter(Boolean).sort(), sortDeep(shape)];
  const bytes = new TextEncoder().encode(JSON.stringify(parts));
  const h = await crypto.subtle.digest("SHA-256", bytes);
  return [...new Uint8Array(h)].map((b) => b.toString(16).padStart(2, "0")).join("");
}
