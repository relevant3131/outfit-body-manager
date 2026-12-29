// SolaceVI for VI:MP - share codes. The same codes as the story mode app: OUTFIT1-, BODY1- and BOTH1-, base64 of a version
// byte, the zlib of the look's JSON, and a CRC32. ALL1- is every look in one code, packed the same way.
(function (root) {
'use strict';
const MAX_CODE = 96000, MAX_ALL = 6000000, MAX_DECODED = 256 * 1024, MAX_ALL_DECODED = 24 * 1024 * 1024, MAX_NAME = 48;
const TYPE = { OUTFIT: 'outfit', BODY: 'body', BOTH: 'both' };
const PREFIX = { outfit: 'OUTFIT', body: 'BODY', both: 'BOTH' };
const TOKEN = /^[A-Za-z0-9:=._-]{1,80}$/;
const B64 = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_';
const B64V = new Int8Array(128).fill(-1);
for (let i = 0; i < 64; ++i) B64V[B64.charCodeAt(i)] = i;
const CRC = new Uint32Array(256);
for (let n = 0; n < 256; ++n) {
  let c = n;
  for (let k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1;
  CRC[n] = c >>> 0;
}
class CodeError extends Error {}

function crc32(b, end) {
  let c = 0xFFFFFFFF;
  for (let i = 0; i < end; ++i) c = CRC[(c ^ b[i]) & 255] ^ (c >>> 8);
  return (c ^ 0xFFFFFFFF) >>> 0;
}
function toBase64(b) {
  let s = '';
  for (let i = 0; i < b.length; i += 3) {
    const n = b[i] << 16 | (b[i + 1] || 0) << 8 | (b[i + 2] || 0), left = b.length - i;
    s += B64[n >> 18] + B64[n >> 12 & 63] + (left > 1 ? B64[n >> 6 & 63] : '') + (left > 2 ? B64[n & 63] : '');
  }
  return s;
}
function fromBase64(s) {
  if (s.length % 4 === 1) return null;
  const out = new Uint8Array(Math.floor(s.length * 3 / 4));
  let n = 0, bits = 0, at = 0;
  for (let i = 0; i < s.length; ++i) {
    const v = B64V[s.charCodeAt(i)];
    if (v === undefined || v < 0) return null;
    n = (n << 6 | v) & 0xFFFFFF;
    bits += 6;
    if (bits >= 8) bits -= 8, out[at++] = n >> bits & 255;
  }
  return out;
}
const crcOk = s => {
  const b = fromBase64(s);
  if (!b || b.length < 6) return false;
  const e = b.length - 4;
  return crc32(b, e) === (b[e] << 24 | b[e + 1] << 16 | b[e + 2] << 8 | b[e + 3]) >>> 0;
};
async function through(stream, bytes, most) {
  const w = stream.writable.getWriter();
  w.write(bytes).catch(() => {});
  w.close().catch(() => {});
  const parts = [], r = stream.readable.getReader();
  let n = 0;
  for (;;) {
    const { done, value } = await r.read();
    if (done) break;
    n += value.length;
    if (most && n > most) { r.cancel().catch(() => {}); throw new CodeError('That code is too big.'); }
    parts.push(value);
  }
  const out = new Uint8Array(n);
  let at = 0;
  for (const p of parts) out.set(p, at), at += p.length;
  return out;
}
const deflate = b => through(new CompressionStream('deflate'), b);
const inflate = (b, most) => through(new DecompressionStream('deflate'), b, most);

// JSON with its keys in order, as the app writes it.
function sorted(v) {
  if (Array.isArray(v)) return v.map(sorted);
  if (v && typeof v === 'object') {
    const o = {};
    for (const k of Object.keys(v).sort()) if (v[k] !== undefined) o[k] = sorted(v[k]);
    return o;
  }
  return v;
}
// Discord drops the underscores of _abc_ before a '-' or at the end, and of __abc__: a code is made without any of those.
async function pack(prefix, payload) {
  let text = '';
  for (let n = 0; n < 400; ++n) {
    const raw = new TextEncoder().encode(JSON.stringify(sorted(n ? { ...payload, n: n < 10 ? n : n * 104729 % (n % 2 ? 99991 : 9999991) } : payload)));
    const z = await deflate(raw), b = new Uint8Array(z.length + 5);
    b[0] = 1;
    b.set(z, 1);
    const c = crc32(b, z.length + 1);
    b.set([c >>> 24, c >>> 16 & 255, c >>> 8 & 255, c & 255], z.length + 1);
    text = toBase64(b);
    if (!text.includes('_-') && !text.includes('__') && !text.endsWith('_')) break;
    if (raw.length > 60000 && n > 40) break;  // a code with everything in it is for pasting whole, not for a chat
  }
  return prefix + '1-' + text;
}
// A code that went through Discord before 1.3.3: the underscores put back, each guess checked by the code's own CRC.
function* pairs(s) {
  for (let j = 1; j <= s.length; ++j) {
    if (j < s.length && s[j] !== '-') continue;
    for (let i = j - 1; i >= 0 && s[i] !== '_'; --i) yield [i, s.slice(0, i) + '_' + s.slice(i, j) + '_' + s.slice(j)];
  }
}
function repair(s) {
  if (s.length > 12000) return null;
  const until = Date.now() + 4000, first = [];
  for (const p of pairs(s)) {
    if (crcOk(p[1])) return p[1];
    first.push(p);
  }
  if (first.length <= 700)
    for (const [i1, c1] of first)
      for (const [i2, c2] of pairs(c1)) {
        if (i2 > i1 + 1 && crcOk(c2)) return c2;
        if (Date.now() > until) return null;
      }
  for (const mark of ['_', '__'])
    for (let i = 0; i < s.length; ++i)
      for (let j = i + 1; j <= Math.min(s.length, i + 60) && s[j - 1] !== '_'; ++j) {
        if (crcOk(s.slice(0, i) + mark + s.slice(i, j) + mark + s.slice(j))) return s.slice(0, i) + mark + s.slice(i, j) + mark + s.slice(j);
        if (Date.now() > until) return null;
      }
  return null;
}
async function unpack(text, most) {
  if (!crcOk(text)) {
    text = repair(text);
    if (!text) throw new CodeError('That code was copied wrong: a part is missing or changed.');
  }
  const b = fromBase64(text);
  if (b[0] !== 1) throw new CodeError('That code is from another version.');
  let raw;
  try { raw = await inflate(b.slice(1, b.length - 4), most); } catch (e) { throw e instanceof CodeError ? e : new CodeError('That code is damaged.'); }
  try { return JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(raw)); } catch (e) { throw new CodeError('That code is damaged.'); }
}

// ---- A look, checked. Nothing it holds is thrown away: what this menu doesn't know stays in it. --------------------------
const num = (v, lo, hi) => typeof v === 'number' && isFinite(v) && v >= lo && v <= hi;
const isObj = v => !!v && typeof v === 'object' && !Array.isArray(v);
function cleanName(s) {
  s = typeof s === 'string' ? s.replace(/[\u0000-\u001f\u007f-\u009f]/g, '').trim().slice(0, MAX_NAME).trim() : '';
  return s;
}
function cleanLook(d) {
  if (!isObj(d) || !PREFIX[d.type]) throw new CodeError("That isn't an outfit or a character.");
  const name = cleanName(d.name);
  if (!name) throw new CodeError('That look has no name.');
  const out = { type: d.type, format: 1, name, who: d.who === 'jason' || d.who === 'lucia' ? d.who : '', created: num(d.created, 0, 4102444800) ? Math.floor(d.created) : 0 };
  if (d.type !== 'body') {
    const tokens = typeof d.outfit === 'string' && d.outfit.length <= 60000 ? d.outfit.split(',').filter(Boolean) : [];
    if (!tokens.length || tokens.length > 2000 || !tokens.every(t => TOKEN.test(t))) throw new CodeError('The clothes in that look are damaged.');
    out.outfit = tokens.join(',');
    if (!out.who) throw new CodeError('That look is damaged.');
  }
  if (d.type !== 'outfit') {
    if (!isObj(d.shape)) throw new CodeError('The body in that look is damaged.');
    for (const g of ['body', 'face', 'fit', 'bounce'])
      if (d.shape[g] !== undefined && (!isObj(d.shape[g]) || !Object.values(d.shape[g]).every(v => num(v, -500, 500)))) throw new CodeError('The body in that look is damaged.');
    if (d.shape.size !== undefined && !num(d.shape.size, 50, 300)) throw new CodeError('The body in that look is damaged.');
    out.shape = d.shape;
    if (!out.who && (d.shape.who === 'jason' || d.shape.who === 'lucia')) out.who = d.shape.who;
  }
  for (const k of ['face_of', 'body_of']) if (d.type === 'outfit' && typeof d[k] === 'string' && /^[a-z0-9_]{1,64}$/.test(d[k])) out[k] = d[k];
  if (typeof d.folder === 'string' && cleanName(d.folder)) out.folder = cleanName(d.folder);
  if (d.pinned === true) out.pinned = true;
  return out;
}
function payload(look) {
  const p = { name: look.name };
  if (look.who) p.who = look.who;
  if (look.type !== 'body') p.outfit = look.outfit;
  if (look.type !== 'outfit') p.shape = look.shape;
  if (look.face_of) p.face_of = look.face_of;
  if (look.body_of) p.body_of = look.body_of;
  return p;
}
async function encode(look) {
  look = cleanLook(look);
  const code = await pack(PREFIX[look.type], payload(look));
  if (code.length > MAX_CODE) throw new CodeError('That look is too big for a code.');
  return code;
}
const encodeAll = looks => pack('ALL', { looks: looks.map(l => { l = cleanLook(l); const p = { type: l.type, ...payload(l), created: l.created }; if (l.folder) p.folder = l.folder; if (l.pinned) p.pinned = true; return p; }) });

// Any code: the looks in it, and how many of an ALL code's couldn't be read.
async function decode(code) {
  code = String(code).replace(/\s+/g, '');
  const m = /^(OUTFIT|BODY|BOTH|ALL)(\d{1,3})-([A-Za-z0-9_-]+)$/.exec(code);
  if (!m) {
    if (/^(POSE|SCENE|THEME)\d/.test(code)) throw new CodeError('Poses, scenes and themes only work in story mode.');
    throw new CodeError("That isn't one of our codes. They start with OUTFIT1-, BODY1-, BOTH1- or ALL1-.");
  }
  if (m[2] !== '1') throw new CodeError('That code is from a newer version. Update this menu first.');
  if (code.length > (m[1] === 'ALL' ? MAX_ALL : MAX_CODE)) throw new CodeError("That's too long to be a code.");
  if (m[1] !== 'ALL') {
    const d = await unpack(m[3], MAX_DECODED);
    if (!isObj(d)) throw new CodeError('That code is damaged.');
    return { looks: [cleanLook({ ...d, type: TYPE[m[1]] })], bad: 0, all: false };
  }
  const d = await unpack(m[3], MAX_ALL_DECODED);
  if (!isObj(d) || !Array.isArray(d.looks) || d.looks.length > 2000) throw new CodeError('That code is damaged.');
  const looks = [];
  let bad = 0;
  for (const x of d.looks) try { looks.push(cleanLook(x)); } catch (e) { ++bad; }
  if (!looks.length) throw new CodeError('There are no looks in that code.');
  return { looks, bad, all: true };
}
// The same look: what it holds, whatever it's called or when it was made.
const same = (a, b) => a.type === b.type && JSON.stringify(sorted({ ...payload(a), name: '' })) === JSON.stringify(sorted({ ...payload(b), name: '' }));

// What a look holds, in one short word: equal words, equal looks.
const mark = l => {
  const s = JSON.stringify(sorted({ ...payload(l), type: l.type, name: '' }));
  let a = 0x811C9DC5, b = 0x1234567;
  for (let i = 0; i < s.length; ++i) a = Math.imul(a ^ s.charCodeAt(i), 0x01000193), b = Math.imul(b + s.charCodeAt(i), 0x5BD1E995) ^ b >>> 15;
  return (a >>> 0).toString(36) + (b >>> 0).toString(36) + s.length.toString(36);
};
// Many story mode saves, one after the other in one text. A file that was cut off or isn't one of ours is passed over.
function readMany(text) {
  const looks = [];
  let bad = 0, at = 0;
  while ((at = text.indexOf('{', at)) >= 0) {
    let deep = 0, quoted = false, end = -1;
    for (let i = at; i < text.length; ++i) {
      const c = text.charCodeAt(i);
      if (quoted) { if (c === 92) ++i; else if (c === 34) quoted = false; }
      else if (c === 34) quoted = true;
      else if (c === 123) ++deep;
      else if (c === 125 && !--deep) { end = i + 1; break; }
    }
    let d = null;
    try { d = end > 0 ? JSON.parse(text.slice(at, end)) : null; } catch (e) {}
    if (d) { try { looks.push(cleanLook(d)); } catch (e) { ++bad; } at = end; continue; }
    ++bad;
    const next = /[\r\n}]\{/g;  // each save starts a line of its own
    next.lastIndex = at + 1;
    const m = next.exec(text);
    if (!m) break;
    at = m.index + 1;
  }
  return { looks, bad };
}

const api = { mark, readMany, encode, encodeAll, decode, cleanLook, cleanName, same, CodeError, sorted, MAX_NAME };
if (typeof module !== 'undefined' && module.exports) module.exports = api;
else root.Codes = api;
})(typeof window !== 'undefined' ? window : globalThis);
