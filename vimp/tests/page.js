// The menu's page in a real browser, with a stand-in for the game: every page opened and pictured, looks worn, saved, shared and undone.
//   node vimp/tests/page.js <folder for pictures> [<chromium>]      (needs playwright)
const { chromium } = require(process.env.PLAYWRIGHT || 'playwright');
const fs = require('fs'), path = require('path'), http = require('http');
const WEB = path.join(__dirname, '../solacevi/web'), OUT = process.argv[2] || '/tmp/pages';
fs.mkdirSync(OUT, { recursive: true });
let bad = 0, n = 0;
const check = (ok, what) => { ++n; if (!ok) ++bad; console.log((ok ? '  ok    ' : '  FAIL  ') + what); };

// The game, as far as the page can tell: one ped, what it wears, and what the server keeps.
function fakeGame() {
  window.__test = {};
  window.GetParentResourceName = () => 'solacevi';
  const LUCIA = '6B13B6B43F959856', head = { item: 0xAAAA0001, style: 0, cat: 0x378AD10C }, top = { item: 0xF31883A7, style: 0, cat: 0x34596CE1 };
  const born = { [LUCIA]: [head, top, { item: 0x12510F45, style: 0, cat: 0x7B420F92 }, { item: 0xBBBB0001, style: 0, cat: 0x864B03AE }] };
  const g = window.__game = { model: LUCIA, worn: born[LUCIA].slice(), calls: [], body: null, looks: {}, refuse: new Set(), slow: 0 };
  const state = () => ({ model: g.model, worn: JSON.parse(JSON.stringify(g.worn)), male: false, alive: true, foot: true, name: 'Tester' });
  const say = (type, d) => window.postMessage({ type, ...d }, '*');
  const does = {
    ready: () => { setTimeout(() => say('saves', { looks: Object.entries(g.looks).map(([id, json]) => ({ id, json })), last: '', prefs: '{"sounds":false}', world: true, most: 400 }), 30); return { resource: 'solacevi', key: 'F4', version: 'test', allow: { clothes: true, peds: true, body: true, emotes: true, copy: true }, state: state() }; },
    state, refs: () => ({ refs: 'v1:0000abcd:' + g.model.toLowerCase() + ':01' }),
    model: d => { g.model = d.key; g.worn = born[d.key] || [{ item: 0xCCCC0001, style: 0, cat: 0x378AD10C }, { item: 0xCCCC0002, style: 0, cat: 0x3817131D }, { item: 0xCCCC0003, style: 7, cat: 0x864B03AE }, { item: 0xCCCC0004, style: 7, cat: 0x1B3E549C }]; g.body = null; return { ok: true, missing: [], state: state() }; },
    dress: d => { const was = new Map(g.worn.map(w => [w.item, w])); g.worn = d.list.filter(p => !g.refuse.has(p.item)).map(p => ({ ...p, cat: (was.get(p.item) || window.__cats[p.item] || {}).cat || 0 })); return { ok: true, missing: d.list.filter(p => g.refuse.has(p.item)).map(p => p.item), state: state() }; },
    piece: d => { if (g.off) return { ok: false, why: 'not available', state: state() }; if (d.item && g.refuse.has(d.item)) return { ok: false, why: 'unknown item', state: state() }; g.worn = g.worn.filter(w => !(d.off || []).includes(w.item) && w.item !== d.item); if (d.item) g.worn.push({ item: d.item, style: d.style, cat: 0 }); return { ok: true, left: 0, state: state() }; },
    body: d => { g.body = d; return { ok: true }; }, controls: () => ({ names: window.TABLES.sliders.map(s => s[0]).filter(k => k !== 'cleavage') }),
    put: d => { g.looks[d.id] = d.json; setTimeout(() => say('kept', { id: d.id, ok: true }), 5); return {}; }, drop: d => { delete g.looks[d.id]; return {}; },
    near: () => ({ list: [{ kind: 'player', id: 2, name: 'Hanna', model: LUCIA, m: 3 }, { kind: 'npc', id: 9, model: window.PEOPLE.rows[40][0], m: 8 }, { kind: 'npc', id: 10, model: '00000000DEADBEEF', m: 9 }] }),
    look: d => d.kind === 'player' ? { ok: true, model: LUCIA, worn: [head, top, { item: 0xEE8FED89, style: 0, cat: 0 }], body: { s: { hip_width: .3 }, z: 1.03 } } : { ok: false, why: 'owner' },
    seen: () => ({ ok: true, asked: 24, dark: [], unsent: [], list: [{ name: 'Hanna', off: [] }, { name: 'Jamie', off: [0xEE8FED89, 0x12510F45] }, { name: 'Sam', far: true }] }),
    hair: d => ({ ok: true, state: state(), missing: d.way !== 2 && !d.me ? [{ name: 'Hanna', off: [] }, { name: 'Sam', wait: true }] : [] }),
    emote: () => ({ ok: true }), close: () => { say('close'); return {}; },
  };
  window.__cats = {};
  window.__say = say;
  window.__open = () => say('open', { state: state() });
  const real = window.fetch;
  window.fetch = async (u, o) => {
    const m = /^https:\/\/solacevi\/(\w+)$/.exec(u);
    if (!m) return real(u, o);
    const d = JSON.parse(o.body);
    g.calls.push([m[1], d]);
    if (g.slow) await new Promise(r => setTimeout(r, g.slow));
    return new Response(JSON.stringify(does[m[1]] ? does[m[1]](d) : {}));
  };
}
(async () => {
  const types = { '.js': 'text/javascript', '.css': 'text/css', '.html': 'text/html', '.jpg': 'image/jpeg', '.ttf': 'font/ttf', '.wav': 'audio/wav' };
  const srv = http.createServer((q, r) => { const f = path.join(WEB, decodeURIComponent(q.url.split('?')[0])); if (!f.startsWith(WEB) || !fs.existsSync(f)) { r.writeHead(404); return r.end(); } r.writeHead(200, { 'Content-Type': types[path.extname(f)] || 'text/plain' }); r.end(fs.readFileSync(f)); }).listen(0, '127.0.0.1');
  await new Promise(r => srv.once('listening', r));
  const b = await chromium.launch({ executablePath: process.argv[3] || undefined, args: ['--no-sandbox'] });
  const ctx = await b.newContext({ viewport: { width: 1920, height: 1080 } });
  await ctx.grantPermissions(['clipboard-read', 'clipboard-write']).catch(() => {});
  const p = await ctx.newPage(), errors = [];
  p.on('pageerror', e => errors.push(e.message));
  p.on('console', m => { if (m.type() === 'error' || m.type() === 'warning') errors.push(m.text()); });
  await p.addInitScript(fakeGame);
  await p.goto(`http://127.0.0.1:${srv.address().port}/index.html`);
  await p.waitForTimeout(500);
  const T = fn => p.evaluate(fn), key = async (...k) => { for (const x of k) { await p.keyboard.press(x); await p.waitForTimeout(25); } };
  const shot = async name => { await p.evaluate(() => { document.body.style.background = 'linear-gradient(160deg,#2b3f63,#6d4a55 55%,#23302c)'; }); await p.waitForTimeout(60); await p.screenshot({ path: path.join(OUT, name + '.png'), clip: { x: 0, y: 0, width: 1240, height: 1080 } }); };
  const title = () => T(() => { const h = document.querySelector('.strip h1, .banner h1'); return h && h.textContent; });
  const labels = () => T(() => window.__test.state().view.map(r => r.t || r.head || r.note || ''));
  const go = async (...names) => { for (const name of names) { const i = await T(new Function(`return window.__test.state().view.findIndex(r => (r.t || '') === ${JSON.stringify(name)})`)); if (i < 0) throw new Error('no row ' + name + ' in ' + (await labels()).slice(0, 40)); const at = await T(() => window.__test.state().stack.at(-1).at); for (let k = at; k !== i;) { await p.keyboard.press(k < i ? 'ArrowDown' : 'ArrowUp'); k = await T(() => window.__test.state().stack.at(-1).at); } await key('Enter'); } };
  const home = async tile => { while (await T(() => window.__test.state().stack.length) > 1) await key('Escape'); const i = ['looks', 'swap', 'clothes', 'hair', 'body', 'emotes', 'weather', 'fix', 'settings'].indexOf(tile); await T(new Function(`window.__test.state().stack[0].at = ${i}`)); await key('Enter'); await p.waitForTimeout(80); };

  check(await T(() => getComputedStyle(document.getElementById('menu')).display === 'none'), 'nothing shows before the menu is opened');
  await T(() => window.__open());
  await p.waitForTimeout(150);
  check(await title() === 'SolaceVI', 'the menu opens on Home');
  await shot('home');
  // Keys that are still down. The page gets the keyboard in the middle of the press that opens it.
  const press = (k, o = {}) => p.evaluate(([k, o]) => { window.dispatchEvent(new KeyboardEvent(o.up ? 'keyup' : 'keydown', { key: k, repeat: !!o.repeat, bubbles: true, cancelable: true })); }, [k, o]);
  const isShown = () => T(() => getComputedStyle(document.getElementById('menu')).display !== 'none');
  const reopen = async () => { await T(() => window.__say('close')); await p.waitForTimeout(40); await T(() => window.__open()); await p.waitForTimeout(40); };
  await reopen();
  await press('F4');
  await p.waitForTimeout(60);
  check(await isShown(), "the press that opened it arrives late: it stays open");
  for (let i = 0; i < 45; ++i) { await press('F4', { repeat: true }); await p.waitForTimeout(33); }
  check(await isShown(), 'the open key held down for a second and a half: it stays open');
  await press('F4', { up: true });
  await p.waitForTimeout(40);
  check(await isShown(), 'let go: still open');
  await press('F4');
  await p.waitForTimeout(60);
  check(!(await isShown()), 'pressed again: it closes');
  await reopen();
  for (let i = 0; i < 20; ++i) { await p.waitForTimeout(i ? 33 : 500); await press('F4'); }
  check(await isShown(), 'the same where repeats look like new presses');
  await press('F4', { up: true });
  await press('F4');
  await p.waitForTimeout(60);
  check(!(await isShown()), 'and the next press closes it');
  await T(() => window.__open());
  await p.waitForTimeout(800);
  await press('F4');
  await p.waitForTimeout(60);
  check(!(await isShown()), 'a quick tap the page never saw: the next press closes it');
  await T(() => window.__open());
  await p.waitForTimeout(40);
  for (let i = 0; i < 5; ++i) await press('Enter', { repeat: true });
  check(await title() === 'SolaceVI', 'Enter still down from the chat picks nothing');
  await home('clothes');
  const deep = await T(() => window.__test.state().stack.length);
  await press('Escape');
  for (let i = 0; i < 5; ++i) await press('Escape', { repeat: true });
  await p.waitForTimeout(40);
  check(deep === 2 && await isShown() && await title() === 'SolaceVI', 'Escape held down goes back one page, not all the way out');
  await home('clothes');
  check(await title() === 'Clothes', 'Clothes opens');
  await shot('clothes');
  await go('T-Shirts, Tanks & Crop Tops');
  const names = await labels();
  check(names.length > 100, 'tops: ' + names.length + ' rows');
  await shot('tops');
  const before = await T(() => window.__game.worn.length);
  await key('Enter');
  await p.waitForTimeout(80);
  check(await T(() => window.__game.worn.length) === before + 1, 'a top goes on');
  await key('ArrowDown', 'Enter');
  await p.waitForTimeout(80);
  check(await T(() => window.__game.worn.length) === before + 1, 'the next top takes its place');
  await key('ArrowRight');
  await p.waitForTimeout(600);
  await shot('tops-on');
  await key('e');
  await p.waitForTimeout(60);
  await shot('tops-others');
  await key('Escape', 'Escape');
  await home('clothes');
  await key('ArrowUp');
  await p.keyboard.type('fur jacket');
  await p.waitForTimeout(150);
  check((await labels()).length > 3, 'search finds: ' + (await labels()).slice(1, 4).join(' | '));
  await shot('search');
  await key('Escape');
  await home('clothes');
  await go('Dresses, Rompers & Jumpsuits');
  await key('Enter');
  await p.waitForTimeout(80);
  check(await T(() => { const w = window.__game.worn, L = window.__test.L; return w.filter(x => (L.find(x.item, x.style) || {}).cat === L.catNo('T-Shirts & Tops')).length === 0; }), 'a dress takes the top off');
  await home('fix');
  await go('What Others See');
  await p.waitForTimeout(120);
  { const l = await labels(); check(l.some(x => /everything you have on: 24 of 24/.test(x)) && l.some(x => /^They don't see: /.test(x)) && l.some(x => /too far away/.test(x)), 'What Others See names what each of them misses'); }
  await shot('seen');
  await home('fix');
  await go('Undo Last Change');
  await p.waitForTimeout(120);
  check(await T(() => { const w = window.__game.worn, L = window.__test.L; return w.some(x => (L.find(x.item, x.style) || {}).cat === L.catNo('T-Shirts & Tops')); }), 'undo puts the top back');
  await shot('fix');
  await go('Hair Color Test');
  await go('Send My Hair Color Again');
  await p.waitForTimeout(80);
  check(!(await T(() => window.__game.calls.some(c => c[0] === 'hair'))), 'Hair Color Test: no hair color on, nothing is sent');
  await go('Put a Test Color On');
  await p.waitForTimeout(120);
  check(await T(() => { const c = window.__game.calls.filter(c => c[0] === 'piece').pop()[1], L = window.__test.L; return c.rebuild === false && L.find(c.item, c.style).cat === L.catNo('Hair Color') && window.__game.worn.filter(L.isColour).length === 1; }), 'the test color goes on without a rebuild');
  check(await T(() => { const c = window.__game.calls.filter(c => c[0] === 'colours').pop()[1], L = window.__test.L, w = window.__game.worn; return c.colours.length === 1 && c.colours[0] === w.find(L.isColour).item && c.small.length > 0 && (c.small.length === 1 || c.small[0] !== c.colours[0]) && c.small.every(x => w.some(p => p.item === x)); }), 'the script is told which piece is the color, and which small ones may be off for a moment');
  await go('Send My Hair Color Again');
  await p.waitForTimeout(120);
  { const l = await labels(); check(l.some(x => /Done\. Give it 10 seconds/.test(x) && /Sam was left out: try again/.test(x)), 'both ways for friends: says who was left out'); }
  check(await T(() => { const c = window.__game.calls.filter(c => c[0] === 'hair').pop()[1]; return c.way === 3 && !c.me; }), 'one press for both ways');
  await shot('hairtest');
  await go('Both Ways on Me');
  await p.waitForTimeout(120);
  check(await T(() => { const c = window.__game.calls.filter(c => c[0] === 'hair').pop()[1]; return c.way === 3 && c.me; }) && (await labels()).some(x => /Both are done/.test(x)), 'and on your own');
  await go('Way 2 on Me');
  await p.waitForTimeout(120);
  check((await labels()).some(x => /Way 2 is done/.test(x)), 'and both work on your own');
  await go('Put My Look Back');
  await p.waitForTimeout(150);
  check(await T(() => window.__game.worn.filter(window.__test.L.isColour).length === 0), 'Put My Look Back takes the test color off');
  check(await T(() => window.__game.calls.filter(c => c[0] === 'colours').pop()[1].colours.length === 0), 'and the script is told there is no color any more');
  await home('fix');
  await go('Hair Color Test');
  await T(() => { window.__game.off = true; });
  await go('Put a Test Color On');
  await p.waitForTimeout(80);
  await go('Put a Test Color On');
  await p.waitForTimeout(80);
  check(await T(() => { const t = [...document.querySelectorAll('.toast')].map(x => x.textContent).filter(x => /switched clothes off/.test(x)); return t.length === 1; }), 'clothes off in VI:MP: said once, not in a pile');
  await T(() => { window.__game.off = false; });
  await home('fix');
  await go("Clothes Won't Change");
  await shot('noclothes');
  await go('Copy the Line');
  await p.waitForTimeout(80);
  check(await T(() => navigator.clipboard.readText()) === 'cmd /c setx LARP_TTAS_SPINFIX 0', 'the line to paste is copied');
  await home('fix');
  await go("What Doesn't Work Here");
  await shot('limits');
  await home('hair');
  await shot('hair');
  await home('body');
  await key('ArrowRight', 'ArrowRight', 'ArrowDown', 'ArrowRight', 'ArrowDown', 'ArrowRight', 'ArrowRight');
  await p.waitForTimeout(200);
  const bd = await T(() => window.__game.body);
  check(bd && bd.shape.chest_fat === .1 && bd.shape.biceps === .05 && Math.abs(bd.size - 1.02) < 1e-9, 'body sliders and height reach the game: ' + JSON.stringify(bd).slice(0, 90));
  await shot('body');
  await go('Chest');
  await p.waitForTimeout(80);
  await shot('body-chest');
  await home('looks');
  await go('Save My Outfit');
  await p.waitForTimeout(150);
  await shot('looks');
  check(await T(() => Object.keys(window.__game.looks).length) === 1, 'an outfit is saved on the server');
  await key('e');
  await go('Save My Character');
  await p.waitForTimeout(150);
  await shot('looks-characters');
  const kept = await T(() => Object.values(window.__game.looks).map(j => JSON.parse(j)));
  check(kept.length === 2 && kept[1].type === 'both' && kept[1].shape.ped.look_of === '0x6b13b6b43f959856' && kept[1].shape.ped.sliders.body.chest_fat === 10 && kept[1].shape.ped.sliders.size === 102, 'a character is saved with who, body and height');
  await home('swap');
  await shot('swap');
  await go('Story Characters');
  await key('ArrowDown', 'Enter');
  await p.waitForTimeout(100);
  await shot('people');
  check(await T(() => window.__game.model !== '6B13B6B43F959856' && window.__test.state().body.size === 100), 'you become somebody else, with their own body');
  await home('looks');
  await go('Lucia Look 1');
  await p.waitForTimeout(150);
  const st = await T(() => ({ m: window.__game.model, w: window.__game.worn, b: window.__game.body }));
  check(st.m === '6B13B6B43F959856' && st.b && st.b.shape.chest_fat === .1 && kept[1].outfit.split(',').filter(t => t[0] === '=').length === st.w.length, 'the saved character comes back whole: ' + st.w.length + ' pieces');
  await key('ArrowRight');
  await p.waitForTimeout(60);
  await shot('look');
  await go('Copy Its Code');
  await p.waitForTimeout(150);
  await shot('code');
  const code = await T(() => document.querySelector('#ask textarea').value);
  check(/^BOTH1-/.test(code), 'its code: ' + code.slice(0, 24) + '... ' + code.length + ' letters');
  fs.writeFileSync(path.join(OUT, 'character.code'), code);
  await key('Enter');
  await home('looks');
  await go('Copy All My Looks');
  await p.waitForTimeout(150);
  const all = await T(() => document.querySelector('#ask textarea').value);
  check(/^ALL1-/.test(all), 'all of them in one code, ' + all.length + ' letters');
  fs.writeFileSync(path.join(OUT, 'all.code'), all);
  await key('Enter');
  await T(new Function(`return window.__test.importCode(${JSON.stringify(all)})`));
  check(await T(() => window.__test.state().looks.length) === 2, 'the same code again adds nothing twice');
  if (process.env.CODES) for (const c of fs.readFileSync(process.env.CODES, 'utf8').split('\n').filter(Boolean)) await T(new Function(`return window.__test.importCode(${JSON.stringify(c)})`));
  await p.waitForTimeout(200);
  await shot('looks-many');
  await home('emotes');
  await shot('emotes');
  await go('Dance');
  await key('ArrowDown', 'Enter', 'ArrowRight');
  await p.waitForTimeout(80);
  await shot('emotes-dance');
  await home('weather');
  await shot('weather');
  await home('settings');
  await shot('settings');
  await home('clothes');
  await go("Someone Else's Outfit");
  await p.waitForTimeout(120);
  await shot('near');
  check(!(await labels()).includes('Someone'), "a person who isn't a grown man or woman of the list isn't offered");
  await go('Hanna', 'Become Them');
  await p.waitForTimeout(150);
  check(await T(() => window.__game.body && window.__game.body.shape.hip_width === .3 && window.__game.body.size === 1.03), "another player's look goes on with their body");
  await T(() => { window.__game.refuse.add(window.__test.state().game.worn[0].item); });
  await home('looks');
  await key('ArrowDown', 'ArrowDown');
  // the controller
  await T(() => window.__say('pad', { key: 'down' }));
  await p.waitForTimeout(80);
  check(await T(() => document.querySelector('.keys kbd').textContent) === 'A', 'a controller shows its own buttons');
  await shot('pad');
  await T(() => window.__say('newBody', { state: { model: '6B13B6B43F959856', worn: [], male: false, alive: true, foot: true } }));
  await p.waitForTimeout(200);
  check(await T(() => window.__game.calls.slice(-6).some(c => c[0] === 'dress')), 'your look goes back on a new body');
  await T(() => window.__say('close'));
  await p.waitForTimeout(80);
  check(await T(() => getComputedStyle(document.getElementById('menu')).display === 'none'), 'it closes');
  for (const [w, h] of [[1280, 720], [2560, 1440], [3440, 1440]]) { await p.setViewportSize({ width: w, height: h }); await T(() => window.__open()); await p.waitForTimeout(120); const r = await T(() => { const m = document.getElementById('menu').getBoundingClientRect(); return [m.left, m.top, m.right, m.bottom]; }); check(r[2] < w / 1.5 && r[3] <= h, `fits ${w} x ${h}`); }
  check(!errors.length, 'no errors on the page' + (errors.length ? ': ' + errors.slice(0, 4).join(' | ') : ''));
  await b.close();
  srv.close();
  console.log(`${n - bad} of ${n} passed`);
  process.exit(bad ? 1 : 0);
})().catch(e => { console.error(e); process.exit(1); });
