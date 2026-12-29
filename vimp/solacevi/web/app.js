// SolaceVI for VI:MP - the menu's page: what it shows, and what it asks the game for. Designed by malviafx.
// Copyright (c) 2026 the Outfit & Body Manager authors. MIT License.
(function () {
'use strict';
const L = Looks.make(PIECES, PEOPLE, TABLES), hex = Looks.hex, C = Codes;
const RES = typeof GetParentResourceName === 'function' ? GetParentResourceName() : 'solacevi';
const $ = id => document.getElementById(id);
const esc = s => String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
const icon = n => `<svg class="ic" viewBox="0 0 24 24"><path d="${TABLES.icons[n] || TABLES.icons.list}"/></svg>`;
const now = () => Math.floor(Date.now() / 1000);
const wait = ms => new Promise(r => setTimeout(r, ms));
const clone = v => JSON.parse(JSON.stringify(v));
async function ask(name, data) {
  try {
    const r = await fetch(`https://${RES}/${name}`, { method: 'POST', headers: { 'Content-Type': 'application/json; charset=UTF-8' }, body: JSON.stringify(data || {}) });
    return await r.json() || {};
  } catch (e) { return { ok: false, why: 'silent' }; }
}

// ---- What's known -----------------------------------------------------------------------------------------------------
let allow = { clothes: true, peds: true, body: true, emotes: true, copy: true }, openKey = 'F4', version = '', world = false, most = 400;
let game = { model: L.LUCIA, worn: [], male: false, foot: true, alive: true, name: 'You' };
let looks = [], prefs = { sounds: true, join: true, share: true, size: 100, favs: [], told: false };
let body = { sliders: {}, size: 100, base: null }, build = null, refs = '', onNow = { outfit: '', person: '' }, undo = [], lastClothes = null, last = null;
let gotSaves = false, shown = false, usingPad = false, hour = '12:00';
const sexNow = () => { const p = L.personBy.get(game.model); return p ? p.sex : game.male ? 1 : 2; };
const nameNow = () => { const p = L.personBy.get(game.model); return p ? p.key === L.LUCIA ? 'Lucia' : p.key === L.JASON ? 'Jason' : p.name : 'Someone'; };
const catName = c => sexNow() === 1 ? L.cats[c].men : L.cats[c].women;
const isOn = r => game.worn.find(w => w.item === r.item && Looks.style0(w.style) === r.style);
const lookById = id => looks.find(l => l.id === id);
const take = r => { if (r && r.state) game = { ...game, ...r.state, worn: Array.isArray(r.state.worn) ? r.state.worn : [] }, tellHair(); };

// ---- Sounds, messages ---------------------------------------------------------------------------------------------------
const sounds = {};
for (const n of ['move1', 'move2', 'move3', 'move4', 'select', 'click', 'back', 'open', 'saved', 'nope']) { sounds[n] = new Audio(`sounds/${n}.wav`); sounds[n].preload = 'auto'; sounds[n].volume = .45; }
let moveAt = 0;
function sound(n) {
  if (!prefs.sounds) return;
  if (n === 'move') { const t = performance.now(); if (t - moveAt < 45) return; moveAt = t; n = 'move' + (1 + Math.floor(Math.random() * 4)); }
  const a = sounds[n];
  a.currentTime = 0;
  const p = a.play();
  if (p) p.catch(() => {});
}
let busyToast = null;
function toast(text, bad, ms) {
  for (const old of $('toasts').children) if (old.dataset.text === text) old.remove();  // the same words again: once, not a pile
  const t = document.createElement('div');
  t.dataset.text = text;
  t.className = 'pane toast' + (bad ? ' bad' : '');
  t.innerHTML = icon(bad ? 'warn' : 'check') + `<span>${esc(text)}</span>`;
  $('toasts').append(t);
  while ($('toasts').children.length > 4) $('toasts').firstChild.remove();
  setTimeout(() => t.remove(), ms || (bad ? 6500 : 3200));
  if (bad) sound('nope');
}
function busy(text) {
  if (busyToast) busyToast.remove(), busyToast = null;
  if (!text) return;
  busyToast = document.createElement('div');
  busyToast.className = 'pane toast busy';
  busyToast.innerHTML = icon('sun') + `<span>${esc(text)}</span>`;
  $('toasts').append(busyToast);
}
const WHY = {
  foot: 'Get out of the car first. It only works on foot.', dead: 'Wait until you are back on your feet.', off: 'This server has that turned off.', missing: 'Your VI:MP is too old for this. Update it in the launcher.',
  refused: "The game wouldn't do that. Try again in a moment.", slow: 'That took too long. Try again in a moment.', busy: 'The game is still busy with the last change. Try again in a moment.',
  'unknown item': `There is no version of that for this body.`, 'load failed': "The game couldn't load that one.", 'not available': "VI:MP has switched clothes off on your PC. See Clothes Won't Change under Undo & Fix.", silent: 'The game did not answer. Try again.', empty: 'There is nothing in that to put on.',
};
const why = r => WHY[r.why] || `That didn't work (${r.why || 'no reason given'}).`;

// ---- Changing how you look ------------------------------------------------------------------------------------------------
// body.base: the build this person has to have, from a save. build: the one the game made them with, for Undo and for saving.
const baseNow = () => body.base || (build && build.model === game.model ? { size: build.size, c: build.c } : null);
let building = 0;
async function readBuild() {
  if (!allow.body) return;
  const my = ++building;
  build = null;
  const r = await ask('build');
  if (my !== building || !r.ok || !r.c || r.model !== game.model) return;
  build = r;
  if (last && last.model === r.model && !last.base) keepLast();
  const who = r.model === L.LUCIA ? 'lucia' : r.model === L.JASON ? 'jason' : '';
  if (!who) return;  // Jason's and Lucia's own numbers: older saves count from them
  const c = {};
  for (const k in r.c) if (Math.abs(r.c[k]) >= .01) c[k] = Math.round(r.c[k] * 100) / 100;
  if (JSON.stringify(c).length < 1200 && JSON.stringify((prefs.leads || {})[who]) !== JSON.stringify({ c })) prefs.leads = { ...prefs.leads, [who]: { c } }, savePrefs();
}
const snap = () => ({ model: game.model, worn: clone(game.worn), sliders: { ...body.sliders }, size: body.size, base: baseNow(), refs, on: { ...onNow } });
function remember() {
  undo.push(snap());
  if (undo.length > 25) undo.shift();
}
let lastTimer = 0;
function keepLast() {  // what you look like, for when you come back
  last = snap();
  clearTimeout(lastTimer);
  lastTimer = setTimeout(() => ask('last', { json: JSON.stringify(last) }), 4000);
}
async function sendBody() {
  if (!allow.body) return;
  const r = await ask('body', { shape: L.controls(body.sliders), size: body.size / 100, base: body.base || undefined });
  if (r.ok === false) toast(why(r), true);
}
let turn = 0;
// what: {model, again, list(fresh worn), sliders, size, base, refs, on, name}. true: all of it was asked for and done.
async function become(what, quiet) {
  const my = ++turn, failed = r => { busy(); if (my === turn && r.why !== 'newer') toast(why(r), true); draw(); return false; };
  if (what.name && !quiet) busy(what.name);
  const swap = what.model && (what.model !== game.model || what.again);
  if (swap) {
    const r = await ask('model', { key: what.model, again: !!what.again });
    if (my !== turn) return false;
    take(r);
    if (!r.ok) return failed(r);
    body = { sliders: {}, size: 100, base: null }, build = null, refs = '';
  }
  let missing = [], faceless = false;
  if (what.list) {
    const plan = what.list(clone(game.worn));
    if (plan.left.length) toast(`Too much for one person: ${plan.left.length} of the pieces stay off.`, true);
    if (plan.list.length) {
      const r = await ask('dress', { list: plan.list.map(p => ({ item: p.item, style: p.style })), refs: what.refs || '', rebuild: plan.list.some(L.isColour) });
      if (my !== turn) return false;
      take(r);
      if (!r.ok) return failed(r);
      missing = (r.missing || []).filter(i => plan.list.some(p => p.item === i && !['body', 'face'].includes(L.kind(p))));
      faceless = (r.missing || []).some(i => plan.list.some(p => p.item === i && L.spot(p) === 'head'));
    }
  }
  if (what.sliders) body = { sliders: { ...what.sliders }, size: what.size || 100, base: what.base || null };
  if (what.sliders || swap) await sendBody();
  if (my !== turn) return false;
  if (what.after) what.after({ faceless });
  if (swap || !build) readBuild();
  refs = what.refs || refs;
  onNow = what.on || { outfit: '', person: '' };
  busy();
  keepLast();
  if (missing.length && !quiet) {
    const names = missing.map(i => L.find(i, 0, sexNow())).filter(Boolean).slice(0, 2).map(r => r.name);
    toast(`${missing.length} piece${missing.length > 1 ? 's' : ''} wouldn't go on${names.length ? ': ' + names.join(', ') + (missing.length > names.length ? ' and more' : '') : ''}. They may not exist for this body.`, true);
  }
  draw();
  return true;
}
async function wear(row) {
  const my = ++turn, before = snap(), off = L.replaced(row, game.worn);
  const hair = ['Hair Color', 'Facial Hair & Brow Color'].includes(L.cats[row.cat].key);
  busy(`Putting on ${row.name}`);
  const r = await ask('piece', { item: row.item, style: row.style, off: off.map(p => p.item), rebuild: hair || off.length > 0 });
  if (my !== turn) return;
  busy();
  take(r);
  if (!r.ok) { if (r.why !== 'newer') toast(r.why === 'refused' ? `${row.name} wouldn't go on. It may not exist for this body.` : why(r), true); return draw(); }
  undo.push(before);
  onNow.outfit = '';
  keepLast();
  if (hair && !prefs.told) prefs.told = true, savePrefs(), toast('Friends see your new color a little later, about 20 seconds.', false, 7000);
  draw();
}
async function takeOff(pieces, what) {
  const my = ++turn, before = snap();
  busy(what);
  const r = await ask('piece', { off: pieces.map(p => p.item), rebuild: true });
  if (my !== turn) return;
  busy();
  take(r);
  if (!r.ok) return toast(why(r), true), draw();
  undo.push(before);
  onNow.outfit = '';
  if (r.left) toast(`${r.left} piece${r.left > 1 ? 's' : ''} wouldn't come off.`, true);
  keepLast();
  draw();
}
const back = (s, name) => become({ model: s.model, list: () => ({ list: s.worn, left: [] }), sliders: s.sliders, size: s.size, base: s.base, refs: s.refs, on: s.on, name });
async function undoLast() {
  const s = undo.pop();
  if (!s) return toast('There is nothing to undo.', true);
  sound('back');
  if (await back(s, 'Undoing')) toast('Undone.');
}
function wearLook(l, clothesOnly) {
  remember();
  const on = { ...onNow, outfit: l.id };
  if (l.type === 'outfit' || clothesOnly) {
    if (l.type === 'body') return toast('That one is only a body. It has no clothes in it.', true);
    return become({ list: w => L.planOutfit(l.outfit, w, { clothesOnly }), name: `Changing into ${l.name}`, on }).then(ok => { if (ok) sound('saved'), toast(`${l.name} is on.`); });
  }
  const p = L.readPerson(l, prefs.leads), not = L.notShown(l);
  let noFace = p.noFace;
  return become({ model: p.model, list: w => L.planPerson(l, w, prefs.leads), after: r => { noFace = noFace || r.faceless; }, sliders: p.sliders, size: p.size, base: p.base, refs: p.refs, on: { outfit: '', person: l.id }, name: `Turning into ${l.name}` }).then(ok => {
    if (!ok) return;
    sound('saved');
    if (noFace || p.noBody) toast(`${l.name} is on, but this save doesn't have their exact ${noFace && p.noBody ? 'face and body' : noFace ? 'face' : 'body'} in it, so the game picked ${noFace && p.noBody ? 'them' : 'one'}.` + (p.noBody ? ' Saving them again in story mode puts their body in it.' : ''), false, 10000);
    else toast(`${l.name} is on.` + (not.length ? ` Not shown here, but kept in the save: ${not.join(', ')}.` : ''), false, not.length ? 7000 : 3200);
  });
}
function bePerson(p, again) {
  remember();
  return become({ model: p.key, again, name: `Turning into ${p.key === L.LUCIA ? 'Lucia' : p.key === L.JASON ? 'Jason' : p.name}` }).then(ok => { if (ok) sound('saved'), toast(`You're ${nameNow()} now.`); });
}

// ---- Saves -------------------------------------------------------------------------------------------------------------------
const newId = () => Date.now().toString(36) + Math.random().toString(36).slice(2, 8);
const stored = l => { const { id, ...d } = l; return d; };
const waiting = new Map(), marks = new WeakMap(), groups = new WeakMap();
const markOf = l => { let m = marks.get(l); if (!m) marks.set(l, m = C.mark(l)); return m; };
async function put(l) {
  marks.delete(l), whoseSaved.delete(l), groups.delete(l);
  waiting.set(l.id, l);
  await ask('put', { id: l.id, json: JSON.stringify(stored(l)) });
}
function freeName(name, type) {
  const taken = new Set(looks.filter(l => (l.type === 'outfit') === (type === 'outfit')).map(l => l.name.toLowerCase()));
  name = C.cleanName(name) || 'Look';
  if (!taken.has(name.toLowerCase())) return name;
  for (let n = 2; ; ++n) { const s = ` (${n})`, t = name.slice(0, C.MAX_NAME - s.length) + s; if (!taken.has(t.toLowerCase())) return t; }
}
function add(l) {
  l.id = newId();
  l.name = freeName(l.name, l.type);
  looks.push(l);
  put(l);
  return l;
}
async function capture(type, name) {
  take({ state: await ask('state') });
  if (!game.worn.length) { toast("Your look can't be read just now. Try again in a moment.", true); return null; }
  if (type === 'outfit') return L.saveOutfit(name, game.worn, sexNow(), now());
  const r = await ask('refs');
  return L.savePerson(name, { model: game.model, worn: game.worn, sex: sexNow(), sliders: body.sliders, size: body.size, base: baseNow(), refs: r.refs || '' }, now());
}
async function saveNew(type, name) {
  if (looks.length >= most) return toast(`You have ${most} looks here, and that's the most this server keeps. Delete one first.`, true);
  if (!name) { let n = 1; const base = nameNow() + (type === 'outfit' ? ' Outfit ' : ' Look '); while (looks.some(l => l.name.toLowerCase() === (base + n).toLowerCase())) ++n; name = base + n; }
  const l = await capture(type, name);
  if (!l) return;
  add(l);
  onNow[type === 'outfit' ? 'outfit' : 'person'] = l.id;
  sound('saved');
  toast(`Saved as ${l.name}.`);
  draw();
}
async function saveOver(l) {
  const n = await capture(l.type === 'outfit' ? 'outfit' : 'both', l.name);
  if (!n) return;
  for (const k of ['type', 'who', 'outfit', 'shape', 'face_of', 'body_of']) delete l[k];
  Object.assign(l, n, { created: l.created, pinned: l.pinned, folder: l.folder });
  put(l);
  sound('saved');
  toast(`${l.name} now has what you have on.`);
  draw();
}
// ---- The host's own story mode saves: looked at and cloned, never changed ----
let story = { can: false, v: 0, looks: [], bad: 0, state: '' }, storyParts = null;
async function loadStory() {
  if (!story.can || story.state === 'busy') return;
  story.state = 'busy';
  const r = await ask('story', { have: story.v });
  if (!r.ok) story.state = 'failed';
  else if (r.same) story.state = '';
  else if (!r.of) story = { ...story, v: r.v, looks: [], bad: 0, state: '' };
  else {
    if (!storyParts || storyParts.v !== r.v) storyParts = { v: r.v, got: [], of: r.of };
    storyParts.of = r.of;
    setTimeout(() => { if (story.state === 'busy' && storyParts && storyParts.v === r.v) story.state = 'failed', draw(); }, 60000);
    storyDone();
  }
  draw();
}
function storyDone() {
  const p = storyParts;
  if (!p || !p.of || p.got.filter(Boolean).length < p.of) return;
  storyParts = null;
  const texts = new Map(), seen = new Set(), out = [];
  for (const x of p.got) texts.set(x.set + x.kind, (texts.get(x.set + x.kind) || '') + x.text);
  let bad = 0;
  for (const t of texts.values()) {
    const r = C.readMany(t);
    bad += r.bad;
    for (const l of r.looks) { const m = markOf(l), k = m + l.name; if (seen.has(k)) continue; seen.add(k); l.id = 'story-' + m + '-' + out.length; out.push(l); }
  }
  const low = l => l.name.toLowerCase();
  out.sort((a, b) => !!b.pinned - !!a.pinned || (low(a) < low(b) ? -1 : low(a) > low(b) ? 1 : 0));
  story = { ...story, v: p.v, looks: out, bad, state: '' };
  draw();
}
const sameKind = (a, b) => (a.type === 'outfit') === (b.type === 'outfit');
const cloneOf = l => { const m = markOf(l); return looks.find(x => x.type === l.type && markOf(x) === m); };
const namedLike = l => looks.find(x => sameKind(x, l) && x.name.toLowerCase() === l.name.toLowerCase());
const copyOfStory = l => { const { id, pinned, ...d } = clone(l); return { ...d, created: d.created || now() }; };
function cloneStory(l) {
  const has = cloneOf(l), like = namedLike(l);
  if (has) return toast(`${l.name} is in My Looks already${has.name === l.name ? '' : `, as ${has.name}`}.`, true);
  const keep = () => {
    if (looks.length >= most) return toast(`You have ${most} looks here, and that's the most this server keeps. Delete one first.`, true);
    const n = add(copyOfStory(l));
    sound('saved');
    toast(`${n.name} is in My Looks now.`);
    draw();
  };
  if (!like) return keep();
  dialog({ title: `You have a ${l.name} already`, text: 'The one in My Looks is different from this one. Keep both, or put this one in its place?', buttons: [['Keep Both', keep], ['Replace Mine', () => {
    for (const k of ['type', 'who', 'outfit', 'shape', 'face_of', 'body_of']) delete like[k];
    const { name, created, folder, ...d } = copyOfStory(l);
    Object.assign(like, d);
    put(like);
    sound('saved');
    toast(`${like.name} is now the one from story mode.`);
    draw();
  }], ['Cancel', () => {}]] });
}
async function cloneAll(list) {
  let had = 0, like = 0, full = 0;
  const fresh = [];
  for (const l of list) {
    if (cloneOf(l)) { ++had; continue; }
    if (namedLike(l)) { ++like; continue; }
    if (looks.length >= most) { ++full; continue; }
    const n = { ...copyOfStory(l), id: newId() };
    looks.push(n);
    fresh.push(n);
  }
  if (fresh.length) sound('saved');
  toast(`${fresh.length} cloned` + (had ? `, ${had} you already had` : '') + (full ? `, no room for ${full}` : '') + '.' + (like ? ` ${like} ha${like > 1 ? 've' : 's'} the same name as one of yours but differ${like > 1 ? '' : 's'}: clone ${like > 1 ? 'those' : 'it'} one by one.` : ''), !fresh.length && !had, like ? 9000 : 5000);
  draw();
  for (let i = 0; i < fresh.length; ++i) { await put(fresh[i]); if (i % 10 === 9) await wait(700); }
}
const groupOf = l => { let g = groups.get(l); if (!g) { const k = l.type === 'body' ? '' : L.readPerson(l).model; groups.set(l, g = !k ? 'Only a body' : k === L.JASON ? 'Jason' : k === L.LUCIA ? 'Lucia' : 'Peds'); } return g; };
let prefTimer = 0;
function savePrefs() {
  clearTimeout(prefTimer);
  prefTimer = setTimeout(() => ask('prefs', { json: JSON.stringify(prefs), share: prefs.share }), 600);
}
async function importCode(text) {
  busy('Reading the code');
  let r;
  try { r = await C.decode(text); } catch (e) { busy(); return toast(e instanceof C.CodeError ? e.message : 'That code is damaged.', true); }
  let had = 0, full = 0;
  const fresh = [];
  for (const l of r.looks) {
    if (looks.some(x => C.same(x, l))) { ++had; continue; }
    if (looks.length >= most) { ++full; continue; }
    if (!l.created) l.created = now();
    l.id = newId(), l.name = freeName(l.name, l.type);
    looks.push(l);
    fresh.push(l);
  }
  busy();
  if (fresh.length) sound('saved');
  if (!r.all) toast(fresh.length ? `${fresh[0].name} is in ${fresh[0].type === 'outfit' ? 'Outfits' : 'Characters'}.` : full ? 'There is no room for it. Delete a look first.' : 'You already have that one.', !fresh.length);
  else toast(`${fresh.length} look${fresh.length === 1 ? '' : 's'} added` + (had ? `, ${had} you already had` : '') + (r.bad ? `, ${r.bad} couldn't be read` : '') + (full ? `, no room for ${full}` : '') + '.', !fresh.length && !had, 7000);
  if (fresh.length === 1) lookTab = fresh[0].type === 'outfit' ? 0 : 1;
  draw();
  for (let i = 0; i < fresh.length; ++i) { await put(fresh[i]); if (i % 10 === 9) await wait(700); }
}
async function copyText(text) {
  try { await navigator.clipboard.writeText(text); return true; } catch (e) {}
  const t = document.createElement('textarea');
  t.value = text;
  t.style.cssText = 'position:fixed;left:-9999px';
  document.body.append(t);
  t.select();
  let ok = false;
  try { ok = document.execCommand('copy'); } catch (e) {}
  t.remove();
  return ok;
}
async function shareCode(list, title) {
  busy('Making the code');
  let code;
  try { code = list.length === 1 && title !== 'all' ? await C.encode(list[0]) : await C.encodeAll(list); } catch (e) { busy(); return toast(e.message, true); }
  const ok = await copyText(code);
  busy();
  dialog({
    title: title === 'all' ? `All ${list.length} looks in one code` : list[0].name, area: code, select: true,
    text: (ok ? 'Copied. ' : 'Press Ctrl + C to copy it. ') + 'In story mode, open the Outfit & Body Manager app, paste it and press Import.' + (title === 'all' ? ' The app needs its next test version for a code with everything in it.' : ''),
    buttons: [['Done', () => {}]],
  });
}

// ---- A box with words to type ---------------------------------------------------------------------------------------------
let box = null;
function boxMove(by) {           // Left and Right between the buttons, where there is nothing to type
  if (box.area !== undefined || box.input !== undefined) return false;
  box.at = ((box.at || 0) + by + box.buttons.length) % box.buttons.length;
  $('ask').querySelectorAll('.btn').forEach((b, i) => b.classList.toggle('sel', i === box.at));
  sound('move');
  return true;
}
function dialog(d) {
  box = d;
  const a = $('ask');
  a.innerHTML = `<div class="pane box"><h2>${esc(d.title)}</h2>${d.text ? `<p>${esc(d.text)}</p>` : ''}${d.area !== undefined ? '<textarea spellcheck="false"></textarea>' : d.input !== undefined ? '<input spellcheck="false" maxlength="48">' : ''}<div class="go">${d.buttons.map((b, i) => `<div class="pane btn${i ? '' : ' sel'}" data-i="${i}">${i ? '' : cap('A', 'Enter')}${esc(b[0])}</div>`).join('')}</div></div>`;
  a.classList.remove('hidden');
  const f = a.querySelector('textarea,input');
  if (f) { f.value = d.area !== undefined ? d.area : d.input; f.readOnly = !!d.select; setTimeout(() => { f.focus(); f.select(); }, 30); }
  a.querySelectorAll('.btn').forEach(b => b.onclick = () => answer(+b.dataset.i));
}
function answer(i) {
  if (!box) return;
  const d = box, f = $('ask').querySelector('textarea,input'), v = f ? f.value : '';
  box = null;
  $('ask').classList.add('hidden');
  sound(i ? 'back' : 'click');
  if (i < d.buttons.length) d.buttons[i][1](v);
}

// ---- Pages: each gives {title, path, tabs, strip, rows, help} -----------------------------------------------------------------
// A row: {t: words, sub, i: icon, v: value on the right, go: opens, do: Enter, l / r: left and right, pick, slide, sw, on: tick, badge, h: help, dim}
const head = t => ({ head: t });
let lookTab = 0, pieceTab = 0;
const query = {}, styleAt = {};
const search = (key, words) => ({ find: key, words, t: 'Search', h: 'Type to search. Up and Down go through what it finds.' });
const matches = (text, q) => q.every(w => text.includes(w));
const wordsOf = q => (q || '').toLowerCase().split(/\s+/).filter(Boolean);
const CAT_ICON = { 'T-Shirts & Tops': 'shirt', Shirts: 'shirt', Sweatshirts: 'sweat', Hoodies: 'sweat', 'Jackets & Coats': 'jacket', 'Vests & Gilets': 'chest', 'Bras & Bikini Tops': 'swim', 'Bodysuits & Swimsuits': 'swim', 'Dresses & Jumpsuits': 'dress', 'Coveralls & Unitards': 'suit',
  'Outfits & Uniforms': 'suit', Pants: 'pants', Shorts: 'shorts', Skirts: 'skirt', 'Bikini Bottoms & Leggings': 'shorts', Leggings: 'pants', Shoes: 'shoe', Socks: 'shoe', 'Hats & Caps': 'cap', Helmets: 'cap', Masks: 'face', Glasses: 'face', 'Headphones & Earbuds': 'sound', 'Necklaces & Chains': 'gem',
  Watches: 'gem', Bracelets: 'gem', Rings: 'gem', Gloves: 'layers', Bags: 'bag', 'Body Armor': 'chest', Hairstyles: 'hair', 'Hair Color': 'tone', 'Facial Hair': 'face', 'Facial Hair & Brow Color': 'tone', Eyebrows: 'face', Lashes: 'face', Makeup: 'makeup', Nails: 'makeup', Tattoos: 'tattoo',
  'Piercings & Earrings': 'gem', Grills: 'gem', 'Chest Hair': 'chest', 'Body Hair': 'body', 'Skin Details': 'tone', Other: 'list' };
const CLOTHES = [['Tops', ['T-Shirts & Tops', 'Shirts', 'Sweatshirts', 'Hoodies', 'Jackets & Coats', 'Vests & Gilets', 'Bras & Bikini Tops']], ['Dresses and one-pieces', ['Dresses & Jumpsuits', 'Bodysuits & Swimsuits', 'Coveralls & Unitards', 'Outfits & Uniforms']],
  ['Pants, shorts and skirts', ['Pants', 'Shorts', 'Skirts', 'Leggings', 'Bikini Bottoms & Leggings']], ['Shoes', ['Shoes', 'Socks']], ['Head', ['Hats & Caps', 'Helmets', 'Masks', 'Glasses', 'Headphones & Earbuds']],
  ['Extras', ['Necklaces & Chains', 'Watches', 'Bracelets', 'Rings', 'Gloves', 'Bags', 'Body Armor', 'Other']]];
const LOOKS = [['Hair', ['Hairstyles', 'Hair Color', 'Facial Hair', 'Facial Hair & Brow Color']], ['Face', ['Makeup', 'Eyebrows', 'Lashes', 'Grills', 'Piercings & Earrings']], ['Body', ['Tattoos', 'Nails', 'Chest Hair', 'Body Hair', 'Skin Details']]];
const counted = {};
// The pieces of a list for this body, those of one name together. where: 0 the shops', 1 what the game's people wear.
function families(c, where) {
  const sex = sexNow(), key = c + ':' + where + ':' + sex;
  if (counted[key]) return counted[key];
  const by = new Map();
  for (const r of L.rows[c] || []) {
    if (r.where !== where || (r.sex && r.sex !== sex)) continue;
    const f = by.get(r.name);
    if (f) f.rows.push(r); else by.set(r.name, { name: r.name, rows: [r], c, where });
  }
  const out = [...by.values()];
  const num = new Intl.Collator('en', { numeric: true });
  out.sort((a, b) => num.compare(a.name, b.name));
  for (const f of out) f.rows.sort((a, b) => num.compare(a.variant, b.variant)), f.text = (f.name + ' ' + L.cats[c].women + ' ' + f.rows.map(r => r.variant).join(' ')).toLowerCase();
  out.count = out.reduce((n, f) => n + f.rows.length, 0);
  return counted[key] = out;
}
const pieces = c => families(c, 0).count + families(c, 1).count;
function familyRow(f, q) {
  const key = f.c + ':' + f.where + ':' + f.name, on = f.rows.findIndex(isOn);
  if (styleAt[key] === undefined) styleAt[key] = on >= 0 ? on : q && q.length ? Math.max(0, f.rows.findIndex(r => matches((f.name + ' ' + r.variant).toLowerCase(), q))) : 0;
  const at = Math.min(styleAt[key], f.rows.length - 1), r = f.rows[at], many = f.rows.length > 1, nice = r.variant ? r.variant[0].toUpperCase() + r.variant.slice(1) : many ? `${at + 1} of ${f.rows.length}` : '';
  const move = by => { styleAt[key] = (at + by + f.rows.length) % f.rows.length; if (on >= 0) soon(() => wear(f.rows[styleAt[key]])); draw(); };
  const isIt = on === at;
  return { t: f.name, i: CAT_ICON[L.cats[f.c].key], on: on >= 0, id: key, pick: many ? nice : null, v: many ? '' : nice, l: many ? () => move(-1) : null, r: many ? () => move(1) : null,
    do: () => isIt ? takeOff([game.worn.find(w => w.item === r.item)], `Taking off ${f.name}`) : wear(r),
    h: isIt ? `You're wearing this. Select to take it off.${many ? ' Left and Right change it.' : ''}` : many ? `${f.rows.length} to choose from. Left and Right go through them, Select puts it on.` : 'Select to put it on.' };
}
let soonTimer = 0;
const soon = fn => { clearTimeout(soonTimer); soonTimer = setTimeout(fn, 420); };
const link = (t, i, page, more) => ({ t, i, go: page, ...more });

const pages = {
  home: () => ({ home: true, title: 'SolaceVI', help: '' }),
  looks: () => {
    const out = lookTab === 0, list = looks.filter(l => (l.type === 'outfit') === out).sort((a, b) => !!b.pinned - !!a.pinned || a.name.localeCompare(b.name, 'en', { numeric: true })), thing = out ? 'Outfit' : 'Character';
    const o = lookById(onNow.outfit), p = lookById(onNow.person), type = out ? 'outfit' : 'both';
    return {
      title: 'My Looks', path: 'Home', strip: `<span>On you</span>${icon('hanger')}<b>${esc(o ? o.name : 'Not saved')}</b>${icon('person')}<b>${esc(p ? p.name : nameNow())}</b>`,
      tabs: [['Outfits', looks.filter(l => l.type === 'outfit').length], ['Characters', looks.filter(l => l.type !== 'outfit').length]], tab: lookTab, setTab: i => { lookTab = i; },
      rows: [
        { t: `Save My ${thing}`, i: 'save', do: () => saveNew(type), h: out ? 'Saves the clothes, hair, makeup and tattoos you have on.' : 'Saves all of you: who you are, your body and everything you have on.' },
        { t: 'Save With a Name...', i: 'save', do: () => dialog({ title: `Name this ${thing.toLowerCase()}`, input: '', buttons: [['Save', v => C.cleanName(v) ? saveNew(type, C.cleanName(v)) : toast('It needs a name.', true)], ['Cancel', () => {}]] }), h: 'The same, with a name you type.' },
        ...(story.can ? [{ t: 'Story Mode', i: 'folder', go: 'story', enter: loadStory, v: story.looks.length || '', h: 'Your outfits and characters from story mode. Clone the ones you want in here.' }] : []),
        head(list.length ? (out ? 'Your outfits' : 'Your characters') : ''),
        ...list.map(l => ({ t: l.name, i: l.pinned ? 'pin' : out ? 'hanger' : l.type === 'body' ? 'body' : 'person', on: onNow[out ? 'outfit' : 'person'] === l.id, id: l.id, v: l.type === 'body' ? 'Body only' : whose(l), more: { name: 'look', arg: l.id }, do: () => wearLook(l),
          h: out ? `Select to wear ${l.name}. You stay who you are.` : l.type === 'body' ? `Select to be ${l.name}. Your clothes stay.` : `Select to be ${l.name}, clothes and all.` })),
        ...(list.length ? [] : [{ note: out ? 'Nothing saved yet. Put something on and save it, or paste a code from story mode below.' : 'Nobody saved yet. Turn into someone and save it, or paste a code from story mode below.' }]),
        head('Story mode and friends'),
        { t: 'Paste a Code...', i: 'plus', do: () => dialog({ title: 'Paste a code', text: 'From the story mode app (Share), from a friend, or one with all your looks in it. Press Ctrl + V.', area: '', buttons: [['Add', v => v.trim() ? importCode(v) : toast('There was nothing in the box.', true)], ['Cancel', () => {}]] }), h: 'Puts looks from story mode or a friend in here.' },
        { t: 'Copy All My Looks', i: 'layers', dim: !looks.length, do: () => looks.length ? shareCode(looks, 'all') : toast('You have no saved looks yet.', true), h: 'Every look you have, in one code, to paste in story mode or on another server.' },
      ],
    };
  },
  story: () => {
    const out = lookTab === 0, all = story.looks, list = all.filter(l => (l.type === 'outfit') === out), mineHas = l => have.has(l.type + markOf(l)), rows = [], used = new Set(), have = new Set(looks.map(x => x.type + markOf(x)));
    const left = list.filter(l => !mineHas(l)).length;
    const row = l => { const has = mineHas(l); used.add(l); return { t: l.name, i: l.pinned ? 'pin' : out ? 'hanger' : l.type === 'body' ? 'body' : 'person', id: l.id, v: has ? 'In My Looks' : l.type === 'body' ? '' : whose(l), more: { name: 'storyLook', arg: l.id }, do: () => cloneStory(l), h: has ? 'You have this one in My Looks.' : `Select to clone it into My Looks. Right puts it on from here.` }; };
    const group = (name, v) => { v = v.filter(l => !used.has(l)); if (v.length) rows.push(head(name), ...v.map(row)); };
    for (const f of [...new Set(list.map(l => l.folder).filter(Boolean))].sort((a, b) => a.toLowerCase() < b.toLowerCase() ? -1 : 1)) group(f, list.filter(l => l.folder === f));
    if (out) group('Your outfits', list); else for (const g of ['Jason', 'Lucia', 'Peds', 'Only a body']) group(g, list.filter(l => groupOf(l) === g));
    return {
      title: 'Story Mode', path: 'Home / My Looks', tabs: [['Outfits', all.filter(l => l.type === 'outfit').length], ['Characters', all.filter(l => l.type !== 'outfit').length]], tab: lookTab, setTab: i => { lookTab = i; },
      rows: [
        ...(list.length > 1 ? [{ t: 'Clone All', i: 'layers', dim: !left, sure: `Select again to clone ${left}.`, do: () => cloneAll(list), h: `Puts a copy of every ${out ? 'outfit' : 'character'} here in My Looks. The ones you have are passed over.` }] : []),
        ...rows,
        ...(list.length ? [] : [{ note: story.state === 'busy' ? 'Getting your story mode saves...' : story.state === 'failed' ? "Your story mode saves couldn't be read. Go back and open this again." : all.length ? `There are no ${out ? 'outfits' : 'characters'} in your story mode saves.` : 'No story mode saves here yet. Close the game and VI:MP, then open VI:MP with the file "VI-MP with clothes on". It brings them here each time.' }]),
        ...(list.length ? [head(''), { note: 'These are copies from story mode, only for you. Nothing you do here changes story mode.' + (story.bad ? ` ${story.bad} couldn't be read.` : '') }] : []),
      ],
    };
  },
  storyLook: id => {
    const l = story.looks.find(x => x.id === id);
    if (!l) return null;
    const out = l.type === 'outfit', not = L.notShown(l), has = cloneOf(l);
    return { title: l.name, path: 'Home / My Looks / Story Mode', rows: [
      { t: 'Clone to My Looks', i: 'save', dim: !!has, do: () => cloneStory(l), h: has ? 'You have this one in My Looks.' : 'A copy you can wear, rename and change here.' },
      { t: 'Put On', i: 'check', do: () => wearLook(l), h: out ? 'Everything in this outfit, without cloning it.' : 'All of this character, without cloning it.' },
      ...(l.type === 'body' ? [] : [{ t: 'Only the Clothes', i: 'shirt', do: () => wearLook(l, true), h: 'Your hair, makeup, tattoos and body stay as they are.' }]),
      ...(not.length ? [head(''), { note: `Not shown in VI:MP: ${not.join(', ')}. A clone keeps ${not.length > 1 ? 'them' : 'it'} for story mode.` }] : []),
    ] };
  },
  look: id => {
    const l = lookById(id);
    if (!l) return null;
    const out = l.type === 'outfit', not = L.notShown(l);
    return {
      title: l.name, path: 'Home / My Looks',
      rows: [
        { t: 'Put On', i: 'check', do: () => wearLook(l), h: out ? 'Everything in this outfit.' : 'All of this character.' },
        ...(l.type === 'body' ? [] : [{ t: 'Only the Clothes', i: 'shirt', do: () => wearLook(l, true), h: 'Your hair, makeup, tattoos and body stay as they are.' }]),
        { t: 'Copy Its Code', i: 'layers', do: () => shareCode([l]), h: 'A code for story mode or a friend.' },
        head('Change it'),
        { t: 'Save What I Have On Here', i: 'save', sure: 'Select again to replace it.', do: () => saveOver(l), h: 'Replaces what this look holds with what you have on now.' },
        { t: 'Rename...', i: 'key', do: () => dialog({ title: 'A new name', input: l.name, buttons: [['Save', v => { v = C.cleanName(v); if (!v) return toast('It needs a name.', true); if (v !== l.name) l.name = '', l.name = freeName(v, l.type), put(l); draw(); }], ['Cancel', () => {}]] }) },
        { t: 'Keep at the Top', i: 'pin', sw: !!l.pinned, do: () => { l.pinned = !l.pinned; put(l); draw(); } },
        { t: 'Delete', i: 'trash', sure: 'Select again to delete it for good.', do: () => { looks = looks.filter(x => x !== l); ask('drop', { id: l.id }); goBack(); toast(`${l.name} is deleted.`); }, h: 'It is gone from this server. Your story mode saves are not touched.' },
        ...(not.length ? [head(''), { note: `Kept in this save but not shown in VI:MP: ${not.join(', ')}. They're still there when you copy its code to story mode.` }] : []),
      ],
    };
  },
  swap: () => {
    const q = wordsOf(query.people);
    const row = p => ({ t: p.key === L.LUCIA ? 'Lucia' : p.key === L.JASON ? 'Jason' : p.name, i: 'person', v: p.sex === 1 ? 'Man' : 'Woman', on: game.model === p.key, id: p.key, dim: !allow.peds, do: () => allow.peds ? bePerson(p, game.model === p.key) : toast(WHY.off, true), h: game.model === p.key ? 'You are this person. Select again for another of their looks.' : `Select to become ${p.name}, from head to toe.` });
    const groups = PEOPLE.groups.map((g, i) => [g, i, L.people.filter(p => p.group === i)]).filter(g => g[2].length > 2);
    return {
      title: 'Swap', path: 'Home', strip: `<span>You are</span>${icon('person')}<b>${esc(nameNow())}</b>`,
      rows: [search('people', 'Search everyone'), ...(q.length ? found(L.people.filter(p => matches((p.name + ' ' + p.id + ' ' + PEOPLE.groups[p.group] + (p.sex === 1 ? ' man male' : ' woman female')).toLowerCase(), q)).map(row)) : [
        row(L.people[0]), row(L.people[1]),
        { t: 'Someone Random', i: 'dice', do: () => allow.peds ? bePerson(L.people[2 + Math.floor(Math.random() * (L.people.length - 2))]) : toast(WHY.off, true), h: 'Anyone in the game.' },
        link('Someone Near You', 'near', 'near', { h: 'Another player or someone on the street: their clothes, or all of them.' }),
        head('Everyone in the game'),
        ...groups.map(([g, i, v]) => link(g, 'group', { name: 'people', arg: i }, { v: v.length })),
      ])],
      rowOf: row,
    };
  },
  people: g => ({ title: PEOPLE.groups[g], path: 'Home / Swap', rows: L.people.filter(p => p.group === g).map(pages.swap().rowOf) }),
  near: () => ({ title: 'Someone Near You', path: 'Home', rows: near === null ? [{ note: 'Looking around...' }] : near.length ? [{ t: 'Look Again', i: 'turn', do: findNear }, head('Closest first'), ...near.map(n => ({ t: nearName(n), i: n.kind === 'player' ? 'person' : 'group', v: `${n.m} m`, go: { name: 'one', arg: n } }))] : [{ t: 'Look Again', i: 'turn', do: findNear }, { note: 'Nobody is close enough. Walk up to someone and look again. People on the street only work when the server shares them.' }] }),
  one: n => ({
    title: nearName(n), path: 'Home / Someone Near You',
    rows: [
      { t: 'Wear Their Clothes', i: 'shirt', do: () => copyNear(n, false), h: 'What they have on, on you. Your face and body stay.' },
      { t: 'Become Them', i: 'person', dim: !allow.peds, do: () => copyNear(n, true), h: 'All of them, clothes too.' },
    ],
  }),
  clothes: () => wardrobe('Clothes', CLOTHES, 'clothes', 'Search all clothing', [
    link('Wearing Now', 'list', 'worn', { v: game.worn.filter(w => L.kind(w) === 'clothes').length + ' on', h: 'Everything you have on, to take off one by one.' }),
    link("Someone Else's Outfit", 'hanger', 'near', { h: 'Wear what someone near you has on.' }),
    head('Undress'),
    { t: 'Take Off Everything', i: 'trash', do: () => { const w = game.worn.filter(p => L.kind(p) === 'clothes'); if (!w.length) return toast('You have nothing on.', true); lastClothes = clone(w); takeOff(w, 'Taking everything off'); }, h: 'All your clothes and extras. Your hair and makeup stay.' },
    { t: 'Put Clothes Back', i: 'undo', dim: !lastClothes, do: () => { if (!lastClothes) return toast('Nothing was taken off yet.', true); remember(); const c = lastClothes; become({ list: w => ({ list: [...w.filter(p => L.kind(p) !== 'clothes'), ...c], left: [] }), name: 'Putting your clothes back' }); }, h: 'What you had on before Take Off Everything.' },
  ]),
  hair: () => wardrobe('Hair & Makeup', LOOKS, 'hair', 'Search hair, makeup and tattoos', [link('Wearing Now', 'list', 'worn', { h: 'Everything you have on, to take off one by one.' })]),
  list: c => {
    const q = wordsOf(query['c' + c]), f = families(c, pieceTab), all = f.filter(x => !q.length || matches(x.text, q));
    return { title: catName(c), path: 'Home / ' + (L.cats[c].group === 0 ? 'Clothes' : 'Hair & Makeup'), tabs: [['Shop Pieces', families(c, 0).count], ['All the Rest', families(c, 1).count]], tab: pieceTab, setTab: i => { pieceTab = i; },
      rows: [search('c' + c, 'Search ' + catName(c).toLowerCase()), ...found(all.map(x => familyRow(x, q)), pieceTab === 0 ? 'The shops have none of these for this body. Look under All the Rest.' : 'Nothing here for this body.')] };
  },
  worn: () => {
    const groups = [['Clothes', 'clothes'], ['Hair', 'hair'], ['Makeup, tattoos and the like', 'self']], rows = [];
    for (const [t, k] of groups) {
      const w = game.worn.filter(p => L.kind(p) === k);
      if (w.length) rows.push(head(t), ...w.map(p => { const r = L.find(p.item, p.style, sexNow()); return { t: r ? r.name : 'A piece with no name', v: r && !r.guess ? r.variant : '', i: r && r.cat >= 0 ? CAT_ICON[L.cats[r.cat].key] : 'list', do: () => takeOff([p], 'Taking it off'), h: 'Select to take it off.' }; }));
    }
    return { title: 'Wearing Now', path: 'Home / Clothes', rows: rows.length ? rows : [{ note: 'You have nothing on.' }] };
  },
  body: () => ({
    title: 'Body', path: 'Home',
    rows: allow.body ? [
      head('All over'), allOver('Body Fat', 1), allOver('Body Muscle', 2),
      { t: 'Height', i: 'size', slide: [90, 115, 1, body.size, v => { body.size = v; }], show: `${body.size}%`, h: 'Everyone on the server sees it. 100% is their own height.' },
      head('One part at a time'), ...TABLES.groups.map((g, i) => link(g, 'body', { name: 'part', arg: i }, { v: changed(i) ? 'Changed' : '' })),
      head('Start over'),
      { t: 'Random Body', i: 'dice', do: () => { remember(); body.sliders = {}; for (const s of TABLES.sliders) if (Math.random() < .55) body.sliders[s[0]] = Math.round((Math.random() * 70 - 25) / 5) * 5; bodyMoved(true); }, h: 'A little of everything. Undo brings yours back.' },
      { t: 'Reset Body', i: 'undo', do: () => { remember(); body = { sliders: {}, size: 100, base: body.base }; bodyMoved(true); toast('Your body is back to normal.'); }, h: 'Every slider back to the middle.' },
    ] : [{ note: WHY.off }],
  }),
  part: g => ({ title: TABLES.groups[g], path: 'Home / Body', rows: [...TABLES.sliders.filter(s => s[2] === g).map(s => ({ t: s[1], i: 'gear', id: s[0], dim: has && !has.has(s[0]), slide: [-100, 150, 5, body.sliders[s[0]] || 0, v => { if (v) body.sliders[s[0]] = v; else delete body.sliders[s[0]]; }], show: signed(body.sliders[s[0]] || 0), h: has && !has.has(s[0]) ? "This person's body doesn't have this one." : 'Left and Right change it. Everyone on the server sees it.' })),
    head(''), { t: 'Reset These', i: 'undo', do: () => { remember(); for (const s of TABLES.sliders) if (s[2] === g) delete body.sliders[s[0]]; bodyMoved(true); } }] }),
  emotes: () => {
    const q = wordsOf(query.emotes), all = EMOTES.rows.map((r, i) => ({ hash: r[0], group: r[1], name: r[2], sex: r[3], i })), fit = all.filter(e => !e.sex || e.sex === sexNow());
    return { title: 'Emotes', path: 'Home', rows: [search('emotes', 'Search emotes'), { t: 'Stop', i: 'stop', do: () => { ask('stopEmote'); playing = 0; draw(); }, h: 'Or just walk away.' },
      ...(q.length ? found(fit.filter(e => matches((e.name + ' ' + EMOTES.groups[e.group]).toLowerCase(), q)).map(emoteRow)) : [
        ...(prefs.favs.length ? [head('Favorites'), ...fit.filter(e => prefs.favs.includes(e.hash)).map(emoteRow)] : []),
        head('Kinds'), ...EMOTES.groups.map((g, i) => [g, i, fit.filter(e => e.group === i).length]).filter(g => g[2]).map(([g, i, n]) => link(g, 'play', { name: 'emotesOf', arg: i }, { v: n }))])] };
  },
  emotesOf: g => ({ title: EMOTES.groups[g], path: 'Home / Emotes', rows: EMOTES.rows.filter(r => r[1] === g && (!r[3] || r[3] === sexNow())).map(r => emoteRow({ hash: r[0], group: r[1], name: r[2] })) }),
  weather: () => {
    const t = v => String(v).padStart(2, '0') + ':00', h = parseInt(hour, 10);
    return { title: 'Weather & Time', path: 'Home', rows: world ? [
      head('Time, for everyone'), { t: 'Time', i: 'sun', slide: [0, 23, 1, h, v => { hour = t(v); }], show: hour, sent: () => ask('world', { what: 'time', value: hour }), h: 'Left and Right change it.' },
      { t: 'Stop the Clock', i: 'lock', sw: frozen, do: () => { frozen = !frozen; ask('world', { what: 'freeze', value: frozen ? 'on' : 'off' }); draw(); } },
      head('Weather, for everyone'), ...TABLES.weather.map(([id, name]) => ({ t: name, i: /rain|shower|drizzle|thunder|storm|hurricane/.test(id) ? 'rain' : /fog|mist|haze/.test(id) ? 'wind' : 'sun', on: weather === id, do: () => { weather = id; ask('world', { what: 'weather', value: id }); draw(); } })),
    ] : [{ note: 'Weather and time are the same for everyone here, so only the person who runs the server can change them. That\'s you? Join with Play on it, on the Host server page of VI:MP.' }] };
  },
  fix: () => ({
    title: 'Undo & Fix', path: 'Home',
    rows: [
      { t: 'Undo Last Change', i: 'undo', v: undo.length || '', dim: !undo.length, do: undoLast, h: 'One step back. X does the same anywhere.' },
      { t: 'Put My Look Back On', i: 'person', dim: !last, do: () => last ? back(last, 'Putting your look back on') : toast('Nothing was changed yet.', true), h: 'If the game changed you, this puts your last look on again.' },
      { t: 'Back to Lucia', i: 'turn', do: () => bePerson(L.people[0], true), h: 'Lucia as she is in the game.' },
      { t: 'Back to Jason', i: 'turn', do: () => bePerson(L.people[1], true), h: 'Jason as he is in the game.' },
      head('Good to know'), link("Clothes Won't Change", 'shirt', 'noClothes', { h: 'What to do when VI:MP has switched clothes off on your PC.' }), link('What Others See', 'group', 'seen', { h: 'Asks the others on this server whether all of your look shows on their screens.' }), link('Hair Color Test', 'tone', 'hairTest', { h: 'Two ways to make your hair color show for friends. Try them and see which one works.' }), link("What Doesn't Work Here", 'info', 'limits'),
    ],
  }),
  seen: () => {
    const again = { t: 'Check Again', i: 'turn', do: findSeen }, names = v => v.map(x => { const r = L.find(x, 0, sexNow()); return r ? r.name : 'a piece with no name'; }).join(', ');
    if (seen === null) return { title: 'What Others See', path: 'Home / Undo & Fix', rows: [{ note: 'Asking the others...' }] };
    if (!seen.ok) return { title: 'What Others See', path: 'Home / Undo & Fix', rows: [again, { note: seen.why === 'missing' ? "The game doesn't tell. Ask a friend to look at you." : 'That did not work just now. Try again in a moment.' }] };
    const extra = [...(seen.unsent || [])];
    return { title: 'What Others See', path: 'Home / Undo & Fix', rows: [again, ...(seen.list.length ? seen.list.flatMap(o => [head(o.name), { note:
      o.far ? "They're too far away. Stand next to each other and check again." : o.other ? 'They still see you as somebody else. Wait a few seconds and check again.' : !o.off ? "Their game didn't answer." : !o.off.length ? `They see everything you have on: ${seen.asked} of ${seen.asked}.` : `They don't see: ${names(o.off)}.` }]) : [{ note: 'Nobody else is on this server right now.' }]),
      ...(extra.length ? [head('Not passed on'), { note: `VI:MP doesn't pass these on: ${names(extra)}.` }] : []),
      ...(seen.dark && seen.dark.length ? [head("Can't be checked"), { note: names(seen.dark) + '.' }] : []),
      head('Hair color'), { note: "This can't tell whether your hair color shows. Ask them what color your hair is. Wrong? Try the Hair Color Test under Undo & Fix." }] };
  },
  noClothes: () => ({ title: "Clothes Won't Change", path: 'Home / Undo & Fix', rows: [
    head('Why'), { note: 'VI:MP checks parts of the game before it lets clothes change. larp-more-better changes one of those parts to run faster, so VI:MP switches clothes off on that PC.' },
    head('What to do'), ...['1. Copy the line below.', '2. Close the game and VI:MP.', '3. Press the Windows key and R, paste it, press Enter.', '4. Open VI:MP and join again.'].map(note => ({ note })),
    { t: 'Copy the Line', i: 'copy', do: () => copyText(CLOTHES_ON).then(ok => toast(ok ? 'Copied.' : 'It could not be copied. The line is in README.txt too.', !ok)), h: CLOTHES_ON },
    head('It can cost fps'), { note: 'It turns off a speed setting of larp-more-better, in story mode too. README.txt has a way that leaves story mode alone. To undo it, copy the line below and do steps 2 to 4 with it.' },
    { t: 'Copy the Undo Line', i: 'undo', do: () => copyText(CLOTHES_BACK).then(ok => toast(ok ? 'Copied.' : 'It could not be copied. The line is in README.txt too.', !ok)), h: CLOTHES_BACK },
    head('Playing with friends'), { note: 'Everyone who plays on larp-more-better has to do this on their own PC, or they can\'t change clothes and won\'t see yours.' },
    head('Something else?'), { note: 'The file vimp.log in %APPDATA%\\ViMP\\client says why, in the line with "outfit: off".' },
  ] }),
  hairTest: () => ({ title: 'Hair Color Test', path: 'Home / Undo & Fix', rows: allow.clothes ? [
    ...(hairSaid ? [head('What happened'), { note: hairSaid }] : []),
    head('With a friend next to you'),
    { note: 'Pick a bright Hair Color. It goes to your friends by itself. After 20 seconds, ask your friend what color your hair is.' },
    { t: 'Send My Hair Color Again', i: 'group', do: () => hairWay(3), h: 'Way 1, then Way 2, on their screens. Only needed if they see the wrong color.' },
    head('On your own'),
    { note: "Put the test color on. If your hair doesn't change, press Both Ways on Me." },
    { t: 'Put a Test Color On', i: 'tone', do: testColour, h: "A bright color, put on the way your friends' games do it." },
    { t: 'Both Ways on Me', i: 'check', do: () => hairWay(3, true), h: 'Way 1, then Way 2. The same as what your friends\' games do.' },
    { t: 'Way 1 on Me', i: 'turn', do: () => hairWay(1, true), h: 'The same as Way 1, on your own screen.' },
    { t: 'Way 2 on Me', i: 'person', do: () => hairWay(2, true), h: 'The same as Way 2, on your own screen.' },
    { t: 'Put My Look Back', i: 'undo', dim: !hairBefore, do: hairBack, h: 'Back to how you were before the test color.' },
  ] : [{ note: WHY.off }] }),
  limits: () => ({ title: "What Doesn't Work Here", path: 'Home / Undo & Fix', rows: LIMITS.flatMap(([t, s]) => [head(t), { note: s }]) }),
  settings: () => {
    const sw = (t, i, k, h, after) => ({ t, i, sw: !!prefs[k], do: () => { prefs[k] = !prefs[k]; savePrefs(); if (after) after(); draw(); }, h });
    return { title: 'Settings', path: 'Home', rows: [
      sw('Put My Look On When I Join', 'person', 'join', 'You come in looking the way you left, and get it back after you die.'),
      sw('Others Can Copy My Look', 'group', 'share', 'Off: nobody can wear what you have on.'),
      sw('Sounds', 'sound', 'sounds', 'The little sounds of the menu.'),
      { t: 'Menu Size', i: 'panel', slide: [80, 120, 5, prefs.size, v => { prefs.size = v; fit(); }], show: prefs.size + '%', sent: savePrefs },
      head('Open and close'), { note: `Press ${openKey}, or type /solace in the chat. On a controller, press the right stick and D-pad down together. Whoever runs the server can pick another key.` },
      head('About'), { note: `SolaceVI, the Outfit & Body Manager, for VI:MP${version ? ', version ' + version : ''}. Designed by malviafx. Free and open source, MIT licence. Not made by or connected to Rockstar Games. Body slider names: KLVS and Z-ROX, SixNG by holdmysocks. All credits are in CREDITS.txt.` },
    ] };
  },
};
const CLOTHES_ON = 'cmd /c setx LARP_TTAS_SPINFIX 0', CLOTHES_BACK = 'cmd /c reg delete HKCU\\Environment /v LARP_TTAS_SPINFIX /f';
const LIMITS = [
  ['What others see', 'Your clothes, hair, body and height show on everyone\'s screen. Tattoos, makeup and skin details should too, a few seconds later. To be sure, use What Others See under Undo & Fix.'],
  ['Hair color, for others', 'Their game has to draw you again for it. That happens by itself, about 20 seconds after you pick a color. Wrong color? Use the Hair Color Test under Undo & Fix.'],
  ['Kept in your saves, not shown', 'Face sliders, clothes fit, bounce, longer or shorter parts, and hair colors mixed on the sliders. They work by changing the game itself, and a server menu may not do that. They come back when you take the save to story mode. The Anatomy sliders are left out here on purpose, and kept in your saves too.'],
  ['Not in this menu', 'The Clothing Studio, walking styles, the Director, and the wardrobe in the safe house. Those need the story mode mod.'],
  ['Somebody\'s face on your own body', 'A save from story mode that mixes two people goes on as one of them, with as much of the other as the game takes.'],
];
let near = null, seen = null, playing = 0, frozen = false, weather = '', has = null;
const whoseIs = l => { if (l.type === 'outfit') return l.who === 'jason' ? 'Men' : 'Women'; const p = L.personBy.get(L.readPerson(l).model); return p ? p.key === L.LUCIA ? 'Lucia' : p.key === L.JASON ? 'Jason' : p.name : ''; };
const whoseSaved = new WeakMap(), whose = l => { let w = whoseSaved.get(l); if (w === undefined) whoseSaved.set(l, w = whoseIs(l)); return w; };
const signed = v => (v > 0 ? '+' : '') + v + '%';
const changed = g => TABLES.sliders.some(s => s[2] === g && body.sliders[s[0]]);
const found = (v, none) => v.length ? v : [{ note: none || 'Nothing found. Try another word.' }];
function allOver(t, kind) {
  const keys = TABLES.sliders.filter(s => s[3] === kind).map(s => s[0]), avg = Math.round(keys.reduce((n, k) => n + (body.sliders[k] || 0), 0) / keys.length / 5) * 5;
  return { t, i: 'gear', slide: [-100, 150, 5, avg, v => { const by = v - avg; for (const k of keys) { const x = Math.max(-100, Math.min(150, (body.sliders[k] || 0) + by)); if (x) body.sliders[k] = x; else delete body.sliders[k]; } }], show: signed(avg), h: `${kind === 1 ? 'Fat' : 'Muscle'} on every part at once. Everyone on the server sees it.` };
}
function wardrobe(title, groups, key, words, first) {
  if (!allow.clothes) return { title, path: 'Home', rows: [{ note: WHY.off }] };
  const q = wordsOf(query[key]);
  if (q.length) {
    const hits = [];
    for (const where of [0, 1]) for (const [, v] of groups) for (const k of v) for (const f of families(L.catNo(k), where)) if (matches(f.text, q)) hits.push(f);
    hits.sort((a, b) => (matches(b.name.toLowerCase(), q) - matches(a.name.toLowerCase(), q)) || a.where - b.where);
    return { title, path: 'Home', rows: [search(key, words), ...found(hits.slice(0, 1500).map(f => familyRow(f, q)))] };
  }
  const rows = [search(key, words), ...first];
  for (const [t, v] of groups) {
    const cs = v.map(L.catNo).filter(c => c >= 0 && pieces(c));
    if (cs.length) rows.push(head(t), ...cs.map(c => { const w = game.worn.map(p => L.find(p.item, p.style, sexNow())).filter(r => r && r.cat === c); return link(catName(c), CAT_ICON[L.cats[c].key], { name: 'list', arg: c }, { v: pieces(c), enter: () => { pieceTab = families(c, 0).count ? 0 : 1; }, h: `${pieces(c)} pieces. Wearing: ${w.length ? w[0].name : 'nothing'}` }); }));
  }
  return { title, path: 'Home', rows };
}
function emoteRow(e) {
  const fav = prefs.favs.includes(e.hash);
  return { t: e.name, i: fav ? 'star' : 'play', on: playing === e.hash, id: 'e' + e.hash, dim: !allow.emotes, do: async () => {
    if (!allow.emotes) return toast(WHY.off, true);
    const r = await ask('emote', { hash: e.hash, seated: e.group === 1 || e.group === 3 });
    if (r.newer) return;
    playing = r.ok ? e.hash : 0;
    if (!r.ok) toast(r.why === 'refused' ? "That one didn't start here. Some need a seat, a wall or something to hold." : why(r), true);
    draw();
  }, r: () => { prefs.favs = fav ? prefs.favs.filter(h => h !== e.hash) : [...prefs.favs, e.hash].slice(-60); savePrefs(); draw(); }, h: `Select to play it. Right ${fav ? 'takes it off' : 'adds it to'} Favorites.` };
}
const nearName = n => n.kind === 'player' ? n.name : (L.personBy.get(n.model) || { name: 'Someone' }).name;
async function findSeen() {
  seen = null;
  draw();
  const r = await ask('seen');
  seen = r && r.ok ? { ...r, list: list(r.list), dark: list(r.dark), unsent: list(r.unsent) } : { ok: false, why: r && r.why };
  draw();
}
const list = v => Array.isArray(v) ? v : [];
// ---- The Hair Color Test: two ways, on the others' screens or on your own
let hairSaid = '', hairBefore = null;
const ON_HEAD = ['Hats & Caps', 'Helmets', 'Masks', 'Glasses', 'Headphones & Earbuds'];
const wornIn = keys => game.worn.filter(p => { const r = L.find(p.item, p.style, sexNow()); return r && keys.includes(L.cats[r.cat].key); });
const namesOf = v => v.map(x => { const r = L.find(x, 0, sexNow()); return r ? r.name : 'a piece with no name'; }).join(', ');
// Which of the pieces are colors, and which small ones can be off for a moment: the script needs that to make a color show for the others.
const COLORS = ['Hair Color', 'Facial Hair & Brow Color'];
const SMALL = ['Nails', 'Rings', 'Bracelets', 'Watches', 'Lashes', 'Piercings & Earrings', 'Necklaces & Chains', 'Makeup', 'Tattoos', 'Skin Details', 'Eyebrows', 'Glasses', 'Shoes', 'Gloves'];
let toldHair = '';
const smallOnes = () => { const c = new Set(wornIn(COLORS).map(p => p.item)); return [...new Set([...SMALL.flatMap(k => wornIn([k])), ...game.worn.filter(p => L.kind(p) === 'self'), ...game.worn.filter(L.isColour)].map(p => p.item))].sort((a, b) => c.has(a) - c.has(b)); };
function tellHair() {
  if (!allow.clothes) return;
  const colours = [...new Set([...wornIn(COLORS), ...game.worn.filter(L.isColour)].map(p => p.item))], styles = wornIn(['Hairstyles', 'Facial Hair']).map(p => p.item), small = colours.length ? smallOnes() : [];
  const key = JSON.stringify([game.model, colours, styles, small]);
  if (key === toldHair || (!toldHair && !colours.length)) return;
  toldHair = key;
  ask('colours', { colours, styles, small });
}
async function hairWay(way, me) {
  const colour = game.worn.find(L.isColour);
  if (!colour) return toast(me ? 'Put the test color on first.' : 'Put a Hair Color on first. It is under Hair & Makeup.', true);
  const head = way === 1 ? wornIn(ON_HEAD) : [];  // Way 1 may take these off
  if (head.length) return toast(`Take this off first: ${namesOf(head.map(p => p.item))}.`, true, 6000);
  const my = ++turn, before = snap(), small = smallOnes();
  busy(way !== 2 ? 'Drawing your hair again' : 'Sending your look again');
  const r = await ask('hair', { way, me: !!me, colour: colour.item, colours: wornIn(COLORS).map(p => p.item), small });
  if (my !== turn) return;
  busy();
  take(r);
  const lost = list(r.missing);
  if (!r.ok) hairSaid = r.why === 'refused' ? "One piece didn't go back on. Use Undo Last Change." : why(r);
  else if (me) hairSaid = lost.length ? `These came off: ${namesOf(lost)}. They are being put back. Did your hair change color?` : `${way === 3 ? 'Both are' : `Way ${way} is`} done. Did your hair change color?`;
  else if (way === 2) hairSaid = 'Sent. Give it 10 seconds, then ask your friend what color your hair is.';
  else if (way === 3 && lost.length && lost.some(o => o.off)) hairSaid = 'Done. Give it 10 seconds, then ask your friend what color your hair is.' + lost.filter(o => !o.off).map(o => ` ${o.name} was left out: ` + (o.far ? 'too far away.' : o.missing ? 'their VI:MP is too old for this.' : 'try again in 10 seconds.')).join('');
  else hairSaid = lost.length ? lost.map(o => `${o.name}: ` + (o.far ? 'too far away. Stand next to each other.' : o.other ? 'still sees you as somebody else. Wait a few seconds.' : o.wait ? "doesn't have your hair color yet. Wait 10 seconds and try again." : o.missing ? 'their VI:MP is too old for this.' : !o.off ? "their game didn't answer." : o.off.length ? `lost ${namesOf(o.off)} on their screen, so ${o.again === false ? 'change any piece of clothing to bring it back' : 'your look was sent again'}. What color is your hair now?` : 'done. Ask them what color your hair is.')).join(' ') : 'Nobody else is on this server right now.';
  undo.push(before);
  draw();
  if (me && lost.length) await back(before, 'Putting it back');
}
async function testColour() {
  const now = game.worn.find(L.isColour), rows = families(L.catNo('Hair Color'), 0).flatMap(f => f.rows || []);
  const pick = rows.find(r => /green|blue|pink|purple|red/i.test(r.name) && !(now && now.item === r.item)) || rows[0];
  if (!pick) return toast("There is no Hair Color for this body.", true);
  const my = ++turn, before = snap();
  busy(`Putting on ${pick.name}`);
  const r = await ask('piece', { item: pick.item, style: pick.style, off: game.worn.filter(L.isColour).map(p => p.item), rebuild: false });
  if (my !== turn) return;
  busy();
  take(r);
  if (!r.ok) return toast(why(r), true), draw();
  hairBefore = hairBefore || before;
  undo.push(before);
  hairSaid = `${pick.name} is on. If your hair already changed, that's good to know too: tell us. If not, try Way 1 on Me, then Way 2 on Me.`;
  draw();
}
async function hairBack() {
  if (!hairBefore) return toast('No test color was put on.', true);
  if (await back(hairBefore, 'Putting your look back')) hairBefore = null, hairSaid = '', draw();
}
async function findNear() {
  near = null;
  draw();
  const r = await ask('near');
  near = (Array.isArray(r.list) ? r.list : []).filter(n => n.kind === 'player' || L.personBy.has(n.model));  // grown men and women only
  draw();
}
async function copyNear(n, all) {
  busy('Reading what they have on');
  const r = await ask('look', { kind: n.kind, id: n.id });
  busy();
  if (!r.ok || !Array.isArray(r.worn) || !r.worn.length) return toast(r.why === 'no' ? 'They turned off copying their look.' : r.why === 'owner' ? 'Walk closer to them and try again.' : "They can't be read just now. Try again in a moment.", true);
  const model = r.model || n.model, p = L.personBy.get(model);
  if (all && !allow.peds) return toast(WHY.off, true);
  if (all && !p) return toast("They're somebody this menu doesn't know. Try only their clothes.", true);
  remember();
  const ok = all ? await become({ model, list: () => ({ list: r.worn.slice(0, L.MOST), left: [] }), sliders: percent(r.body), size: r.body ? Math.round(r.body.z * 100) : 100, base: r.body && r.body.b ? L.bodyFrom(L.bodyText({ size: r.body.a, c: r.body.b })) : null, name: `Turning into ${nearName(n)}` })
    : await become({ list: w => ({ list: [...w.filter(x => L.kind(x) !== 'clothes'), ...r.worn.filter(x => L.kind(x) === 'clothes')].slice(0, L.MOST), left: [] }), name: 'Putting on their clothes', on: { ...onNow, outfit: '' } });
  if (ok) sound('saved'), toast(all ? `You look like ${nearName(n)} now.` : `You're wearing what ${nearName(n)} has on.`);
}
const percent = b => { const out = {}; for (const [k, v] of Object.entries(b && b.s || {})) if (L.KEYS.includes(k) && typeof v === 'number') out[k] = Math.max(-100, Math.min(150, Math.round(v * 100))); return out; };
let bodyTimer = 0, bodyBusy = false;
function bodyMoved(nowDraw) {
  onNow.person = '';
  if (nowDraw) draw();
  if (!bodyBusy) { bodyBusy = true; setTimeout(async () => { bodyBusy = false; await sendBody(); }, 60); }
  clearTimeout(bodyTimer);
  bodyTimer = setTimeout(keepLast, 800);
}

// ---- Drawing, moving about --------------------------------------------------------------------------------------------------
let stack = [{ name: 'home', at: 0 }], page = null, view = [], sure = '';
const cur = () => stack[stack.length - 1];
const TILES = [['looks', 'My Looks', 'hanger', 'Your saved outfits and characters, from here and from story mode.'],
  ['swap', 'Swap', 'swap', 'Become anyone in the game.'], ['clothes', 'Clothes', 'shirt', 'Every piece of clothing in the game, for free.'], ['hair', 'Hair & Makeup', 'hair', 'Hair, beards, makeup, nails and tattoos.'], ['body', 'Body', 'body', 'Height, fat, muscle and every part on its own.'],
  ['emotes', 'Emotes', 'play', 'Sit, dance, lean, smoke and a thousand more.'], ['weather', 'Weather & Time', 'sun', 'For everyone on the server.'], ['fix', 'Undo & Fix', 'undo', 'Take back a change, or go back to normal.'], ['settings', 'Settings', 'gear', 'Sounds, menu size and who can copy you.']];
const canPick = r => !r.head && r.head !== '' && !r.note;
const height = r => r.head !== undefined ? (r.head ? 36 : 12) : r.note ? r.high || 60 : r.find ? 52 : r.sub ? 58 : 46;
const cap = (pad, key) => `<kbd>${usingPad ? pad : key}</kbd>`;
const keysLine = extra => `<span>${cap('A', 'Enter')} Select</span><span>${cap('B', 'Esc')} ${stack.length > 1 ? 'Back' : 'Close'}</span><span>${cap('X', 'X')} Undo</span>${extra || ''}`;
function draw() {
  if (!shown) return;
  const s = cur();
  page = pages[s.name](s.arg);
  if (!page) return goBack();
  const m = $('menu');
  m.className = page.home ? 'home' : '';
  if (page.home) return drawHome(s);
  $('top').innerHTML = '';
  $('top').style.display = 'none';
  view = page.rows;
  if (s.id !== undefined) { const i = view.findIndex(r => r.id === s.id); if (i >= 0) s.at = i; }
  if (!(s.at >= 0) || s.at >= view.length || !canPick(view[s.at])) s.at = near1(Math.max(0, Math.min(s.at || 0, view.length - 1)));
  const tabs = page.tabs ? `<div class="tabs">${page.tabs.map((t, i) => `<div class="pane tab${i === page.tab ? ' sel' : ''}" data-tab="${i}">${i === 0 ? cap('LB', 'Q') : ''}<span>${esc(t[0])}</span><em>${t[1]}</em>${i ? cap('RB', 'E') : ''}</div>`).join('')}</div>` : '';
  $('main').innerHTML = `<div class="strip${page.title.length > 20 ? ' long' : ''}"><h1>${esc(page.title)}</h1><p>${esc(page.path || '')}</p></div>${page.strip ? `<div class="pane on">${page.strip}</div>` : ''}${tabs}<div class="pane list"><div class="view"><div class="rows"></div></div></div>`;
  const used = 104 + 8 + (page.strip ? 62 : 0) + (page.tabs ? 58 : 0) + 8 + 112 + 14, room = 1000 - used;
  s.room = room;
  measure();
  let y = 5;
  s.tops = view.map(r => { const t = y; y += height(r); return t; });
  s.all = y + 5;
  document.querySelector('.list .view').style.height = Math.min(room, s.all) + 'px';
  document.querySelectorAll('.tab').forEach(t => t.onclick = () => setTab(+t.dataset.tab));
  drawRows(true);
}
function measure() {  // notes are as high as their words
  const list = view.filter(r => r.note && !r.high);
  if (!list.length) return;
  const d = document.createElement('div');
  d.className = 'text';
  d.style.cssText = 'position:absolute;visibility:hidden;width:508px;left:0';
  $('menu').append(d);
  for (const r of list) d.textContent = r.note, r.high = d.offsetHeight + 14;
  d.remove();
}
function rowHtml(r, i, on, top) {
  const at = `style="top:${top}px" data-i="${i}"`;
  if (r.head !== undefined) return r.head ? `<div class="head${i && view[i - 1].head === undefined ? ' line' : ''}" ${at}>${esc(r.head)}</div>` : '';
  if (r.note) return `<div class="text" ${at}>${esc(r.note)}</div>`;
  if (r.find) { const q = query[r.find] || ''; return `<div class="find${on ? ' sel' : ''}" ${at}>${icon('search')}${q || on ? `<b>${esc(q)}</b>` : `<span>${esc(r.words)}</span>`}</div>`; }
  let right = '';
  if (r.slide) {
    const [lo, hi, , v] = r.slide, x = (v - lo) / (hi - lo) * 100, zero = lo < 0 ? -lo / (hi - lo) * 100 : 0;
    right = `<div class="sl" data-slide><i style="left:${Math.min(x, zero)}%;width:${Math.abs(x - zero)}%"></i><u style="left:${x}%"></u></div><div class="num">${esc(r.show)}</div>`;
  } else if (r.sw !== undefined) right = `<div class="sw${r.sw ? ' yes' : ''}"></div>`;
  else if (r.pick !== null && r.pick !== undefined) right = `<div class="pick"><a class="l" data-by="l"></a><span class="val">${esc(r.pick)}</span><a data-by="r"></a></div>`;
  else if (r.v !== undefined && r.v !== '') right = `<span class="val">${esc(r.v)}</span>`;
  const words = sure && sure === r.t && on ? r.sure : r.t;
  return `<div class="row${on ? ' sel' : ''}${r.dim ? ' dim' : ''}${r.sub ? ' tall' : ''}" ${at}>${r.on ? `<span class="tick">${icon('check')}</span>` : icon(r.i)}<div class="t">${esc(words)}${r.sub ? `<span class="sub">${esc(r.sub)}</span>` : ''}</div>${right}${r.on && r.pick === undefined ? '<span class="badge">On</span>' : ''}${r.go || r.more ? '<span class="chev" data-by="more"></span>' : ''}</div>`;
}
function drawRows(jump) {
  const s = cur(), v = document.querySelector('.list .rows');
  if (!v || !page || page.home) return;
  const most = Math.max(0, s.all - s.room);
  if (s.at >= 0 && s.tops.length && s.follow !== false) {
    const t = s.tops[s.at], b = t + height(view[s.at]), first = view.findIndex(canPick);
    s.y = s.y || 0;
    if (s.at === first) s.y = 0;
    else if (t - 46 < s.y) s.y = t - 46;
    else if (b + 46 > s.y + s.room) s.y = b + 46 - s.room;
  }
  s.y = Math.max(0, Math.min(most, s.y || 0));
  let html = '';
  for (let i = 0; i < view.length; ++i) if (s.tops[i] + height(view[i]) >= s.y - 60 && s.tops[i] <= s.y + s.room + 60) html += rowHtml(view[i], i, i === s.at, s.tops[i] - s.y);
  if (most) { const h = Math.max(40, s.room * s.room / s.all); html += `<div class="thumb" style="height:${h}px;top:${(s.room - h) * s.y / most}px"></div>`; }
  v.innerHTML = html;
  v.querySelectorAll('.row,.find').forEach(e => {
    e.onmousemove = ev => { const i = +e.dataset.i; if ((ev.movementX || ev.movementY) && i !== s.at && !drag) pick(i, true); };
    e.onclick = ev => { const i = +e.dataset.i; if (drag) return; if (i !== s.at) pick(i, true); const by = ev.target.closest('[data-by]'); if (by) return by.dataset.by === 'more' && view[i].more ? open(view[i].more) : by.dataset.by === 'more' ? enter() : side(by.dataset.by === 'l' ? -1 : 1); if (!ev.target.closest('[data-slide]')) enter(); };
  });
  v.querySelectorAll('[data-slide]').forEach(e => { e.onmousedown = ev => { const i = +e.closest('.row').dataset.i; pick(i, true); drag = { i, e: document.querySelector(`.row[data-i="${i}"] [data-slide]`), before: view[i].sent ? null : snap() }; slideTo(ev); ev.stopPropagation(); }; });
  foot();
}
let drag = null;
function slideTo(ev) {
  const r = view[drag.i], b = drag.e.getBoundingClientRect(), [lo, hi, step] = r.slide, v = Math.max(lo, Math.min(hi, Math.round((lo + (ev.clientX - b.left) / b.width * (hi - lo)) / step) * step));
  if (v === r.slide[3]) return;
  setSlide(r, v, true);
  const e = document.querySelector(`.row[data-i="${drag.i}"] [data-slide]`);
  if (e) drag.e = e;
}
let sentTimer = 0;
function setSlide(r, v, dragging) {
  r.slide[4](v);
  if (r.sent) clearTimeout(sentTimer), sentTimer = setTimeout(r.sent, 350); else bodyMoved(false);
  const s = cur(), fresh = pages[s.name](s.arg);
  view = page.rows = fresh.rows;
  measure();
  drawRows();
}
function foot() {
  const s = cur(), r = view[s.at] || {}, n = view.filter(canPick).length, k = view.slice(0, s.at + 1).filter(canPick).length;
  const extra = r.slide || r.pick !== undefined && r.pick !== null ? '<span><kbd>&lt; &gt;</kbd> Change</span>' : r.more ? '<span><kbd>&gt;</kbd> Options</span>' : r.find ? '' : '';
  $('foot').innerHTML = `<div class="pane foot"><div class="help">${esc(r.h || page.help || (r.go ? 'Select to open it.' : ''))}</div><div class="keys">${keysLine(extra)}<em>${n ? k + ' / ' + n : ''}</em></div></div>`;
}
function drawHome(s) {
  if (s.at === undefined || s.at < 0) s.at = 0;
  const outs = looks.filter(l => l.type === 'outfit').length, tile = (i, more) => { const t = TILES[i], dim = t[0] === 'weather' && !world || t[0] === 'body' && !allow.body || t[0] === 'emotes' && !allow.emotes || t[0] === 'swap' && !allow.peds; return `<div class="pane tile${s.at === i ? ' sel' : ''}${dim ? ' dim' : ''}" data-i="${i}"><div class="up">${icon(t[2])}${more ? `<i>${esc(more)}</i>` : ''}</div><div>${esc(t[1])}</div></div>`; };
  $('top').style.display = 'contents';
  $('main').innerHTML = '';
  $('top').innerHTML = `<div class="banner"><h1>SolaceVI</h1><p>Outfit &amp; Body Manager</p><small>Designed by malviafx</small></div>
    <div class="pane bar">Saved</div>
    <div class="pane tile wide${s.at === 0 ? ' sel' : ''}" data-i="0"><div class="l"><span>${icon('hanger')}${icon('person')}</span><div>My Looks</div></div><div class="r"><b>${outs}</b><span>outfit${outs === 1 ? '' : 's'}</span><b>${looks.length - outs}</b><span>character${looks.length - outs === 1 ? '' : 's'}</span></div></div>
    <div class="pane bar">Your look</div><div class="tiles">${[1, 2, 3, 4].map(i => tile(i)).join('')}</div>
    <div class="bars"><div class="pane bar">Around you</div><div class="pane bar">Help</div></div><div class="tiles">${tile(5)}${tile(6)}${tile(7, undo.length ? undo.length + (undo.length === 1 ? ' step' : ' steps') : '')}${tile(8)}</div>`;
  $('foot').innerHTML = `<div class="pane foot"><div class="help">${esc(TILES[s.at][3])}</div><div class="keys">${keysLine()}</div></div>`;
  $('top').querySelectorAll('.tile').forEach(e => { e.onmousemove = ev => { if ((ev.movementX || ev.movementY) && s.at !== +e.dataset.i) s.at = +e.dataset.i, sound('move'), draw(); }; e.onclick = () => { s.at = +e.dataset.i; enter(); }; });
}
function near1(i, by) {  // the closest row that can be picked
  for (let d = 0; d < view.length; ++d) for (const k of by ? [i + d * by] : [i + d, i - d]) if (view[k] && canPick(view[k])) return k;
  return -1;
}
function pick(i, mouse) {
  const s = cur();
  s.at = i, s.id = view[i] && view[i].id, s.follow = !mouse;
  sure = '';
  sound('move');
  drawRows();
}
function move(by) {
  const s = cur();
  if (page.home) {
    const row = [[0], [1, 2, 3, 4], [5, 6, 7, 8]], y = row.findIndex(r => r.includes(s.at)), x = y ? row[y].indexOf(s.at) : s.x || 0, ny = (y + by + 3) % 3;
    if (y) s.x = x;
    s.at = row[ny][Math.min(x, row[ny].length - 1)];
    sound('move');
    return draw();
  }
  const n = view.length;
  if (view.findIndex(canPick) < 0) { s.follow = false; s.y = (s.y || 0) + by * 60; return drawRows(); }
  let i = s.at;
  do i = (i + by + n) % n; while (!canPick(view[i]));
  pick(i);
  if (view.some(r => r.note)) s.follow = true;
}
function jumpBy(by) {
  if (page.home) return;
  const s = cur(), i = near1(Math.max(0, Math.min(view.length - 1, s.at + by)), 0);
  if (i >= 0 && i !== s.at) pick(i);
}
function side(by, held) {
  const s = cur();
  if (page.home) {
    if (s.at === 0) return;
    const lo = s.at < 5 ? 1 : 5;
    s.at = lo + (s.at - lo + by + 4) % 4, s.x = s.at - lo;
    sound('move');
    return draw();
  }
  const r = view[s.at];
  if (!r) return;
  if (r.slide) {
    const [lo, hi, step, v] = r.slide, n = Math.max(lo, Math.min(hi, v + by * step));
    if (n === v) return;
    if (!r.sent && !held && (!s.slid || s.slid !== r.t)) undo.push(snap()), s.slid = r.t;
    sound('move');
    return setSlide(r, n);
  }
  if (by > 0 && r.r) sound('click'), r.r();
  else if (by < 0 && r.l) sound('click'), r.l();
  else if (by > 0 && r.more) open(r.more);
  else if (by > 0 && r.go) enter();
}
function open(p) {
  if (typeof p === 'string') p = { name: p };
  sound('select');
  sure = '';
  stack.push({ name: p.name, arg: p.arg, at: 0 });
  if (p.name === 'near') return findNear();
  if (p.name === 'seen') return findSeen();
  if (p.name === 'part') loadControls();
  draw();
  const s = cur();
  if (view[0] && view[0].find) { const i = view.findIndex((r, k) => k && canPick(r)); const on = view.findIndex(r => r.on); if (on > 0 && p.name === 'list') pick(on); else if (i > 0) s.at = i, s.id = view[i].id, drawRows(); }
}
async function loadControls() {
  const r = await ask('controls');
  has = Array.isArray(r.names) && r.names.length ? new Set(r.names) : null;
  draw();
}
function enter() {
  const s = cur();
  if (page.home) return open(TILES[s.at][0]);
  const r = view[s.at];
  if (!r) return;
  if (r.go) { if (r.enter) r.enter(); return open(r.go); }
  if (r.sure && sure !== r.t) { sure = r.t; sound('click'); return drawRows(); }
  sure = '';
  if (r.do) sound('click'), r.do();
}
function goBack() {
  const s = cur();
  const f = page && page.rows && page.rows[0] && page.rows[0].find;
  if (f && query[f]) { query[f] = ''; s.at = 0; delete s.id; sound('back'); return draw(); }
  if (stack.length === 1) return ask('close');
  stack.pop();
  sound('back');
  draw();
}
function setTab(i) {
  if (!page.tabs || i === page.tab || i < 0 || i >= page.tabs.length) return;
  page.setTab(i);
  const s = cur();
  s.at = 0, s.y = 0;
  delete s.id;
  sound('select');
  draw();
  if (view[0] && view[0].find) { const k = view.findIndex((r, n) => n && canPick(r)); if (k > 0) s.at = k, s.id = view[k].id, drawRows(); }
}
function type(ch) {
  const r = page.rows && page.rows[0];
  if (!r || !r.find) return false;
  const s = cur();
  query[r.find] = ch === null ? (query[r.find] || '').slice(0, -1) : ((query[r.find] || '') + ch).slice(0, 40);
  for (const k of Object.keys(styleAt)) delete styleAt[k];
  s.at = 0, s.y = 0;
  delete s.id;
  draw();
  return true;
}
function fit() { document.documentElement.style.setProperty('--z', Math.max(.4, innerHeight / 1080 * prefs.size / 100)); }
addEventListener('resize', fit);

// The key that opens the menu is still down when the page gets the keyboard, so its own press and repeats arrive here too. They don't
// count: it closes the menu only once it has been let go. The page may never hear of that, so after a moment without it, it counts as let go.
const LET_GO = 700;
let openPress = 0;               // until then a press of the open key is the one that opened the menu
const isOpenKey = e => e.key.toUpperCase() === openKey.toUpperCase();
addEventListener('keyup', e => { if (isOpenKey(e)) openPress = 0; });
addEventListener('keydown', e => {
  if (!shown) return;
  if (isOpenKey(e) && (e.repeat || performance.now() < openPress)) return e.preventDefault(), void (openPress && (openPress = performance.now() + LET_GO));
  if (usingPad) usingPad = false, draw();
  if (box) {
    if (e.key === 'Escape') e.repeat || answer(box.buttons.length - 1), e.preventDefault();
    else if (e.key === 'Enter' && (!e.shiftKey)) e.repeat || answer(box.at || 0), e.preventDefault();
    else if (e.key === 'ArrowLeft' || e.key === 'ArrowRight') boxMove(e.key === 'ArrowLeft' ? -1 : 1) && e.preventDefault();
    return;
  }
  if (isOpenKey(e)) return e.preventDefault(), void ask('close');
  if (e.ctrlKey || e.altKey || e.metaKey) return;
  const finding = !page.home && page.rows[0] && page.rows[0].find && (cur().at === 0 || query[page.rows[0].find]);
  const k = e.key;
  let did = true;
  if (k === 'ArrowUp') move(-1);
  else if (k === 'ArrowDown') move(1);
  else if (k === 'ArrowLeft') side(-1, e.repeat);
  else if (k === 'ArrowRight') side(1, e.repeat);
  else if (k === 'PageUp') jumpBy(-12);
  else if (k === 'PageDown') jumpBy(12);
  else if (k === 'Enter') e.repeat || enter();
  else if (k === 'Escape') e.repeat || goBack();
  else if (k === 'Backspace') { if (!(finding && query[page.rows[0].find] && type(null))) e.repeat || goBack(); }
  else if (k.length === 1 && finding && (k !== ' ' || query[page.rows[0].find])) type(k);
  else if (/^[qQ]$/.test(k)) page.tabs && setTab(page.tab - 1);
  else if (/^[eE]$/.test(k)) page.tabs && setTab(page.tab + 1);
  else if (/^[xX]$/.test(k)) e.repeat || undoLast();
  else did = false;
  if (did) e.preventDefault();
});
addEventListener('wheel', e => {
  if (!shown || box || !page || page.home || !e.target.closest || !e.target.closest('#menu')) return;
  const s = cur();
  s.follow = false, s.y = (s.y || 0) + Math.sign(e.deltaY) * 138;
  drawRows();
}, { passive: true });
// The mouse beside the menu turns you round.
let spin = null;
$('turn').onmousedown = e => { spin = e.clientX; };
addEventListener('mousemove', e => {
  if (drag) return slideTo(e);
  if (spin === null || Math.abs(e.clientX - spin) < 6) return;
  ask('turn', { by: (e.clientX - spin) * .008 });
  spin = e.clientX;
});
addEventListener('mouseup', () => {
  spin = null;
  if (drag) { const d = drag; if (d.before) undo.push(d.before); setTimeout(() => { drag = null; }, 0); }
});
addEventListener('contextmenu', e => { e.preventDefault(); if (shown && !box) goBack(); });

// ---- What the game says -------------------------------------------------------------------------------------------------------
let backs = [];
async function returnLook(s) {  // a new body, and it wasn't us
  const t = Date.now();
  backs = backs.filter(x => t - x < 60000);
  if (backs.length >= 3) return;  // something else keeps changing you: it wins
  backs.push(t);
  await become({ model: s.model, list: () => ({ list: s.worn, left: [] }), sliders: s.sliders, size: s.size, base: s.base, refs: s.refs, on: s.on }, true);
}
const goodLast = s => s && typeof s.model === 'string' && L.personBy.has(s.model) && Array.isArray(s.worn) && s.worn.length > 0;
const on = {
  open: d => { shown = true; openPress = performance.now() + LET_GO; take(d); fit(); sound('open'); $('menu').classList.remove('hidden'); draw(); },
  close: () => { shown = false; box = null; drag = spin = null; $('ask').classList.add('hidden'); $('menu').classList.add('hidden'); sound('back'); },
  saves: d => {
    const first = !gotSaves;
    gotSaves = true;
    looks = [];
    for (const x of Array.isArray(d.looks) ? d.looks : []) try { looks.push({ ...C.cleanLook(JSON.parse(x.json)), id: x.id }); } catch (e) { console.warn('a saved look could not be read: ' + x.id); }
    try { prefs = { ...prefs, ...JSON.parse(d.prefs || '{}') }; } catch (e) {}
    if (!Array.isArray(prefs.favs)) prefs.favs = [];
    world = d.world === true, most = d.most || most, story.can = d.story === true;
    fit();
    ask('prefs', { json: JSON.stringify(prefs), share: prefs.share });
    let was = null;
    try { was = JSON.parse(d.last || 'null'); } catch (e) {}
    const back = first && goodLast(was) && prefs.join;
    if (first && goodLast(was)) last = was;
    if (first) setTimeout(async () => { take({ state: await ask('state') }); if (!undo.length) await readBuild(); if (back && !undo.length && game.alive) returnLook(was); }, 2500);
    draw();
  },
  newBody: d => {
    take(d);
    if (prefs.join && goodLast(last) && (game.model === last.model || game.model === L.LUCIA || game.model === L.JASON)) returnLook(last);  // anyone else: another script chose who you are
    else body = { sliders: {}, size: 100, base: null }, sendBody(), readBuild();
    draw();
  },
  kept: d => {
    const l = waiting.get(d.id);
    waiting.delete(d.id);
    if (d.ok || !l) return;
    if (d.why === 'fast') return void setTimeout(() => put(l), 20000);
    if (d.why === 'full') looks = looks.filter(x => x.id !== d.id);
    toast(`${l.name} couldn't be kept on the server: ` + ({ full: 'there is no room for more.', big: 'it is too big.', who: 'the server does not know who you are.' }[d.why] || 'try again.'), true);
    draw();
  },
  worldNow: () => {},
  storyPiece: d => {
    if (!storyParts || storyParts.v !== d.v) storyParts = { v: d.v, got: [], of: 0 };
    storyParts.got[d.i - 1] = d;
    storyDone();
  },
  pad: d => {
    if (!shown) return;
    if (!usingPad) usingPad = true, draw();
    if (box) { if (d.key === 'left' || d.key === 'right') boxMove(d.key === 'left' ? -1 : 1); else if (d.key === 'a') answer(box.at || 0); else if (d.key === 'b') answer(box.buttons.length - 1); return; }
    ({ up: () => move(-1), down: () => move(1), left: () => side(-1, d.held), right: () => side(1, d.held), a: enter, b: goBack, x: undoLast, y: () => {}, lb: () => page.tabs ? setTab(page.tab - 1) : jumpBy(-12), rb: () => page.tabs ? setTab(page.tab + 1) : jumpBy(12) }[d.key] || (() => {}))();
  },
};
addEventListener('message', e => { const d = e.data; if (d && typeof d === 'object' && Object.prototype.hasOwnProperty.call(on, d.type)) on[d.type](d); });
fit();
ask('ready').then(r => {
  if (r.allow) allow = r.allow;
  openKey = r.key || openKey, version = r.version || '';
  take(r);
});
if (typeof window.__test === 'object') Object.assign(window.__test, { L, state: () => ({ game, looks, body, undo, prefs, onNow, last, stack, view, page }), importCode, wearLook, capture });
})();
