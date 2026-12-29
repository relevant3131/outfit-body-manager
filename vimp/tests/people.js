// Who a story mode save turns you into: the person, their face and their own build, from every version's kind of save.
//   node vimp/tests/people.js [<folder of saves the story menu's own tests wrote>...]
const fs = require('fs'), path = require('path');
const w = {};
for (const f of ['pieces', 'people', 'tables']) new Function('window', fs.readFileSync(path.join(__dirname, '../solacevi/web/data', f + '.js'), 'utf8'))(w);
const L = require('../solacevi/web/looks.js').make(w.PIECES, w.PEOPLE, w.TABLES), C = require('../solacevi/web/codes.js');
let bad = 0, n = 0;
const check = (ok, what, more) => { ++n; if (!ok) ++bad; console.log((ok ? '  ok    ' : '  FAIL  ') + what + (ok || more === undefined ? '' : ' ' + JSON.stringify(more))); };
const ANNA = '71458D0B04B43BE6', HEAD = '131E5330:378AD10C:44E21C90131E5330:FF0F0401:0', TORSO = 'F31883A7:34596CE1:44E21C90F31883A7:FF0F0401:0';
// Real numbers: what the story menu read off a woman in the game (a code shared in the Discord), and somebody softer.
const FIT = 'size=0.971;083E8443=0.5;0978BF99=0;2267FEEB=0.5;33C4E1EA=0.5;37657A6B=0.5;377B0101=0;48F90678=0;6C83D62B=0;79FFFFFF=0;9E37DC2E=0.5;F8CA1901=0.5;FBC18785=0;47164EB7=0;EFC858C0=0;74A5940E=0';
const SOFT = 'size=1.058;083E8443=0;0978BF99=0.4;596B89F1=0;377B0101=0.3;48F90678=0;525A6395=0.4;7636CA63=0;FBC18785=0.5;47164EB7=0;EFC858C0=0.2;74A5940E=0;6C83D62B=0';
const LUCIA = { c: { '377B0101': .1, '083E8443': .1, FBC18785: .1 } }, leads = { lucia: LUCIA };
const byId = Object.fromEntries(w.TABLES.sliders.map(s => [s[0], s]));
const hx = v => v.toString(16).toUpperCase().padStart(8, '0');
// what the ped has in the end, control by control: its build and the sliders on it (as client/main.lua puts it on)
const body = p => { const out = { ...(p.base ? p.base.c : {}) }; for (const [k, v] of Object.entries(L.controls(p.sliders))) { const s = byId[k], id = v < 0 && s[5] ? hx(s[5]) : hx(s[4]); out[id] = Math.round(((out[id] || 0) + Math.abs(v) * (v < 0 && !s[5] ? -1 : 1)) * 1000) / 1000; } return out; };
const same = (a, text, by) => { const b = L.bodyFrom(text).c; return Object.keys({ ...a, ...b }).every(k => Math.abs((a[k] || 0) - (b[k] || 0)) <= (by || .0011)); };
const sl = (o, more) => ({ body: o, face: {}, fit: {}, bounce: {}, size: 100, ...more });
const ped = more => ({ mp: true, who: 'lucia', look_of: '0x' + ANNA.toLowerCase(), look: 12, look_known: true, look_name: 'Anna', parts: [HEAD, TORSO], style: [], whole: true, ...more });
const part = more => ({ model: '0x' + ANNA.toLowerCase(), id: '', name: 'Anna', pieces: HEAD + ':1;' + TORSO + ':1', ...more });
const both = (shape, outfit) => ({ type: 'both', name: 'Anna', who: 'lucia', outfit: outfit || '=12510F45:7B420F92:44E21C9012510F45:FF0F0401:0', shape: { who: 'lucia', body: {}, size: 100, style: [], ...shape } });
const matchOf = (text, lead) => { const b = L.bodyFrom(text).c, o = {}; for (const s of w.TABLES.sliders) if (s[0] !== 'hip_height' && hx(s[4]) in b) { const at = (c, i) => i ? c[hx(i)] || 0 : 0, v = Math.round((at(b, s[4]) - at(lead.c, s[4]) - (s[5] && hx(s[5]) in b ? at(b, s[5]) - at(lead.c, s[5]) : 0)) * 85); if (Math.abs(v) >= 2) o[s[0]] = v; } return o; };

let p = L.readPerson(both({ face_of: 'x', body_of: 'x', face_part: part(), body_part: part({ shape: FIT }), own_body: 'size=100', size_worn: true, body: matchOf(FIT, LUCIA), ped: ped({ look: 3, sliders: sl({}, { over: 'ped' }) }) }), leads);
check(p.model === ANNA && same(body(p), FIT) && p.base.size === .971 && p.size === 100 && !p.noFace && !p.noBody, 'a ped saved in story mode (2.0.0 beta 5.1 and later): that person with that very build', p);
p = L.readPerson(both({ face_of: 'x', body_of: 'x', body_part: part({ shape: SOFT }), ped: ped({ look: 3, sliders: sl({ hip_fat: 20, breast_size: -10 }, { over: 'ped', size: 103 }) }) }), leads);
check(body(p)['0978BF99'] === .6 && body(p)['48F90678'] === .1 && body(p)['377B0101'] === .3 && p.size === 103, 'and their sliders on top of it, once', body(p));
const twice = matchOf(FIT, LUCIA);
p = L.readPerson(both({ face_of: 'x', body_of: 'x', body_part: part({ shape: FIT }), ped: ped({ look: 3, sliders: sl(twice) }) }), leads);
check(Object.values(body(p)).every(v => v <= .52), 'a ped from beta 5, whose sliders held the whole body already: not twice as big', body(p));
p = L.readPerson(both({ face_of: 'x', body_of: 'x', ped: ped({ look: 3, sliders: sl(twice) }) }), leads);
check(Object.values(body(p)).every(v => v <= .52) && body(p)['083E8443'] >= .4, 'the same with no numbers in it: made from the sliders alone', body(p));
p = L.readPerson(both({ face_of: 'x', body_of: 'x', ped: ped({ look: 3, sliders: sl({}, { over: 'ped' }) }) }), leads);
check(p.model === ANNA && p.noBody && !p.noFace, 'a save without the numbers: said so');
p = L.readPerson(both({ face_of: 'x', body_of: 'x', ped: ped({ sliders: sl({ hip_width: 5 }, { over: 'ped' }) }) }), leads);
check(!p.noBody && body(p).B65F7951 === .6 && body(p).FBC18785 === .5 && body(p)['6C83D62B'] === .25 && body(p)['37657A6B'] === 0, 'unless it is a look whose build was read in the game', body(p));
for (const [who, l] of [['known', leads], ['not known', undefined]]) {
  p = L.readPerson(both({ face_of: 'x', body_of: 'x', face_part: part(), body_part: part({ shape: FIT }), own_body: 'size=100', size_worn: true, size: 103.1, body: matchOf(FIT, LUCIA) }), l);
  check(p.model === ANNA && same(body(p), FIT, .09) && p.size === 100, `Lucia made into somebody (1.3.9 to 2.0.0), Lucia's own body ${who}: that person, not twice`, body(p));
}
p = L.readPerson(both({ face_of: 'x', body_of: 'x', face_part: part(), body_part: part({ shape: FIT }), own_body: 'size=100', size_worn: true, size: 103.1, body: { ...matchOf(FIT, LUCIA), hip_fat: 30 } }), leads);
check(Math.abs(body(p)['0978BF99'] - .3) < .01, 'and what was changed on them by hand comes too', body(p));
p = L.readPerson(both({ face_of: 'x', body_of: 'x', face_part: part(), body_part: part({ shape: SOFT }), size: 97, body: { hip_fat: 80, biceps: 50 } }), leads);
check(same(body(p), SOFT) && p.size === 100, 'from 1.3.8 or older, where the sliders are the ones from before the swap: only that person', body(p));
p = L.readPerson(both({ face_of: 'x', body_of: '', face_part: part(), body: { hip_fat: 25 }, size: 100 }), leads);
check(p.model === '6B13B6B43F959856' && !p.base && p.sliders.hip_fat === 25, "somebody's face on Lucia: Lucia's own body and sliders, as before");
p = L.readPerson(both({ face_of: 'x', body_of: 'y', face_part: part({ pieces: '', bylook: true }), body_part: { ...part({ shape: SOFT, matched: true, pieces: '' }), model: '0x26c09d3dbe732a9c' }, own_body: 'size=100', body: matchOf(SOFT, LUCIA) }), leads);
check(p.model === ANNA && same(body(p), SOFT, .09) && p.noFace, "one's face and another's body: the face's person with the body as it was, and no face in the save is said", body(p));
p = L.readPerson({ type: 'both', name: 'L', who: 'lucia', outfit: 'wear:' + ANNA + ':12,=12510F45:7B420F92:44E21C9012510F45:FF0F0401:0', shape: { who: 'lucia', face_of: '', body_of: '', body: { hip_width: 10 }, size: 100 } }, leads);
check(p.model === '6B13B6B43F959856' && p.sliders.hip_width === 10, "Lucia's own save that once wore somebody's look: Lucia");
p = L.readPerson({ type: 'both', name: 'L', who: 'lucia', outfit: 'wear:' + ANNA + ':12,=' + HEAD + ',=12510F45:7B420F92:44E21C9012510F45:FF0F0401:0', shape: { who: 'lucia', body: {}, size: 100 } }, leads);
check(p.model === ANNA && !p.noFace && p.noBody, 'from before 1.1.1, only the look says who: them, with the face from the clothes list');
p = L.readPerson(both({ body: { hip_width: 10 }, size: 104 }), leads);
check(p.model === '6B13B6B43F959856' && !p.base && p.sliders.hip_width === 10 && p.size === 104 && !p.noBody && !p.noFace, "Lucia's own: as before");
const st = { model: ANNA, worn: [{ item: 0x131E5330, style: 0, cat: 0x378AD10C }], sex: 2, sliders: { hip_fat: 10 }, size: 102, refs: '', base: L.bodyFrom(SOFT) };
p = L.readPerson(L.savePerson('Mine', st, 1));
check(same(p.base.c, SOFT) && p.base.size === 1.058 && p.sliders.hip_fat === 10 && p.size === 102, 'a character saved on the server keeps its build');
p = L.planPerson(both({ face_of: 'x', body_of: 'x', body_part: part({ shape: FIT }), ped: ped({ parts: [], sliders: sl({}, { over: 'ped' }) }) }, '=131E5330:378AD10C,=12510F45:7B420F92:44E21C9012510F45:FF0F0401:0'), [{ item: 0xCCCC0001, style: 0, cat: 0x378AD10C }, { item: 0xCCCC0002, style: 0, cat: 0x3817131D }, { item: 0xCCCC0005, style: 0, cat: 0x7B420F92 }], leads);
check(p.list.some(x => x.item === 0x131E5330) && !p.list.some(x => x.item === 0xCCCC0001) && p.list.some(x => x.item === 0x12510F45) && !p.list.some(x => x.item === 0xCCCC0005), 'a face only the clothes list has goes on in place of the one the game picked', p.list);
for (const t of ['', 'x', 'size=9;zz=1', 'size=1;0978BF99=NaN', null, 5]) if (L.bodyFrom(t)) check(false, 'nonsense is no body: ' + t);

p = L.readPerson(both({ face_of: 'x', body_of: 'x', face_part: part({ pieces: '', bylook: true, look: 12 }), body_part: part({ pieces: '', bylook: true, shape: FIT }), own_body: 'size=100', look_pieces: [HEAD, TORSO] }), leads);
check(p.model === ANNA && !p.noFace && p.parts.length === 2 && same(body(p), FIT), 'a save with a look and the face it was (the next beta): that face', p);

// Saves the story menu itself wrote, as it says who they are
for (const dir of process.argv.slice(2)) {
  let k = 0, peds = 0, faces = 0, full = 0, big = 0, no = 0;
  const odd = [];
  for (const f of fs.readdirSync(dir)) {
    let l;
    try { l = C.cleanLook(JSON.parse(fs.readFileSync(path.join(dir, f), 'utf8'))); } catch (e) { continue; }
    if (l.type === 'outfit') continue;
    ++k;
    for (const ld of [undefined, leads]) {
      const q = L.readPerson(l, ld), t = L.bodyFrom(((l.shape || {}).body_part || {}).shape);
      if (!ld) { if (q.model !== L.LUCIA && q.model !== L.JASON) ++peds; if (q.base) ++full; if (!q.noFace && q.model !== L.LUCIA && q.model !== L.JASON) ++faces; if (q.noBody) ++no; }
      if (Object.values(body(q)).some(v => v > 1.51 || v < -1.01)) ++big, odd.push(f);
      if (q.model !== L.LUCIA && q.model !== L.JASON && t && !q.base) odd.push('no build: ' + f);
    }
  }
  check(k > 0 && !odd.length, `${dir}: ${k} characters the story menu's own tests saved, ${peds} of them somebody else, ${faces} with their face, ${full} with a build, ${no} without`, odd.slice(0, 8));
}
console.log(`${n - bad} of ${n} passed`);
process.exit(bad ? 1 : 0);
