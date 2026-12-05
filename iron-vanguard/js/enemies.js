'use strict';
// Regular enemies: troopers, snipers, turrets, drones, wasps, carriers, crates, tank, bugs, nests, eyes, eggs, missiles.
(function (IV) {
  const S = () => IV.Sprites;
  const AIMV = { f: [1, 0], uf: [0.7071, -0.7071], u: [0, -1], df: [0.7071, 0.7071] };

  class Enemy {
    constructor(g, x, y, o) {
      this.g = g; this.x = x; this.y = y; this.o = o || {};
      this.vx = 0; this.vy = 0; this.w = 12; this.h = 20;
      this.hp = 1; this.flash = 0; this.t = 0; this.dead = false; this.dying = false;
      this.score = 100; this.touch = true; this.lock = !!this.o.lock; this.expSize = 16;
    }
    boxes() { return [{ x: this.x - this.w / 2, y: this.y - this.h, w: this.w, h: this.h }]; }
    touchBoxes() { return this.boxes(); }
    center() { return [this.x, this.y - this.h / 2]; }
    near() { return this.g.nearestPlayer(this.x, this.y); }
    onScreen(m) { m = m || 0; const g = this.g; return this.x > g.camX - m && this.x < g.camX + g.W + m; }
    hurt(dmg, owner) {
      if (this.dead || this.dying) return;
      this.hp -= dmg;
      this.flash = 4;
      if (this.hp <= 0) this.kill(owner);
      else IV.Audio.play('hit');
    }
    kill(owner) {
      this.dead = true;
      this.g.addScore(owner, this.score, this.x, this.y - this.h);
      const c = this.center();
      this.g.explode(c[0], c[1], this.expSize);
      if (this.onKill) this.onKill(owner);
    }
    update() {
      this.t++;
      if (this.flash > 0) this.flash--;
      this.tick();
      const g = this.g;
      if (!this.boss && (this.x < g.camX - 70 || this.x > g.camX + g.W + 160 || this.y > g.H + 40)) this.dead = true;
    }
    tick() {}
    draw() {}
  }

  // shared "knocked back then poof" death for humanoids
  function humanKill(e, owner) {
    e.g.addScore(owner, e.score, e.x, e.y - 26);
    e.dying = true;
    e.dieT = e.t;
    e.touch = false;
    e.vy = -2.6;
    e.vx = (e.face || e.dir || -1) * -0.9;
    IV.Audio.play('hit');
    e.g.burst(e.x, e.y - 14, 6, ['#ffffff', '#ff6040', '#ffd040']);
  }
  function humanDying(e) {
    e.vy += 0.2;
    e.x += e.vx;
    e.y += e.vy;
    if (e.t - e.dieT > 22) {
      e.dead = true;
      e.g.fx.push(new IV.FX('exp', e.x, e.y - 14, { size: 16, rate: 2 }));
      IV.Audio.play('boom');
    }
  }

  // ---------- running trooper ----------
  class Soldier extends Enemy {
    constructor(g, x, y, o) {
      super(g, x, y, o);
      this.pal = this.o.pal || 'trooper';
      this.dir = this.o.dir || -1;
      this.face = this.dir;
      this.w = 10; this.h = 24;
      this.speed = (this.pal === 'mutant' ? 1.4 : 1.15) + g.loop * 0.1;
      this.canShoot = g.loop > 0 || Math.random() < 0.35;
      this.shootT = IV.rndi(40, 100);
      this.stop = 0;
      this.jumper = Math.random() < 0.55;
      this.runT = 0;
    }
    kill(owner) { humanKill(this, owner); }
    tick() {
      const g = this.g;
      if (this.dying) return humanDying(this);
      if (this.stop > 0) {
        this.stop--;
        this.vx = 0;
        if (this.stop === 12) g.eshot(this.x + this.face * 14, this.y - 18, this.face * 2.2 * g.bs, 0);
        if (this.stop === 0) this.face = this.dir;
      } else this.vx = this.dir * this.speed;
      this.vy = Math.min(this.vy + 0.2, 5);
      g.level.move(this, false);
      if (this.onGround) {
        if (this.hitWall) this.vy = -4.2;
        else if (this.vx && !g.level.groundAt(this.x + this.dir * (this.w / 2 + 3), this.y + 2) && this.jumper) this.vy = -4.4;
        if (this.vx) this.runT++;
        if (this.canShoot && --this.shootT <= 0 && this.onScreen(-10)) {
          const p = this.near();
          if (p) { this.face = p.x < this.x ? -1 : 1; this.stop = 32; }
          this.shootT = IV.rndi(150, 240) / g.diff;
        }
      }
    }
    draw(ctx, cam) {
      const Sp = S();
      let spr;
      if (this.dying) spr = Sp.soldier(this.pal, 'fall', 0, 'uf');
      else if (!this.onGround) spr = Sp.soldier(this.pal, 'fall', 0, 'f');
      else if (this.stop > 0) spr = Sp.soldier(this.pal, 'stand', 0, 'f');
      else spr = Sp.soldier(this.pal, 'run', Math.floor(this.runT / 5) % 6, 'f');
      spr.draw(ctx, this.x - cam, this.y, this.face < 0, this.flash > 0 || (this.dying && (this.t & 2)));
    }
  }

  // ---------- stationary sniper ----------
  class Sniper extends Enemy {
    constructor(g, x, y, o) {
      super(g, x, y, o);
      this.pal = this.o.pal || 'sniper';
      this.prone = !!this.o.prone;
      this.w = this.prone ? 18 : 10;
      this.h = this.prone ? 9 : 24;
      this.score = 200;
      this.cd = IV.rndi(30, 80);
      this.face = -1;
      this.aim = 'f';
      this.burst = 0;
    }
    kill(owner) { humanKill(this, owner); }
    tick() {
      const g = this.g;
      if (this.dying) return humanDying(this);
      this.vy = Math.min(this.vy + 0.2, 5);
      g.level.move(this, false);
      const p = this.near();
      if (!p) return;
      const sy = this.y - (this.prone ? 4 : 18);
      const dx = p.x - this.x, dy = p.y - 12 - sy;
      this.face = dx < 0 ? -1 : 1;
      if (this.prone) this.aim = 'f';
      else {
        const a = (Math.atan2(-dy, Math.abs(dx)) * 180) / Math.PI;
        this.aim = a > 67 ? 'u' : a > 22 ? 'uf' : a < -22 ? 'df' : 'f';
      }
      if (!this.onScreen(-6)) return;
      if (--this.cd <= 0) {
        const m = S().muzzle(this.prone ? 'prone' : 'stand', this.aim, 0);
        const v = AIMV[this.aim];
        const sp = 2.1 * g.bs;
        g.eshot(this.x + m[0] * this.face, this.y + m[1], v[0] * this.face * sp, v[1] * sp);
        this.flashT = 4;
        this.burst++;
        if (this.burst < (g.loop > 0 ? 3 : 2) && Math.random() < 0.5) this.cd = 14;
        else { this.burst = 0; this.cd = IV.rndi(85, 130) / g.diff; }
      }
      if (this.flashT > 0) this.flashT--;
    }
    draw(ctx, cam) {
      const Sp = S();
      const spr = this.dying ? Sp.soldier(this.pal, 'fall', 0, 'uf') : Sp.soldier(this.pal, this.prone ? 'prone' : 'stand', 0, this.aim);
      spr.draw(ctx, this.x - cam, this.y, this.face < 0, this.flash > 0 || (this.dying && (this.t & 2)));
      if (this.flashT > 0 && !this.dying) {
        const m = Sp.muzzle(this.prone ? 'prone' : 'stand', this.aim, 0);
        Sp.muz[this.t & 1].draw(ctx, this.x + m[0] * this.face - cam, this.y + m[1]);
      }
    }
  }

  // ---------- dome turret ----------
  class Turret extends Enemy {
    constructor(g, x, y, o) {
      super(g, x, y, o);
      this.w = 24; this.h = 18;
      this.hp = 10 + g.loop * 4;
      this.score = 500;
      this.ai = 2;
      this.cd = 60;
      this.touch = false;
      this.expSize = 32;
    }
    boxes() { return [{ x: this.x - 12, y: this.y - 20, w: 24, h: 20 }]; }
    tick() {
      const g = this.g, p = this.near();
      if (!p) return;
      const px = this.x, py = this.y - 10;
      let a = Math.atan2(p.y - 14 - py, p.x - px);
      if (a > 0) a = a < Math.PI / 2 ? 0 : -Math.PI;
      const target = IV.clamp(Math.round((a + Math.PI) / (Math.PI / 8)), 0, 8);
      if (this.t % 9 === 0 && this.ai !== target) this.ai += Math.sign(target - this.ai);
      if (this.onScreen(-10) && --this.cd <= 0 && Math.abs(this.ai - target) <= 1) {
        const th = -Math.PI + (this.ai * Math.PI) / 8;
        const sp = 2.2 * g.bs;
        g.eshot(px + Math.cos(th) * 17, py + Math.sin(th) * 17, Math.cos(th) * sp, Math.sin(th) * sp);
        this.cd = IV.rndi(70, 105) / g.diff;
      }
    }
    draw(ctx, cam) {
      S().turret[this.ai].draw(ctx, this.x - cam, this.y, false, this.flash > 0);
      if ((this.t >> 4) & 1) { ctx.fillStyle = '#ff3020'; ctx.fillRect(Math.round(this.x - cam) - 1, this.y - 21, 2, 1); }
    }
  }

  // ---------- flying drone ----------
  class Drone extends Enemy {
    constructor(g, x, y, o) {
      super(g, x, y, o);
      this.x = g.camX + g.W + 14;
      this.by = IV.rnd(36, 84);
      this.y = this.by;
      this.hp = 2;
      this.score = 300;
      this.cd = IV.rndi(30, 70);
      this.ph = Math.random() * 6;
    }
    boxes() { return [{ x: this.x - 8, y: this.y - 6, w: 16, h: 12 }]; }
    center() { return [this.x, this.y]; }
    tick() {
      const g = this.g;
      this.x -= 1.05;
      this.y = this.by + Math.sin(this.t * 0.06 + this.ph) * 14;
      if (--this.cd <= 0) {
        const p = this.near();
        if (p && Math.abs(p.x - this.x) < 18) { g.eb.push(new IV.EBullet(this.x, this.y + 7, 0, 0.6, 'bomb')); this.cd = 70 / g.diff; }
        else if (p && g.loop > 0 && Math.random() < 0.02) { g.aimShot(this.x, this.y + 4, p, 2); this.cd = 90; }
        else this.cd = 4;
      }
    }
    draw(ctx, cam) { S().drone[(this.t >> 1) & 1].draw(ctx, this.x - cam, this.y, false, this.flash > 0); }
  }

  // ---------- hive wasp (swoops at players) ----------
  class Wasp extends Enemy {
    constructor(g, x, y, o) {
      super(g, x, y, o);
      this.x = g.camX + g.W + 14;
      this.y = IV.rnd(24, 60);
      this.hx = g.W * IV.rnd(0.5, 0.85);
      this.hy = IV.rnd(30, 70);
      this.hp = 2;
      this.score = 300;
      this.st = 'in';
      this.st_t = 0;
    }
    boxes() { return [{ x: this.x - 8, y: this.y - 6, w: 16, h: 12 }]; }
    center() { return [this.x, this.y]; }
    tick() {
      const g = this.g;
      this.st_t++;
      if (this.st === 'in') {
        const tx = g.camX + this.hx, ty = this.hy;
        const dx = tx - this.x, dy = ty - this.y, d = Math.hypot(dx, dy);
        if (d < 3) { this.st = 'hover'; this.st_t = 0; }
        else { this.vx = (dx / d) * 2.2; this.vy = (dy / d) * 2.2; }
      } else if (this.st === 'hover') {
        this.vx = (g.camX + this.hx - this.x) * 0.1;
        this.vy = Math.sin(this.t * 0.2) * 0.5;
        if (this.st_t > 45 / g.diff) {
          const p = this.near();
          if (p) {
            const dx = p.x - this.x, dy = p.y - 14 - this.y, d = Math.hypot(dx, dy) || 1;
            const sp = 3.1 * g.bs;
            this.vx = (dx / d) * sp; this.vy = (dy / d) * sp;
            this.st = 'dive'; this.st_t = 0;
            IV.Audio.play('screech');
          }
        }
      } else if (this.st === 'dive') {
        if (this.st_t > 50 || this.y > g.H - 40) { this.st = 'out'; this.vy = -2.4; this.vx = this.vx > 0 ? 1.6 : -1.6; }
      }
      this.x += this.vx;
      this.y += this.vy;
      if (this.st === 'out' && this.y < -20) this.dead = true;
    }
    draw(ctx, cam) { S().wasp[(this.t >> 1) & 1].draw(ctx, this.x - cam, this.y, this.vx > 0.3, this.flash > 0); }
  }

  // ---------- weapon carrier pod ----------
  class Carrier extends Enemy {
    constructor(g, x, y, o) {
      super(g, x, y, o);
      this.sx = -16;
      this.x = g.camX + this.sx;
      this.by = this.o.y || IV.rnd(46, 72);
      this.y = this.by;
      this.score = 500;
      this.touch = false;
      this.kind = this.o.kind || IV.pick(['S', 'L', 'F', 'H']);
    }
    boxes() { return [{ x: this.x - 13, y: this.y - 8, w: 26, h: 16 }]; }
    center() { return [this.x, this.y]; }
    tick() {
      const g = this.g;
      this.sx += 1.25;
      this.x = g.camX + this.sx;
      this.y = this.by + Math.sin(this.t * 0.045) * 18;
      if (this.sx > g.W + 30) this.dead = true;
    }
    onKill() { this.g.pickups.push(new IV.Pickup(this.x, this.y, this.kind)); }
    draw(ctx, cam) { S().carrier[(this.t >> 3) & 1].draw(ctx, this.x - cam, this.y, false, this.flash > 0); }
  }

  // ---------- supply crate ----------
  class Crate extends Enemy {
    constructor(g, x, y, o) {
      super(g, x, y, o);
      this.w = 16; this.h = 16; this.hp = 4; this.score = 300; this.touch = false;
      this.kind = this.o.kind || IV.pick(['S', 'L', 'F', 'H']);
    }
    onKill() {
      this.g.pickups.push(new IV.Pickup(this.x, this.y - 8, this.kind));
      for (let i = 0; i < 8; i++) this.g.fx.push(new IV.FX('debris', this.x, this.y - 8, { vx: IV.rnd(-2, 2), vy: IV.rnd(-3, -1), col: i & 1 ? '#5e6a3a' : '#94a46a', sz: 2, life: 40 }));
    }
    draw(ctx, cam) { S().crate.draw(ctx, this.x - cam, this.y, false, this.flash > 0); }
  }

  // ---------- tank mid-boss ----------
  class Tank extends Enemy {
    constructor(g, x, y, o) {
      super(g, x, y, o);
      this.x = g.camX + g.W + 60;
      this.hp = this.maxHp = 70 + g.loop * 20;
      this.score = 5000;
      this.w = 80; this.h = 34;
      this.ai = 2;
      this.cdShell = 80;
      this.cdMG = 60;
      this.mg = 0;
      this.st = 'enter';
      this.showBar = true;
      this.name = 'ASSAULT TANK';
      this.expSize = 48;
      this.mv = 0;
    }
    boxes() { return [{ x: this.x - 8, y: this.y - 44, w: 30, h: 14 }, { x: this.x - 40, y: this.y - 30, w: 82, h: 30 }]; }
    touchBoxes() { return [{ x: this.x - 42, y: this.y - 27, w: 86, h: 27 }]; }
    center() { return [this.x, this.y - 22]; }
    pivot() { return [this.x + 6, this.y - 33]; }
    tick() {
      const g = this.g;
      const home = g.camX + g.W - 60;
      const ox = this.x;
      // the tank fills the right of the screen: players can't slip behind it
      if (!this.dying) for (const pl of g.players) if (pl.state === 'normal' && pl.x > this.x - 50) pl.x = this.x - 50;
      if (this.st === 'enter') {
        this.x -= 0.9;
        if (this.x <= home) this.st = 'fight';
      } else {
        this.x += (home + Math.sin(this.t * 0.012) * 18 - this.x) * 0.05;
      }
      this.mv += Math.abs(this.x - ox);
      this.y = g.level.surfaceY(this.x, 100) || this.y;
      const p = this.near();
      if (!p) return;
      const pv = this.pivot();
      let a = (Math.atan2(p.y - 12 - pv[1], p.x - pv[0]) * 180) / Math.PI;
      if (a < 0) a += 360;
      const target = IV.clamp(Math.round((a - 160) / 11), 0, 5);
      if (this.t % 6 === 0 && this.ai !== target) this.ai += Math.sign(target - this.ai);
      if (this.st !== 'fight') return;
      if (--this.cdShell <= 0) {
        const th = ((160 + this.ai * 11) * Math.PI) / 180;
        const sp = 2.7 * g.bs;
        const mx = pv[0] + Math.cos(th) * 30, my = pv[1] + Math.sin(th) * 30;
        const T = Math.abs((p.x - mx) / (Math.cos(th) * sp)) || 30;
        g.eb.push(new IV.EBullet(mx, my, Math.cos(th) * sp, Math.sin(th) * sp - 0.025 * Math.min(T, 60), 'shell'));
        IV.Audio.play('cannon');
        g.burst(mx, my, 4, ['#ffffff', '#ffd040']);
        this.cdShell = (this.hp < this.maxHp * 0.4 ? (this.burstN = (this.burstN || 0) + 1) % 2 ? 22 : 80 : 95) / g.diff;
      }
      if (--this.cdMG <= 0) {
        this.mg = 3;
        this.cdMG = 120 / g.diff;
      }
      if (this.mg > 0 && this.t % 9 === 0) {
        this.mg--;
        g.eshot(this.x - 46, this.y - 20, -2.6 * g.bs, 0);
        IV.Audio.play('eshot');
      }
    }
    kill(owner) {
      this.dead = true;
      this.g.addScore(owner, this.score, this.x, this.y - 40);
      this.g.bigBlast(this.x, this.y - 18, 60, 30, 14);
    }
    draw(ctx, cam) {
      const Sp = S(), wf = this.flash > 0;
      const pv = this.pivot();
      Sp.tankTurret[this.ai].drawHit(ctx, pv[0] - cam, pv[1], false, wf);
      Sp.tankHull[(this.mv >> 2) & 1].drawHit(ctx, this.x - cam, this.y, false, wf);
      if (this.mg > 0 && this.t % 9 < 3) Sp.muz[0].draw(ctx, this.x - 46 - cam, this.y - 20);
    }
  }

  // ---------- hopping alien bug ----------
  class Bug extends Enemy {
    constructor(g, x, y, o) {
      super(g, x, y, o);
      this.w = 14; this.h = 10;
      this.hp = 2 + g.loop;
      this.score = 100;
      this.dir = this.o.dir || -1;
      this.wait = IV.rndi(5, 30);
      if (this.o.leap) { this.vx = this.dir * 1.6; this.vy = -3; }
    }
    tick() {
      const g = this.g;
      this.vy = Math.min(this.vy + 0.18, 5);
      g.level.move(this, false);
      if (this.onGround) {
        this.vx = 0;
        if (--this.wait <= 0) {
          const p = this.near();
          if (p) this.dir = p.x < this.x ? -1 : 1;
          this.vx = this.dir * IV.rnd(1.4, 2.1);
          this.vy = -IV.rnd(2.6, 3.8);
          this.wait = IV.rndi(22, 50) / g.diff;
        }
      }
    }
    draw(ctx, cam) { S().bug[this.onGround ? 0 : 1].draw(ctx, this.x - cam, this.y, this.dir > 0, this.flash > 0); }
  }

  // ---------- organic nest that spawns bugs ----------
  class Nest extends Enemy {
    constructor(g, x, y, o) {
      super(g, x, y, o);
      this.w = 26; this.h = 22; this.hp = 16 + g.loop * 4; this.score = 800; this.touch = false;
      this.cd = IV.rndi(40, 90);
      this.expSize = 32;
      this.puff = 0;
    }
    tick() {
      const g = this.g;
      if (this.puff > 0) this.puff--;
      if (this.onScreen(-10) && --this.cd <= 0) {
        if (g.enemies.filter((e) => e instanceof Bug).length < 6) {
          g.enemies.push(new Bug(g, this.x, this.y - 20, { dir: g.nearestPlayer(this.x, this.y) && g.nearestPlayer(this.x, this.y).x > this.x ? 1 : -1, leap: true }));
          this.puff = 12;
          IV.Audio.play('splat');
        }
        this.cd = IV.rndi(120, 170) / g.diff;
      }
    }
    onKill() { this.g.burst(this.x, this.y - 12, 14, ['#a4f070', '#5cc83c', '#e07ab4']); }
    draw(ctx, cam) { S().nest[this.puff > 0 ? 1 : (this.t >> 4) % 2 ? 2 : 0].drawHit(ctx, this.x - cam, this.y, false, this.flash > 0, 0.6); }
  }

  // ---------- watcher eye (vulnerable only while open) ----------
  class Eye extends Enemy {
    constructor(g, x, y, o) {
      super(g, x, y, o);
      this.w = 18; this.h = 24; this.hp = 8 + g.loop * 2; this.score = 500; this.touch = false;
      this.ph = IV.rndi(0, 80);
      this.expSize = 32;
    }
    phase() { return (this.t + this.ph) % 180; }
    openFrame() { const p = this.phase(); return p < 90 || p >= 170 ? 0 : p < 100 || p >= 160 ? 1 : 2; }
    boxes() { return [{ x: this.x - 8, y: this.y - 22, w: 16, h: 17, armor: this.openFrame() !== 2 }]; }
    tick() {
      const g = this.g;
      const p = this.phase();
      if ((p === 115 || (g.loop > 0 && p === 140)) && this.onScreen(-10)) {
        const t = this.near();
        if (t) {
          const base = IV.clamp((t.x - this.x) / 55, -2.6, 2.6);
          for (const o of [-1, 0, 1]) g.eb.push(new IV.EBullet(this.x, this.y - 14, base + o * 0.55, -3.3 - Math.abs(o) * 0.3, 'acid'));
          IV.Audio.play('splat');
        }
      }
    }
    onKill() { this.g.burst(this.x, this.y - 12, 12, ['#ffffff', '#e07ab4', '#ff3030']); }
    draw(ctx, cam) {
      const f = this.openFrame();
      S().eye[f].drawHit(ctx, this.x - cam, this.y, false, this.flash > 0, 0.6);
      if (f === 2) {
        const t = this.near();
        let ox = 0, oy = 0;
        if (t) { const a = Math.atan2(t.y - 12 - (this.y - 15), t.x - this.x); ox = Math.round(Math.cos(a) * 3); oy = Math.round(Math.sin(a) * 3); }
        const cx = Math.round(this.x - cam) + ox, cy = this.y - 15 + oy;
        ctx.fillStyle = '#c01818'; ctx.fillRect(cx - 2, cy - 2, 5, 5);
        ctx.fillStyle = '#ff5030'; ctx.fillRect(cx - 1, cy - 2, 3, 1);
        ctx.fillStyle = '#100404'; ctx.fillRect(cx - 1, cy - 1, 3, 3);
        ctx.fillStyle = '#ffffff'; ctx.fillRect(cx - 1, cy - 1, 1, 1);
      }
    }
  }

  // ---------- egg dropped by the queen ----------
  class Egg extends Enemy {
    constructor(g, x, y, o) {
      super(g, x, y, o);
      this.w = 10; this.h = 12; this.hp = 1; this.score = 50; this.touch = false;
      this.vx = this.o.vx || 0;
      this.hatch = 0;
    }
    tick() {
      const g = this.g;
      this.vy = Math.min(this.vy + 0.15, 4);
      g.level.move(this, false);
      if (this.onGround) {
        this.vx = 0;
        if (++this.hatch > 80) {
          this.dead = true;
          g.enemies.push(new Bug(g, this.x, this.y, { dir: -1 }));
          g.burst(this.x, this.y - 6, 6, ['#e8d0f0', '#8a4a90', '#a4f070']);
          IV.Audio.play('splat');
        }
      }
    }
    draw(ctx, cam) {
      const wob = this.hatch > 50 && (this.t >> 2) & 1;
      S().egg[wob ? 1 : 0].drawHit(ctx, this.x - cam + (wob ? 1 : 0), this.y, false, this.flash > 0, 0.6);
    }
  }

  // ---------- boss missile (destructible) ----------
  class BMissile extends Enemy {
    constructor(g, x, y, o) {
      super(g, x, y, o);
      this.vx = this.o.vx || 0; this.vy = this.o.vy || -2.6;
      this.hp = 1; this.score = 100; this.life = 0;
    }
    boxes() { return [{ x: this.x - 5, y: this.y - 5, w: 10, h: 10 }]; }
    center() { return [this.x, this.y]; }
    tick() {
      const g = this.g;
      this.life++;
      if (this.life < 34) { this.vy *= 0.95; this.vx *= 0.95; this.vy -= 0.02; }
      else {
        const p = this.near();
        const sp = 2.3 * g.bs;
        let a = Math.atan2(this.vy, this.vx);
        if (p && this.life < 150) {
          const ta = Math.atan2(p.y - 12 - this.y, p.x - this.x);
          let da = ta - a;
          while (da > Math.PI) da -= Math.PI * 2;
          while (da < -Math.PI) da += Math.PI * 2;
          a += IV.clamp(da, -0.05, 0.05);
        }
        const cs = Math.hypot(this.vx, this.vy);
        const ns = Math.min(sp, cs + 0.12);
        this.vx = Math.cos(a) * ns; this.vy = Math.sin(a) * ns;
      }
      this.x += this.vx;
      this.y += this.vy;
      if (this.life % 3 === 0) g.fx.push(new IV.FX('smoke', this.x - this.vx * 3, this.y - this.vy * 3, { life: 18 }));
      if ((this.vy > 0 && g.level.groundAt(this.x, this.y + 3)) || this.life > 320) { this.dead = true; g.explode(this.x, this.y, 16); }
    }
    draw(ctx, cam) {
      ctx.save();
      ctx.translate(Math.round(this.x - cam), Math.round(this.y));
      ctx.rotate(Math.round(Math.atan2(this.vy, this.vx) / (Math.PI / 8)) * (Math.PI / 8));
      S().b.missile.draw(ctx, 0, 0, false, this.flash > 0);
      ctx.fillStyle = this.t & 2 ? '#ffd040' : '#ff6020';
      ctx.fillRect(-11, -1, 3, 2);
      ctx.restore();
    }
  }

  const TYPES = { soldier: Soldier, mutant: Soldier, sniper: Sniper, turret: Turret, drone: Drone, wasp: Wasp, carrier: Carrier, crate: Crate, tank: Tank, bug: Bug, nest: Nest, eye: Eye, egg: Egg, bmissile: BMissile };
  IV.Enemies = {
    Enemy, Soldier, Sniper, Turret, Drone, Wasp, Carrier, Crate, Tank, Bug, Nest, Eye, Egg, BMissile,
    create(type, g, x, y, o) {
      o = o || {};
      if (type === 'mutant') o = Object.assign({ pal: 'mutant' }, o);
      if (type === 'walker') return new IV.Bosses.Walker(g, x, y, o);
      if (type === 'queen') return new IV.Bosses.Queen(g, x, y, o);
      const C = TYPES[type];
      return C ? new C(g, x, y, o) : null;
    },
  };
})(window.IV);
