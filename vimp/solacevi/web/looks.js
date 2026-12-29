// SolaceVI for VI:MP - the game's pieces and people, and what a saved look means here. A piece is {item, style, cat}: style is the
// game's own version of it (0 the plain one), which is the high half of the key our saves hold.
(function (root) {
'use strict';
const PLAIN = 0x44E21C90, MOST = 64;
const LUCIA = '6B13B6B43F959856', JASON = 'FBF1DAE41545B75D';
const hex = (n, w) => (n >>> 0).toString(16).toUpperCase().padStart(w || 8, '0');
const style0 = v => (v >>> 0) === PLAIN ? 0 : v >>> 0;
const HEADS = [0x378AD10C, 0xC43CD230, 0x61326BC9];
const FACE = new Set([...HEADS, 0xEA24B45E, 0x87BBF6B1, 0x53A7715F, 0x96EDAE5C, 0x5CA211D2, 0xC348277E, 0xDE72533B, 0x9FA9B61D, 0xDD786BF7, 0xF87BA513, 0xEE602204, 0x123AA1AB]);
const FACE_STYLE = new Set([0x7C50AD43, 0xBC5D1108, 0x83A664E7, 0xBB5A1E47, 0x9F7CE58F, 0x8CBFFD53, 0x424F80A0]);  // brows, lashes, makeup: a face's, and kept as style in a save
const BODY = new Set([0x34596CE1, 0x4E347DC1, 0xB094E700, 0x6EDE472E, 0x05DCC7A8, 0x121D2B2B, 0x3817131D, 0x44925BFD, 0xCFDFF07D, 0x4B894C48, 0x71D870AD, 0xA684DF51, 0xAC82AD6B, 0x20AAFA4D, 0x5E03C64B, 0x2B7F9BC8]);
const NATURAL = new Set([0x7C50AD43, 0xC9469A2B, 0xB7F3ECA1, 0xC97C0C01, 0x2F8556CD]);  // brows and nails of their own
const HAIRCOLOR = 0x83BC550A, SKIN = 0x2B7F9BC8;
const HAIRISH = new Set([0x5438003C, 0x01ED8E42, 0xFEC4EFEA, HAIRCOLOR, 0x38B84C7D, 0xCDECC238, 0x3C31D8BF]);
const BARE = new Set([0x28B9713F, 0xF31883A7]);

// Where a wardrobe category sits, and what it takes the place of.
const TOP = 1, LEGS = 2, OUTER = 4, VEST = 8, BRA = 16, FEET = 32, SOCKS = 64, HEAD = 128;
const SITS = {
  'T-Shirts & Tops': [TOP], Shirts: [TOP], Sweatshirts: [TOP], Hoodies: [TOP], 'Jackets & Coats': [OUTER], 'Vests & Gilets': [VEST],
  'Bras & Bikini Tops': [BRA, BRA | TOP], 'Bodysuits & Swimsuits': [TOP | LEGS | BRA], 'Dresses & Jumpsuits': [TOP | LEGS], 'Coveralls & Unitards': [TOP | LEGS],
  'Outfits & Uniforms': [TOP | LEGS | OUTER | VEST], Pants: [LEGS], Shorts: [LEGS], Skirts: [LEGS], 'Bikini Bottoms & Leggings': [LEGS], Leggings: [LEGS],
  Shoes: [FEET], Socks: [SOCKS], 'Hats & Caps': [HEAD], Helmets: [HEAD],
};
const SITS_GAME = {  // the same by the game's own names for them
  shirts: TOP, tshirts: TOP, tanktops: TOP, sweatshirts: TOP, hoodies: TOP, jackets: OUTER, coats: OUTER, vests: VEST, gilets: VEST, bras: BRA,
  swimsuit: TOP | LEGS | BRA, lingerie: TOP | LEGS | BRA, dress: TOP | LEGS, costume: TOP | LEGS, cycling: LEGS, pants: LEGS, shorts: LEGS, skirts: LEGS, undies: LEGS,
  shoes: FEET, boots: FEET, socks: SOCKS, hats: HEAD, helmets: HEAD,
};
// Kinds that can be on twice: one more goes on beside the others.
const MANY = new Set(['Tattoos', 'Makeup', 'Piercings & Earrings', 'Body Hair', 'Skin Details', 'Bracelets', 'Rings', 'Other', 'Body Armor']);

function make(PIECES, PEOPLE, TABLES) {
  const cats = PIECES.cats.map(c => ({ key: c[0], group: c[1], men: c[2], women: c[3] }));
  const byKey = new Map(), byItem = new Map(), rows = {};
  const extraKey = (item, style) => item * 4294967296 + style;
  const add = (map, k, r) => { const v = map.get(k); if (v) v.push(r); else map.set(k, [r]); };
  for (const c of Object.keys(PIECES.rows)) {
    const v = PIECES.rows[c], list = rows[c] = [];
    for (let i = 0; i < v.length; i += 6) {
      const r = { item: v[i], style: v[i + 1], name: PIECES.names[v[i + 2]], variant: PIECES.names[v[i + 3]], sex: v[i + 4], where: v[i + 5], cat: +c };
      r.sits = PIECES.moves[hex(r.item)] !== undefined && !r.style ? PIECES.moves[hex(r.item)] : r.cat;
      list.push(r);
      add(byItem, r.item, r);
      add(byKey, r.item + ':' + r.style, r);
    }
  }
  const people = PEOPLE.rows.map(p => ({ key: p[0], id: p[1], name: p[2], group: p[3], sex: p[4], scale: p[5] / 1000 }));
  const personBy = new Map();
  for (const p of people) personBy.set(p.key, p), personBy.set(p.id, p);

  const place = cat => (TABLES.places[hex(cat || 0)] || ['', '']);
  const bare = cat => place(cat)[0].replace(/^(alt|proxy)/, '');
  const pickFor = (v, sex) => v && (v.find(r => r.sex === sex) || v.find(r => !r.sex) || v[0]);
  // The list entry of a worn or saved piece (sex: 1 men, 2 women), or undefined.
  function find(item, style, sex) {
    return pickFor(byKey.get(item + ':' + style0(style || 0)), sex) || (byItem.has(item) ? { ...pickFor(byItem.get(item), sex), guess: true } : undefined);
  }
  // clothes, hair, self (tattoos, makeup, beards, nails), face, body, or other
  function kind(p) {
    const cat = p.cat >>> 0, r = find(p.item, p.style), pl = place(cat), list = r && r.cat >= 0 ? cats[r.cat] : null;
    if (BARE.has(p.item)) return 'body';
    if (HEADS.includes(cat)) return 'face';
    if (BODY.has(cat)) return list && list.group === 0 && !r.guess && r.where === 0 ? 'clothes' : 'body';  // tight shorts and some tops are filed with the body
    if (FACE.has(cat)) return 'face';
    if (HAIRISH.has(cat) || pl[1] === 'hair' && bare(cat) === 'hair') return 'hair';
    if (pl[1] === 'hair') return 'self';
    if (pl[1] === 'cover' || pl[1] === 'extra') return 'clothes';
    if (list) return list.key === 'Hairstyles' || list.key === 'Hair Color' ? 'hair' : list.key === 'Piercings & Earrings' || list.group === 0 ? 'clothes' : 'self';
    if (FACE_STYLE.has(cat) || pl[1] === 'body') return 'self';
    return r || cat ? 'self' : 'other';
  }
  const isColour = p => (p.cat >>> 0) === HAIRCOLOR || ((find(p.item, p.style) || {}).cat === catNo('Hair Color'));
  const catNo = k => cats.findIndex(c => c.key === k);
  const natural = p => NATURAL.has(p.cat >>> 0) && !(find(p.item, p.style) || {}).item;
  // One place on the person: a second piece there takes the first one's.
  function spot(p) {
    const cat = p.cat >>> 0, k = kind(p);
    if (HEADS.includes(cat)) return 'head';
    if (k === 'body') return cat === SKIN ? 'skin' : 'body';
    if (bare(cat)) return bare(cat);
    const r = find(p.item, p.style);
    if (r && r.cat >= 0 && !MANY.has(cats[r.cat].key)) return 'list ' + cats[r.cat].key;
    return 'item ' + p.item;
  }
  function sits(p, listed) {  // [where it is, what it takes the place of]
    const r = listed || find(p.item, p.style);
    const s = r && r.sits >= 0 && SITS[cats[r.sits].key];
    if (s) return [s[0], s[1] || s[0]];
    const g = SITS_GAME[bare(p.cat)] || 0;
    return [g, g];
  }
  // Which of the worn pieces come off when this one goes on.
  function replaced(row, worn) {
    const p = { item: row.item, style: row.style, cat: 0 }, [, takes] = sits(p, row), key = row.sits >= 0 ? cats[row.sits].key : '', off = [];
    for (const w of worn) {
      if (w.item === row.item && style0(w.style) === row.style) continue;
      const k = kind(w);
      if (k === 'body' || k === 'face') continue;
      const r = find(w.item, w.style), wk = r && r.sits >= 0 ? cats[r.sits].key : '';
      const many = MANY.has(key) && key !== 'Makeup';
      if (w.item === row.item) off.push(w);
      else if (takes && k === 'clothes' && (sits(w)[0] & takes)) off.push(w);
      else if (key && !many && key !== 'Makeup' && wk === key) off.push(w);
      else if (key === 'Makeup' && wk === key && r.name === row.name) off.push(w);  // another shade of the same
      else if (key === 'Hairstyles' && k === 'hair' && !isColour(w) && bare(w.cat) !== 'hairstrands') off.push(w);
      else if (key === 'Hair Color' && isColour(w)) off.push(w);
      else if (key === 'Facial Hair' && bare(w.cat) === 'beard') off.push(w);
    }
    return off;
  }

  // ---- Saves ----
  const keyText = p => hex(style0(p.style) || PLAIN) + hex(p.item);
  const full = (p, sex) => `${hex(p.item)}:${hex(p.cat || 0)}:${keyText(p)}:${sex === 1 ? 'FF0F0411' : 'FF0F0401'}:${sex === 1 ? 1 : 0}`;
  function fromFull(t) {
    const f = t.split(':');
    if (f.length < 2 || !/^[0-9A-Fa-f]{8}$/.test(f[0]) || !/^[0-9A-Fa-f]{8}$/.test(f[1])) return null;
    const p = { item: parseInt(f[0], 16), cat: parseInt(f[1], 16), style: 0, keyed: false };
    if (f[2] && /^[0-9A-Fa-f]{16}$/.test(f[2]) && /[1-9A-Fa-f]/.test(f[2])) {
      p.keyed = true;
      p.style = style0(parseInt(f[2].slice(0, 8), 16));
      const it = parseInt(f[2].slice(8), 16);
      if (it) p.item = it;  // what goes on is the key's own piece
      if (f[4] === '0' || f[4] === '1') p.sex = f[4] === '1' ? 1 : 2;
    }
    return p.item ? p : null;
  }
  // The pieces of an outfit as saved: {clothes, hair, self, person (the face and body), hasHair, hasSelf, only}
  function readOutfit(text) {
    const o = { clothes: [], hair: [], self: [], person: [], hasHair: false, hasSelf: false, only: false, look: null };
    const named = [], exact = [];
    let drawn = 0;
    for (const raw of String(text || '').split(',')) {
      const t = raw.trim();
      if (!t) continue;
      if (t === 'only:clothes') o.only = true;
      else if (t === 'self:worn') o.hasSelf = true;
      else if (t.startsWith('hairset:')) o.hasHair = true;
      else if (t.startsWith('hairdrawn:')) drawn = parseInt(t.slice(10), 16) || 0;
      else if (t.startsWith('wear:')) o.look = t.slice(5).split(':')[0];
      else if (/^(only|picked|look):/.test(t) || t === 'under:worn' || t === 'under:all') continue;
      else {
        const m = /^(=|hair:|self:|live:|under:)?(.*)$/.exec(t), pre = m[1] || '';
        if (pre === 'hair:') o.hasHair = true;
        if (m[2].includes(':')) {
          const p = fromFull(m[2]);
          if (p) exact.push({ ...p, as: pre === 'hair:' ? 'hair' : pre === 'self:' ? 'self' : pre === 'under:' ? 'clothes' : '' });
        } else if (/^[0-9A-Fa-f]{8}$/.test(m[2])) named.push({ item: parseInt(m[2], 16), style: 0, cat: 0, keyed: false, as: pre === 'hair:' ? 'hair' : pre === 'self:' ? 'self' : '' });
      }
    }
    const seen = new Set();
    for (const p of [...exact.filter(p => p.keyed), ...exact.filter(p => !p.keyed), ...named]) {
      if (seen.has(p.item)) continue;
      seen.add(p.item);
      const k = p.as || kind(p);
      (k === 'hair' ? o.hair : k === 'clothes' ? o.clothes : k === 'face' || k === 'body' ? o.person : o.self).push(p);
    }
    if (drawn && !o.hair.some(isColour) && !seen.has(drawn)) o.hair.push({ item: drawn, style: 0, cat: HAIRCOLOR, keyed: false });
    if (!o.only) o.hasHair = o.hasHair || o.hair.length > 0, o.hasSelf = o.hasSelf || o.self.length > 0;
    return o;
  }
  const modelOf = t => {
    t = String(t || '').trim().toLowerCase();
    if (/^0x[0-9a-f]{1,16}$/.test(t)) return t.slice(2).toUpperCase().padStart(16, '0');
    const p = personBy.get(t);
    return p ? p.key : '';
  };
  const leadKey = who => who === 'jason' ? JASON : LUCIA;
  const texts = v => Array.isArray(v) ? v.filter(x => typeof x === 'string').slice(0, 96).map(fromFull).filter(Boolean) : [];
  const partPieces = part => part && typeof part.pieces === 'string' ? part.pieces.split(';').map(fromFull).filter(p => p && p.keyed) : [];
  // ---- The body itself. A ped's own build is a list of numbers, and the game gives every new ped of a model another build at random,
  // muscular or heavy, small or tall. So who a save is needs those numbers, not only the model: {size, c: {control: number}}.
  const CTL = TABLES.sliders.map(s => ({ key: s[0], more: hex(s[4]), less: s[5] ? hex(s[5]) : '' }));
  const LEAD_SIZE = { jason: 1.027, lucia: 0.942 };
  function bodyFrom(text) {  // "size=0.971;0978BF99=0.2;...", as saves have it
    const b = { size: 0, c: {} };
    if (typeof text !== 'string' || text.length > 8000) return null;
    let n = 0;
    for (const kv of text.split(';')) {
      const at = kv.indexOf('='), k = kv.slice(0, at), v = parseFloat(kv.slice(at + 1));
      if (at < 1 || !Number.isFinite(v)) continue;
      if (k === 'size') { if (v > 0.8 && v < 1.3) b.size = v; }
      else if (/^[0-9A-Fa-f]{1,8}$/.test(k) && Math.abs(v) <= 4 && n < 128) b.c[k.toUpperCase().padStart(8, '0')] = v, ++n;
    }
    return n ? b : null;
  }
  // Builds read in the game, for saves from before the numbers were in them: a model's look always comes with the same one. control: [more, less]
  const BUILDS = {
    '71458D0B04B43BE6:12': { chest_fat: [.5], breast_size: [.3], breast_spacing: [.4], belly_fat: [.2], hip_width: [.2], butt_fat: [.6], butt_size: [.2], thigh_fat: [.4], calf_fat: [.2], shoulder_fat: [.2],
      upper_arm_fat: [.2], forearm_fat: [.2], back_fat: [.2], neck_fat: [.2] },
    '26C09D3DBE732A9C:0': { chest_fat: [0, .2], belly_fat: [.1, .2], love_handles: [0, .2], hip_fat: [.25, .2], butt_fat: [.3, .2], thigh_fat: [.3, .2], calf_fat: [0, .2], shoulder_fat: [0, .2],
      upper_arm_fat: [0, .2], forearm_fat: [0, .2], back_fat: [0, .2], neck_fat: [0, .2] },
    'BE87B459DB325423:18': { chest_fat: [0, .4], chest_muscle: [.6], breast_height: [0, .2], chest_height: [.4], belly_fat: [0, .5], belly_muscle: [.6], love_handles_muscle: [.6], hip_fat: [0, .4],
      hip_muscle: [.8], butt_fat: [0, .3], butt_muscle: [.6], thigh_fat: [0, .4], thigh_muscle: [.8], calf_fat: [0, .3], calf_muscle: [.6], shoulder_fat: [0, .4], shoulder_muscle: [.4], upper_arm_fat: [0, .4],
      upper_arm_muscle: [.6], forearm_fat: [0, .4], back_fat: [0, .5], back_muscle: [.4], neck_fat: [0, .4], neck_muscle: [.4] },
  };
  function builtAs(model, look, saved) {
    const k = BUILDS[model + ':' + (look | 0)];
    if (!k) return saved;
    const b = { size: saved && saved.size || 0, c: {} };
    for (const c of CTL) { const v = k[c.key] || []; b.c[c.more] = v[0] || 0; if (c.less) b.c[c.less] = v[1] || 0; }
    return b;
  }
  const bodyText = b => b && b.c && Object.keys(b.c).length ? [`size=${b.size || 0}`, ...Object.keys(b.c).sort().map(k => `${k}=${+b.c[k].toFixed(4)}`)].join(';') : '';
  const at = (b, id) => b && b.c[id] || 0;
  const slid = (v, k) => { v = +(v || {})[k]; return Number.isFinite(v) ? Math.max(-100, Math.min(150, v)) : 0; };
  // Up to a point the story menu made somebody's body on Jason or Lucia with their sliders. Put on that person, who has it all already, it
  // would come twice. sliders: a save's. theirs: that person's numbers. lead: Jason's or Lucia's (null: not known here). What is left for
  // the person, null: it can't be told.
  function onThem(sliders, theirs, lead, sure) {
    let all = 0, off = 0;
    const more = {};
    for (const c of CTL) {
      const v = slid(sliders, c.key);
      all += Math.abs(v);
      let pct = 0;
      if (c.key !== 'hip_height' && c.more in theirs.c) {
        pct = theirs.c[c.more] - at(lead, c.more) - (c.less && c.less in theirs.c ? theirs.c[c.less] - at(lead, c.less) : 0);
        pct = Math.max(c.less ? -100 : -50, Math.min(150, Math.round(pct * 85)));
        if (Math.abs(pct) < 2) pct = 0;
      }
      off += Math.abs(v - pct);
      if (Math.abs(v - pct) >= 20) more[c.key] = v - pct;
    }
    if (!all) return {};
    if (!(off < (sure ? all * .35 : all - 5))) return lead || sure ? { ...sliders } : null;
    if (!lead) return more;  // without the lead's own numbers only a change that stands out is known to be one
    const out = {};
    for (const c of CTL) {
      const v = slid(sliders, c.key);
      if (!v) continue;
      if (!(c.more in theirs.c)) { out[c.key] = v; continue; }
      const left = Math.round((at(lead, c.more) + v / 100 - theirs.c[c.more] - (c.less && c.less in theirs.c ? at(lead, c.less) - theirs.c[c.less] : 0)) * 100);
      if (Math.abs(left) >= 2) out[c.key] = Math.max(-100, Math.min(150, left));
    }
    return out;
  }
  const whole = b => { const c = {}; for (const x of CTL) c[x.more] = at(b, x.more), x.less && (c[x.less] = at(b, x.less)); return { size: b && b.size || 0, c }; };
  const headed = v => v.some(p => HEADS.includes(p.cat >>> 0));
  // Who a character's save is: {model, parts (face and body pieces), style, whole, sliders {name: percent}, size, base (the body's own
  // numbers, null: as the game makes them), noFace, noBody (the save doesn't say: the game picks)}. leads: Jason's and Lucia's own numbers.
  function readPerson(look, leads) {
    const s = look.shape || {}, ped = s.ped && typeof s.ped === 'object' ? s.ped : s.mp ? s : null, part = k => s[k] && typeof s[k] === 'object' ? s[k] : {};
    const o = readOutfit(look.outfit), who = look.who === 'jason' || look.who === 'lucia' ? look.who : s.who === 'jason' ? 'jason' : 'lucia', lead = leads && leads[who] || null;
    const done = r => {
      const person = r.model !== LUCIA && r.model !== JASON;
      if (person && !headed(r.parts)) {  // the face and what else of them the clothes list still has
        const have = new Set(r.parts.map(spot));
        r.parts = [...r.parts, ...(r.model === modelOf(part('face_part').model) || r.model === modelOf(part('body_part').model) ? texts(s.look_pieces) : []).concat(o.person).filter(p => !have.has(spot(p)) && !(spot(p) === 'body' && !p.keyed) && (spot(p) === 'body' || have.add(spot(p))))];
      }
      r.noFace = person && !r.refs && !headed(r.parts), r.noBody = person && !r.refs && !r.base;
      return r;
    };
    if (ped) {
      const sl = ped.sliders || {}, model = modelOf(ped.look_of) || leadKey(look.who || ped.who), of = modelOf(part('body_part').model);
      let base = bodyFrom(ped.body_was) || builtAs(model, ped.look_known === false || ped.refs ? -1 : ped.look, !of || of === model ? bodyFrom(part('body_part').shape) : null), sliders = sl.body || {};
      if (sl.over !== 'ped' && Object.keys(sliders).length && model !== LUCIA && model !== JASON) {  // one early test version saved them over Jason's or Lucia's body
        if (base) sliders = onThem(sliders, base, lead, true) || {};
        else base = whole(lead);
      }
      return done({ model, parts: texts(ped.parts).filter(p => p.keyed), style: texts(ped.style), whole: ped.whole === true, sliders, size: typeof sl.size === 'number' ? sl.size : 100,
        base, refs: typeof ped.refs === 'string' ? ped.refs : '' });
    }
    const own = leadKey(look.who || s.who);
    const f = { model: modelOf((s.face_part || {}).model) || modelOf(s.face_of), pieces: partPieces(s.face_part), byLook: !!(s.face_part || {}).bylook || (!s.face_part && !!s.face_of) };
    const b = { model: modelOf((s.body_part || {}).model) || modelOf(s.body_of), pieces: partPieces(s.body_part), byLook: !!(s.body_part || {}).bylook || (!s.body_part && !!s.body_of) };
    const saved = bodyFrom(part('body_part').shape), theirs = b.byLook && s.body_part ? builtAs(b.model, s.body_part.look, saved) : saved, matched = part('body_part').matched === true;
    if (matched) b.model = '', b.pieces = [], b.byLook = false;  // their own body, by its sliders
    // whose look it was saved in: only when the save says nothing of a face and a body, as saves before 1.1.1
    const wear = o.look && s.face_of === undefined && s.body_of === undefined ? modelOf('0x' + o.look.replace(/^0x/i, '')) : '';
    const from = wear ? null : f.model && f.byLook ? f : b.model && b.byLook ? b : f.model && b.model ? b : null;
    const model = wear || (from ? from.model : own);
    const parts = [];
    if (!from || f !== from || f.pieces.length) parts.push(...f.pieces);
    if (!from || b !== from || b.pieces.length) parts.push(...b.pieces);
    const r = { model, parts, style: texts(s.style), whole: false, sliders: {}, size: 100, base: null, refs: '' }, num = typeof s.size === 'number' ? s.size : 100;
    if (model === own) return done({ ...r, sliders: s.body || {}, size: num });
    if (wear) return done(r);
    // the sliders say something about the body in this save: not up to 1.3.8, where they were the ones from before the swap
    const goes = !s.body_of || !!s.own_body || !theirs;
    if (b.model) {
      if (theirs) r.base = theirs, r.sliders = goes ? onThem(s.body, theirs, lead) || {} : {};
    } else if (matched && theirs && !goes) r.base = theirs;
    else if (lead) r.base = whole(lead), r.sliders = s.body || {};  // somebody's face on Jason's or Lucia's own body
    else if (matched && theirs) r.base = theirs;
    if (r.base && r.base.size && b.model && (s.size_worn === true || Math.abs(num - 97) > .05 && Math.abs(num - 100) > .05)) {
      const z = num * LEAD_SIZE[who] / r.base.size;
      r.size = Math.abs(z - 100) < 1.5 ? 100 : Math.max(85, Math.min(125, Math.round(z * 10) / 10));
    }
    return done(r);
  }

  // ---- What goes on. worn: what's on now ({item, style, cat}[]). -> {list, left (pieces over the game's most)} ----
  function merge(base, over) {  // over's pieces take the places of base's
    const taken = new Set(over.map(spot)), items = new Set(over.map(p => p.item));
    return [...base.filter(p => !taken.has(spot(p)) && !items.has(p.item)), ...over];
  }
  function limit(list) {
    const seen = new Set(), rank = { face: 0, body: 0, clothes: 1, hair: 2, self: 3, other: 4 };
    list = list.filter(p => !seen.has(p.item) && seen.add(p.item));
    if (list.length <= MOST) return { list, left: [] };
    const order = list.map((p, i) => [rank[kind(p)], i, p]).sort((a, b) => a[0] - b[0] || a[1] - b[1]).map(x => x[2]);
    return { list: order.slice(0, MOST), left: order.slice(MOST) };
  }
  function planOutfit(text, worn, opt) {
    const o = readOutfit(text), keep = [];
    opt = opt || {};
    const self = o.hasSelf && !opt.clothesOnly, hair = o.hasHair && o.hair.length > 0 && !opt.clothesOnly;
    const hairStyle = hair && o.hair.some(p => !isColour(p)), selfSpots = new Set(o.self.map(spot));
    for (const p of worn) {
      const k = kind(p);
      if (k === 'clothes') continue;
      if (k === 'hair' && hair && (isColour(p) ? o.hair.some(isColour) : hairStyle)) continue;
      if (k === 'self' && self && !(natural(p) && !selfSpots.has(spot(p)))) continue;
      keep.push(p);
    }
    return limit([...keep, ...o.clothes, ...(hair ? o.hair : []), ...(self ? o.self : [])]);
  }
  // fresh: what the new body came in, before anything of the save is on it.
  function planPerson(look, fresh, leads) {
    const who = readPerson(look, leads), o = readOutfit(look.outfit), style = [];
    const base = fresh.filter(p => ['face', 'body'].includes(kind(p)));
    const hairFrom = o.hair.length ? o.hair : [], selfFrom = o.self;
    for (const p of [...who.style, ...hairFrom, ...selfFrom]) if (!style.some(q => q.item === p.item)) style.push(p);
    const parts = who.parts.length ? who.parts : o.person.filter(p => p.keyed);
    const spots = new Set(style.map(spot));
    const own = who.whole ? [] : fresh.filter(p => ['hair', 'self'].includes(kind(p)) && !spots.has(spot(p)) && !(kind(p) === 'hair' && style.some(q => kind(q) === 'hair' && isColour(q) === isColour(p))));
    const bodySpot = parts.some(p => spot(p) === 'body');
    const under = base.filter(p => !(bodySpot && spot(p) === 'body'));
    const clothes = look.type === 'body' ? fresh.filter(p => kind(p) === 'clothes') : o.clothes;
    return limit([...merge(under, parts), ...own, ...style.filter(p => !parts.some(q => q.item === p.item)), ...clothes]);
  }

  // ---- A save of what's on now, the way the story menu writes and reads it ----
  function saveOutfit(name, worn, sex, now) {
    let t = ['only:clothes', 'self:worn'];
    for (const p of worn) {
      const k = kind(p), r = find(p.item, p.style);
      if (k === 'clothes') {
        if (r && !r.guess && r.where !== 1 && !style0(p.style) && r.cat >= 0) t.push(hex(p.item));
        t.push((BODY.has(p.cat >>> 0) ? 'under:' : '=') + full(p, sex));
        if (BODY.has(p.cat >>> 0) && !t.includes('under:worn')) t.push('under:worn');
      } else if (k === 'hair') t.push('hair:' + full(p, sex));
      else if (k === 'self') t.push('self:' + full(p, sex));
    }
    t = t.filter(x => x.length <= 80);
    return { type: 'outfit', format: 1, name, who: sex === 1 ? 'jason' : 'lucia', outfit: t.join(','), created: now };
  }
  function savePerson(name, st, now) {  // st: {model, worn, sex, sliders, size, refs, base (the body's own numbers)}
    const who = st.sex === 1 ? 'jason' : 'lucia', lead = st.model === LUCIA || st.model === JASON, p = personBy.get(st.model);
    const parts = [], style = [], face = [], body = [];
    for (const x of st.worn) {
      const k = kind(x);
      if (k === 'face' || k === 'body') parts.push(x), (k === 'face' ? face : body).push(x);
      else if (k === 'hair' || k === 'self') style.push(x);
    }
    const text = v => v.slice(0, 96).map(x => full(x, st.sex)), sliders = { ...st.sliders };
    const ped = { mp: true, who, look_of: '0x' + st.model.toLowerCase(), look: 0, look_known: false, look_name: p ? p.name : '', parts: text(parts), style: text(style), whole: true,
      sliders: { body: sliders, face: {}, fit: {}, bounce: {}, size: st.size, who: '', over: 'ped' } };
    if (st.refs) ped.refs = st.refs;
    if (bodyText(st.base)) ped.body_was = bodyText(st.base);
    const shape = { who, body: lead ? sliders : {}, face: {}, fit: {}, bounce: {}, size: lead ? st.size : 100, stand: true, style: text(style).slice(0, 64), ped };
    if (!lead) {
      const id = p ? p.id : '', part = v => ({ model: '0x' + st.model.toLowerCase(), id, name: p ? p.name : 'Someone', pieces: v.map(x => full(x, st.sex) + ':1').join(';') });
      for (const [k, v] of [['face', face], ['body', body]]) {
        shape[k + '_of'] = id || '0x' + st.model.toLowerCase();
        shape[k + '_part'] = v.length ? part(v) : { ...part(v), bylook: true };
      }
    }
    const t = [];
    for (const x of st.worn) {
      const r = find(x.item, x.style), k = kind(x);
      if (k === 'other') continue;
      if (r && !r.guess && r.where !== 1 && !style0(x.style) && r.cat >= 0) t.push(hex(x.item));
      if (lead || k === 'clothes' || k === 'hair' || k === 'self') t.push('=' + full(x, st.sex));
    }
    return { type: 'both', format: 1, name, who, outfit: t.length ? t.join(',') : 'self:worn', shape, created: now };
  }
  // The story menu's sliders to VI:MP's: percent of a control, added to the ped's own value.
  const KEYS = TABLES.sliders.map(s => s[0]);
  function controls(sliders, all) {
    const out = {};
    for (const s of TABLES.sliders) {
      let v = +(sliders[s[0]] || 0) + (s[3] === 1 ? +(all && all.fat || 0) : s[3] === 2 ? +(all && all.muscle || 0) : 0);
      v = Math.max(-150, Math.min(150, v)) / 100;
      if (Math.abs(v) >= 0.005) out[s[0]] = Math.round(v * 1000) / 1000;
    }
    return out;
  }
  // What in a save this menu keeps but can't show here.
  function notShown(look) {
    const s = look.shape || {}, sl = (s.ped && s.ped.sliders) || s, any = o => o && typeof o === 'object' && Object.values(o).some(v => +v), out = [];
    if (any(s.face) || any(sl.face)) out.push('face sliders');
    if (any(s.fit) || any(sl.fit)) out.push('clothes fit');
    if (+((s.bounce || {}).breast || 0) || +((s.bounce || {}).butt || 0)) out.push('bounce');
    if (Object.keys({ ...(s.body || {}), ...((sl && sl.body) || {}) }).some(k => !KEYS.includes(k) && +({ ...(s.body || {}), ...(sl.body || {}) })[k])) out.push('some body sliders');
    if (typeof s.sizes === 'string' && s.sizes || s.ped && s.ped.sizes) out.push('longer or shorter parts');
    if (/(^|,)hairset:(?!00000000:00000000)/.test(look.outfit || '')) out.push('hair colour mixed on the sliders');
    return out;
  }
  const label = r => r.name + (r.variant ? ', ' + r.variant : '');
  return { cats, rows, people, personBy, find, kind, spot, sits, replaced, isColour, natural, readOutfit, readPerson, planOutfit, planPerson, saveOutfit, savePerson, controls, notShown, bodyFrom, bodyText, onThem, label, catNo, merge, full, fromFull, modelOf, place, KEYS, LUCIA, JASON, MOST };
}
const api = { make, hex, style0 };
if (typeof module !== 'undefined' && module.exports) module.exports = api;
else root.Looks = api;
})(typeof window !== 'undefined' ? window : globalThis);
