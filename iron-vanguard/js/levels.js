'use strict';
// Tile maps, collision, procedural tile art, parallax backgrounds, props and the stage layouts.
(function (IV) {
  const T = 16, ROWS = 14;
  const P = IV.Painter, Spr = IV.Spr;
  const R = () => IV.Sprites.R;

  // ======================= Level class =======================
  class Level {
    constructor(cols, stage) {
      this.cols = cols;
      this.stage = stage;
      this.width = cols * T;
      this.t = new Uint8Array(cols * ROWS);
      this.spawns = [];
      this.zones = [];
      this.props = [];
      this.locks = [];
      this.amb = [];
    }
    get(c, r) {
      if (r < 0 || r >= ROWS) return 0;
      if (c < 0 || c >= this.cols) return 1;
      return this.t[r * this.cols + c];
    }
    set(c, r, v) {
      if (c < 0 || c >= this.cols || r < 0 || r >= ROWS) return;
      this.t[r * this.cols + c] = v;
    }
    solid(c, r) { const v = this.get(c, r); return v === 1 || v === 3; }
    plat(c, r) { return this.get(c, r) === 2; }
    any(c, r) { return this.get(c, r) !== 0; }
    // body: x = centre, y = feet, w, h, vx, vy
    move(b, drop) {
      b.hitWall = 0;
      if (b.vx) {
        b.x += b.vx;
        const r0 = Math.floor((b.y - b.h + 1) / T), r1 = Math.floor((b.y - 1) / T);
        if (b.vx > 0) {
          const c = Math.floor((b.x + b.w / 2) / T);
          for (let r = r0; r <= r1; r++) if (this.solid(c, r)) { b.x = c * T - b.w / 2 - 0.01; b.hitWall = 1; break; }
        } else {
          const c = Math.floor((b.x - b.w / 2) / T);
          for (let r = r0; r <= r1; r++) if (this.solid(c, r)) { b.x = (c + 1) * T + b.w / 2 + 0.01; b.hitWall = -1; break; }
        }
      }
      const old = b.y;
      b.y += b.vy;
      b.onGround = false;
      b.onPlat = false;
      const c0 = Math.floor((b.x - b.w / 2 + 1) / T), c1 = Math.floor((b.x + b.w / 2 - 1) / T);
      if (b.vy >= 0) {
        const r = Math.floor(b.y / T), surf = r * T;
        for (let c = c0; c <= c1; c++) {
          if (this.solid(c, r) && old <= surf + 6) { b.y = surf; b.vy = 0; b.onGround = true; break; }
          if (this.plat(c, r) && !drop && old <= surf + 0.5) { b.y = surf; b.vy = 0; b.onGround = true; b.onPlat = true; }
        }
        if (b.onPlat) for (let c = c0; c <= c1; c++) if (this.solid(c, r)) b.onPlat = false;
      } else {
        const r = Math.floor((b.y - b.h) / T);
        for (let c = c0; c <= c1; c++) if (this.solid(c, r)) { b.y = (r + 1) * T + b.h; b.vy = 0; break; }
      }
    }
    groundAt(x, y) {
      const c = Math.floor(x / T), r = Math.floor(y / T);
      return this.any(c, r);
    }
    surfaces(x) {
      const c = Math.floor(x / T), out = [];
      for (let r = 0; r < ROWS; r++) if (this.any(c, r) && (r === 0 || !this.any(c, r - 1))) out.push(r * T);
      return out;
    }
    surfaceY(x, fromY) {
      const c = Math.floor(x / T);
      for (let r = Math.max(0, Math.floor((fromY || 0) / T)); r < ROWS; r++) if (this.any(c, r) && (r === 0 || !this.any(c, r - 1))) return r * T;
      return null;
    }
    isPit(c) { return !this.any(c, ROWS - 1); }
  }
  IV.Level = Level;

  // ======================= builder =======================
  class Builder {
    constructor(cols, stage) { this.L = new Level(cols, stage); }
    ground(c0, c1, h, v) { for (let c = c0; c < c1; c++) for (let r = ROWS - h; r < ROWS; r++) this.L.set(c, r, v || 1); return this; }
    block(c0, c1, r0, r1) { for (let c = c0; c < c1; c++) for (let r = r0; r <= r1; r++) this.L.set(c, r, 3); return this; }
    plat(c0, c1, r) { for (let c = c0; c < c1; c++) this.L.set(c, r, 2); return this; }
    e(c, type, o) { this.L.spawns.push({ x: c * T + 8, type, o: o || {} }); return this; }
    zone(c0, c1, o) { this.L.zones.push(Object.assign({ x0: c0 * T, x1: c1 * T, every: 110, max: 4, timer: 30 }, o)); return this; }
    lock(c) { this.L.locks.push({ x: c * T, done: false }); return this; }
    prop(c, type, o) { this.L.props.push(Object.assign({ x: c * T + 8, type }, o || {})); return this; }
    done() {
      const L = this.L;
      L.spawns.sort((a, b) => a.x - b.x);
      L.locks.sort((a, b) => a.x - b.x);
      for (const p of L.props) if (p.y == null) p.y = L.surfaceY(p.x, p.row != null ? p.row * T : 0) || 176;
      return L;
    }
  }

  // ======================= tile art =======================
  function ditherPick(ramp, v, x, y) {
    return ramp[IV.clamp(Math.floor(v * (ramp.length - 1) + 0.5 + (IV.bayer(x, y) - 0.5) * 0.9), 0, ramp.length - 1)];
  }
  const ART = [];
  // ---- stage 1: burning city ----
  ART[0] = {
    dirt: ['#1e120c', '#33201a', '#4a2e20', '#5e3c28', '#764e34'],
    ground(p, L, c, r, X, Y) {
      const up = L.get(c, r - 1), top = !(up === 1 || up === 3);
      const lf = !L.solid(c - 1, r), rt = !L.solid(c + 1, r);
      for (let y = 0; y < 16; y++)
        for (let x = 0; x < 16; x++) {
          const wx = X + x, wy = Y + y;
          const n = IV.fbm(wx * 0.11, wy * 0.11, 3) * 0.85 + IV.hash(wx, wy, 5) * 0.15 - (top ? 0 : 0.08);
          p.px(wx, wy, ditherPick(this.dirt, n, wx, wy));
        }
      const rr = IV.rng(c * 131 + r * 977 + 1);
      const ns = rr() < 0.75 ? 1 + Math.floor(rr() * 2) : 0;
      for (let k = 0; k < ns; k++) p.shade(X + 3 + rr() * 10, Y + (top ? 8 : 3) + rr() * 8, 1.6 + rr() * 1.6, 1.2 + rr() * 1.2, ['#2a2422', '#4a423e', '#6e6460', '#948a84']);
      if (rr() < 0.15) { const py = Y + 6 + Math.floor(rr() * 8); p.rect(X, py, 16, 2, '#4a3a34'); p.rect(X, py, 16, 1, '#8a7a70'); }
      if (top) {
        for (let x = 0; x < 16; x++) {
          const wx = X + x;
          p.px(wx, Y, '#d8d0c4');
          for (let y = 1; y < 4; y++) p.px(wx, Y + y, IV.hash(wx, Y + y, 9) < 0.18 ? '#7a7066' : y === 1 ? '#a89e90' : '#948a7e');
          p.px(wx, Y + 4, '#4e443c');
          p.px(wx, Y + 5, '#2a1e18');
        }
        if (rr() < 0.5) { const cx = X + 2 + Math.floor(rr() * 12); p.line(cx, Y + 1, cx + (rr() < 0.5 ? -1 : 1), Y + 4, '#4e443c'); }
        if (rr() < 0.3) { const cx = X + 2 + Math.floor(rr() * 10); p.rect(cx, Y - 1, 2, 1, '#6e6460'); p.px(cx + 1, Y - 2, '#948a84'); }
      }
      if (lf) for (let y = 0; y < 16; y++) { p.px(X, Y + y, '#140a06'); p.px(X + 1, Y + y, this.dirt[0]); }
      if (rt) for (let y = 0; y < 16; y++) { p.px(X + 15, Y + y, '#140a06'); p.px(X + 14, Y + y, this.dirt[0]); }
      if (top && lf) p.rect(X, Y, 2, 5, '#5e544c');
      if (top && rt) p.rect(X + 14, Y, 2, 5, '#5e544c');
    },
    plat(p, L, c, r, X, Y) {
      const lp = L.get(c - 1, r) === 2, rp = L.get(c + 1, r) === 2;
      const below = !L.any(c, r + 1);
      if (below) {
        p.line(X, Y + 6, X + 7, Y + 12, '#5a2a14');
        p.line(X + 8, Y + 12, X + 15, Y + 6, '#5a2a14');
        p.line(X + 1, Y + 6, X + 7, Y + 11, '#a85a2c');
        p.line(X, Y + 12, X + 15, Y + 12, '#4a2010');
        p.line(X, Y + 13, X + 15, Y + 13, '#2a1008');
      }
      const rows = ['#f4b070', '#d07c40', '#ac5c2c', '#a0542a', '#743818', '#3e1c0e'];
      for (let y = 0; y < 6; y++) for (let x = 0; x < 16; x++) p.px(X + x, Y + y, rows[y]);
      for (const rx of [3, 11]) { p.px(X + rx, Y + 2, '#fcd0a0'); p.px(X + rx, Y + 3, '#4e2410'); }
      for (let x = 0; x < 16; x++) if (IV.hash(X + x, Y, 4) < 0.2) p.px(X + x, Y + 1, '#8a4420');
      if (!lp) { p.rect(X, Y, 2, below ? 14 : 6, '#4a2010'); p.px(X, Y, '#f4b070'); }
      if (!rp) { p.rect(X + 14, Y, 2, below ? 14 : 6, '#4a2010'); p.px(X + 15, Y, '#f4b070'); }
    },
    block(p, L, c, r, X, Y) {
      const ub = L.get(c, r - 1) === 3, db = L.get(c, r + 1) === 3, lb = L.get(c - 1, r) === 3, rb = L.get(c + 1, r) === 3;
      const ramp = ['#3e3846', '#56505e', '#6c6676', '#847e8e', '#9c96a6'];
      for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) { const wx = X + x, wy = Y + y; p.px(wx, wy, ditherPick(ramp, 0.3 + IV.fbm(wx * 0.2, wy * 0.2, 11) * 0.5, wx, wy)); }
      if (!ub) { p.rect(X, Y, 16, 1, '#c4bece'); p.rect(X, Y + 1, 16, 1, '#a8a2b4'); }
      if (!lb) p.rect(X, Y, 1, 16, '#a8a2b4');
      if (!db) p.rect(X, Y + 15, 16, 1, '#26222c');
      if (!rb) p.rect(X + 15, Y, 1, 16, '#2e2a34');
      p.rect(X, Y + 7, 16, 1, '#4a4452');
      p.rect(X + (r % 2 ? 4 : 11), Y, 1, 7, '#4a4452');
      p.rect(X + (r % 2 ? 11 : 4), Y + 8, 1, 8, '#4a4452');
      const rr = IV.rng(c * 17 + r * 3);
      if (rr() < 0.4) { const cx = X + 3 + rr() * 10, cy = Y + 2 + rr() * 6; p.line(cx, cy, cx + 3, cy + 5, '#2e2a34'); }
      if (!ub && rr() < 0.4) { const bx = X + 3 + Math.floor(rr() * 10); p.line(bx, Y, bx + 1, Y - 4, '#7a4a2a'); }
    },
  };
  // ---- stage 2: hive ----
  ART[1] = {
    tissue: ['#14060f', '#220a1e', '#30102c', '#40163a', '#521e4a'],
    ground(p, L, c, r, X, Y) {
      const up = L.get(c, r - 1), top = !(up === 1 || up === 3);
      const lf = !L.solid(c - 1, r), rt = !L.solid(c + 1, r);
      for (let y = 0; y < 16; y++)
        for (let x = 0; x < 16; x++) {
          const wx = X + x, wy = Y + y;
          const n = IV.fbm(wx * 0.09, wy * 0.13, 21);
          let col = ditherPick(this.tissue, n, wx, wy);
          const v = Math.abs(IV.vnoise(wx * 0.08, wy * 0.08, 33) - 0.5);
          if (v < 0.035) col = '#7a2468';
          else if (v < 0.06) col = '#561a4c';
          p.px(wx, wy, col);
        }
      const rr = IV.rng(c * 71 + r * 13 + 2);
      if (rr() < 0.35) { const bx = X + 3 + rr() * 10, by = Y + 6 + rr() * 7; p.shade(bx, by, 1.8, 1.8, ['#0e3610', '#2e9426', '#5cc83c', '#a4f070', '#e8ffc8']); }
      if (top) {
        const mem = ['#ffb8e0', '#e070b8', '#b04890', '#80306c', '#52184a', '#2a0c26'];
        for (let x = 0; x < 16; x++) {
          const wx = X + x, off = Math.round(Math.sin(wx * 0.4) * 0.8 + Math.sin(wx * 0.13) * 0.8);
          for (let y = 0; y < 6; y++) p.px(wx, Y + y + Math.max(0, off), mem[y]);
          if (IV.hash(wx, Y, 3) < 0.12) p.px(wx, Y + 1, '#ffffff');
        }
        if (rr() < 0.5) { const dx = X + 2 + Math.floor(rr() * 12), ln = 2 + Math.floor(rr() * 5); p.rect(dx, Y + 5, 1, ln, '#b04890'); p.px(dx, Y + 5 + ln, '#e070b8'); }
      }
      if (lf) for (let y = 0; y < 16; y++) { p.px(X, Y + y, '#0a0208'); p.px(X + 1, Y + y, '#2a0c26'); }
      if (rt) for (let y = 0; y < 16; y++) { p.px(X + 15, Y + y, '#0a0208'); p.px(X + 14, Y + y, '#2a0c26'); }
    },
    plat(p, L, c, r, X, Y) {
      const lp = L.get(c - 1, r) === 2, rp = L.get(c + 1, r) === 2;
      const rows = ['#fff6e0', '#e6dac0', '#cabc9a', '#a29270', '#76664a', '#3a3024'];
      for (let y = 0; y < 6; y++) for (let x = 0; x < 16; x++) p.px(X + x, Y + y, rows[y]);
      for (const jx of [0, 8]) { p.rect(X + jx, Y + 1, 1, 4, '#76664a'); p.px(X + jx + 1, Y - 1, '#e6dac0'); p.px(X + jx + 2, Y - 1, '#cabc9a'); }
      if (!L.any(c, r + 1)) {
        const rr = IV.rng(c * 5 + r);
        for (let k = 0; k < 2; k++) { const sx = X + 2 + Math.floor(rr() * 12), ln = 3 + Math.floor(rr() * 7); for (let j = 0; j < ln; j++) p.px(sx + Math.round(Math.sin(j * 0.8)), Y + 6 + j, j === ln - 1 ? '#e070b8' : '#80306c'); }
      }
      if (!lp) { p.rect(X, Y, 2, 6, '#a29270'); p.ellipse(X + 1, Y + 3, 2.5, 3.5, '#e6dac0'); }
      if (!rp) { p.rect(X + 14, Y, 2, 6, '#a29270'); p.ellipse(X + 15, Y + 3, 2.5, 3.5, '#e6dac0'); }
    },
    block(p, L, c, r, X, Y) {
      for (let y = 0; y < 16; y++)
        for (let x = 0; x < 16; x++) {
          const wx = X + x, wy = Y + y;
          const hx = wx / 8, hy = wy / 7 + ((Math.floor(wx / 8) & 1) ? 0.5 : 0);
          const fx = hx - Math.floor(hx), fy = hy - Math.floor(hy);
          const edge = fx < 0.13 || fy < 0.15;
          const lit = (1 - fx) * 0.5 + (1 - fy) * 0.5;
          p.px(wx, wy, edge ? '#2a1606' : ditherPick(['#4a2c08', '#6a420e', '#8a5a14', '#b07a20', '#d8a038'], lit * 0.8, wx, wy));
        }
      if (!L.solid(c, r + 1)) {
        const rr = IV.rng(c * 3 + r * 7);
        for (let k = 0; k < 3; k++) { const sx = X + 2 + Math.floor(rr() * 12), ln = 2 + Math.floor(rr() * 6); for (let j = 0; j < ln; j++) p.rect(sx, Y + 16 + j, Math.max(1, 3 - Math.floor(j / 2)), 1, j > ln - 2 ? '#d8a038' : '#6a420e'); }
      }
    },
  };

  function renderTiles(L) {
    const art = ART[L.stage];
    const p = new P(L.cols * T, ROWS * T);
    for (let r = 0; r < ROWS; r++)
      for (let c = 0; c < L.cols; c++) {
        const v = L.get(c, r);
        if (v === 1) art.ground(p, L, c, r, c * T, r * T);
        else if (v === 3) art.block(p, L, c, r, c * T, r * T);
      }
    for (let r = 0; r < ROWS; r++) for (let c = 0; c < L.cols; c++) if (L.get(c, r) === 2) art.plat(p, L, c, r, c * T, r * T);
    return p.canvas();
  }

  // ======================= backgrounds =======================
  function bandSky(p, bands, y0, y1) {
    const P2 = bands.map(IV.pack);
    for (let y = 0; y < p.h; y++) {
      const t = IV.clamp((y - y0) / (y1 - y0), 0, 1) * (bands.length - 1);
      for (let x = 0; x < p.w; x++) p.px(x, y, P2[Math.min(bands.length - 1, Math.floor(t + IV.bayer(x, y) * 0.999))]);
    }
  }
  function bg1() {
    const sky = new P(480, 224);
    bandSky(sky, ['#0e0820', '#180c2c', '#241034', '#36143e', '#4c1842', '#661c44', '#842642', '#a2363a', '#c04c30', '#d8642a', '#ec822c', '#f6a036'], 0, 190);
    const rr = IV.rng(11);
    for (let i = 0; i < 70; i++) { const x = rr() * 480, y = rr() * 70; sky.px(x, y, rr() < 0.3 ? '#ffffff' : '#a890d0'); }
    const sx = 330, sy = 150, sr = 48;
    for (let y = sy - sr; y <= sy + sr; y++)
      for (let x = sx - sr; x <= sx + sr; x++) {
        const d = Math.hypot(x - sx, y - sy);
        if (d > sr) continue;
        if (y > sy - 8 && (y - sy) % 7 < Math.max(1, Math.floor((y - sy + 8) / 9))) continue;
        const t = (y - (sy - sr)) / (2 * sr);
        sky.px(x, y, t < 0.3 ? '#fff0a0' : t < 0.5 ? '#ffd060' : t < 0.7 ? '#ffa040' : '#ff7a36');
      }
    for (let y = 26; y < 140; y++)
      for (let x = 0; x < 480; x++) {
        const n = IV.fbm(x * 0.012, y * 0.045, 4) + (y - 80) * 0.002;
        if (n > 0.6) {
          const below = IV.fbm(x * 0.012, (y + 2) * 0.045, 4) + (y + 2 - 80) * 0.002 <= 0.6;
          sky.px(x, y, below ? '#e0603c' : n > 0.66 ? '#1e1024' : '#2e1630');
        }
      }
    const far = new P(512, 224);
    let x = 0;
    while (x < 512) {
      const w = 12 + Math.floor(rr() * 30), h = 50 + Math.floor(rr() * 80), top = 200 - h;
      const col = rr() < 0.5 ? '#2a1a40' : '#24163a';
      const draw = (ox) => {
        far.rect(ox, top, w, 224 - top, col);
        far.rect(ox, top, 1, 224 - top, '#3c2656');
        if (rr() < 0.45) for (let k = 0; k < w; k += 2) { const cut = Math.floor(rr() * 8); far.rect(ox + k, top, 2, cut, '#00000000'); }
        for (let wy = top + 4; wy < 200; wy += 5)
          for (let wx = ox + 2; wx < ox + w - 2; wx += 4) {
            const q = rr();
            if (q < 0.16) far.rect(wx, wy, 2, 2, q < 0.05 ? '#ffe090' : '#e8a048');
            else if (q < 0.4) far.rect(wx, wy, 2, 2, '#3a2a56');
          }
        if (rr() < 0.25) { const ax = ox + Math.floor(w / 2); far.line(ax, top, ax, top - 10 - rr() * 12, '#3c2656'); }
      };
      draw(x);
      if (x + w > 512) draw(x - 512);
      x += w + Math.floor(rr() * 5);
    }
    for (let y = 150; y < 224; y++) for (let xx = 0; xx < 512; xx++) if (far.on(xx, y) && IV.bayer(xx, y) < (y - 150) / 140) far.px(xx, y, '#4a1e44');
    const mid = new P(512, 224);
    x = 0;
    const glows = [];
    while (x < 512) {
      const w = 34 + Math.floor(rr() * 40), h = 70 + Math.floor(rr() * 80), top = 224 - h;
      const drawB = (ox) => {
        mid.rect(ox, top, w, h, '#1c0e16');
        for (let k = 0; k < w; k += 3) { const cut = Math.floor(rr() * rr() * 24); mid.rect(ox + k, top, 3, cut, '#00000000'); }
        mid.rect(ox, top + 24, 1, h, '#2e1822');
        for (let fy = top + 12; fy < 224; fy += 16) {
          mid.rect(ox, fy, w, 1, '#2a141e');
          for (let wx = ox + 4; wx < ox + w - 6; wx += 9) {
            if (!mid.on(wx, fy - 9)) continue;
            const q = rr();
            const col = q < 0.22 ? '#ff7a20' : q < 0.34 ? '#ffc040' : '#0a0408';
            mid.rect(wx, fy - 9, 5, 7, col);
            if (q < 0.34) { mid.rect(wx, fy - 9, 5, 2, '#ffe080'); glows.push([wx + 2, fy - 6]); }
          }
        }
        if (rr() < 0.5) { const by = top + 20 + Math.floor(rr() * 30); mid.line(ox + w - 2, by, ox + w + 8, by - 6, '#3a1e14', 2); }
      };
      drawB(x);
      if (x + w > 512) drawB(x - 512);
      x += w + 8 + Math.floor(rr() * 40);
    }
    return { sky: sky.canvas(), layers: [{ c: far.canvas(), f: 0.15, y: 0 }, { c: mid.canvas(), f: 0.4, y: 30 }], glows };
  }
  function bg2() {
    const sky = new P(480, 224);
    bandSky(sky, ['#04020a', '#08040e', '#0e0616', '#160a20', '#1e0c28', '#280e30', '#341238', '#401640'], 0, 224);
    const rr = IV.rng(23);
    for (let i = 0; i < 90; i++) sky.px(rr() * 480, rr() * 224, rr() < 0.5 ? '#2e9426' : '#3a6a8a');
    const far = new P(512, 224);
    for (let x = 0; x < 512; x += 0) {
      const w = 10 + Math.floor(rr() * 26), len = 30 + Math.floor(rr() * 70);
      for (const ox of [x, x - 512]) {
        for (let y = 0; y < len; y++) { const hw = (w / 2) * (1 - y / len); far.rect(ox + w / 2 - hw + Math.sin(y * 0.15) * 2, y, hw * 2, 1, '#1c0c26'); }
        const bl = 40 + Math.floor(rr() * 90);
        for (let y = 0; y < bl; y++) { const hw = (w / 2 + 6) * Math.pow(1 - y / bl, 0.6); far.rect(ox + w / 2 - hw, 224 - y, hw * 2, 1, '#1a0a22'); }
      }
      x += w + Math.floor(rr() * 20);
    }
    for (let y = 0; y < 224; y++) for (let x = 1; x < 512; x++) if (far.on(x, y) && !far.on(x - 1, y)) far.px(x, y, '#3a1a4c');
    const mid = new P(512, 224);
    const glows = [];
    for (let x = 6; x < 512; x += 38 + Math.floor(rr() * 20)) {
      const h = 120 + Math.floor(rr() * 60);
      for (let y = 224 - h; y < 224; y++) {
        const k = (y - (224 - h)) / h;
        const off = Math.sin(k * 3.14) * -10;
        mid.rect(x + off, y, 7, 1, '#2a1030');
        mid.px(x + off, y, '#5a2460');
        mid.px(x + off + 6, y, '#16081a');
      }
      for (let n = 0; n < 2; n++) {
        const gx = x + 14 + rr() * 16, gy = 120 + rr() * 80;
        mid.shade(gx, gy, 4, 5, ['#0e3610', '#1a6018', '#2e9426', '#5cc83c', '#a4f070']);
        glows.push([gx, gy]);
      }
    }
    return { sky: sky.canvas(), layers: [{ c: far.canvas(), f: 0.15, y: 0 }, { c: mid.canvas(), f: 0.4, y: 10 }], glows, hive: true };
  }

  // ======================= props =======================
  const PROPS = {};
  function mkProps() {
    const r = R();
    const sp = (w, h, fn) => { const p = new P(w, h); fn(p); p.outline('#06060a'); return new Spr(p.canvas(), Math.floor(w / 2), h); };
    PROPS.car = sp(50, 22, (p) => {
      p.poly([[2, 11], [10, 10], [15, 3], [33, 3], [39, 10], [48, 12], [48, 18], [2, 18]], '#4a3a36');
      p.vgrad(0, 3, 49, 18, ['#7a5a4a', '#5e463c', '#4a3630', '#2e2220']);
      p.poly([[17, 5], [24, 5], [24, 10], [13, 10]], '#120a0a');
      p.poly([[26, 5], [32, 5], [36, 10], [26, 10]], '#120a0a');
      p.line(18, 6, 20, 9, '#5a7a8a');
      p.rect(2, 14, 46, 1, '#2a1c18');
      for (let i = 0; i < 40; i++) { const x = 3 + IV.hash(i, 1, 4) * 44, y = 4 + IV.hash(i, 2, 4) * 13; if (p.on(x, y)) p.px(x, y, IV.hash(i, 3, 4) < 0.5 ? '#8a4a24' : '#1a1210'); }
      p.shade(12, 18, 4.5, 3.5, ['#0a0a0a', '#1e1e20', '#3a3a3e']);
      p.shade(38, 18, 4.5, 3.5, ['#0a0a0a', '#1e1e20', '#3a3a3e']);
    });
    PROPS.lamp = sp(14, 60, (p) => {
      p.rect(5, 8, 2, 52, '#3a3e48'); p.rect(5, 8, 1, 52, '#6a7080');
      p.line(6, 8, 10, 4, '#3a3e48', 2); p.rect(8, 3, 6, 3, '#2a2e36'); p.rect(9, 6, 4, 1, '#ffd890');
      p.rect(3, 56, 6, 4, '#2a2e36');
    });
    PROPS.barrel = sp(12, 16, (p) => {
      p.rect(1, 1, 10, 15, '#a02a1c');
      p.vgrad(1, 1, 11, 15, ['#d84a30', '#b8341e', '#8a2216', '#5a160e']);
      for (let x = 1; x < 11; x++) { const t = (x - 1) / 9; const c = t < 0.3 ? '#e06a48' : t > 0.75 ? '#5a160e' : null; if (c) for (let y = 1; y < 16; y++) p.px(x, y, c); }
      p.rect(1, 5, 10, 1, '#3a0e08'); p.rect(1, 11, 10, 1, '#3a0e08');
      p.rect(4, 7, 4, 3, '#f2c020'); p.px(5, 8, '#1a1410'); p.px(6, 8, '#1a1410');
    });
    PROPS.sandbags = sp(32, 15, (p) => {
      const t = r.tan;
      for (let i = 0; i < 4; i++) p.shade(4.5 + i * 7.5, 12, 4.4, 2.8, t);
      for (let i = 0; i < 3; i++) p.shade(8 + i * 7.5, 7.5, 4.4, 2.8, t);
      for (let i = 0; i < 2; i++) p.shade(11.5 + i * 7.5, 3, 4.4, 2.8, t);
    });
    PROPS.barrier = sp(30, 14, (p) => {
      p.poly([[2, 14], [6, 6], [8, 1], [22, 1], [24, 6], [28, 14]], '#8a8a8e');
      p.vgrad(0, 1, 29, 13, ['#c8c8cc', '#a8a8ae', '#8a8a8e', '#5a5a5e']);
      for (let x = 0; x < 30; x++) for (let y = 6; y < 9; y++) if (p.on(x, y)) p.px(x, y, ((x + y) >> 2) & 1 ? '#e83030' : '#f0f0f0');
    });
    PROPS.rubble = sp(40, 12, (p) => {
      const rr = IV.rng(5);
      for (let i = 0; i < 14; i++) p.shade(4 + rr() * 32, 7 + rr() * 4, 2 + rr() * 4, 1.5 + rr() * 3, ['#2a2422', '#4a423e', '#6e6460', '#948a84', '#b8aea6']);
      p.line(10, 8, 20, 1, '#6a3a20', 2);
      p.line(26, 9, 31, 3, '#6a3a20');
    });
    PROPS.sign = sp(16, 26, (p) => {
      p.rect(7, 10, 2, 16, '#4a4e58');
      p.poly([[8, 0], [16, 8], [8, 16], [0, 8]], '#f2c020');
      p.poly([[8, 2], [14, 8], [8, 14], [2, 8]], '#f2c020');
      p.rect(7, 4, 2, 6, '#1a1410'); p.rect(7, 11, 2, 2, '#1a1410');
    });
    PROPS.wire = sp(34, 12, (p) => {
      for (let i = 0; i < 4; i++) { const cx = 4 + i * 8.5; for (let a = 0; a < 6.3; a += 0.25) p.px(cx + Math.cos(a) * 4.2, 7 + Math.sin(a) * 4.2, a > 3.14 ? '#9aa0ac' : '#5a5e68'); }
      p.rect(0, 11, 34, 1, '#4a4e58');
      for (let x = 2; x < 34; x += 5) p.px(x, 2 + (x % 3), '#c8ccd8');
    });
    PROPS.pillar = sp(20, 48, (p) => {
      p.rect(2, 0, 16, 48, '#5a5462');
      p.vgrad(2, 0, 17, 47, ['#7a7484', '#5a5462', '#3e3846']);
      p.rect(2, 0, 2, 48, '#8a8494'); p.rect(15, 0, 3, 48, '#2e2a34');
      p.rect(0, 0, 20, 4, '#6c6676'); p.rect(0, 0, 20, 1, '#a8a2b4');
      for (let y = 8; y < 48; y += 9) p.line(5, y, 12, y + 3, '#3e3846');
      p.line(16, 30, 21, 24, '#7a4a2a');
    });
    PROPS.eggs = sp(34, 16, (p) => {
      const egg = ['#2a1030', '#5a2060', '#8a4a90', '#b88ac0', '#e8d0f0'];
      [[6, 10, 5, 6], [15, 9, 5.5, 7], [25, 10, 5, 6], [10, 13, 4, 3.5], [21, 13, 4.5, 3.5]].forEach(([x, y, a, b]) => p.shade(x, y, a, b, egg));
      p.rect(1, 14, 32, 2, '#3a6a2a');
      p.px(15, 6, '#a4f070'); p.px(6, 8, '#a4f070');
    });
    PROPS.spikes = sp(26, 30, (p) => {
      const b = r.bone;
      [[6, 30, 2, 6], [13, 30, 12, 4], [20, 30, 23, 9]].forEach(([bx, by, tx, ty]) => {
        for (let k = 0; k < 24; k++) { const t = k / 24; const x = IV.lerp(bx, tx, t) + Math.sin(t * 3) * 2, y = IV.lerp(by, ty, t), hw = 3 * (1 - t) + 0.5; p.rect(x - hw, y, hw * 2, 1, b[Math.min(6, 2 + Math.floor((1 - t) * 3 + (x < bx ? 1 : 0)))]); }
      });
    });
    PROPS.pod = sp(14, 32, (p) => {
      for (let y = 10; y < 32; y++) p.rect(6 + Math.round(Math.sin(y * 0.3)), y, 2, 1, '#5a1a4e');
      p.shade(7, 7, 5, 6, ['#0e3610', '#1a6018', '#2e9426', '#5cc83c', '#a4f070', '#e8ffc8']);
    });
    PROPS.tendril = sp(18, 44, (p) => {
      for (let y = 0; y < 44; y++) { const w = 1 + (y / 44) * 4, x = 9 + Math.sin(y * 0.18) * 4; p.rect(x - w / 2, y, w, 1, y < 4 ? '#e070b8' : '#80306c'); p.px(x - w / 2, y, '#b04890'); }
    });
    PROPS.stalactite = sp(18, 34, (p) => {
      for (let y = 0; y < 34; y++) { const hw = 8 * (1 - y / 34); p.rect(9 - hw, y, hw * 2, 1, y > 30 ? '#d8a038' : '#5a3a0e'); p.px(9 - hw, y, '#b07a20'); }
    });
  }

  // ======================= stages =======================
  function stage1() {
    const B = new Builder(214, 0);
    B.ground(0, 30, 3).ground(33, 41, 3).ground(41, 53, 5).ground(53, 66, 3);
    B.plat(21, 28, 8);
    B.plat(56, 64, 8).plat(58, 62, 5);
    B.plat(67, 70, 9);
    B.ground(71, 97, 3);
    B.ground(100, 104, 3).ground(110, 118, 3).ground(124, 161, 3);
    B.plat(102, 120, 8).plat(122, 128, 8);
    B.block(140, 143, 9, 10);
    B.ground(164, 214, 3);
    B.plat(168, 173, 8);

    B.zone(3, 66, { type: 'soldier', every: 105, max: 4 });
    B.zone(72, 79, { type: 'soldier', every: 140, max: 2 });
    B.zone(84, 160, { type: 'soldier', every: 115, max: 4, both: true });
    B.zone(165, 186, { type: 'soldier', every: 100, max: 4 });

    B.e(12, 'carrier', { kind: 'S' });
    B.e(18, 'sniper', { row: 10 });
    B.e(25, 'sniper', { row: 7 });
    B.e(31, 'drone');
    B.e(38, 'drone');
    B.e(46, 'turret', { row: 8 });
    B.e(51, 'crate', { kind: 'L', row: 8 });
    B.e(57, 'drone');
    B.e(59, 'sniper', { row: 4 });
    B.e(62, 'sniper', { row: 7, prone: true });
    B.e(65, 'drone');
    B.e(76, 'sniper', { row: 10 });
    B.e(82, 'tank', { lock: true });
    B.lock(82);
    B.e(88, 'turret', { row: 10 });
    B.e(92, 'sniper', { row: 10, prone: true });
    B.e(96, 'carrier', { kind: 'H' });
    B.e(106, 'sniper', { row: 7 });
    B.e(108, 'drone');
    B.e(113, 'drone');
    B.e(115, 'sniper', { row: 10 });
    B.e(119, 'drone');
    B.e(125, 'turret', { row: 7 });
    B.e(130, 'sniper', { row: 10, prone: true });
    B.e(136, 'crate', { kind: 'F', row: 10 });
    B.e(141, 'turret', { row: 8 });
    B.e(146, 'sniper', { row: 10 });
    B.e(150, 'drone');
    B.e(154, 'sniper', { row: 10 });
    B.e(156, 'carrier', { kind: 'B' });
    B.e(158, 'drone');
    B.e(170, 'sniper', { row: 7 });
    B.e(174, 'turret', { row: 10 });
    B.e(178, 'crate', { kind: 'S', row: 10 });
    B.e(181, 'drone');

    B.prop(6, 'car').prop(12, 'lamp').prop(17, 'sandbags', { row: 10 }).prop(22, 'barrel', { row: 10 }).prop(29, 'barrier');
    B.prop(36, 'lamp').prop(44, 'rubble').prop(52, 'sign', { row: 8 }).prop(55, 'barrel', { row: 10 }).prop(60, 'car', { row: 10 });
    B.prop(74, 'car').prop(84, 'lamp').prop(90, 'barrel').prop(91, 'sandbags', { row: 10 }).prop(95, 'wire');
    B.prop(103, 'pillar', { row: 10 }).prop(111, 'pillar', { row: 10 }).prop(116, 'pillar', { row: 10 }).prop(126, 'pillar', { row: 10 });
    B.prop(113, 'rubble', { row: 10 }).prop(133, 'wire').prop(138, 'barrel').prop(147, 'lamp').prop(152, 'sandbags', { row: 10 });
    B.prop(167, 'car', { row: 10 }).prop(176, 'lamp').prop(186, 'rubble').prop(192, 'barrier').prop(200, 'sign').prop(206, 'rubble');
    const L = B.done();
    L.name = 'BURNING CITY';
    L.boss = 'walker';
    L.music = 'stage1';
    return L;
  }
  function stage2() {
    const B = new Builder(204, 1);
    B.ground(0, 22, 3).ground(25, 38, 4).ground(38, 48, 2).ground(51, 64, 3);
    B.plat(39, 47, 9);
    B.block(60, 86, 0, 1);
    B.ground(64, 84, 3);
    B.plat(67, 73, 8).plat(76, 82, 8).plat(70, 78, 5);
    B.ground(84, 102, 3);
    B.ground(105, 108, 4).ground(111, 114, 5).ground(117, 120, 4).ground(123, 160, 3);
    B.plat(140, 148, 8);
    B.block(152, 155, 9, 10);
    B.ground(163, 204, 3);

    B.zone(2, 48, { type: 'bug', every: 120, max: 3 });
    B.zone(10, 48, { type: 'mutant', every: 170, max: 2 });
    B.zone(52, 84, { type: 'mutant', every: 130, max: 3, both: true });
    B.zone(124, 182, { type: 'bug', every: 120, max: 3 });
    B.zone(124, 182, { type: 'mutant', every: 150, max: 3 });

    B.e(8, 'carrier', { kind: 'S' });
    B.e(15, 'nest', { row: 10 });
    B.e(30, 'eye', { row: 9 });
    B.e(34, 'wasp');
    B.e(43, 'sniper', { row: 8, pal: 'mutant' });
    B.e(46, 'wasp');
    B.e(57, 'nest', { row: 10 });
    B.e(62, 'eye', { row: 10 });
    B.e(66, 'carrier', { kind: 'L' });
    B.e(70, 'wasp');
    B.e(74, 'sniper', { row: 4, pal: 'mutant' });
    B.e(79, 'sniper', { row: 7, pal: 'mutant', prone: true });
    B.e(81, 'wasp');
    B.e(88, 'nest', { row: 10, lock: true });
    B.e(93, 'eye', { row: 10, lock: true });
    B.e(98, 'nest', { row: 10, lock: true });
    B.lock(100);
    B.e(107, 'eye', { row: 9 });
    B.e(110, 'wasp');
    B.e(113, 'crate', { kind: 'H', row: 8 });
    B.e(118, 'wasp');
    B.e(119, 'eye', { row: 9 });
    B.e(131, 'carrier', { kind: 'F' });
    B.e(136, 'nest', { row: 10 });
    B.e(144, 'sniper', { row: 7, pal: 'mutant' });
    B.e(148, 'wasp');
    B.e(153, 'eye', { row: 8 });
    B.e(156, 'wasp');
    B.e(168, 'eye', { row: 10 });
    B.e(172, 'crate', { kind: 'S', row: 10 });
    B.e(175, 'carrier', { kind: 'B' });
    B.e(178, 'wasp');

    B.prop(5, 'eggs').prop(11, 'pod').prop(20, 'spikes').prop(28, 'tendril', { row: 9 }).prop(35, 'eggs', { row: 9 });
    B.prop(44, 'pod', { row: 11 }).prop(54, 'spikes').prop(61, 'eggs');
    for (let c = 61; c < 86; c += 3) B.prop(c, 'stalactite', { y: 32, hang: true });
    B.prop(68, 'pod').prop(86, 'eggs').prop(91, 'tendril').prop(96, 'eggs').prop(106, 'spikes', { row: 9 }).prop(112, 'pod', { row: 8 });
    B.prop(127, 'eggs').prop(133, 'tendril').prop(142, 'spikes').prop(150, 'pod').prop(158, 'eggs').prop(166, 'tendril').prop(180, 'spikes').prop(188, 'eggs').prop(196, 'tendril');
    const L = B.done();
    L.name = 'HIVE DEPTHS';
    L.boss = 'queen';
    L.music = 'stage2';
    return L;
  }

  // ======================= public =======================
  IV.Levels = {
    count: 2,
    names: ['BURNING CITY', 'HIVE DEPTHS'],
    subs: ['THE INVASION BEGINS', 'INTO THE NEST'],
    bgCache: [],
    bg(i) {
      if (!this.bgCache[i]) this.bgCache[i] = i === 0 ? bg1() : bg2();
      return this.bgCache[i];
    },
    build(i) {
      if (!PROPS.car) mkProps();
      const L = i === 0 ? stage1() : stage2();
      L.tiles = renderTiles(L);
      L.bg = this.bg(i);
      L.pits = [];
      for (let c = 0; c < L.cols; c++) if (L.isPit(c)) L.pits.push(c);
      return L;
    },
    drawBg(ctx, bg, camX, t, W) {
      ctx.drawImage(bg.sky, 0, 0);
      for (const ly of bg.layers) {
        const off = Math.floor(camX * ly.f) % 512;
        for (let x = -off; x < W; x += 512) ctx.drawImage(ly.c, x, ly.y);
        if (ly === bg.layers[1] && bg.glows) {
          for (let i = 0; i < bg.glows.length; i++) {
            const g = bg.glows[i];
            const a = bg.hive ? 0.25 + 0.2 * Math.sin(t * 0.05 + i) : (Math.sin(t * 0.21 + i * 1.7) > 0.6 ? 0.35 : 0.15);
            ctx.fillStyle = bg.hive ? `rgba(120,255,120,${a})` : `rgba(255,170,60,${a})`;
            let gx = g[0] - off;
            if (gx < -10) gx += 512;
            for (let xx = gx; xx < W + 10; xx += 512) ctx.fillRect(Math.round(xx) - 3, g[1] + ly.y - 3, 6, 6);
          }
        }
      }
    },
    drawProps(ctx, L, camX, W) {
      for (const p of L.props) {
        if (p.x < camX - 40 || p.x > camX + W + 40) continue;
        const s = PROPS[p.type];
        if (!s) continue;
        s.draw(ctx, p.x - camX, p.hang ? p.y + s.h - 2 : p.y);
      }
    },
    drawPits(ctx, L, camX, t, W) {
      const c0 = Math.floor(camX / T), c1 = Math.ceil((camX + W) / T);
      for (const c of L.pits) {
        if (c < c0 || c > c1) continue;
        const x = c * T - Math.floor(camX);
        if (L.stage === 1) {
          for (let k = 0; k < 16; k++) {
            const wy = 210 + Math.round(Math.sin((c * 16 + k) * 0.3 + t * 0.08) * 1.5);
            ctx.fillStyle = '#a4f070';
            ctx.fillRect(x + k, wy, 1, 1);
            ctx.fillStyle = '#2e9426';
            ctx.fillRect(x + k, wy + 1, 1, 224 - wy);
          }
          if ((t + c * 13) % 50 < 12) { ctx.fillStyle = '#e8ffc8'; ctx.fillRect(x + ((c * 7) % 12) + 2, 212 - ((t + c * 13) % 50) / 4, 2, 2); }
        } else {
          ctx.fillStyle = 'rgba(0,0,0,0.5)';
          ctx.fillRect(x, 190, 16, 34);
        }
      }
    },
    updateAmbient(L, camX, t, W) {
      const a = L.amb;
      const want = L.stage === 0 ? 34 : 26;
      while (a.length < want) a.push({ x: Math.random() * W, y: Math.random() * 224, s: Math.random() * 6.28, v: 0.2 + Math.random() * 0.5 });
      for (const p of a) {
        if (L.stage === 0) { p.y -= p.v; p.x += Math.sin(t * 0.03 + p.s) * 0.3; }
        else { p.y += p.v * 0.4; p.x += Math.sin(t * 0.02 + p.s) * 0.25; }
        if (p.y < -4) { p.y = 228; p.x = Math.random() * W; }
        if (p.y > 228) { p.y = -4; p.x = Math.random() * W; }
        if (p.x < -4) p.x += W + 8;
        if (p.x > W + 4) p.x -= W + 8;
      }
    },
    drawAmbient(ctx, L, t) {
      for (let i = 0; i < L.amb.length; i++) {
        const p = L.amb[i];
        if (L.stage === 0) ctx.fillStyle = (i + (t >> 3)) % 3 === 0 ? '#ffe080' : i % 2 ? '#ff8a30' : '#ff5a20';
        else ctx.fillStyle = i % 3 === 0 ? '#a4f070' : '#5a8a70';
        ctx.fillRect(Math.round(p.x), Math.round(p.y), 1, i % 4 === 0 ? 2 : 1);
      }
    },
    props: PROPS,
  };
})(window.IV);
