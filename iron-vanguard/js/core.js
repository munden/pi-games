'use strict';
// Core helpers: math, colour packing, a pixel "painter" for procedural sprites,
// sprite wrapper with flip/flash variants, and a 5x7 bitmap font.
window.IV = window.IV || {};
(function (IV) {
  IV.H = 224;
  IV.W = 384;
  IV.T = 16;
  IV.ROWS = 14;

  IV.rnd = (a, b) => a + Math.random() * (b - a);
  IV.rndi = (a, b) => Math.floor(a + Math.random() * (b - a + 1));
  IV.pick = (arr) => arr[Math.floor(Math.random() * arr.length)];
  IV.clamp = (v, a, b) => (v < a ? a : v > b ? b : v);
  IV.lerp = (a, b, t) => a + (b - a) * t;
  IV.overlap = (a, b) => a.x < b.x + b.w && a.x + a.w > b.x && a.y < b.y + b.h && a.y + a.h > b.y;

  IV.rng = function (seed) {
    let a = seed >>> 0;
    return function () {
      a = (a + 0x6d2b79f5) >>> 0;
      let t = a;
      t = Math.imul(t ^ (t >>> 15), t | 1);
      t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
      return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    };
  };
  IV.hash = function (x, y, s) {
    let h = (Math.imul(x | 0, 374761393) + Math.imul(y | 0, 668265263) + Math.imul((s || 0) | 0, 982451653)) | 0;
    h = Math.imul(h ^ (h >>> 13), 1274126177);
    h ^= h >>> 16;
    return (h >>> 0) / 4294967296;
  };
  IV.vnoise = function (x, y, s) {
    const xi = Math.floor(x), yi = Math.floor(y), xf = x - xi, yf = y - yi;
    const u = xf * xf * (3 - 2 * xf), v = yf * yf * (3 - 2 * yf);
    const a = IV.hash(xi, yi, s), b = IV.hash(xi + 1, yi, s), c = IV.hash(xi, yi + 1, s), d = IV.hash(xi + 1, yi + 1, s);
    return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
  };
  IV.fbm = function (x, y, s) {
    return IV.vnoise(x, y, s) * 0.55 + IV.vnoise(x * 2.1, y * 2.1, s + 7) * 0.3 + IV.vnoise(x * 4.3, y * 4.3, s + 13) * 0.15;
  };
  IV.BAYER = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5].map((v) => (v + 0.5) / 16);
  IV.bayer = (x, y) => IV.BAYER[((y & 3) << 2) | (x & 3)];

  IV.canvas = function (w, h) {
    const c = document.createElement('canvas');
    c.width = w;
    c.height = h;
    const x = c.getContext('2d');
    x.imageSmoothingEnabled = false;
    return [c, x];
  };

  // ---------- colour ----------
  const cc = new Map();
  IV.pack = function (c) {
    if (typeof c === 'number') return c;
    let v = cc.get(c);
    if (v !== undefined) return v;
    let s = c.slice(1);
    if (s.length === 3 || s.length === 4) s = s.split('').map((ch) => ch + ch).join('');
    const r = parseInt(s.slice(0, 2), 16), g = parseInt(s.slice(2, 4), 16), b = parseInt(s.slice(4, 6), 16);
    const a = s.length >= 8 ? parseInt(s.slice(6, 8), 16) : 255;
    v = ((a << 24) | (b << 16) | (g << 8) | r) >>> 0;
    cc.set(c, v);
    return v;
  };
  IV.mix = function (c1, c2, t) {
    const a = IV.pack(c1), b = IV.pack(c2);
    const m = (s) => Math.round(((a >>> s) & 255) + ((((b >>> s) & 255) - ((a >>> s) & 255)) * t));
    const hx = (n) => n.toString(16).padStart(2, '0');
    return '#' + hx(m(0)) + hx(m(8)) + hx(m(16));
  };
  IV.dk = (c, t) => IV.mix(c, '#000000', t == null ? 0.35 : t);
  IV.lt = (c, t) => IV.mix(c, '#ffffff', t == null ? 0.35 : t);

  // ---------- Painter: integer pixel drawing into a Uint32 buffer ----------
  class Painter {
    constructor(w, h) {
      this.w = w;
      this.h = h;
      this.d = new Uint32Array(w * h);
    }
    px(x, y, c) {
      x = Math.floor(x);
      y = Math.floor(y);
      if (x < 0 || y < 0 || x >= this.w || y >= this.h) return;
      this.d[y * this.w + x] = typeof c === 'number' ? c : IV.pack(c);
    }
    get(x, y) {
      if (x < 0 || y < 0 || x >= this.w || y >= this.h) return 0;
      return this.d[y * this.w + x];
    }
    on(x, y) {
      return (this.get(x, y) >>> 24) > 0;
    }
    rect(x, y, w, h, c) {
      const v = IV.pack(c);
      x = Math.round(x);
      y = Math.round(y);
      const x0 = Math.max(0, x), y0 = Math.max(0, y), x1 = Math.min(this.w, x + w), y1 = Math.min(this.h, y + h);
      for (let j = y0; j < y1; j++) {
        const o = j * this.w;
        for (let i = x0; i < x1; i++) this.d[o + i] = v;
      }
    }
    line(x0, y0, x1, y1, c, t) {
      t = t || 1;
      const v = IV.pack(c);
      x0 = Math.round(x0); y0 = Math.round(y0); x1 = Math.round(x1); y1 = Math.round(y1);
      const o = Math.floor((t - 1) / 2);
      const dx = Math.abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -Math.abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
      let err = dx + dy;
      for (;;) {
        if (t === 1) this.px(x0, y0, v);
        else this.rect(x0 - o, y0 - o, t, t, v);
        if (x0 === x1 && y0 === y1) break;
        const e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
      }
    }
    poly(pts, c) {
      const v = IV.pack(c);
      let minY = Infinity, maxY = -Infinity;
      for (const p of pts) { minY = Math.min(minY, p[1]); maxY = Math.max(maxY, p[1]); }
      for (let y = Math.floor(minY); y <= Math.ceil(maxY); y++) {
        const yc = y + 0.5, xs = [];
        for (let i = 0; i < pts.length; i++) {
          const a = pts[i], b = pts[(i + 1) % pts.length];
          if ((a[1] <= yc && b[1] > yc) || (b[1] <= yc && a[1] > yc)) xs.push(a[0] + ((yc - a[1]) / (b[1] - a[1])) * (b[0] - a[0]));
        }
        xs.sort((p, q) => p - q);
        for (let i = 0; i + 1 < xs.length; i += 2) {
          const xa = Math.round(xs[i]), xb = Math.round(xs[i + 1]);
          for (let x = xa; x < xb; x++) this.px(x, y, v);
        }
      }
    }
    ellipse(cx, cy, rx, ry, c) {
      const v = IV.pack(c);
      for (let y = Math.floor(cy - ry); y <= Math.ceil(cy + ry); y++)
        for (let x = Math.floor(cx - rx); x <= Math.ceil(cx + rx); x++) {
          const nx = (x + 0.5 - cx) / rx, ny = (y + 0.5 - cy) / ry;
          if (nx * nx + ny * ny <= 1) this.px(x, y, v);
        }
    }
    // shaded ellipsoid lit from the upper-left, ordered-dithered across a colour ramp
    shade(cx, cy, rx, ry, ramp, o) {
      o = o || {};
      const L = o.light || [-0.55, -0.65, 0.52], amb = o.amb == null ? 0.1 : o.amb, n = ramp.length;
      const P = ramp.map(IV.pack), dith = o.dither == null ? 0.8 : o.dither;
      for (let y = Math.floor(cy - ry); y <= Math.ceil(cy + ry); y++)
        for (let x = Math.floor(cx - rx); x <= Math.ceil(cx + rx); x++) {
          const nx = (x + 0.5 - cx) / rx, ny = (y + 0.5 - cy) / ry, dd = nx * nx + ny * ny;
          if (dd > 1) continue;
          const nz = Math.sqrt(1 - dd);
          const i = amb + (1 - amb) * Math.max(0, nx * L[0] + ny * L[1] + nz * L[2]);
          if (o.spec && i > 0.96) { this.px(x, y, o.spec); continue; }
          const k = IV.clamp(Math.floor(i * (n - 1) + 0.5 + (IV.bayer(x, y) - 0.5) * dith), 0, n - 1);
          this.px(x, y, P[k]);
        }
    }
    // recolour opaque pixels in a box with a vertical ramp
    vgrad(x0, y0, x1, y1, ramp, dith) {
      const P = ramp.map(IV.pack), n = ramp.length;
      dith = dith == null ? 0.8 : dith;
      for (let y = Math.max(0, y0); y <= Math.min(this.h - 1, y1); y++) {
        const t = (y - y0) / Math.max(1, y1 - y0);
        for (let x = Math.max(0, x0); x <= Math.min(this.w - 1, x1); x++) {
          const i = y * this.w + x;
          if (!(this.d[i] >>> 24)) continue;
          this.d[i] = P[IV.clamp(Math.floor(t * (n - 1) + 0.5 + (IV.bayer(x, y) - 0.5) * dith), 0, n - 1)];
        }
      }
    }
    box(x, y, w, h, base, light, dark) {
      this.rect(x, y, w, h, base);
      if (light) { this.rect(x, y, w, 1, light); this.rect(x, y, 1, h, light); }
      if (dark) { this.rect(x, y + h - 1, w, 1, dark); this.rect(x + w - 1, y, 1, h, dark); }
    }
    // edge lighting: top/left edges light, bottom/right edges dark
    rim(dark, light) {
      const { w, h, d } = this, o = d.slice();
      const D = dark ? IV.pack(dark) : 0, L = light ? IV.pack(light) : 0;
      for (let y = 0; y < h; y++)
        for (let x = 0; x < w; x++) {
          const i = y * w + x;
          if (!(d[i] >>> 24)) continue;
          const up = y > 0 ? d[i - w] >>> 24 : 0, lf = x > 0 ? d[i - 1] >>> 24 : 0;
          const dn = y < h - 1 ? d[i + w] >>> 24 : 0, rt = x < w - 1 ? d[i + 1] >>> 24 : 0;
          if (L && (!up || !lf)) o[i] = L;
          else if (D && (!dn || !rt)) o[i] = D;
        }
      this.d = o;
    }
    outline(c) {
      const { w, h, d } = this, o = d.slice(), v = IV.pack(c);
      for (let y = 0; y < h; y++)
        for (let x = 0; x < w; x++) {
          const i = y * w + x;
          if (d[i] >>> 24) continue;
          if ((x > 0 && d[i - 1] >>> 24) || (x < w - 1 && d[i + 1] >>> 24) || (y > 0 && d[i - w] >>> 24) || (y < h - 1 && d[i + w] >>> 24)) o[i] = v;
        }
      this.d = o;
    }
    blit(p, ox, oy) {
      ox = ox || 0;
      oy = oy || 0;
      for (let y = 0; y < p.h; y++)
        for (let x = 0; x < p.w; x++) {
          const v = p.d[y * p.w + x];
          if (v >>> 24) this.px(x + ox, y + oy, v);
        }
    }
    canvas() {
      const [c, x] = IV.canvas(this.w, this.h);
      const id = x.createImageData(this.w, this.h);
      new Uint32Array(id.data.buffer).set(this.d);
      x.putImageData(id, 0, 0);
      return c;
    }
  }
  IV.Painter = Painter;

  IV.flip = function (c) {
    const [o, x] = IV.canvas(c.width, c.height);
    x.translate(c.width, 0);
    x.scale(-1, 1);
    x.drawImage(c, 0, 0);
    return o;
  };
  IV.tint = function (c, col) {
    const [o, x] = IV.canvas(c.width, c.height);
    x.drawImage(c, 0, 0);
    x.globalCompositeOperation = 'source-atop';
    x.fillStyle = col;
    x.fillRect(0, 0, c.width, c.height);
    return o;
  };

  // ---------- Sprite with anchor, lazily-built flipped and white-flash variants ----------
  class Spr {
    constructor(c, ax, ay) {
      this.c = c;
      this.ax = ax;
      this.ay = ay;
      this.w = c.width;
      this.h = c.height;
      this.v = {};
    }
    variant(flip, white) {
      const k = (flip ? 1 : 0) | (white ? 2 : 0);
      if (!k) return this.c;
      let v = this.v[k];
      if (!v) {
        v = white ? IV.tint(this.c, '#ffffff') : this.c;
        if (flip) v = IV.flip(v);
        this.v[k] = v;
      }
      return v;
    }
    draw(ctx, x, y, flip, white) {
      const ax = flip ? this.w - this.ax : this.ax;
      ctx.drawImage(this.variant(flip, white), Math.round(x - ax), Math.round(y - this.ay));
    }
    // big sprites: a translucent white wash instead of a solid white silhouette
    drawHit(ctx, x, y, flip, on, a = 0.5) {
      this.draw(ctx, x, y, flip, false);
      if (!on) return;
      ctx.globalAlpha = a;
      this.draw(ctx, x, y, flip, true);
      ctx.globalAlpha = 1;
    }
  }
  IV.Spr = Spr;

  // ---------- 5x7 bitmap font ----------
  const F = {
    A: [14, 17, 17, 31, 17, 17, 17], B: [30, 17, 17, 30, 17, 17, 30], C: [14, 17, 16, 16, 16, 17, 14],
    D: [28, 18, 17, 17, 17, 18, 28], E: [31, 16, 16, 30, 16, 16, 31], F: [31, 16, 16, 30, 16, 16, 16],
    G: [14, 17, 16, 23, 17, 17, 15], H: [17, 17, 17, 31, 17, 17, 17], I: [14, 4, 4, 4, 4, 4, 14],
    J: [7, 2, 2, 2, 2, 18, 12], K: [17, 18, 20, 24, 20, 18, 17], L: [16, 16, 16, 16, 16, 16, 31],
    M: [17, 27, 21, 21, 17, 17, 17], N: [17, 17, 25, 21, 19, 17, 17], O: [14, 17, 17, 17, 17, 17, 14],
    P: [30, 17, 17, 30, 16, 16, 16], Q: [14, 17, 17, 17, 21, 18, 13], R: [30, 17, 17, 30, 20, 18, 17],
    S: [15, 16, 16, 14, 1, 1, 30], T: [31, 4, 4, 4, 4, 4, 4], U: [17, 17, 17, 17, 17, 17, 14],
    V: [17, 17, 17, 17, 17, 10, 4], W: [17, 17, 17, 21, 21, 21, 10], X: [17, 17, 10, 4, 10, 17, 17],
    Y: [17, 17, 17, 10, 4, 4, 4], Z: [31, 1, 2, 4, 8, 16, 31],
    0: [14, 17, 19, 21, 25, 17, 14], 1: [4, 12, 4, 4, 4, 4, 14], 2: [14, 17, 1, 2, 4, 8, 31],
    3: [31, 2, 4, 2, 1, 17, 14], 4: [2, 6, 10, 18, 31, 2, 2], 5: [31, 16, 30, 1, 1, 17, 14],
    6: [6, 8, 16, 30, 17, 17, 14], 7: [31, 1, 2, 4, 8, 8, 8], 8: [14, 17, 17, 14, 17, 17, 14],
    9: [14, 17, 17, 15, 1, 2, 12],
    '!': [4, 4, 4, 4, 4, 0, 4], '?': [14, 17, 1, 2, 4, 0, 4], '.': [0, 0, 0, 0, 0, 12, 12],
    ',': [0, 0, 0, 0, 12, 4, 8], ':': [0, 12, 12, 0, 12, 12, 0], '-': [0, 0, 0, 31, 0, 0, 0],
    "'": [12, 4, 8, 0, 0, 0, 0], '/': [0, 1, 2, 4, 8, 16, 0], '+': [0, 4, 4, 31, 4, 4, 0],
    '=': [0, 0, 31, 0, 31, 0, 0], '(': [2, 4, 8, 8, 8, 4, 2], ')': [8, 4, 2, 2, 2, 4, 8],
    '>': [8, 4, 2, 1, 2, 4, 8], '<': [2, 4, 8, 16, 8, 4, 2], '*': [0, 10, 31, 31, 14, 4, 0],
    '#': [10, 10, 31, 10, 31, 10, 10], '%': [24, 25, 2, 4, 8, 19, 3], '"': [10, 10, 0, 0, 0, 0, 0],
  };
  IV.FONT = F;
  const glyphs = new Map();
  function glyph(ch, col, sh, s) {
    const key = ch + '|' + col + '|' + sh + '|' + s;
    let g = glyphs.get(key);
    if (g) return g;
    const rows = F[ch] || F['?'];
    const p = new Painter(5 * s + 2, 7 * s + 2);
    for (let y = 0; y < 7; y++) for (let x = 0; x < 5; x++) if (rows[y] & (16 >> x)) p.rect(1 + x * s, 1 + y * s, s, s, col);
    if (sh) p.outline(sh);
    g = p.canvas();
    glyphs.set(key, g);
    return g;
  }
  IV.textW = (s, sc) => String(s).length * 6 * (sc || 1) - (sc || 1);
  IV.text = function (ctx, str, x, y, col, o) {
    o = o || {};
    col = col || '#ffffff';
    const s = o.scale || 1;
    str = String(str).toUpperCase();
    const w = IV.textW(str, s);
    if (o.align === 'center') x -= Math.floor(w / 2);
    else if (o.align === 'right') x -= w;
    const sh = o.sh === undefined ? '#000000' : o.sh;
    for (let i = 0; i < str.length; i++) {
      const ch = str[i];
      if (ch !== ' ') ctx.drawImage(glyph(ch, col, sh, s), Math.round(x + i * 6 * s - 1), Math.round(y - 1));
    }
  };

  // Chrome-gradient bevelled logo text
  IV.logo = function (str, s, ramp, outline) {
    const W = IV.textW(str, s) + 10, H = 7 * s + 10;
    const p = new Painter(W, H);
    const n = ramp.length;
    for (let i = 0; i < str.length; i++) {
      const rows = F[str[i]];
      if (!rows) continue;
      for (let gy = 0; gy < 7; gy++)
        for (let gx = 0; gx < 5; gx++) {
          if (!(rows[gy] & (16 >> gx))) continue;
          for (let yy = 0; yy < s; yy++) {
            const t = (gy * s + yy) / (7 * s);
            p.rect(5 + (i * 6 + gx) * s, 5 + gy * s + yy, s, 1, ramp[Math.min(n - 1, Math.floor(t * n))]);
          }
        }
    }
    p.rim(IV.dk(ramp[n - 1], 0.4), '#ffffff');
    p.outline(outline || '#0a0c1c');
    p.outline(outline || '#0a0c1c');
    return p.canvas();
  };
})(window.IV);
