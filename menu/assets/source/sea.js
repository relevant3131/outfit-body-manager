// A purple evening by the sea, drawn from scratch: a pale one and a deep one. node sea.js
const { createCanvas } = require('/opt/node-tools/node_modules/@napi-rs/canvas'); const fs = require('fs');
const W = 1120, H = 560, HZ = 372;
function draw(P) {
  let seed = 11; const rnd = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
  const S = 2, c = createCanvas(W * S, H * S), g = c.getContext('2d'); g.scale(S, S);
  const vg = (a, b, cs) => { const l = g.createLinearGradient(0, a, 0, b); cs.forEach(([p, k]) => l.addColorStop(p, k)); return l; };
  g.fillStyle = vg(0, HZ, P.sky); g.fillRect(0, 0, W, HZ + 2);
  const sx = 742, sy = HZ - 34, r = 74;
  const gl = g.createRadialGradient(sx, sy, 10, sx, sy, 460); P.glow.forEach(([p, k]) => gl.addColorStop(p, k)); g.fillStyle = gl; g.fillRect(0, 0, W, HZ + 2);
  if (P.stars) for (let i = 0; i < 80; i++) { g.fillStyle = `rgba(255,244,255,${.25 + rnd() * .6})`; const q = .6 + rnd() * 1.1; g.beginPath(); g.arc(rnd() * W, rnd() * 190, q, 0, 7); g.fill(); }
  // thin long clouds
  P.clouds.forEach(([x, y, w, h, k]) => { g.fillStyle = k; for (let j = 0; j < 3; j++) { g.beginPath(); g.ellipse(x + j * w * .22, y + j * h * .8, w * (.5 - j * .1), h, 0, 0, 7); g.fill(); } });
  // the sun, cut by a few bars of haze near the water
  g.save(); g.beginPath(); g.rect(0, 0, W, HZ); g.clip(); g.fillStyle = vg(sy - r, sy + r * .5, P.sun); g.beginPath(); g.arc(sx, sy, r, 0, 7); g.fill(); g.beginPath(); g.arc(sx, sy, r + .5, 0, 7); g.clip(); g.fillStyle = P.haze; [[HZ - 10, 4], [HZ - 25, 3], [HZ - 39, 2]].forEach(([y, h]) => g.fillRect(sx - 90, y, 180, h)); g.restore();
  // far shore: low hills and a small invented skyline
  g.fillStyle = P.far; g.beginPath(); g.moveTo(0, HZ); for (let x = 0; x <= 430; x += 6) g.lineTo(x, HZ - 26 * Math.sin(Math.PI * Math.min(1, x / 430) * .5 + 1.57) - 7 * Math.sin(x * .03) - 4); g.lineTo(470, HZ); g.fill();
  g.fillStyle = P.city; [[40, 18, 44], [64, 24, 62], [94, 16, 38], [116, 26, 80], [148, 18, 54], [172, 30, 34], [208, 16, 58], [230, 22, 28], [262, 14, 40], [284, 26, 20]].forEach(([x, w, h], i) => { g.fillRect(x, HZ - h, w, h); g.save(); g.fillStyle = P.lit; for (let a = 0; a < h / 9 - 1; a++) for (let b = 0; b < w / 7 - 1; b++) if (rnd() > .55) g.fillRect(x + 3 + b * 7, HZ - h + 5 + a * 9, 2.4, 3); g.restore(); });
  // sea
  g.fillStyle = vg(HZ, H, P.sea); g.fillRect(0, HZ, W, H - HZ);
  for (let i = 0; i < 74; i++) { const t = rnd(), y = HZ + 3 + t * t * 118, w = (10 + rnd() * 60) * (.5 + t), off = (rnd() - .5) * (60 + t * 170); g.fillStyle = P.shine; g.globalAlpha = .28 + rnd() * .6; g.fillRect(sx + off - w / 2, y, w, 1.6 + t * 2.6); }
  for (let i = 0; i < 70; i++) { const t = rnd(), y = HZ + 4 + t * 120; g.fillStyle = P.wave; g.globalAlpha = .12 + rnd() * .3; g.fillRect(rnd() * W, y, 20 + rnd() * 90 * (.4 + t), 1.4 + t); } g.globalAlpha = 1;
  // the beach, a soft curve
  g.fillStyle = P.foam; g.beginPath(); g.moveTo(0, 506); g.bezierCurveTo(300, 478, 620, 520, W, 456); g.lineTo(W, H); g.lineTo(0, H); g.fill(); g.fillStyle = vg(470, H, P.sand); g.beginPath(); g.moveTo(0, 513); g.bezierCurveTo(300, 486, 620, 529, W, 465); g.lineTo(W, H); g.lineTo(0, H); g.fill();
  // palms
  const palm = (x, y, h, lean, k, kk, sc) => { const tx = x + lean, ty = y - h; g.strokeStyle = k; g.lineCap = 'round'; for (let i = 0; i < 40; i++) { const t = i / 40, u = (i + 1) / 40; g.lineWidth = (13 - 6.5 * t) * sc; g.beginPath(); g.moveTo(x + lean * t * t, y - h * t); g.lineTo(x + lean * u * u, y - h * u); g.stroke(); }
    const n = 9; for (let i = 0; i < n; i++) { const a = -Math.PI * (-.1 + i / (n - 1) * 1.2), L = (112 + rnd() * 26) * sc, ex = tx + Math.cos(a) * L, ey = ty + Math.sin(a) * L * .62 + L * .34, mx = tx + Math.cos(a) * L * .55, my = ty + Math.sin(a) * L * .85 - L * .06; g.strokeStyle = i % 3 ? k : kk; g.lineWidth = 2.4 * sc; const pt = t => [(1 - t) ** 2 * tx + 2 * t * (1 - t) * mx + t * t * ex, (1 - t) ** 2 * ty + 2 * t * (1 - t) * my + t * t * ey];
      g.beginPath(); g.moveTo(tx, ty); g.quadraticCurveTo(mx, my, ex, ey); g.stroke(); for (let j = 1; j < 20; j++) { const [px, py] = pt(j / 20), [qx, qy] = pt(Math.min(1, (j + 1) / 20)), d = Math.atan2(qy - py, qx - px), l = 24 * sc * Math.sin(Math.PI * Math.min(.96, j / 20 * .82 + .16)); g.lineWidth = 2.9 * sc; for (const s of [-1, 1]) { const b = d + s * .95; g.beginPath(); g.moveTo(px, py); g.lineTo(px + Math.cos(b) * l, py + Math.sin(b) * l + l * .32); g.stroke(); } } }
    g.fillStyle = k; for (const [a, b] of [[-5, 6], [5, 7], [0, 11]]) { g.beginPath(); g.arc(tx + a * sc, ty + b * sc, 5 * sc, 0, 7); g.fill(); } };
  palm(880, 508, 150, -30, P.palm2, P.palm2, .72); palm(1090, 520, 408, -40, P.palm, P.palmL, 1.16); palm(962, 530, 232, 14, P.palm, P.palmL, .9);
  g.fillStyle = P.palm; for (let i = 0; i < 60; i++) { const x = 870 + i * 4.4, h = 12 + rnd() * 30; g.beginPath(); g.moveTo(x, 545); g.quadraticCurveTo(x + (rnd() - .5) * 20, 530 - h * .6, x + (rnd() - .5) * 34, 526 - h); g.lineTo(x + 5, 545); g.fill(); }
  g.beginPath(); g.moveTo(820, H); g.quadraticCurveTo(950, 500, W, 512); g.lineTo(W, H); g.fill();
  const o = createCanvas(W, H), q = o.getContext('2d'); q.imageSmoothingEnabled = true; q.imageSmoothingQuality = 'high'; q.drawImage(c, 0, 0, W, H); return o;
}
const deep = draw({ sky: [[0, '#150a35'], [.4, '#36196f'], [.72, '#7434ad'], [.9, '#bb52bd'], [1, '#ec7fb9']], glow: [[0, 'rgba(255,190,200,.75)'], [.25, 'rgba(240,120,200,.4)'], [1, 'rgba(150,70,220,0)']], stars: true, clouds: [[250, 236, 420, 6, 'rgba(178,92,206,.45)'], [560, 270, 460, 7, 'rgba(236,132,205,.4)'], [900, 208, 380, 6, 'rgba(160,84,204,.4)'], [120, 296, 300, 5, 'rgba(228,122,200,.32)']], sun: [[0, '#ffe3c2'], [.55, '#ffb3b0'], [1, '#ff7fae']], haze: 'rgba(214,92,184,.85)', far: '#4a2388', city: '#371a70', lit: '#ffc5dd', sea: [[0, '#a249b6'], [.25, '#5b2c98'], [1, '#231051']], shine: '#ffc0d4', wave: '#c98cf0', foam: 'rgba(240,190,255,.55)', sand: [[0, '#4d2787'], [1, '#22104a']], palm: '#130830', palmL: '#241050', palm2: '#311663' });
const pale = draw({ sky: [[0, '#dccbfb'], [.45, '#e6d3fb'], [.8, '#f4d3f1'], [1, '#ffdbe4']], glow: [[0, 'rgba(255,250,240,.95)'], [.3, 'rgba(255,224,238,.6)'], [1, 'rgba(240,220,255,0)']], clouds: [[250, 236, 420, 6, 'rgba(255,255,255,.6)'], [560, 270, 460, 7, 'rgba(255,255,255,.55)'], [900, 208, 380, 6, 'rgba(255,255,255,.5)'], [120, 296, 300, 5, 'rgba(255,255,255,.45)']], sun: [[0, '#fffdf6'], [.6, '#fff0dd'], [1, '#ffd3dc']], haze: 'rgba(250,206,230,.9)', far: '#c3a6ee', city: '#ae8be4', lit: '#fbeeff', sea: [[0, '#d9b1ee'], [.3, '#b48cea'], [1, '#9068dc']], shine: '#fff2ee', wave: '#f0e2ff', foam: 'rgba(255,255,255,.9)', sand: [[0, '#eadcfb'], [1, '#d3bef5']], palm: '#4f2aa8', palmL: '#6a40c6', palm2: '#8a62d8' });
fs.writeFileSync('out/sea-deep.jpg', deep.toBuffer('image/jpeg', 90)); fs.writeFileSync('out/sea-pale.jpg', pale.toBuffer('image/jpeg', 90));
const s = createCanvas(1120, 1120), t = s.getContext('2d'); t.drawImage(deep, 0, 0); t.drawImage(pale, 0, 560); fs.writeFileSync('out/sea.png', s.toBuffer('image/png'));
