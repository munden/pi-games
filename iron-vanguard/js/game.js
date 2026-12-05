'use strict';
// Game state machine, camera, spawning, collisions, HUD and menus.
(function (IV) {
  const G = (IV.Game = {
    state: 'boot', t: 0, W: 384, H: 224, camX: 0, shake: 0, flashT: 0, loop: 0, stage: 0, numP: 1,
    players: [], enemies: [], pb: [], eb: [], fx: [], pickups: [], diff: 1, bs: 1, menuSel: 0, hi: 20000, godMode: false,
  });
  try { G.hi = +localStorage.getItem('iv_hi') || 20000; } catch (e) { /* ignore */ }
  const saveHi = () => { try { localStorage.setItem('iv_hi', String(G.hi)); } catch (e) { /* ignore */ } };
  const params = new URLSearchParams(location.search);

  G.init = function () {
    G.cv = document.getElementById('game');
    G.ctx = G.cv.getContext('2d');
    IV.Sprites.init();
    IV.Input.init(document.getElementById('touch'), G.cv, G);
    window.addEventListener('resize', G.resize);
    window.addEventListener('orientationchange', () => setTimeout(G.resize, 200));
    G.resize();
    G.titleBg = IV.Levels.bg(0);
    const chrome = ['#ffffff', '#e8f0ff', '#c4d4f4', '#90a8dc', '#5a70b0', '#3a4c8c', '#d8e4ff', '#a8bce8'];
    const fire = ['#fff8c0', '#ffe070', '#ffc040', '#ff9a20', '#f06a10', '#d04010', '#ffb040', '#e05010'];
    G.logo1 = IV.logo('IRON', 5, chrome);
    G.logo2 = IV.logo('VANGUARD', 4, fire, '#1a0604');
    G.logo1s = IV.tint(G.logo1, '#5a0c0c');
    G.logo2s = IV.tint(G.logo2, '#000000');
    document.addEventListener('visibilitychange', () => { if (document.hidden && G.state === 'play') G.pause(); });
    G.toTitle();
    if (params.has('s') || params.has('p')) {
      G.godMode = params.get('god') === '1';
      G.startGame(+params.get('p') || 1, Math.max(0, (+params.get('s') || 1) - 1));
      if (params.has('x')) G.debugX = +params.get('x');
    }
    let last = performance.now(), acc = 0;
    const STEP = 1000 / 60;
    const frame = (now) => {
      acc += Math.min(100, now - last);
      last = now;
      let n = 0;
      while (acc >= STEP && n < 4) { G.update(); acc -= STEP; n++; }
      if (n >= 4) acc = 0;
      G.render();
      IV.Input.draw(G);
      requestAnimationFrame(frame);
    };
    requestAnimationFrame(frame);
  };

  G.resize = function () {
    const w = window.innerWidth, h = window.innerHeight;
    let W = Math.round((224 * w) / h);
    W = IV.clamp(W, 256, 480);
    W -= W % 2;
    G.W = IV.W = W;
    G.cv.width = W;
    G.cv.height = 224;
    const sc = Math.min(w / W, h / 224);
    G.cv.style.width = Math.floor(W * sc) + 'px';
    G.cv.style.height = Math.floor(224 * sc) + 'px';
    G.ctx.imageSmoothingEnabled = false;
    IV.Input.layout();
  };

  // ======================= flow =======================
  G.toTitle = function () {
    G.state = 'title';
    G.menuSel = 0;
    G.godMode = false;
    IV.Audio.music('title');
    IV.Input.clearTouches();
    IV.Input.consumeMenu();
    saveHi();
  };
  G.startGame = function (n, stage) {
    IV.Audio.init();
    IV.Audio.play('select');
    G.numP = n;
    IV.Input.setPlayers(n);
    G.players = [];
    for (let i = 0; i < n; i++) G.players.push(new IV.Player(i));
    G.loop = 0;
    G.loadStage(stage || 0);
  };
  G.loadStage = function (i) {
    G.stage = i;
    G.level = IV.Levels.build(i);
    G.camX = 0;
    G.lockX = null;
    G.enemies = []; G.pb = []; G.eb = []; G.fx = []; G.pickups = [];
    G.spawnI = 0; G.lockI = 0;
    G.boss = null; G.bossSpawned = false; G.bossDead = false; G.clearT = 0; G.warnT = 0;
    G.godMode = params.get('god') === '1';
    for (const z of G.level.zones) z.timer = 40;
    G.diff = 1 + 0.3 * G.loop;
    G.bs = 1 + 0.15 * G.loop;
    for (const p of G.players) if (p.state !== 'out') p.state = 'wait';
    G.state = 'intro';
    G.introT = 0;
    IV.Audio.stopMusic();
    IV.Input.clearTouches();
  };
  G.beginPlay = function () {
    G.state = 'play';
    if (G.debugX) { G.camX = Math.min(G.debugX, G.level.width - G.W); while (G.spawnI < G.level.spawns.length && G.level.spawns[G.spawnI].x < G.camX + G.W) G.spawnI++; while (G.lockI < G.level.locks.length && G.level.locks[G.lockI].x < G.camX + G.W) G.lockI++; G.debugX = 0; }
    for (const p of G.players) if (p.state === 'wait') p.spawn(G.findSpawnX(G.camX + 40 + p.idx * 28));
    IV.Audio.music(G.level.music);
  };
  G.findSpawnX = function (x) {
    for (let d = 0; d < 200; d += 8) {
      for (const s of [1, -1]) {
        const xx = x + d * s;
        if (xx < G.camX + 12 || xx > G.camX + G.W - 12) continue;
        if (G.level.surfaces(xx).length && G.level.surfaces(xx + 6).length && G.level.surfaces(xx - 6).length) return xx;
      }
    }
    return x;
  };
  G.pause = function () {
    if (G.state !== 'play') return;
    G.state = 'paused';
    G.menuSel = 0;
    IV.Audio.duck(true);
    IV.Audio.play('pause');
    IV.Input.clearTouches();
  };
  G.resume = function () {
    G.state = 'play';
    IV.Audio.duck(false);
    IV.Input.consumeMenu();
    IV.Input.clearTouches();
  };
  G.toGameOver = function () {
    G.state = 'gameover';
    G.goT = 0;
    G.menuSel = 0;
    IV.Audio.music('over');
    saveHi();
  };
  G.continueGame = function () {
    for (const p of G.players) { p.lives = 3; p.score = 0; p.nextExtend = 20000; p.weapon = 'N'; p.state = 'wait'; }
    IV.Audio.play('select');
    G.loadStage(G.stage);
  };
  G.onBossDefeated = function () {
    G.bossDead = true;
    G.clearT = 0;
    G.godMode = true;
    for (const e of G.enemies) if (!e.boss && !e.dead) { e.dead = true; G.explode(e.center()[0], e.center()[1], 16); }
    G.eb.length = 0;
    IV.Audio.stopMusic();
  };
  G.nextLoop = function () {
    G.loop++;
    for (const p of G.players) if (p.state === 'out') { p.lives = 2; p.state = 'wait'; }
    G.loadStage(0);
  };
  G.nextStage = function () {
    saveHi();
    if (G.stage + 1 < IV.Levels.count) G.loadStage(G.stage + 1);
    else { G.state = 'ending'; G.endT = 0; IV.Audio.music('ending'); }
  };

  // ======================= update =======================
  G.update = function () {
    G.t++;
    IV.Input.update();
    switch (G.state) {
      case 'title': G.updateTitle(); break;
      case 'intro': G.updateIntro(); break;
      case 'play': G.updatePlay(); break;
      case 'paused': G.updatePaused(); break;
      case 'gameover': G.updateGameOver(); break;
      case 'ending': G.updateEnding(); break;
      default: break;
    }
  };
  G.updateTitle = function () {
    const m = IV.Input.consumeMenu();
    if (m.up || m.down) { G.menuSel ^= 1; IV.Audio.play('hit'); }
    if (m.ok) G.startGame(G.menuSel + 1);
  };
  G.updateIntro = function () {
    const m = IV.Input.consumeMenu();
    G.introT++;
    if (G.introT > 170 || (G.introT > 40 && m.ok)) G.beginPlay();
  };
  G.updatePaused = function () {
    const m = IV.Input.consumeMenu();
    if (m.up || m.down) { G.menuSel ^= 1; IV.Audio.play('hit'); }
    if (m.pause && !m.ok) G.resume();
    else if (m.ok) { if (G.menuSel === 0) G.resume(); else G.toTitle(); }
    else if (m.back) G.resume();
  };
  G.updateGameOver = function () {
    const m = IV.Input.consumeMenu();
    G.goT++;
    if (m.up || m.down) { G.menuSel ^= 1; IV.Audio.play('hit'); }
    if (m.ok && G.goT > 40) { if (G.menuSel === 0) G.continueGame(); else G.toTitle(); }
    if (G.goT > 60 * 10) G.toTitle();
  };
  G.updateEnding = function () {
    const m = IV.Input.consumeMenu();
    G.endT++;
    if ((m.ok && G.endT > 200) || G.endT > 60 * 20) G.nextLoop();
  };

  G.updatePlay = function () {
    const m = IV.Input.consumeMenu();
    if (m.pause) { G.pause(); return; }
    for (const p of G.players) {
      p.update(G);
      if (p.state === 'out') {
        const mate = G.players.find((q) => q !== p && q.lives > 0 && q.state !== 'out');
        if (mate && IV.Input.p[p.idx].jp) G.joinFrom(p, mate);
      }
    }
    G.updateCamera();
    G.runSpawns();
    for (const e of G.enemies) e.update();
    for (const b of G.pb) b.update(G);
    for (const b of G.eb) b.update(G);
    for (const k of G.pickups) k.update(G);
    for (const f of G.fx) f.update();
    G.collide();
    G.enemies = G.enemies.filter((e) => !e.dead);
    G.pb = G.pb.filter((b) => !b.dead);
    G.eb = G.eb.filter((b) => !b.dead);
    G.pickups = G.pickups.filter((k) => !k.dead);
    G.fx = G.fx.filter((f) => !f.dead);
    if (G.fx.length > 400) G.fx.splice(0, G.fx.length - 400);
    IV.Levels.updateAmbient(G.level, G.camX, G.t, G.W);
    if (G.warnT > 0) G.warnT--;
    if (G.shake > 0.3) G.shake *= 0.88; else G.shake = 0;
    if (G.flashT > 0) G.flashT--;
    if (G.bossDead) {
      G.clearT++;
      if (G.clearT === 80) IV.Audio.music('clear');
      if (G.clearT === 200) for (const p of G.players) if (p.state === 'normal') G.addScore(p, 10000 * (G.loop + 1));
      if (G.clearT > 420) G.nextStage();
    } else if (G.players.every((p) => p.state === 'out')) G.toGameOver();
  };
  G.joinFrom = function (p, mate) {
    mate.lives--;
    p.lives = 0;
    p.spawn(G.findSpawnX(mate.alive ? mate.x : G.camX + 50));
    IV.Audio.play('extend');
  };
  G.onTouchPlayer = function (zi) {
    const p = G.players[zi];
    if (p && p.state === 'out') {
      const mate = G.players.find((q) => q !== p && q.lives > 0 && q.state !== 'out');
      if (mate) { G.joinFrom(p, mate); return true; }
    }
    return false;
  };

  G.updateCamera = function () {
    const alive = G.players.filter((p) => p.state === 'normal');
    const maxAll = Math.max(0, G.level.width - G.W);
    if (alive.length) {
      let lead = -Infinity, trail = Infinity;
      for (const p of alive) { lead = Math.max(lead, p.x); trail = Math.min(trail, p.x); }
      let target = lead - G.W * 0.45;
      if (alive.length > 1) target = Math.min(target, trail - 14);
      let maxCam = maxAll;
      if (G.lockX != null) {
        if (G.enemies.some((e) => e.lock && !e.dead)) maxCam = Math.min(maxCam, G.lockX);
        else G.lockX = null;
      }
      if (target > G.camX) G.camX = Math.min(target, Math.max(G.camX, maxCam));
    }
    G.camX = Math.min(G.camX, maxAll);
  };

  G.runSpawns = function () {
    const L = G.level, edge = G.camX + G.W;
    while (G.spawnI < L.spawns.length && L.spawns[G.spawnI].x <= edge + 8) G.spawn(L.spawns[G.spawnI++]);
    while (G.lockI < L.locks.length && L.locks[G.lockI].x <= edge) { G.lockX = G.camX; G.lockI++; }
    if (G.bossSpawned) return;
    for (const z of L.zones) {
      if (edge < z.x0 || edge > z.x1) continue;
      if (--z.timer > 0) continue;
      z.timer = (z.every * IV.rnd(0.7, 1.3)) / G.diff;
      let n = 0;
      for (const e of G.enemies) if (e.zone === z) n++;
      if (n < z.max) G.spawnRunner(z);
    }
    if (G.camX >= L.width - G.W - 2) {
      G.bossSpawned = true;
      const b = IV.Enemies.create(L.boss, G, 0, 0, {});
      G.enemies.push(b);
      G.boss = b;
      G.warnT = 160;
      IV.Audio.play('alarm');
      IV.Audio.music('boss');
    }
  };
  G.spawn = function (s) {
    let y = s.o.y;
    if (y == null) {
      y = G.level.surfaceY(s.x, s.o.row != null ? s.o.row * 16 : 0);
      if (y == null) y = 176;
    }
    const e = IV.Enemies.create(s.type, G, s.x, y, s.o);
    if (e) G.enemies.push(e);
  };
  G.spawnRunner = function (z) {
    const side = z.both && Math.random() < 0.35 ? -1 : 1;
    const x = side > 0 ? G.camX + G.W + 10 : G.camX - 10;
    const ys = G.level.surfaces(x);
    if (!ys.length) return;
    const e = IV.Enemies.create(z.type, G, x, IV.pick(ys), { dir: -side });
    if (!e) return;
    e.zone = z;
    G.enemies.push(e);
  };

  // ======================= collisions =======================
  G.collide = function () {
    const en = G.enemies;
    for (const b of G.pb) {
      if (b.dead) continue;
      const bb = b.box();
      for (const e of en) {
        if (e.dead || e.dying) continue;
        if (b.hits && b.hits.has(e)) continue;
        let hb = null;
        for (const bx of e.boxes()) if (IV.overlap(bb, bx)) { hb = bx; break; }
        if (!hb) continue;
        if (hb.armor) {
          if (b.kind !== 'f' || Math.random() < 0.25) { G.fx.push(new IV.FX('hitflash', b.x, b.y, { life: 4 })); IV.Audio.play('clank'); }
          if (b.pierce && b.kind === 'f') b.hits.add(e);
          else b.dead = true;
        } else {
          e.hurt(b.dmg, b.owner, hb);
          G.fx.push(new IV.FX('hitflash', b.x, b.y, { life: 4 }));
          if (b.pierce) b.hits.add(e);
          else b.dead = true;
        }
        if (b.dead) break;
      }
    }
    for (const p of G.players) {
      if (p.state !== 'normal') continue;
      const hb = p.hurtbox();
      for (const b of G.eb) {
        if (b.dead || !IV.overlap(hb, b.box())) continue;
        if (p.shield > 0) { if (b.kind !== 'wave') { b.dead = true; G.burst(b.x, b.y, 3, ['#e0b0ff', '#ffffff']); } continue; }
        if (p.hit(G)) { if (b.kind !== 'wave') b.dead = true; break; }
      }
      if (p.state !== 'normal') continue;
      for (const e of en) {
        if (e.dead || e.dying || !e.touch) continue;
        let hit = false;
        for (const bx of e.touchBoxes()) if (IV.overlap(hb, bx)) { hit = true; break; }
        if (!hit) continue;
        if (p.shield > 0 && !e.boss && !e.showBar) e.hurt(99, p, null);
        else p.hit(G);
        if (p.state !== 'normal') break;
      }
      if (p.state !== 'normal') continue;
      for (const k of G.pickups) if (!k.dead && IV.overlap(hb, k.box())) { k.dead = true; G.collect(p, k.kind); }
    }
  };
  G.collect = function (p, kind) {
    if (kind === 'B') { p.shield = 600; IV.Audio.play('shield'); }
    else { p.weapon = kind; IV.Audio.play('power'); }
    G.addScore(p, 1000);
    G.fx.push(new IV.FX('text', p.x, p.y - 36, { txt: IV.Sprites.PICK_NAME[kind], life: 60, col: IV.Sprites.PICK_COL[kind] }));
  };

  // ======================= helpers used by entities =======================
  G.addScore = function (p, n) {
    if (!p || !(p instanceof IV.Player)) return;
    p.score += n;
    if (p.score >= p.nextExtend) {
      p.lives++;
      p.nextExtend += p.nextExtend < 50000 ? 30000 : 50000;
      IV.Audio.play('extend');
      G.fx.push(new IV.FX('text', p.x, p.y - 44, { txt: '1UP', life: 70 }));
    }
    if (p.score > G.hi) G.hi = p.score;
  };
  G.nearestPlayer = function (x, y) {
    let best = null, bd = Infinity;
    for (const p of G.players) {
      if (p.state !== 'normal') continue;
      const d = Math.abs(p.x - x) + Math.abs(p.y - y) * 0.5;
      if (d < bd) { bd = d; best = p; }
    }
    return best;
  };
  G.nearestEnemy = function (x, y) {
    let best = null, bd = Infinity;
    for (const e of G.enemies) {
      if (e.dead || e.dying || e instanceof IV.Enemies.Carrier) continue;
      const c = e.center();
      if (c[0] < G.camX - 8 || c[0] > G.camX + G.W + 8) continue;
      const d = Math.hypot(c[0] - x, c[1] - y);
      if (d < bd) { bd = d; best = e; }
    }
    return best;
  };
  G.eshot = function (x, y, vx, vy, kind) {
    G.eb.push(new IV.EBullet(x, y, vx, vy, kind || 'e'));
    IV.Audio.play('eshot');
  };
  G.aimShot = function (x, y, p, sp) {
    const a = Math.atan2(p.y - 12 - y, p.x - x);
    G.eshot(x, y, Math.cos(a) * sp * G.bs, Math.sin(a) * sp * G.bs);
  };
  G.explode = function (x, y, size) {
    size = size || 16;
    G.fx.push(new IV.FX('exp', x, y, { size, rate: size >= 48 ? 4 : 3 }));
    const n = size >= 32 ? 8 : 4;
    for (let i = 0; i < n; i++) G.fx.push(new IV.FX('spark', x, y, { vx: IV.rnd(-2.6, 2.6), vy: IV.rnd(-2.6, 2.6), life: IV.rndi(8, 16) }));
    if (size >= 32) for (let i = 0; i < 4; i++) G.fx.push(new IV.FX('chunk', x, y, { vx: IV.rnd(-2, 2), vy: IV.rnd(-3.6, -1), life: 40 }));
    IV.Audio.play(size >= 48 ? 'bigboom' : 'boom');
    G.shake = Math.max(G.shake, size >= 48 ? 5 : size >= 32 ? 2.5 : 1);
  };
  G.burst = function (x, y, n, cols) {
    for (let i = 0; i < n; i++) G.fx.push(new IV.FX('spark', x, y, { vx: IV.rnd(-2.2, 2.2), vy: IV.rnd(-2.6, 1.2), life: IV.rndi(8, 18), col: IV.pick(cols) }));
  };
  G.bigBlast = function (x, y, rx, ry, n) {
    for (let i = 0; i < n; i++) G.fx.push(new IV.FX('exp', x + IV.rnd(-rx / 2, rx / 2), y + IV.rnd(-ry / 2, ry / 2), { size: i % 3 === 0 ? 48 : 32, rate: 3, delay: i * 4 }));
    for (let i = 0; i < 10; i++) G.fx.push(new IV.FX('chunk', x, y, { vx: IV.rnd(-3, 3), vy: IV.rnd(-4.5, -1), life: 50 }));
    IV.Audio.play('bigboom');
    G.shake = 8;
    G.flashT = Math.max(G.flashT, 6);
  };

  // ======================= input from taps / keys =======================
  function inRect(x, y, r) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }
  G.titleButtons = function () {
    const W = G.W;
    return [{ x: W / 2 - 64, y: 128, w: 128, h: 20, label: '1 PLAYER' }, { x: W / 2 - 64, y: 154, w: 128, h: 20, label: '2 PLAYERS' }];
  };
  G.menuButtons = function (labels, y0) {
    const W = G.W;
    return labels.map((l, i) => ({ x: W / 2 - 56, y: y0 + i * 24, w: 112, h: 18, label: l }));
  };
  G.icons = function () { return { snd: { x: G.W - 26, y: G.state === 'paused' ? 204 : 4, w: 22, h: 16 }, fs: { x: 4, y: 4, w: 22, h: 16 } }; };
  G.onTap = function (x, y) {
    if (G.state === 'title') {
      const ic = G.icons();
      if (inRect(x, y, ic.snd)) { IV.Audio.setMuted(!IV.Audio.muted); return; }
      if (inRect(x, y, ic.fs)) { G.toggleFullscreen(); return; }
      const b = G.titleButtons();
      for (let i = 0; i < b.length; i++) if (inRect(x, y, b[i])) { G.menuSel = i; G.startGame(i + 1); return; }
    } else if (G.state === 'paused') {
      const b = G.menuButtons(['RESUME', 'QUIT'], 110);
      if (inRect(x, y, b[0])) G.resume();
      else if (inRect(x, y, b[1])) G.toTitle();
      else if (inRect(x, y, G.icons().snd)) IV.Audio.setMuted(!IV.Audio.muted);
    } else if (G.state === 'gameover') {
      if (G.goT < 40) return;
      const b = G.menuButtons(['CONTINUE', 'QUIT'], 128);
      if (inRect(x, y, b[0])) G.continueGame();
      else if (inRect(x, y, b[1])) G.toTitle();
    } else if (G.state === 'intro') {
      if (G.introT > 40) G.beginPlay();
    } else if (G.state === 'ending') {
      if (G.endT > 200) G.nextLoop();
    }
  };
  G.onKey = function (code) {
    if (G.state === 'title') {
      if (code === 'Digit1') G.startGame(1);
      else if (code === 'Digit2') G.startGame(2);
    }
  };
  G.toggleFullscreen = function () {
    const d = document;
    try {
      if (d.fullscreenElement || d.webkitFullscreenElement) { const pr = (d.exitFullscreen || d.webkitExitFullscreen).call(d); if (pr && pr.catch) pr.catch(() => {}); return; }
    } catch (e) { return; }
    {
      const el = d.documentElement;
      const req = el.requestFullscreen || el.webkitRequestFullscreen;
      if (req) {
        let pr = null;
        try { pr = req.call(el); } catch (e) { return; }
        if (pr && pr.then) pr.then(() => { if (screen.orientation && screen.orientation.lock) screen.orientation.lock('landscape').catch(() => {}); }).catch(() => {});
      }
    }
  };

  // ======================= rendering =======================
  G.render = function () {
    const c = G.ctx;
    c.setTransform(1, 0, 0, 1, 0, 0);
    c.globalAlpha = 1;
    switch (G.state) {
      case 'title': G.renderTitle(c); break;
      case 'intro': G.renderWorld(c, true); G.renderIntro(c); break;
      case 'play': G.renderWorld(c); G.renderHUD(c); G.renderPlayOverlay(c); break;
      case 'paused': G.renderWorld(c); G.renderHUD(c); G.renderPause(c); break;
      case 'gameover': G.renderWorld(c); G.renderHUD(c); G.renderGameOver(c); break;
      case 'ending': G.renderEnding(c); break;
      default: c.fillStyle = '#000'; c.fillRect(0, 0, G.W, 224);
    }
  };
  G.renderWorld = function (c, noActors) {
    const L = G.level, W = G.W, cam = Math.floor(G.camX);
    c.fillStyle = '#000';
    c.fillRect(0, 0, W, 224);
    let sx = 0, sy = 0;
    if (G.shake > 0.5) { sx = Math.round(IV.rnd(-G.shake, G.shake)); sy = Math.round(IV.rnd(-G.shake, G.shake)); }
    c.save();
    c.translate(sx, sy);
    IV.Levels.drawBg(c, L.bg, cam, G.t, W);
    IV.Levels.drawProps(c, L, cam, W);
    const sw = Math.min(W + 4, L.tiles.width - cam);
    if (sw > 0) c.drawImage(L.tiles, cam, 0, sw, 224, 0, 0, sw, 224);
    IV.Levels.drawPits(c, L, cam, G.t, W);
    if (!noActors) {
      for (const k of G.pickups) k.draw(c, cam);
      for (const e of G.enemies) if (e.boss) e.draw(c, cam);
      for (const e of G.enemies) if (!e.boss) e.draw(c, cam);
      for (const p of G.players) p.draw(c, cam);
      for (const b of G.pb) b.draw(c, cam);
      for (const b of G.eb) b.draw(c, cam, G.t);
      for (const f of G.fx) f.draw(c, cam);
    }
    IV.Levels.drawAmbient(c, L, G.t);
    c.restore();
    if (G.flashT > 0) { c.fillStyle = `rgba(255,255,255,${Math.min(0.85, G.flashT / 14)})`; c.fillRect(0, 0, W, 224); }
  };

  function panel(c, r, label, sel) {
    c.fillStyle = sel ? '#2a3c86' : '#121832';
    c.fillRect(r.x, r.y, r.w, r.h);
    c.fillStyle = sel ? '#9ac0ff' : '#46588e';
    c.fillRect(r.x, r.y, r.w, 1);
    c.fillRect(r.x, r.y, 1, r.h);
    c.fillStyle = '#04050c';
    c.fillRect(r.x, r.y + r.h - 1, r.w, 1);
    c.fillRect(r.x + r.w - 1, r.y, 1, r.h);
    IV.text(c, label, r.x + r.w / 2, r.y + Math.floor(r.h / 2) - 3, sel ? '#ffffff' : '#a8b8e0', { align: 'center' });
    if (sel && (G.t >> 3) & 1) { IV.text(c, '>', r.x - 10, r.y + Math.floor(r.h / 2) - 3, '#ffd040'); IV.text(c, '<', r.x + r.w + 5, r.y + Math.floor(r.h / 2) - 3, '#ffd040'); }
  }
  function dim(c, a) { c.fillStyle = `rgba(0,0,0,${a})`; c.fillRect(0, 0, G.W, 224); }
  function speaker(c, r) {
    const x = r.x + 4, y = r.y + 4;
    c.fillStyle = '#000';
    c.fillRect(r.x, r.y, r.w, r.h);
    c.fillStyle = '#c8d4f0';
    c.fillRect(x, y + 3, 3, 4); c.fillRect(x + 3, y + 1, 2, 8); c.fillRect(x + 5, y, 1, 10);
    if (IV.Audio.muted) { c.fillStyle = '#ff5040'; for (let i = 0; i < 6; i++) { c.fillRect(x + 8 + i, y + 2 + i, 1, 1); c.fillRect(x + 13 - i, y + 2 + i, 1, 1); } }
    else { c.fillRect(x + 8, y + 3, 1, 4); c.fillRect(x + 10, y + 1, 1, 8); c.fillRect(x + 12, y + 2, 1, 6); }
  }

  G.renderTitle = function (c) {
    const W = G.W, t = G.t;
    IV.Levels.drawBg(c, G.titleBg, t * 0.7, t, W);
    c.fillStyle = '#140a12';
    c.fillRect(0, 196, W, 28);
    c.fillStyle = '#5e544c';
    c.fillRect(0, 196, W, 2);
    c.fillStyle = '#2a1e18';
    for (let x = -((t * 0.7) % 24); x < W; x += 24) c.fillRect(Math.round(x), 202, 12, 2);
    dim(c, 0.25);
    const bob = Math.round(Math.sin(t * 0.05) * 2);
    const x1 = Math.floor(W / 2 - G.logo1.width / 2), x2 = Math.floor(W / 2 - G.logo2.width / 2);
    c.drawImage(G.logo1s, x1 + 3, 18 + bob + 3);
    c.drawImage(G.logo1, x1, 18 + bob);
    c.drawImage(G.logo2s, x2 + 2, 62 + bob + 2);
    c.drawImage(G.logo2, x2, 62 + bob);
    const sp = (t % 160) / 160;
    if (sp < 0.4) {
      const sx = x1 + (sp / 0.4) * (G.logo1.width + 30) - 15;
      c.fillStyle = 'rgba(255,255,255,0.55)';
      for (let yy = 0; yy < G.logo1.height; yy++) c.fillRect(Math.round(sx + (G.logo1.height - yy) * 0.4), 18 + bob + yy, 3, 1);
    }
    IV.text(c, 'ALIEN SIEGE', W / 2, 106, '#ffd8a0', { align: 'center' });
    const b = G.titleButtons();
    b.forEach((r, i) => panel(c, r, r.label, G.menuSel === i));
    IV.text(c, 'HI ' + String(G.hi).padStart(7, '0'), W / 2, 182, '#ffffff', { align: 'center' });
    const f = Math.floor(t / 5) % 6;
    IV.Sprites.soldier('p1', 'run', f, 'f').draw(c, 34, 222);
    IV.Sprites.soldier('p2', 'run', (f + 3) % 6, 'f').draw(c, W - 34, 222, true);
    IV.text(c, IV.Input.touchUI ? 'TAP TO START' : 'KEYS  1P:WASD F G   2P:ARROWS , .', W / 2, 208, (t >> 4) & 1 ? '#c8d4f0' : '#8090b8', { align: 'center' });
    const ic = G.icons();
    speaker(c, ic.snd);
    c.fillStyle = '#000';
    c.fillRect(ic.fs.x, ic.fs.y, ic.fs.w, ic.fs.h);
    c.fillStyle = '#c8d4f0';
    const fx = ic.fs.x + 5, fy = ic.fs.y + 3;
    c.fillRect(fx, fy, 4, 1); c.fillRect(fx, fy, 1, 4); c.fillRect(fx + 8, fy, 4, 1); c.fillRect(fx + 11, fy, 1, 4);
    c.fillRect(fx, fy + 9, 4, 1); c.fillRect(fx, fy + 6, 1, 4); c.fillRect(fx + 8, fy + 9, 4, 1); c.fillRect(fx + 11, fy + 6, 1, 4);
    if (window.innerHeight > window.innerWidth) IV.text(c, 'ROTATE DEVICE FOR WIDESCREEN', W / 2, 192 - 2, '#ff8060', { align: 'center' });
  };

  G.renderIntro = function (c) {
    const W = G.W, t = G.introT;
    dim(c, t < 140 ? 0.82 : 0.82 - (t - 140) / 40);
    const L = G.level;
    const slide = Math.max(0, 30 - t) * 8;
    c.fillStyle = '#7a1410';
    c.fillRect(0, 74, W, 2);
    c.fillRect(0, 128, W, 2);
    IV.text(c, 'STAGE ' + (G.stage + 1), W / 2 - slide, 82, '#ffd040', { scale: 3, align: 'center', sh: '#5a0c0c' });
    IV.text(c, L.name, W / 2 + slide, 108, '#ffffff', { scale: 2, align: 'center' });
    IV.text(c, IV.Levels.subs[G.stage], W / 2, 138, '#c8a080', { align: 'center' });
    if (G.loop > 0) IV.text(c, 'LOOP ' + (G.loop + 1) + '  - HARDER -', W / 2, 52, '#ff6060', { align: 'center' });
    if (t > 40 && (t >> 3) & 1) IV.text(c, 'GET READY', W / 2, 160, '#ffffff', { align: 'center' });
  };

  G.renderHUD = function (c) {
    const W = G.W, S = IV.Sprites;
    for (const p of G.players) {
      const right = p.idx === 1;
      const x = right ? W - 5 : 5;
      const al = right ? 'right' : 'left';
      IV.text(c, p.idx + 1 + 'P', x, 5, right ? '#ff8a8a' : '#8ab8ff', { align: al });
      const nm = Math.max(0, Math.min(p.lives, 5));
      for (let i = 0; i < nm; i++) S.medal[p.idx].draw(c, right ? x - 24 - i * 9 : x + 16 + i * 9, 3);
      if (p.lives > 5) IV.text(c, '+' + (p.lives - 5), right ? x - 24 - 5 * 9 - 2 : x + 16 + 5 * 9 + 2, 5, '#ffffff', { align: al });
      IV.text(c, String(p.score).padStart(7, '0'), x, 16, '#ffffff', { align: al });
      if (p.state !== 'out') {
        const wx = right ? x - 50 : x + 44;
        const col = p.weapon === 'N' ? '#a0a8b8' : S.PICK_COL[p.weapon];
        c.fillStyle = '#000';
        c.fillRect(wx - 1, 14, 9, 11);
        c.fillStyle = col;
        c.fillRect(wx, 15, 7, 9);
        IV.text(c, p.weapon === 'N' ? 'R' : p.weapon, wx + 1, 16, '#ffffff', { sh: IV.dk(col, 0.6) });
        if (p.shield > 0 && (p.shield > 120 || (G.t & 4))) IV.text(c, 'B', right ? wx - 10 : wx + 11, 16, '#e0b0ff');
      } else {
        const mate = G.players.find((q) => q !== p && q.lives > 0 && q.state !== 'out');
        if ((G.t >> 4) & 1) IV.text(c, mate ? (IV.Input.touchUI ? 'TAP TO JOIN' : 'JUMP TO JOIN') : 'GAME OVER', x, 27, '#ffd040', { align: al });
      }
    }
    const b = G.enemies.find((e) => e.showBar && !e.dead && !e.dying);
    if (b && b.st !== 'dying') {
      const frac = IV.clamp(b.barFrac ? b.barFrac() : Math.max(0, b.hp) / b.maxHp, 0, 1);
      const bw = Math.min(120, W - 190), bx = Math.floor(W / 2 - bw / 2), by = 38;
      const nw = IV.textW(b.name) + 8;
      c.fillStyle = 'rgba(0,0,0,0.55)';
      c.fillRect(Math.floor(W / 2 - nw / 2), by - 11, nw, 18);
      IV.text(c, b.name, W / 2, by - 9, '#ff9a80', { align: 'center' });
      c.fillStyle = '#000';
      c.fillRect(bx - 1, by - 1, bw + 2, 6);
      c.fillStyle = '#3a0a0a';
      c.fillRect(bx, by, bw, 4);
      c.fillStyle = frac > 0.3 ? '#ff4030' : (G.t & 4) ? '#ffd040' : '#ff4030';
      c.fillRect(bx, by, Math.round(bw * frac), 4);
      c.fillStyle = '#ffb0a0';
      c.fillRect(bx, by, Math.round(bw * frac), 1);
    }
  };
  G.renderPlayOverlay = function (c) {
    const W = G.W;
    if (G.warnT > 0) {
      const on = (G.warnT >> 3) & 1;
      if (on) {
        c.fillStyle = 'rgba(200,0,0,0.25)';
        c.fillRect(0, 0, W, 224);
        IV.text(c, 'WARNING', W / 2, 84, '#ff3020', { scale: 3, align: 'center', sh: '#ffffff' });
        IV.text(c, 'HUGE ENEMY APPROACHING', W / 2, 112, '#ffffff', { align: 'center' });
      }
      c.fillStyle = '#ff2010';
      for (let x = -((G.t * 2) % 16); x < W; x += 16) { c.fillRect(x, 64, 8, 3); c.fillRect(x + 8, 124, 8, 3); }
    }
    if (G.bossDead && G.clearT > 70) {
      IV.text(c, 'STAGE CLEAR', W / 2, 70, '#ffd040', { scale: 3, align: 'center', sh: '#5a0c0c' });
      if (G.clearT > 200) {
        let y = 104;
        for (const p of G.players) {
          const alive = p.state === 'normal';
          IV.text(c, `${p.idx + 1}P  BONUS ${alive ? 10000 * (G.loop + 1) : 0}`, W / 2, y, p.idx ? '#ff9a9a' : '#9ac0ff', { align: 'center' });
          y += 14;
        }
      }
    }
  };
  G.renderPause = function (c) {
    const W = G.W;
    dim(c, 0.6);
    IV.text(c, 'PAUSED', W / 2, 66, '#ffffff', { scale: 3, align: 'center', sh: '#1a2a6a' });
    G.menuButtons(['RESUME', 'QUIT'], 110).forEach((r, i) => panel(c, r, r.label, G.menuSel === i));
    if (!IV.Input.touchUI) {
      IV.text(c, '1P  WASD MOVE  F FIRE  G JUMP', W / 2, 172, '#8ab8ff', { align: 'center' });
      IV.text(c, '2P  ARROWS  , FIRE  . JUMP', W / 2, 184, '#ff8a8a', { align: 'center' });
      IV.text(c, 'M  MUTE     ESC  PAUSE', W / 2, 198, '#c8d4f0', { align: 'center' });
    } else {
      IV.text(c, 'DOWN+JUMP: DROP FROM LEDGE', W / 2, 176, '#c8d4f0', { align: 'center' });
      IV.text(c, 'FIRE+JUMP TOGETHER: PRESS BETWEEN THE BUTTONS', W / 2, 188, '#8090b8', { align: 'center' });
    }
    speaker(c, G.icons().snd);
  };
  G.renderGameOver = function (c) {
    const W = G.W;
    dim(c, 0.65);
    IV.text(c, 'GAME OVER', W / 2, 60, '#ff3020', { scale: 3, align: 'center', sh: '#ffffff' });
    const left = Math.max(0, 10 - Math.floor(G.goT / 60));
    IV.text(c, 'CONTINUE?  ' + left, W / 2, 100, '#ffd040', { scale: 2, align: 'center' });
    if (G.goT > 40) G.menuButtons(['CONTINUE', 'QUIT'], 128).forEach((r, i) => panel(c, r, r.label, G.menuSel === i));
    IV.text(c, 'HI ' + String(G.hi).padStart(7, '0'), W / 2, 186, '#ffffff', { align: 'center' });
  };
  G.renderEnding = function (c) {
    const W = G.W, t = G.endT;
    IV.Levels.drawBg(c, G.titleBg, t * 0.2, G.t, W);
    c.fillStyle = '#140a12';
    c.fillRect(0, 196, W, 28);
    dim(c, 0.35);
    const lines = [
      ['MISSION COMPLETE', '#ffd040', 2],
      ['', '#fff', 1],
      ['THE HIVE QUEEN HAS FALLEN.', '#ffffff', 1],
      ['THE CITY BREATHES AGAIN...', '#ffffff', 1],
      ['BUT THE SKY IS STILL BURNING.', '#ff9a70', 1],
    ];
    let y = 34;
    lines.forEach((l, i) => {
      if (t > i * 40) IV.text(c, l[0], W / 2, y, l[1], { scale: l[2], align: 'center' });
      y += l[2] === 2 ? 22 : 13;
    });
    if (t > 220) {
      let yy = 122;
      for (const p of G.players) { IV.text(c, `${p.idx + 1}P  ${String(p.score).padStart(7, '0')}`, W / 2, yy, p.idx ? '#ff9a9a' : '#9ac0ff', { align: 'center' }); yy += 12; }
    }
    G.players.forEach((p, i) => IV.Sprites.soldier(p.pal, 'stand', 0, 'u').draw(c, W / 2 - 20 + i * 40, 198, i === 1));
    if (t > 200 && (G.t >> 4) & 1) IV.text(c, (IV.Input.touchUI ? 'TAP' : 'PRESS FIRE') + ' FOR LOOP ' + (G.loop + 2), W / 2, 208, '#ffffff', { align: 'center' });
  };
})(window.IV);
