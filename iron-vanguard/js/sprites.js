'use strict';
// Procedural 16-bit style sprites: soldiers, enemies, bosses, bullets, pickups, explosions.
(function (IV) {
  const S = (IV.Sprites = {});
  const P = IV.Painter, Spr = IV.Spr;

  const R = (S.R = {
    steel: ['#10141f', '#1e2638', '#313e58', '#4a5c7c', '#6d84a6', '#9fb4d0', '#d4e2f2'],
    dsteel: ['#0a0c14', '#151a28', '#222a3e', '#323e58', '#465676', '#62769a'],
    olive: ['#161a0e', '#262e18', '#3a4626', '#526238', '#6e8050', '#94a874', '#c4d4a0'],
    rust: ['#240e06', '#44180c', '#6c2a14', '#96441e', '#c0642c', '#e08c48', '#f6c08c'],
    fire: ['#3a0806', '#7a1408', '#c8300c', '#f47018', '#fcb428', '#fff0a0', '#ffffff'],
    red: ['#2a0408', '#5a0a10', '#9a1418', '#d82828', '#ff5a48', '#ffa898', '#ffffff'],
    flesh: ['#1a0818', '#361030', '#5a1a4e', '#862a6e', '#b44a8e', '#e07ab4', '#ffc0e0'],
    acid: ['#061a08', '#0e3610', '#1a6018', '#2e9426', '#5cc83c', '#a4f070', '#e8ffc8'],
    chitin: ['#0c0814', '#1a1228', '#2c2040', '#42325c', '#5e4a7e', '#8670a6', '#b8a6d6'],
    bone: ['#2a2018', '#4a3c2c', '#76664a', '#a29270', '#cabc9a', '#ece2c8', '#ffffff'],
    gold: ['#2e1a04', '#5a360a', '#946010', '#cc9418', '#f2c438', '#fff0a0'],
    tan: ['#2a1e10', '#4a3a22', '#6e5a38', '#968058', '#bca67c', '#e0d0a8'],
    cyan: ['#04202c', '#084058', '#107088', '#20a8c8', '#60e0f0', '#d0fcff'],
  });

  S.PAL = {
    p1: {
      skin: '#f4b88c', skinD: '#b8704a', skinL: '#ffdcbc', hair: '#2a1a12', band: '#f03c3c', bandD: '#a01c1c',
      vest: '#3a74dc', vestD: '#1c3a8a', vestL: '#88b8fc', pants: '#2a427e', pantsD: '#18264e', pantsL: '#5072bc',
      boot: '#4a3020', bootL: '#80603c', belt: '#5a3a20', outline: '#08060e',
    },
    p2: {
      skin: '#e2a274', skinD: '#a26038', skinL: '#ffcca4', hair: '#3a2010', band: '#fcd030', bandD: '#b08010',
      vest: '#dc3c3c', vestD: '#801c24', vestL: '#ff8a78', pants: '#62302a', pantsD: '#3a1a18', pantsL: '#9a5244',
      boot: '#3a2a20', bootL: '#6a5038', belt: '#3a2618', outline: '#08060e',
    },
    trooper: {
      helmet: true, helm: '#6c7a5c', helmD: '#3e4834', helmL: '#a8b88c', mask: '#22261e', visor: '#ff3a2a',
      skin: '#4c5840', skinD: '#2c3426', skinL: '#6e7c5c', vest: '#5c6a4c', vestD: '#343c2a', vestL: '#8c9c72',
      pants: '#464e3c', pantsD: '#2a3024', pantsL: '#6c765a', boot: '#1e1a16', bootL: '#3e3830', belt: '#24201a', outline: '#06060a',
    },
    sniper: {
      helmet: true, helm: '#5a6680', helmD: '#323a4c', helmL: '#8e9ab4', mask: '#1c1e26', visor: '#ffcc30',
      skin: '#424a5e', skinD: '#262a36', skinL: '#646e86', vest: '#4c566e', vestD: '#2a3040', vestL: '#7884a0',
      pants: '#363e50', pantsD: '#20242e', pantsL: '#58627a', boot: '#16161c', bootL: '#34343e', belt: '#1a1a20', outline: '#06060a',
    },
    mutant: {
      helmet: true, helm: '#6a3a6e', helmD: '#3a1c40', helmL: '#a46aa8', mask: '#1e1022', visor: '#80ff60',
      skin: '#7a5a88', skinD: '#4a3456', skinL: '#a888b4', vest: '#5a2c50', vestD: '#341830', vestL: '#8c5280',
      pants: '#3c1e3a', pantsD: '#221022', pantsL: '#643a5e', boot: '#160c16', bootL: '#342234', belt: '#1a0e1a', outline: '#06040a',
    },
  };

  // ---------- soldiers (players + enemy troopers), facing right, anchor = feet ----------
  const FW = 48, FH = 54, AX = 24, AY = 50;
  const GUN = (S.GUN = {
    f: { g: [3, -18], d: [1, 0] },
    uf: { g: [3, -20], d: [0.7071, -0.7071] },
    u: { g: [5, -23], d: [0, -1] },
    df: { g: [3, -17], d: [0.7071, 0.7071] },
  });
  const RUN = [
    [[4, -8], [7, -2], [-3, -7], [-7, -3]],
    [[3, -7], [3, 0], [-1, -8], [-5, -5]],
    [[1, -7], [-1, 0], [3, -9], [1, -5]],
    [[-3, -7], [-7, -3], [4, -8], [7, -2]],
    [[-1, -8], [-5, -5], [3, -7], [3, 0]],
    [[3, -9], [1, -5], [1, -7], [-1, 0]],
  ];
  const BOB = [0, -1, 0, 0, -1, 0];
  const STAND = [[2, -7], [3, 0], [-2, -7], [-3, 0]];
  const FALL = [[4, -9], [2, -4], [-1, -8], [-4, -4]];

  function limb(p, pts, t, c, d, l) {
    const q = new P(p.w, p.h);
    for (let i = 0; i < pts.length - 1; i++) q.line(pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1], c, t);
    if (d || l) q.rim(d, l);
    p.blit(q);
  }
  S.limb = limb;
  const elbow = (a, b, up) => [(a[0] + b[0]) / 2 + (up ? 2 : 1), (a[1] + b[1]) / 2 + (up ? 1 : 2)];

  function boot(p, f, C, flat) {
    const x = Math.round(f[0]), y = Math.round(f[1]);
    if (flat) { p.rect(x - 1, y - 2, 2, 3, C.boot); p.px(x - 1, y - 2, C.bootL); return; }
    p.rect(x - 1, y - 2, 5, 2, C.boot);
    p.rect(x - 1, y - 2, 4, 1, C.bootL);
  }
  function head(p, c, C, frame) {
    const hx = Math.round(c[0]), hy = Math.round(c[1]);
    if (C.helmet) {
      p.rect(hx - 3, hy - 4, 6, 4, C.helm);
      p.rect(hx - 2, hy - 5, 4, 1, C.helm);
      p.rect(hx - 2, hy - 5, 2, 1, C.helmL);
      p.px(hx - 3, hy - 4, C.helmL);
      p.px(hx - 2, hy - 4, C.helmL);
      p.rect(hx - 3, hy - 1, 6, 1, C.helmD);
      p.rect(hx - 2, hy, 5, 2, C.mask);
      p.rect(hx, hy - 2, 3, 1, C.visor);
      p.px(hx + 2, hy - 2, '#ffffff');
      return;
    }
    p.rect(hx - 2, hy - 3, 5, 6, C.skin);
    p.px(hx + 3, hy, C.skin);
    p.rect(hx - 2, hy + 2, 4, 1, C.skinD);
    p.rect(hx - 3, hy - 4, 5, 2, C.hair);
    p.rect(hx - 3, hy - 2, 1, 3, C.hair);
    p.rect(hx - 3, hy - 2, 6, 1, C.band);
    const fl = frame & 1;
    p.px(hx - 4, hy - 2, C.band);
    p.px(hx - 5, hy - 1 - fl, C.band);
    p.px(hx - 6, hy - 1, C.bandD);
    p.px(hx - 7, hy - fl, C.bandD);
    p.px(hx + 1, hy - 1, '#140c0c');
  }
  function gun(p, g, d) {
    const q = new P(p.w, p.h);
    const e = [g[0] + d[0] * 12, g[1] + d[1] * 12], s = [g[0] - d[0] * 3, g[1] - d[1] * 3];
    q.line(s[0], s[1], g[0], g[1], '#3e3a40', 2);
    q.line(g[0], g[1], e[0], e[1], '#5c6474', 2);
    q.rim('#22262e', '#b0bacc');
    const n = [-d[1], d[0]];
    q.line(g[0] + d[0] * 4, g[1] + d[1] * 4, g[0] + d[0] * 4 + n[0] * 3, g[1] + d[1] * 4 + n[1] * 3, '#30343e', 2);
    p.blit(q);
    p.px(Math.round(e[0] + d[0]), Math.round(e[1] + d[1]), '#e0e4f0');
  }

  function genSpin(C, k) {
    const q = new P(28, 28);
    limb(q, [[9, 18], [11, 9]], 6, C.vest, C.vestD, C.vestL);
    limb(q, [[11, 19], [19, 13]], 4, C.pants, C.pantsD, C.pantsL);
    limb(q, [[19, 13], [16, 21]], 4, C.pants, C.pantsD, C.pantsL);
    q.rect(13, 21, 5, 3, C.boot);
    q.rect(13, 21, 4, 1, C.bootL);
    if (C.helmet) { q.rect(13, 3, 7, 6, C.helm); q.rect(16, 5, 4, 1, C.visor); }
    else { q.rect(14, 3, 6, 6, C.skin); q.rect(13, 3, 7, 2, C.hair); q.rect(13, 5, 7, 1, C.band); q.px(12, 6, C.band); q.px(18, 6, '#140c0c'); }
    limb(q, [[12, 10], [18, 15]], 3, C.skin, C.skinD, C.skinL);
    q.outline(C.outline);
    const c0 = q.canvas();
    const [c, x] = IV.canvas(28, 28);
    x.translate(14, 14);
    x.rotate((k * Math.PI) / 2);
    x.drawImage(c0, -14, -14);
    return new Spr(c, 14, 29);
  }

  function genSoldier(C, state, frame, aim) {
    if (state === 'spin') return genSpin(C, frame);
    const p = new P(FW, FH);
    const at = (x, y) => [AX + x, AY + y];
    if (state === 'prone' || state === 'dead') {
      const dead = state === 'dead';
      limb(p, [at(-5, -4), at(-10, -4), at(-14, -4)], 3, C.pantsD, IV.dk(C.pantsD, 0.4), C.pants);
      boot(p, at(-15, -3), C, true);
      limb(p, [at(-5, -2), at(-10, -2), at(-15, -2)], 3, C.pants, C.pantsD, C.pantsL);
      boot(p, at(-16, -1), C, true);
      limb(p, [at(-5, -3), at(3, -4)], 5, C.vest, C.vestD, C.vestL);
      p.rect(AX - 6, AY - 5, 2, 5, C.belt);
      if (dead) {
        limb(p, [at(1, -5), at(5, -9), at(8, -10)], 2, C.skin, C.skinD, C.skinL);
        limb(p, [at(2, -2), at(7, -1)], 2, C.skinD);
        head(p, at(8, -4), C, 0);
      } else {
        limb(p, [at(1, -5), at(5, -6), at(8, -4)], 2, C.skinD);
        head(p, at(8, -6), C, frame);
        gun(p, at(7, -4), [1, 0]);
        limb(p, [at(3, -4), at(8, -2), at(13, -4)], 2, C.skin, C.skinD, C.skinL);
      }
    } else {
      const bob = state === 'run' ? BOB[frame % 6] : 0;
      const legs = state === 'run' ? RUN[frame % 6] : state === 'fall' ? FALL : STAND;
      const hip = [0, -14 + bob], sh = [1, -22 + bob], hd = [2, -27 + bob];
      const G = GUN[aim] || GUN.f;
      const g = [G.g[0], G.g[1] + bob], d = G.d;
      const rear = [g[0] + d[0], g[1] + d[1]], fore = [g[0] + d[0] * 6, g[1] + d[1] * 6];
      const up = aim === 'u' || aim === 'uf';
      const fs = [sh[0] - 1, sh[1] + 1];
      limb(p, [at(...fs), at(...elbow(fs, rear, up)), at(...rear)], 2, C.skinD);
      limb(p, [at(...hip), at(...legs[2]), at(...legs[3])], 3, C.pantsD, IV.dk(C.pantsD, 0.4), C.pants);
      boot(p, at(...legs[3]), C);
      limb(p, [at(...hip), at(...sh)], 5, C.vest, C.vestD, C.vestL);
      p.rect(AX + hip[0] - 2, AY + hip[1] - 1, 5, 2, C.belt);
      p.px(AX + hip[0] + 1, AY + hip[1] - 1, '#e8c040');
      limb(p, [at(hip[0] + 1, hip[1]), at(...legs[0]), at(...legs[1])], 3, C.pants, C.pantsD, C.pantsL);
      boot(p, at(...legs[1]), C);
      head(p, at(...hd), C, frame);
      gun(p, at(...g), d);
      const ns = [sh[0] + 1, sh[1] + 1];
      limb(p, [at(...ns), at(...elbow(ns, fore, up)), at(...fore)], 2, C.skin, C.skinD, C.skinL);
    }
    p.outline(C.outline);
    return new Spr(p.canvas(), AX, AY);
  }

  const scache = new Map();
  S.soldier = function (pal, state, frame, aim) {
    frame = frame | 0;
    aim = aim || 'f';
    const key = pal + state + frame + aim;
    let s = scache.get(key);
    if (!s) {
      s = genSoldier(S.PAL[pal], state, frame, aim);
      scache.set(key, s);
    }
    return s;
  };
  S.muzzle = function (state, aim, frame) {
    if (state === 'prone') return [20, -4];
    const G = GUN[aim] || GUN.f;
    const bob = state === 'run' ? BOB[(frame | 0) % 6] : 0;
    return [G.g[0] + G.d[0] * 13, G.g[1] + G.d[1] * 13 + bob];
  };

  // ---------- explosions ----------
  const ecache = {};
  S.exp = function (size, f) {
    const k = size + '_' + f;
    return ecache[k] || (ecache[k] = genExp(size, f));
  };
  function genExp(N, f) {
    const p = new P(N, N), c = N / 2, prog = f / 7;
    const rr = IV.rng(N * 7 + 3);
    const blobs = [[0, 0, 0.75]];
    for (let i = 0; i < 5; i++) {
      const a = rr() * 6.283, dd = 0.3 + rr() * 0.3;
      blobs.push([Math.cos(a) * dd, Math.sin(a) * dd, 0.4 + rr() * 0.22]);
    }
    const Rr = (c - 1) * (0.35 + 0.65 * Math.sqrt(prog));
    const cols = ['#ffffff', '#fff2a8', '#ffd040', '#ff9020', '#e04810', '#9a2010', '#4a1810'];
    const smoke = ['#5e4e4a', '#40343a', '#2a2228'];
    for (let y = 0; y < N; y++)
      for (let x = 0; x < N; x++) {
        const nx = (x + 0.5 - c) / Rr, ny = (y + 0.5 - c) / Rr;
        let h = -1;
        for (const b of blobs) {
          const dx = nx - b[0], dy = ny - b[1];
          const v = 1 - Math.sqrt(dx * dx + dy * dy) / b[2];
          if (v > h) h = v;
        }
        h += (IV.vnoise(x * 0.3 + f * 1.7, y * 0.3, N) - 0.5) * 0.45;
        if (h <= 0) continue;
        const T = h * (1.5 - prog * 1.35) + (IV.bayer(x, y) - 0.5) * 0.12;
        let col;
        if (T > 1.0) col = cols[0];
        else if (T > 0.8) col = cols[1];
        else if (T > 0.6) col = cols[2];
        else if (T > 0.42) col = cols[3];
        else if (T > 0.26) col = cols[4];
        else if (T > 0.14) col = cols[5];
        else {
          if (prog > 0.5 && IV.hash(x, y, f) < (prog - 0.5) * 1.6) continue;
          col = prog > 0.45 ? smoke[Math.min(2, Math.max(0, Math.floor((0.14 - T) * 20)))] : cols[6];
        }
        p.px(x, y, col);
      }
    return new Spr(p.canvas(), c, c);
  }

  // ---------- generic small sprites ----------
  function spr(w, h, ax, ay, fn, outline) {
    const p = new P(w, h);
    fn(p);
    if (outline) p.outline(outline);
    return new Spr(p.canvas(), ax, ay);
  }
  S.PICK_COL = { S: '#e83030', L: '#30b8f0', F: '#ff8020', H: '#40d040', B: '#b060ff' };
  S.PICK_NAME = { S: 'SPREAD', L: 'LASER', F: 'FLAME', H: 'HOMING', B: 'SHIELD', N: 'RIFLE' };

  function genPick(kind) {
    const col = S.PICK_COL[kind];
    return spr(26, 16, 13, 16, (p) => {
      const wing = '#dcdcec', wingD = '#8a8aa0';
      p.poly([[1, 4], [8, 5], [8, 12], [2, 10]], wing);
      p.poly([[25, 4], [18, 5], [18, 12], [24, 10]], wing);
      p.line(3, 7, 7, 8, wingD); p.line(3, 9, 7, 10, wingD);
      p.line(23, 7, 19, 8, wingD); p.line(23, 9, 19, 10, wingD);
      p.shade(13, 8, 7.5, 7.5, R.gold);
      p.shade(13, 8, 5.5, 5.5, [IV.dk(col, 0.6), IV.dk(col, 0.3), col, IV.lt(col, 0.3), IV.lt(col, 0.6)]);
      const rows = IV.FONT[kind];
      for (let y = 0; y < 7; y++) for (let x = 0; x < 5; x++) if (rows[y] & (16 >> x)) p.px(12 + x, 6 + y, IV.dk(col, 0.7));
      for (let y = 0; y < 7; y++) for (let x = 0; x < 5; x++) if (rows[y] & (16 >> x)) p.px(11 + x, 5 + y, '#ffffff');
    }, '#120a10');
  }

  function genTurret(i) {
    const th = -Math.PI + (i * Math.PI) / 8, dx = Math.cos(th), dy = Math.sin(th);
    return spr(40, 30, 20, 30, (p) => {
      const cx = 20, cy = 20;
      const q = new P(40, 30);
      q.line(cx, cy, cx + dx * 15, cy + dy * 15, '#4a5c7c', 4);
      q.rim('#1e2638', '#9fb4d0');
      p.blit(q);
      p.ellipse(cx + dx * 15, cy + dy * 15, 2.5, 2.5, '#313e58');
      p.px(cx + dx * 16, cy + dy * 16, '#05060a');
      p.shade(cx, cy + 2, 12, 10, R.steel);
      p.rect(cx - 4, cy - 1, 8, 2, '#0c0e16');
      p.rect(cx - 3, cy - 1, 6, 1, '#ff5030');
      p.rect(3, 25, 34, 5, '#262f44');
      p.rect(3, 25, 34, 1, '#5c6e90');
      for (const bx of [6, 13, 27, 34]) p.px(bx, 27, '#a8b8d0');
    }, '#06080e');
  }

  function genDrone(f) {
    return spr(22, 17, 11, 8, (p) => {
      p.rect(f ? 4 : 1, 1, f ? 14 : 20, 1, '#c8d4e8');
      p.rect(10, 2, 2, 2, '#4a5c7c');
      p.shade(11, 8, 8, 5, R.steel);
      p.rect(4, 9, 14, 1, '#1e2638');
      p.shade(6, 8, 2.6, 2.6, R.red, { spec: '#ffffff' });
      p.rect(8, 13, 6, 2, '#262f44');
      p.rect(9, 15, 4, 1, f ? '#ffd040' : '#ff7020');
      p.rect(10, 16, 2, 1, f ? '#ff7020' : '#ffd040');
    }, '#06080e');
  }
  function genWasp(f) {
    return spr(26, 20, 12, 10, (p) => {
      if (f) p.poly([[10, 10], [5, 18], [15, 19], [14, 10]], '#c8b0ff70');
      else p.poly([[10, 9], [6, 0], [17, 1], [14, 9]], '#c8b0ff70');
      p.line(1 + 6, 12, 5, 16, '#2c2040');
      p.line(10, 12, 9, 16, '#2c2040');
      p.shade(18, 11, 6, 4, R.acid);
      for (const x of [16, 19, 22]) for (let y = 7; y < 16; y++) if (p.on(x, y)) p.px(x, y, '#142a10');
      p.line(24, 12, 25, 14, '#cabc9a');
      p.shade(11, 10, 4.5, 4, R.chitin);
      p.shade(5, 10, 3.5, 3.2, R.chitin);
      p.px(3, 9, '#ff3030'); p.px(4, 9, '#ff9080');
      p.line(2, 12, 1, 14, '#cabc9a');
    }, '#06040a');
  }
  function genCarrier(f) {
    return spr(28, 18, 14, 9, (p) => {
      p.poly([[9, 4], [13, 0], [18, 4]], '#6d84a6');
      p.poly([[9, 14], [13, 18], [18, 14]], '#6d84a6');
      p.shade(14, 9, 12, 6, R.steel);
      for (let y = 2; y < 16; y++)
        for (let x = 9; x < 18; x++) {
          if (!p.on(x, y)) continue;
          const sh = y < 7 ? 0.25 : y > 11 ? -0.25 : 0;
          const base = x < 12 ? '#d82828' : x < 15 ? '#f2f2f2' : '#d82828';
          p.px(x, y, sh > 0 ? IV.lt(base, sh) : sh < 0 ? IV.dk(base, -sh) : base);
        }
      p.rect(24, 8, 2, 2, f ? '#ffff70' : '#806020');
      p.rect(2, 8, 3, 2, '#1e2638');
    }, '#06080e');
  }
  function genCrate() {
    return spr(16, 16, 8, 16, (p) => {
      p.box(0, 1, 16, 15, '#5e6a3a', '#94a46a', '#2a3216');
      p.rect(1, 4, 14, 1, '#3e4824');
      p.rect(1, 11, 14, 1, '#3e4824');
      p.line(2, 13, 13, 5, '#46522a', 2);
      p.rect(6, 6, 4, 4, '#e8e0c0');
      p.rect(7, 5, 2, 6, '#e8e0c0');
      p.rect(5, 7, 6, 2, '#e8e0c0');
      p.rect(7, 7, 2, 2, '#c82828');
    }, '#0a0c06');
  }
  function genBug(f) {
    return spr(24, 16, 12, 16, (p) => {
      const lc = '#2c2040';
      if (f === 1) {
        for (let k = 0; k < 3; k++) { p.line(10 + k * 3, 10, 15 + k * 3, 13, lc); p.line(15 + k * 3, 13, 19 + k * 2, 15, lc); }
      } else {
        for (let k = 0; k < 3; k++) { p.line(8 + k * 4, 10, 6 + k * 5, 12, lc); p.line(6 + k * 5, 12, 7 + k * 5, 15, lc); }
      }
      p.shade(14, 9, 8, 5, R.chitin);
      p.shade(6, 9, 4, 3.4, R.chitin);
      p.px(12, 6, '#a4f070'); p.px(16, 7, '#a4f070'); p.px(19, 8, '#5cc83c'); p.px(13, 9, '#5cc83c');
      p.px(4, 8, '#ff3030'); p.px(6, 8, '#ff3030');
      p.line(3, 11, 1, 13, '#cabc9a'); p.line(5, 12, 3, 14, '#cabc9a');
    }, '#06040a');
  }
  function genNest(f) {
    const s = [0, 1.2, 0.5][f];
    return spr(34, 30, 17, 30, (p) => {
      p.shade(17, 18, 13 + s, 11 + s, R.flesh);
      const rr = IV.rng(77);
      for (let k = 0; k < 7; k++) {
        let x = 6 + rr() * 22, y = 10 + rr() * 16;
        for (let j = 0; j < 6; j++) { const nx = x + rr() * 4 - 2, ny = y + rr() * 3 - 1.5; if (p.on(nx, ny)) p.line(x, y, nx, ny, '#4a1240'); x = nx; y = ny; }
      }
      p.ellipse(17, 9 - s * 0.5, 5, 2.4, '#0e2a10');
      p.ellipse(17, 9 - s * 0.5, 3, 1.2, f === 1 ? '#e8ffc8' : '#a4f070');
      p.rect(3, 27, 28, 3, '#361030');
      p.rect(5, 26, 24, 1, '#5a1a4e');
    }, '#08040a');
  }
  function genEye(f) {
    const open = [0, 3, 7][f];
    return spr(28, 28, 14, 28, (p) => {
      p.shade(14, 24, 13, 7, R.flesh);
      const cx = 14, cy = 13, rr = 8;
      p.shade(cx, cy, rr, rr, ['#4a2030', '#a06070', '#e0b0b8', '#fff0f0', '#ffffff']);
      const lid = new P(28, 28);
      lid.shade(cx, cy, rr + 0.6, rr + 0.6, R.flesh);
      for (let y = 0; y < 28; y++)
        for (let x = 0; x < 28; x++) {
          if (!lid.on(x, y)) continue;
          if (y + 0.5 < cy - open || y + 0.5 > cy + open) p.px(x, y, lid.get(x, y));
        }
      if (open > 0) { p.line(cx - 7, cy - open, cx + 7, cy - open, '#ffc0e0'); p.line(cx - 6, cy + open, cx + 6, cy + open, '#5a1a4e'); }
      else p.line(cx - 7, cy, cx + 7, cy, '#361030');
    }, '#08040a');
  }
  function genEgg(f) {
    return spr(12, 14, 6, 14, (p) => {
      p.shade(6, 7 + (f ? 0.5 : 0), 4.6, 5.6, ['#2a1030', '#5a2060', '#8a4a90', '#b88ac0', '#e8d0f0']);
      p.line(4, 4, 5, 10, '#5a2060');
      p.line(8, 5, 7, 11, '#5a2060');
      p.px(6, 6, '#a4f070');
    }, '#08040a');
  }

  // ---------- tank (mid boss, facing left) ----------
  function genTankHull(f) {
    return spr(90, 40, 45, 40, (p) => {
      p.poly([[6, 26], [83, 26], [88, 31], [84, 38], [8, 38], [2, 32]], '#1e2026');
      for (const wx of [13, 26, 39, 52, 65, 78]) { p.shade(wx, 32, 5, 5, ['#14161c', '#2a2e38', '#464c5a', '#6a7282', '#a0a8b8']); p.px(wx, 32, '#0a0a0e'); }
      for (let x = 6; x < 84; x++) {
        const on = (x + f * 2) % 4 < 2;
        p.px(x, 26, on ? '#5a5e6a' : '#2a2c34');
        p.px(x, 38, on ? '#4a4e58' : '#1a1c22');
      }
      p.poly([[3, 25], [14, 12], [70, 12], [84, 18], [87, 26]], '#526238');
      p.vgrad(0, 12, 89, 25, ['#c4d4a0', '#94a874', '#6e8050', '#526238', '#3a4626']);
      p.rect(6, 22, 79, 5, '#3a4626');
      p.rect(6, 22, 79, 1, '#6e8050');
      for (let x = 10; x < 84; x += 8) p.px(x, 24, '#94a874');
      p.rect(0, 18, 6, 3, '#262e18');
      p.rect(0, 19, 3, 1, '#0c0e08');
      p.poly([[46, 20], [50, 13], [54, 20]], '#c82020');
      p.px(50, 15, '#ff8060');
      p.rect(78, 13, 5, 4, '#262e18');
      p.line(20, 14, 64, 14, '#c4d4a0');
    }, '#060804');
  }
  function genTankTurret(i) {
    const th = ((160 + i * 11) * Math.PI) / 180, dx = Math.cos(th), dy = Math.sin(th);
    return spr(64, 40, 38, 24, (p) => {
      const cx = 38, cy = 24;
      const q = new P(64, 40);
      q.line(cx, cy, cx + dx * 28, cy + dy * 28, '#526238', 4);
      q.rim('#262e18', '#a4b884');
      p.blit(q);
      p.ellipse(cx + dx * 28, cy + dy * 28, 3, 3, '#3a4626');
      p.px(cx + dx * 29, cy + dy * 29, '#0a0c06');
      p.line(cx + 10, cy - 6, cx + 15, cy - 22, '#2a2a2a');
      p.px(cx + 15, cy - 23, '#ff4040');
      p.poly([[cx - 14, cy + 7], [cx - 10, cy - 6], [cx + 12, cy - 7], [cx + 17, cy + 7]], '#526238');
      p.vgrad(cx - 14, cy - 7, cx + 17, cy + 7, ['#c4d4a0', '#94a874', '#6e8050', '#526238', '#3a4626']);
      p.ellipse(cx + 3, cy - 6, 5, 2, '#3a4626');
      p.rect(cx - 9, cy, 22, 1, '#262e18');
    }, '#060804');
  }

  // ---------- Siege Walker boss (facing left) ----------
  function genWalkerHull() {
    return spr(116, 64, 58, 64, (p) => {
      const pts = [[6, 30], [18, 10], [40, 4], [96, 4], [110, 14], [112, 44], [100, 58], [24, 58], [10, 46]];
      p.rect(98, 0, 5, 8, '#313e58');
      p.rect(104, 1, 4, 8, '#313e58');
      p.poly(pts, '#4a5c7c');
      p.vgrad(0, 2, 115, 58, ['#b8cae0', '#8ea6c8', '#6d84a6', '#4a5c7c', '#313e58', '#1e2638']);
      p.line(20, 14, 106, 14, '#1e2638');
      p.line(21, 15, 105, 15, '#9fb4d0');
      for (const sx of [56, 82]) { p.line(sx, 5, sx, 57, '#1e2638'); p.line(sx + 1, 5, sx + 1, 57, '#7d93b5'); }
      for (let x = 24; x <= 104; x += 8) { p.px(x, 19, '#d4e2f2'); p.px(x, 20, '#1e2638'); }
      for (let y = 49; y <= 56; y++) for (let x = 24; x <= 101; x++) if (p.on(x, y)) p.px(x, y, ((x + y) >> 2) & 1 ? '#f2c020' : '#1a1410');
      p.rect(24, 48, 78, 1, '#0c0e14');
      p.ellipse(36, 36, 13.5, 13.5, '#9fb4d0');
      p.ellipse(36, 36, 12, 12, '#120c14');
      p.poly([[14, 21], [24, 11], [44, 11], [42, 21]], '#0c0610');
      p.line(21, 15, 40, 15, '#ff3020');
      p.line(19, 17, 40, 17, '#a01810');
      for (let k = 0; k < 3; k++) { p.rect(88, 24 + k * 7, 16, 3, '#0c0610'); p.rect(90, 25 + k * 7, 12, 1, '#ff6020'); }
      for (let y = 4; y < 58; y++)
        for (let x = 6; x < 112; x++) {
          if (!p.on(x, y)) continue;
          if (IV.fbm(x * 0.09, y * 0.09, 5) > 0.68 && IV.bayer(x, y) > 0.35) p.px(x, y, '#2a2028');
        }
    }, '#06080e');
  }
  function genWalkerLeg(ph, far) {
    return spr(140, 68, 70, 66, (p) => {
      const hip = far ? [86, 2] : [52, 4];
      const offs = [[0, 0], [6, 0], [0, -9], [-6, 0], [0, 0]][ph];
      const ankle = [hip[0] - 4 + offs[0], hip[1] + 54 + offs[1]];
      const knee = [hip[0] + 12 + offs[0] * 0.4, hip[1] + 26 + offs[1] * 0.5];
      const ramp = far ? R.dsteel : R.steel;
      const b = far ? '#323e58' : '#4a5c7c', d = far ? '#151a28' : '#1e2638', l = far ? '#465676' : '#8ea6c8';
      limb(p, [hip, knee], 11, b, d, l);
      limb(p, [knee, ankle], 8, b, d, l);
      for (let k = 0.25; k < 0.8; k += 0.25) { const hx = hip[0] + (knee[0] - hip[0]) * k, hy = hip[1] + (knee[1] - hip[1]) * k; p.line(hx - 4, hy, hx + 4, hy, d); }
      p.line(knee[0] - 1, knee[1] + 5, ankle[0] + 1, ankle[1] - 4, far ? '#62769a' : '#b8cae0');
      p.shade(knee[0], knee[1], 7, 7, ramp);
      p.shade(ankle[0], ankle[1], 4.5, 4.5, ramp);
      const gy = ankle[1] + 7;
      p.poly([[ankle[0] - 4, ankle[1] - 2], [ankle[0] - 19, gy], [ankle[0] - 7, gy], [ankle[0] + 4, ankle[1] + 2]], b);
      p.poly([[ankle[0] + 1, ankle[1]], [ankle[0] + 12, gy], [ankle[0] + 4, gy]], d);
      p.line(ankle[0] - 4, ankle[1], ankle[0] - 17, gy - 1, l);
      p.rect(ankle[0] - 19, gy, 24, 1, d);
      if (!far) for (let y = 0; y < 68; y++) for (let x = 0; x < 140; x++) if (p.on(x, y) && y >= knee[1] - 1 && y <= knee[1] && Math.abs(x - knee[0]) < 4) p.px(x, y, '#f2c020');
    }, '#06080e');
  }
  function genWalkerCannon(i) {
    const th = ((130 + i * 10) * Math.PI) / 180, dx = Math.cos(th), dy = Math.sin(th), nx = -dy, ny = dx;
    return spr(80, 64, 44, 26, (p) => {
      const cx = 44, cy = 26;
      for (const s of [-3, 3]) {
        const q = new P(80, 64);
        q.line(cx + nx * s, cy + ny * s, cx + nx * s + dx * 30, cy + ny * s + dy * 30, '#4a5c7c', 4);
        q.rim('#1e2638', '#9fb4d0');
        p.blit(q);
        p.ellipse(cx + nx * s + dx * 31, cy + ny * s + dy * 31, 2.6, 2.6, '#10141f');
      }
      const q2 = new P(80, 64);
      q2.line(cx, cy, cx + dx * 14, cy + dy * 14, '#313e58', 11);
      q2.rim('#10141f', '#6d84a6');
      p.blit(q2);
      p.line(cx + dx * 4 + nx * 5, cy + dy * 4 + ny * 5, cx + dx * 4 - nx * 5, cy + dy * 4 - ny * 5, '#f2c020');
      p.shade(cx, cy, 8.5, 8.5, R.steel);
      p.px(cx - 2, cy - 2, '#ff4020');
    }, '#06080e');
  }
  function genWalkerPod(open) {
    return spr(42, 26, 21, 26, (p) => {
      p.poly([[3, 26], [5, 7], [11, 3], [39, 3], [39, 26]], '#4a5c7c');
      p.vgrad(0, 3, 41, 25, ['#b8cae0', '#8ea6c8', '#6d84a6', '#4a5c7c', '#313e58']);
      for (let k = 0; k < 4; k++) {
        const x = 11 + k * 7;
        p.ellipse(x + 1.5, 4.5, 3, 1.6, open ? '#ff9020' : '#10141f');
        if (open) p.px(x + 1, 4, '#ffff90');
      }
      for (let x = 7; x < 38; x++) for (let y = 15; y < 19; y++) p.px(x, y, ((x + y) >> 1) & 1 ? '#f2c020' : '#1a1410');
      p.rect(7, 21, 30, 1, '#1e2638');
    }, '#06080e');
  }
  function genCore(f) {
    return spr(24, 24, 12, 12, (p) => {
      const ramps = [R.red.slice(0, 5), R.red.slice(1, 6), R.red.slice(2, 7)];
      p.shade(12, 12, 10, 10, ramps[f], { spec: f === 2 ? '#ffffff' : null });
      p.rect(11, 5, 2, 14, f === 2 ? '#5a0a10' : '#2a0408');
      p.rect(10, 9, 4, 6, f === 2 ? '#5a0a10' : '#2a0408');
    });
  }

  // ---------- Hive Queen boss (facing left) ----------
  function genQueen(f) {
    return spr(140, 110, 70, 55, (p) => {
      for (const [hx, kx, fx] of [[56, 46, 38], [64, 60, 54], [72, 78, 84]]) {
        limb(p, [[hx, 58], [kx, 78], [fx, 96]], 3, '#2c2040', '#0c0814', '#5e4a7e');
        p.line(fx, 96, fx - 3, 99, '#cabc9a');
      }
      p.shade(98, 62, 32, 24, R.chitin);
      for (const k of [78, 90, 102, 114])
        for (let y = 36; y < 88; y++) {
          const x = Math.round(k + (y - 62) * 0.12 + Math.abs(y - 62) * 0.08);
          if (p.on(x, y)) { p.px(x, y, '#120c1e'); p.px(x + 1, y, '#5e4a7e'); }
        }
      p.shade(100, 75, 22, 10, R.acid.slice(2), { spec: '#ffffff' });
      p.poly([[126, 66], [139, 82], [123, 73]], '#cabc9a');
      p.shade(64, 48, 19, 16, R.chitin.slice(1));
      for (let a = -1.2; a < 1.2; a += 0.05) {
        const x = 64 + Math.cos(a - 1.57) * 14, y = 50 + Math.sin(a - 1.57) * 11;
        p.px(x, y, '#b8a6d6');
      }
      p.line(52, 40, 74, 38, '#1a1228');
      p.poly([[30, 45], [25, 31], [34, 43]], '#ece2c8');
      p.poly([[38, 43], [39, 29], [44, 44]], '#ece2c8');
      p.poly([[45, 42], [51, 33], [50, 44]], '#cabc9a');
      p.shade(36, 54, 14, 12, R.chitin);
      p.shade(29, 51, 5.5, 4.5, R.red, { spec: '#ffffff' });
      p.shade(40, 48, 4, 3.4, R.red, { spec: '#ffffff' });
      const o = f ? 4 : 0;
      limb(p, [[27, 61], [18, 64 + o], [13, 70 + o]], 3, '#cabc9a', '#76664a', '#ffffff');
      limb(p, [[31, 63], [25, 71 + o], [23, 77 + o]], 3, '#cabc9a', '#76664a', '#ffffff');
      p.rect(22, 60, 8, 3, f ? '#a4f070' : '#1a0818');
    }, '#06040a');
  }
  function genWings(f) {
    return spr(140, 110, 70, 55, (p) => {
      const sets = [
        [[60, 36], [72, 1], [120, 6], [106, 24], [74, 40]],
        [[60, 38], [102, 14], [138, 26], [112, 40], [72, 44]],
        [[60, 40], [100, 52], [126, 70], [96, 64], [70, 48]],
      ];
      const w = sets[f];
      p.poly(w, '#c8b0ff58');
      for (let i = 1; i < 4; i++) p.line(w[0][0], w[0][1], w[i][0], w[i][1], '#efe4ffa0');
      for (let i = 1; i < w.length; i++) { const a = w[i], b = w[(i + 1) % w.length]; p.line(a[0], a[1], b[0], b[1], '#efe4ffc0'); }
    });
  }

  // ---------- init: build static sprite sets ----------
  S.init = function () {
    S.b = {};
    S.b.n = spr(5, 5, 2.5, 2.5, (p) => { p.ellipse(2.5, 2.5, 2.5, 2.5, '#ff9a20'); p.ellipse(2.5, 2.5, 1.5, 1.5, '#fff6c0'); });
    S.b.s1 = spr(7, 7, 3.5, 3.5, (p) => { p.shade(3.5, 3.5, 3.5, 3.5, R.red.slice(2), { spec: '#ffffff' }); });
    S.b.s2 = spr(9, 9, 4.5, 4.5, (p) => { p.ellipse(4.5, 4.5, 4.5, 4.5, '#ff6a30'); p.shade(4.5, 4.5, 3.5, 3.5, R.red.slice(3), { spec: '#ffffff' }); });
    S.b.h = spr(10, 5, 5, 2.5, (p) => { p.rect(2, 1, 6, 3, '#c8ccd8'); p.rect(2, 1, 6, 1, '#ffffff'); p.rect(8, 1, 2, 3, '#ffd040'); p.rect(0, 0, 2, 5, '#6a7082'); });
    S.b.e = [0, 1].map((f) => spr(7, 7, 3.5, 3.5, (p) => { p.ellipse(3.5, 3.5, 3.5, 3.5, '#ff2a50'); p.ellipse(3.5, 3.5, 2, 2, f ? '#ffffff' : '#ffd0dc'); }));
    S.b.shell = spr(9, 9, 4.5, 4.5, (p) => { p.ellipse(4.5, 4.5, 4.5, 4.5, '#ff7020'); p.shade(4.5, 4.5, 3.5, 3.5, ['#401010', '#802010', '#c04018', '#ff8030', '#ffd080']); });
    S.b.acid = spr(8, 8, 4, 4, (p) => { p.shade(4, 4, 3.8, 3.8, R.acid.slice(1), { spec: '#ffffff' }); });
    S.b.bomb = spr(7, 9, 3.5, 4.5, (p) => { p.rect(2, 0, 3, 2, '#4a5c7c'); p.shade(3.5, 5, 3, 3.6, R.dsteel); p.px(4, 4, '#ff4040'); }, '#06080e');
    S.b.missile = spr(16, 7, 8, 3.5, (p) => { p.rect(3, 2, 9, 3, '#8ea6c8'); p.rect(3, 2, 9, 1, '#d4e2f2'); p.poly([[12, 1], [16, 3.5], [12, 6]], '#d82828'); p.poly([[3, 2], [0, 0], [1, 3]], '#4a5c7c'); p.poly([[3, 5], [0, 7], [1, 4]], '#4a5c7c'); }, '#06080e');
    S.b.wave = [0, 1].map((f) => spr(18, 14, 9, 14, (p) => {
      for (let x = 0; x < 18; x++) { const h = Math.round(6 + Math.sin((x + f * 3) * 0.7) * 3 + (x > 4 && x < 14 ? 4 : 0)); p.rect(x, 14 - h, 1, h, x % 3 === f ? '#fff0c0' : '#c8a070'); }
      p.rect(0, 12, 18, 2, '#8a6a48');
    }));
    S.flame = [5, 7, 9, 11, 13, 15].map((n, i) => spr(n + 2, n + 2, (n + 2) / 2, (n + 2) / 2, (p) => {
      const c = (n + 2) / 2;
      for (let y = 0; y < n + 2; y++)
        for (let x = 0; x < n + 2; x++) {
          const d = Math.hypot(x + 0.5 - c, y + 0.5 - c) / (n / 2) + (IV.hash(x, y, i) - 0.5) * 0.35;
          if (d > 1) continue;
          const T = 1 - d - i * 0.07 + (IV.bayer(x, y) - 0.5) * 0.15;
          p.px(x, y, T > 0.55 ? '#fffbe0' : T > 0.38 ? '#ffd040' : T > 0.2 ? '#ff8a20' : T > 0.05 ? '#e03c10' : '#8a1c0c');
        }
    }));
    S.muz = [0, 1].map((f) => spr(9, 9, 4.5, 4.5, (p) => {
      p.line(0, 4, 8, 4, '#ffd040'); p.line(4, 0, 4, 8, '#ffd040');
      if (f) { p.line(1, 1, 7, 7, '#ff9020'); p.line(1, 7, 7, 1, '#ff9020'); }
      p.ellipse(4.5, 4.5, 2.2, 2.2, '#ffffff');
    }));
    S.pick = {};
    for (const k of Object.keys(S.PICK_COL)) S.pick[k] = genPick(k);
    S.medal = ['#3a74dc', '#dc3c3c'].map((rc) => spr(8, 11, 0, 0, (p) => {
      p.poly([[1, 0], [3, 0], [4, 4], [3, 5]], rc); p.poly([[6, 0], [4, 0], [3, 4], [4, 5]], IV.dk(rc, 0.3));
      p.shade(4, 7.5, 3.2, 3.2, R.gold);
    }, '#000000'));
    S.turret = []; for (let i = 0; i <= 8; i++) S.turret.push(genTurret(i));
    S.drone = [genDrone(0), genDrone(1)];
    S.wasp = [genWasp(0), genWasp(1)];
    S.carrier = [genCarrier(0), genCarrier(1)];
    S.crate = genCrate();
    S.bug = [genBug(0), genBug(1)];
    S.nest = [genNest(0), genNest(1), genNest(2)];
    S.eye = [genEye(0), genEye(1), genEye(2)];
    S.egg = [genEgg(0), genEgg(1)];
    S.tankHull = [genTankHull(0), genTankHull(1)];
    S.tankTurret = []; for (let i = 0; i < 6; i++) S.tankTurret.push(genTankTurret(i));
    S.walker = {
      hull: genWalkerHull(),
      near: [0, 1, 2, 3, 4].map((k) => genWalkerLeg(k, false)),
      far: [0, 1, 2, 3, 4].map((k) => genWalkerLeg(k, true)),
      cannon: [0, 1, 2, 3, 4, 5, 6, 7].map(genWalkerCannon),
      pod: [genWalkerPod(false), genWalkerPod(true)],
      core: [0, 1, 2].map(genCore),
    };
    S.queen = { body: [genQueen(0), genQueen(1)], wings: [0, 1, 2].map(genWings) };
    for (const n of [16, 32, 48]) for (let f = 0; f < 8; f++) S.exp(n, f);
    for (const pal of ['p1', 'p2', 'trooper', 'sniper', 'mutant']) {
      for (let f = 0; f < 6; f++) S.soldier(pal, 'run', f, 'f');
      for (const a of ['f', 'u', 'uf']) S.soldier(pal, 'stand', 0, a);
    }
  };
})(window.IV);
