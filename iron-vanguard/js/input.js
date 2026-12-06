'use strict';
// Input: multi-touch virtual sticks + buttons (screen split in 2P), keyboard and gamepads.
(function (IV) {
  const I = (IV.Input = {});
  const mk = () => ({ l: 0, r: 0, u: 0, d: 0, jump: 0, fire: 0, jp: 0, fp: 0, _pj: 0, _pf: 0, latchJ: 0, latchF: 0 });
  I.p = [mk(), mk()];
  I.numPlayers = 1;
  I.touchUI = 'ontouchstart' in window || navigator.maxTouchPoints > 0;
  I.keys = {};
  I.menu = { up: 0, down: 0, left: 0, right: 0, ok: 0, back: 0, pause: 0 };
  I.pads = [];

  // keyboard clusters: A = WASD side, B = arrows side
  const KA = { KeyA: 'l', KeyD: 'r', KeyW: 'u', KeyS: 'd', KeyF: 'fire', KeyJ: 'fire', KeyG: 'jump', KeyK: 'jump', Space: 'jump' };
  const KB = {
    ArrowLeft: 'l', ArrowRight: 'r', ArrowUp: 'u', ArrowDown: 'd', KeyX: 'fire', KeyZ: 'jump',
    Comma: 'fire', Period: 'jump', Numpad1: 'fire', Numpad2: 'jump', Numpad0: 'jump', Slash: 'jump', ShiftRight: 'fire', ControlRight: 'fire',
  };
  const cl = [{}, {}];

  function onKey(e, down) {
    const c = e.code;
    if (KA[c] || KB[c] || c === 'Escape' || c === 'Enter' || c === 'KeyP') e.preventDefault();
    if (KA[c]) { if (down && !cl[0][KA[c]]) latch(0, KA[c]); cl[0][KA[c]] = down ? 1 : 0; }
    if (KB[c]) { if (down && !cl[1][KB[c]]) latch(1, KB[c]); cl[1][KB[c]] = down ? 1 : 0; }
    if (down && !e.repeat) {
      IV.Audio.init();
      if (c === 'ArrowUp' || c === 'KeyW') I.menu.up = 1;
      if (c === 'ArrowDown' || c === 'KeyS') I.menu.down = 1;
      if (c === 'ArrowLeft' || c === 'KeyA') I.menu.left = 1;
      if (c === 'ArrowRight' || c === 'KeyD') I.menu.right = 1;
      if (c === 'Enter' || c === 'Space' || c === 'KeyF' || c === 'KeyJ' || c === 'KeyX' || c === 'KeyZ' || c === 'NumpadEnter') I.menu.ok = 1;
      if (c === 'Escape' || c === 'Backspace') I.menu.back = 1;
      if (c === 'Escape' || c === 'KeyP' || c === 'Enter') I.menu.pause = 1;
      if (c === 'KeyM') IV.Audio.setMuted(!IV.Audio.muted);
      if (I.game && I.game.onKey) I.game.onKey(c);
    }
  }
  function clusterPlayer(k) { return I.numPlayers === 1 ? 0 : k; }
  function latch(k, act) {
    const pl = I.p[clusterPlayer(k)];
    if (act === 'jump') pl.latchJ = 1;
    if (act === 'fire') pl.latchF = 1;
  }

  // ---------- touch layout (CSS pixels) ----------
  I.layout = function () {
    const w = window.innerWidth, h = window.innerHeight, n = I.numPlayers;
    I.sw = w;
    I.sh = h;
    I.zones = [];
    const zw = w / n;
    for (let i = 0; i < n; i++) {
      const x0 = i * zw, x1 = x0 + zw;
      const bw = zw * 0.5;
      const r = IV.clamp(Math.min(bw * 0.21, h * 0.12), 24, 58);
      const jump = { x: x1 - r * 1.45, y: h - r * 2.55 - h * 0.03, r };
      const fire = { x: jump.x - r * 2.35, y: h - r * 1.45 - h * 0.03, r };
      const R = IV.clamp(Math.min(zw * 0.16, h * 0.15), 34, 80);
      I.zones.push({ player: i, x0, x1, split: x0 + zw * 0.5, jump, fire, R, home: { x: x0 + Math.max(R * 1.4, zw * 0.2), y: h - R * 1.5 - h * 0.03 } });
    }
    const pr = IV.clamp(h * 0.045, 16, 26);
    I.pauseBtn = { x: w / 2, y: pr + 6, r: pr };
    if (!I.sticks || I.sticks.length !== n) I.sticks = I.zones.map(() => ({ id: null, ox: 0, oy: 0, x: 0, y: 0 }));
    if (!I.btn || I.btn.length !== n) I.btn = I.zones.map(() => ({ fire: new Set(), jump: new Set() }));
    if (I.cv) {
      const dpr = Math.min(2, window.devicePixelRatio || 1);
      I.dpr = dpr;
      I.cv.width = Math.round(w * dpr);
      I.cv.height = Math.round(h * dpr);
    }
  };
  I.setPlayers = function (n) {
    I.numPlayers = n;
    I.sticks = null;
    I.btn = null;
    I.ptr.clear();
    I.layout();
  };

  I.ptr = new Map();
  function zoneAt(x) {
    for (const z of I.zones) if (x >= z.x0 && x < z.x1) return z;
    return I.zones[I.zones.length - 1];
  }
  function btnFor(z, x, y) {
    const df = Math.hypot(x - z.fire.x, y - z.fire.y), dj = Math.hypot(x - z.jump.x, y - z.jump.y);
    if (Math.abs(df - dj) < z.fire.r * 0.55 && Math.min(df, dj) < z.fire.r * 2.2) return 'both';
    return df < dj ? 'fire' : 'jump';
  }
  function setBtn(zi, id, which) {
    const b = I.btn[zi];
    const pl = I.p[zi];
    const wasF = b.fire.has(id), wasJ = b.jump.has(id);
    const f = which === 'fire' || which === 'both', j = which === 'jump' || which === 'both';
    if (f && !wasF) pl.latchF = 1;
    if (j && !wasJ) pl.latchJ = 1;
    if (f) b.fire.add(id); else b.fire.delete(id);
    if (j) b.jump.add(id); else b.jump.delete(id);
  }

  function onDown(e) {
    e.preventDefault();
    IV.Audio.init();
    if (e.pointerType === 'touch') I.touchUI = true;
    const x = e.clientX, y = e.clientY;
    const G = I.game;
    if (!G || G.state !== 'play') {
      const g = I.toGame(x, y);
      if (G && G.onTap) G.onTap(g.x, g.y);
      return;
    }
    const pb = I.pauseBtn;
    if (Math.hypot(x - pb.x, y - pb.y) < pb.r * 1.5) { G.pause(); return; }
    try { I.cv.setPointerCapture(e.pointerId); } catch (err) { /* ignore */ }
    const z = zoneAt(x), zi = z.player;
    if (G.onTouchPlayer && G.onTouchPlayer(zi)) return;
    if (x < z.split) {
      const s = I.sticks[zi];
      if (s.id !== null) return;
      s.id = e.pointerId;
      s.ox = x; s.oy = y; s.x = x; s.y = y;
      I.ptr.set(e.pointerId, { kind: 'stick', zi });
    } else {
      I.ptr.set(e.pointerId, { kind: 'btn', zi });
      setBtn(zi, e.pointerId, btnFor(z, x, y));
    }
  }
  function onMove(e) {
    const t = I.ptr.get(e.pointerId);
    if (!t) return;
    e.preventDefault();
    const x = e.clientX, y = e.clientY;
    const z = I.zones[t.zi];
    if (!z) return;
    if (t.kind === 'stick') {
      const s = I.sticks[t.zi];
      s.x = x; s.y = y;
      const dx = x - s.ox, dy = y - s.oy, d = Math.hypot(dx, dy);
      if (d > z.R) { s.ox = x - (dx / d) * z.R; s.oy = y - (dy / d) * z.R; }
    } else {
      setBtn(t.zi, e.pointerId, btnFor(z, x, y));
    }
  }
  function onUp(e) {
    const t = I.ptr.get(e.pointerId);
    if (!t) return;
    I.ptr.delete(e.pointerId);
    if (t.kind === 'stick') { const s = I.sticks[t.zi]; if (s && s.id === e.pointerId) s.id = null; }
    else if (I.btn[t.zi]) { I.btn[t.zi].fire.delete(e.pointerId); I.btn[t.zi].jump.delete(e.pointerId); }
  }
  I.clearTouches = function () {
    I.ptr.clear();
    if (I.sticks) for (const s of I.sticks) s.id = null;
    if (I.btn) for (const b of I.btn) { b.fire.clear(); b.jump.clear(); }
  };

  function stickDirs(zi) {
    const out = { l: 0, r: 0, u: 0, d: 0 };
    const s = I.sticks && I.sticks[zi], z = I.zones[zi];
    if (!s || s.id === null || !z) return out;
    const dx = s.x - s.ox, dy = s.y - s.oy;
    if (Math.hypot(dx, dy) < z.R * 0.28) return out;
    const deg = (Math.atan2(-dy, dx) * 180) / Math.PI;
    const ax = Math.abs(deg);
    if (ax < 67.5) out.r = 1;
    else if (ax > 112.5) out.l = 1;
    if (ax > 28 && ax < 152) { if (deg > 0) out.u = 1; else out.d = 1; }
    return out;
  }

  I.toGame = function (cx, cy) {
    const r = I.gameCanvas.getBoundingClientRect();
    return { x: ((cx - r.left) / r.width) * IV.W, y: ((cy - r.top) / r.height) * IV.H };
  };

  I.init = function (overlay, gameCanvas, game) {
    I.cv = overlay;
    I.cx = overlay.getContext('2d');
    I.gameCanvas = gameCanvas;
    I.game = game;
    overlay.addEventListener('pointerdown', onDown, { passive: false });
    overlay.addEventListener('pointermove', onMove, { passive: false });
    overlay.addEventListener('pointerup', onUp);
    overlay.addEventListener('pointercancel', onUp);
    overlay.addEventListener('contextmenu', (e) => e.preventDefault());
    window.addEventListener('keydown', (e) => onKey(e, true));
    window.addEventListener('keyup', (e) => onKey(e, false));
    window.addEventListener('blur', () => { cl[0] = {}; cl[1] = {}; I.clearTouches(); });
    I.layout();
  };

  // ---------- per-step update: merge sources, compute edges ----------
  const padPrev = [{}, {}, {}, {}];
  I.update = function () {
    const n = I.numPlayers;
    const pads = navigator.getGamepads ? navigator.getGamepads() : [];
    const pstate = [{}, {}];
    let pi = 0;
    for (let k = 0; k < pads.length; k++) {
      const gp = pads[k];
      if (!gp || !gp.connected) continue;
      const pl = n === 1 ? 0 : Math.min(pi, 1);
      const b = (i) => !!(gp.buttons[i] && gp.buttons[i].pressed);
      const ax = gp.axes[0] || 0, ay = gp.axes[1] || 0;
      const st = {
        l: b(14) || ax < -0.45, r: b(15) || ax > 0.45, u: b(12) || ay < -0.5, d: b(13) || ay > 0.5,
        jump: b(0) || b(1), fire: b(2) || b(3) || b(5) || b(7), start: b(9), sel: b(8),
      };
      const pp = padPrev[k];
      if (st.jump && !pp.jump) { I.p[pl].latchJ = 1; I.menu.ok = 1; }
      if (st.fire && !pp.fire) { I.p[pl].latchF = 1; I.menu.ok = 1; }
      if (st.start && !pp.start) { I.menu.pause = 1; I.menu.ok = 1; }
      if (st.u && !pp.u) I.menu.up = 1;
      if (st.d && !pp.d) I.menu.down = 1;
      if (st.l && !pp.l) I.menu.left = 1;
      if (st.r && !pp.r) I.menu.right = 1;
      if (st.sel && !pp.sel) I.menu.back = 1;
      padPrev[k] = st;
      for (const a of ['l', 'r', 'u', 'd', 'jump', 'fire']) pstate[pl][a] = pstate[pl][a] || st[a];
      if (st.l || st.r || st.u || st.d || st.jump || st.fire) I.lastPad = performance.now();
      pi++;
    }
    for (let i = 0; i < 2; i++) {
      const pl = I.p[i];
      const ka = n === 1 ? [cl[0], cl[1]] : [i === 0 ? cl[0] : cl[1]];
      const sd = i < n ? stickDirs(i) : {};
      const bt = I.btn && I.btn[i];
      for (const a of ['l', 'r', 'u', 'd']) pl[a] = (ka.some((c) => c[a]) || sd[a] || pstate[i][a]) ? 1 : 0;
      pl.jump = (ka.some((c) => c.jump) || (bt && bt.jump.size > 0) || pstate[i].jump) ? 1 : 0;
      pl.fire = (ka.some((c) => c.fire) || (bt && bt.fire.size > 0) || pstate[i].fire) ? 1 : 0;
      if (pl.l && pl.r) { pl.l = 0; pl.r = 0; }
      pl.jp = (pl.jump && !pl._pj) || pl.latchJ ? 1 : 0;
      pl.fp = (pl.fire && !pl._pf) || pl.latchF ? 1 : 0;
      pl._pj = pl.jump;
      pl._pf = pl.fire;
      pl.latchJ = 0;
      pl.latchF = 0;
    }
  };
  I.consumeMenu = function () {
    const m = Object.assign({}, I.menu);
    for (const k in I.menu) I.menu[k] = 0;
    return m;
  };

  // ---------- overlay drawing ----------
  const PCOL = ['80,150,255', '255,90,90'];
  function circle(ctx, x, y, r, fill, stroke, lw) {
    ctx.beginPath();
    ctx.arc(x, y, r, 0, Math.PI * 2);
    if (fill) { ctx.fillStyle = fill; ctx.fill(); }
    if (stroke) { ctx.lineWidth = lw || 2; ctx.strokeStyle = stroke; ctx.stroke(); }
  }
  I.draw = function (G) {
    const ctx = I.cx, dpr = I.dpr || 1;
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.clearRect(0, 0, I.cv.width, I.cv.height);
    if (!G || (G.state !== 'play' && G.state !== 'intro')) return;
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    const h = I.sh;
    const pb = I.pauseBtn;
    circle(ctx, pb.x, pb.y, pb.r, 'rgba(0,0,0,0.35)', 'rgba(255,255,255,0.55)', 2);
    ctx.fillStyle = 'rgba(255,255,255,0.8)';
    ctx.fillRect(pb.x - pb.r * 0.35, pb.y - pb.r * 0.4, pb.r * 0.22, pb.r * 0.8);
    ctx.fillRect(pb.x + pb.r * 0.13, pb.y - pb.r * 0.4, pb.r * 0.22, pb.r * 0.8);
    if (!I.touchUI) return;
    if (I.numPlayers === 2) {
      ctx.save();
      ctx.setLineDash([10, 10]);
      ctx.lineWidth = 3;
      ctx.strokeStyle = 'rgba(0,0,0,0.45)';
      ctx.beginPath(); ctx.moveTo(I.sw / 2 + 1, pb.y + pb.r + 6); ctx.lineTo(I.sw / 2 + 1, h); ctx.stroke();
      ctx.lineWidth = 2;
      ctx.strokeStyle = 'rgba(255,255,255,0.7)';
      ctx.beginPath(); ctx.moveTo(I.sw / 2, pb.y + pb.r + 6); ctx.lineTo(I.sw / 2, h); ctx.stroke();
      ctx.restore();
    }
    const fs = Math.round(IV.clamp(h * 0.028, 10, 15));
    ctx.font = `bold ${fs}px monospace`;
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    for (const z of I.zones) {
      const pc = PCOL[z.player];
      const s = I.sticks[z.player];
      const active = s.id !== null;
      const bx = active ? s.ox : z.home.x, by = active ? s.oy : z.home.y;
      circle(ctx, bx, by, z.R, `rgba(${pc},${active ? 0.16 : 0.08})`, `rgba(255,255,255,${active ? 0.5 : 0.28})`, 2);
      let kx = bx, ky = by;
      if (active) { kx = s.x; ky = s.y; }
      circle(ctx, kx, ky, z.R * 0.45, `rgba(${pc},${active ? 0.55 : 0.3})`, 'rgba(255,255,255,0.6)', 2);
      if (!active) {
        ctx.fillStyle = 'rgba(255,255,255,0.45)';
        ctx.fillText(I.numPlayers === 2 ? `P${z.player + 1} MOVE` : 'MOVE', bx, by - z.R - fs);
      }
      const b = I.btn[z.player];
      const pl = I.p[z.player];
      ctx.lineWidth = z.fire.r * 0.9;
      ctx.lineCap = 'round';
      ctx.strokeStyle = 'rgba(255,255,255,0.06)';
      ctx.beginPath(); ctx.moveTo(z.fire.x, z.fire.y); ctx.lineTo(z.jump.x, z.jump.y); ctx.stroke();
      for (const [nm, bt] of [['FIRE', z.fire], ['JUMP', z.jump]]) {
        const on = nm === 'FIRE' ? b.fire.size > 0 || pl.fire : b.jump.size > 0 || pl.jump;
        circle(ctx, bt.x, bt.y, bt.r, on ? `rgba(${pc},0.6)` : 'rgba(0,0,0,0.3)', `rgba(255,255,255,${on ? 0.9 : 0.5})`, 2.5);
        ctx.fillStyle = `rgba(255,255,255,${on ? 1 : 0.75})`;
        ctx.fillText(nm, bt.x, bt.y);
      }
    }
  };
})(window.IV);
