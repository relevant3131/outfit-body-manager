// The page's share codes against the story mode app's own code: made here and read there, made there and read here.
//   node vimp/tests/codes.js <a checkout with app/omcore.py that knows ALL1->
const fs = require('fs'), path = require('path'), { execFileSync } = require('child_process');
const C = require('../solacevi/web/codes.js'), APP = path.resolve(process.argv[2], 'app');
const w = {};
for (const f of ['pieces', 'people', 'tables']) new Function('window', fs.readFileSync(path.join(__dirname, '../solacevi/web/data', f + '.js'), 'utf8'))(w);
const L = require('../solacevi/web/looks.js').make(w.PIECES, w.PEOPLE, w.TABLES);
let bad = 0, n = 0;
const check = (ok, what) => { ++n; if (!ok) ++bad; console.log((ok ? '  ok    ' : '  FAIL  ') + what); };
const py = (code, input) => JSON.parse(execFileSync('python3', ['-c', 'import sys, json\nsys.path.insert(0, sys.argv[1])\nfrom omcore import *\nimport omcore\nd = json.load(sys.stdin)\n' + code, APP], { input: JSON.stringify(input), maxBuffer: 1 << 28 }).toString());
const show = 'def show(i): return {"type": omcore.TYPE_OF[i.kind], "name": i.name, "who": i.who, "outfit": i.outfit, "shape": i.shape}\n';
const plain = l => JSON.stringify(C.sorted({ type: l.type, name: l.name, who: l.who, outfit: l.outfit || '', shape: l.shape || {} }));
(async () => {
  const golden = [...new Set(fs.readFileSync(path.join(APP, 'omcore.py'), 'utf8').match(/(OUTFIT|BODY|BOTH)1-[A-Za-z0-9_-]{60,}/g))];
  const theirs = py(show + 'print(json.dumps([show(decode(c)) for c in d]))', golden), mine = [];
  for (const c of golden) mine.push((await C.decode(c)).looks[0]);
  const loose = l => { const s = { ...(l.shape || {}) }; for (const k of ['body', 'face', 'fit', 'bounce']) if (s[k] && !Object.keys(s[k]).length) delete s[k]; if (s.size === 100) delete s.size; if (s.stand === true) delete s.stand; return plain({ ...l, shape: s }); };
  check(golden.length >= 8 && mine.every((m, i) => loose(m) === loose(theirs[i])), `${golden.length} codes players have shared since 1.0.0 read the same here and in the app`);
  // everything in the lists, as a piece of a save, in both directions
  const rows = Object.values(L.rows).flat().filter(r => r.where < 2), step = 7, looks = [];
  let at = 0;
  for (let k = 0; k < 200; ++k) {
    const sex = 1 + k % 2, worn = [], model = L.people[(k * 37) % L.people.length];
    while (worn.length < 38) { at = (at + step) % rows.length; const r = rows[at]; if (!r.sex || r.sex === sex) worn.push({ item: r.item, style: r.style, cat: 0x1B3E549C }); }
    looks.push(k % 3 ? L.savePerson('Person ' + k, { model: model.key, sex: model.sex, worn: [{ item: 0xAAAA0001 + k, style: 9, cat: 0x378AD10C }, ...worn], sliders: { hip_width: k - 60, biceps: 12.5 }, size: 90 + k % 25, refs: 'v1:abc' }, 1700000000 + k) : L.saveOutfit('Outfit ' + k, worn, sex, 1700000000 + k));
  }
  const codes = [];
  for (const l of looks) codes.push(await C.encode(l));
  const risky = codes.filter(c => /_-|__|_$/.test(c.slice(c.indexOf('-') + 1)));
  check(!risky.length, 'none has what Discord takes for italics or underline');
  const back = py(show + 'out = []\nfor c in d:\n    i = decode(c)\n    out.append([show(i), encode(i)])\nprint(json.dumps(out))', codes);
  check(back.every((b, i) => plain(C.cleanLook(b[0])) === plain({ ...looks[i], shape: looks[i].shape })), '200 looks made here are taken by the app, nothing lost');
  let same = 0;
  for (let i = 0; i < back.length; ++i) { const l = (await C.decode(back[i][1])).looks[0]; if (C.same(l, looks[i])) ++same; }
  check(same === 200, 'and come back from the app the same: ' + same);
  const all = await C.encodeAll(looks), a = py(show + 'items, bad = decode_all(d)\nprint(json.dumps([[show(i) for i in items], bad, encode_all(items)]))', all);
  check(a[0].length === 200 && a[1] === 0 && a[0].every((b, i) => plain(C.cleanLook(b)) === plain(looks[i])), `all 200 in one code (${Math.round(all.length / 1000)} thousand letters) go into the app`);
  const r = await C.decode(a[2]);
  check(r.all && r.bad === 0 && r.looks.every((l, i) => C.same(l, looks[i]) && l.name === looks[i].name && l.created === looks[i].created), 'and the app\'s own code with everything comes back in here');
  // what a story save keeps that VI:MP can't show is still there afterwards
  const odd = C.cleanLook({ type: 'both', name: 'Odd', who: 'lucia', outfit: 'look:3,wear:0123456789ABCDEF:2,picked:12510F45,hairset:000000AA:00000000,12510F45', shape: { body: { hip_width: 3, anatomy_size: 5 }, face: { jaw_w: 22 }, fit: { waist: 2 }, bounce: { breast: 60 }, size: 104, stand: false, who: 'lucia', sizes: 'arm=1.1', something_new: { a: [1, 'b', null] } } });
  const o2 = py(show + 'print(json.dumps(show(decode(d))))', await C.encode(odd));
  check(plain(C.cleanLook(o2)) === plain(odd), 'face, fit, bounce and whatever a newer version adds stay in the save');
  check(L.notShown(odd).length === 6, 'and the menu says which of it does not show: ' + L.notShown(odd).join(', '));
  // the pieces' own keys
  let wrong = 0;
  for (const x of rows) { const p = L.fromFull(L.full({ item: x.item, style: x.style, cat: 1 }, 2)); if (!p || p.item !== x.item || p.style !== x.style) ++wrong; }
  check(!wrong, `${rows.length} pieces keep their colour and style through a save`);
  for (const [code, what] of [['OUTFIT1-abc', 'cut short'], [codes[0].slice(0, -30), 'cut short'], [codes[0].slice(0, 60) + (codes[0][60] === 'A' ? 'B' : 'A') + codes[0].slice(61), 'changed'], ['POSE1-' + codes[0].slice(8), 'a pose'], ['hello', 'no code'], ['ALL2-abc', 'newer']]) {
    let said = '';
    try { await C.decode(code); } catch (e) { said = e instanceof C.CodeError ? e.message : 'CRASH ' + e; }
    check(said && !said.startsWith('CRASH'), `a code that is ${what}: ${said}`);
  }
  console.log(`${n - bad} of ${n} passed`);
  process.exit(bad ? 1 : 0);
})();
