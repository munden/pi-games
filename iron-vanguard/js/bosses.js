'use strict';
// Stage bosses: Siege Walker (stage 1) and Hive Queen (stage 2).
(function (IV) {
  const S = () => IV.Sprites;
  const E = () => IV.Enemies;

  // ======================= SIEGE WALKER =======================
  class Walker extends IV.Enemies.Enemy {
    constructor(g, x, y, o) {
      super(g, x, y, o);
      const L = g.loop;
      this.boss = true;
      this.showBar = true;
      this.name = 'SIEGE WALKER';
      this.x = g.camX + g.W + 90;
      this.y = g.level.surfaceY(g.level.width - 40, 100) || 176;
      this.core = { hp: 90 + L * 30, max: 90 + L * 30 };
      this.cannon = { hp: 45 + L * 15, max: 45 + L * 15 };
      this.pod = { hp: 45 + L * 15, max: 45 + L * 15 };
      this.total = this.core.max + this.cannon.max + this.pod.max;
      this.st = 'enter';
      this.hop = 0; this.vy = 0; this.air = false;
      this.walkT = 0; this.walking = false;
      this.shut = 0; this.coreT = 0;
      this.cdCannon = 90; this.cdPod = 170; this.cdCore = 40; this.cdStomp = 300;
      this.ai = 4; this.vol = 0; this.podOpen = 0; this.mq = 0;
      this.fCore = 0; this.fCan = 0; this.fPod = 0;
      this.dx = 0;
      this.expSize = 48;
    }
    barFrac() { return (Math.max(0, this.core.hp) + Math.max(0, this.cannon.hp) + Math.max(0, this.pod.hp)) / this.total; }
    hb() { return { x: this.x - 58, y: this.y + this.hop - 118 }; }
    cpivot() { const h = this.hb(); return [h.x + 24, h.y + 50]; }
    cangle() { return ((130 + this.ai * 10) * Math.PI) / 180; }
    center() { const h = this.hb(); return [h.x + 36, h.y + 36]; }
    boxes() {
      const h = this.hb(), out = [];
      if (this.st === 'fight') {
        out.push({ x: h.x + 24, y: h.y + 24, w: 28, h: 28, part: 'core', armor: this.shut < 9 });
        if (this.cannon.hp > 0) {
          const pv = this.cpivot(), th = this.cangle();
          out.push({ x: pv[0] + Math.cos(th) * 14 - 13, y: pv[1] + Math.sin(th) * 14 - 11, w: 26, h: 22, part: 'cannon' });
        }
        if (this.pod.hp > 0) out.push({ x: h.x + 48, y: h.y - 22, w: 48, h: 30, part: 'pod' });
      }
      if (this.st !== 'dying') {
        // armour: top plate and rear hull. The front-lower hull is left open so diagonal shots reach the core.
        out.push({ x: h.x + 8, y: h.y + 4, w: 104, h: 20, armor: true });
        out.push({ x: h.x + 52, y: h.y + 4, w: 60, h: 54, armor: true });
      }
      return out;
    }
    touchBoxes() {
      if (this.st === 'dying') return [];
      const h = this.hb();
      return [{ x: h.x + 10, y: h.y + 8, w: 100, h: 50 }, { x: this.x - 30, y: this.y + this.hop - 62, w: 56, h: 62 }];
    }
    hurt(dmg, owner, box) {
      if (this.st !== 'fight') return;
      const g = this.g, part = box && box.part;
      if (part === 'cannon' && this.cannon.hp > 0) {
        this.cannon.hp -= dmg;
        this.fCan = 4;
        if (this.cannon.hp <= 0) {
          const pv = this.cpivot();
          g.bigBlast(pv[0] - 10, pv[1] + 4, 24, 16, 5);
          g.addScore(owner, 3000, pv[0], pv[1]);
        } else IV.Audio.play('hit');
      } else if (part === 'pod' && this.pod.hp > 0) {
        this.pod.hp -= dmg;
        this.fPod = 4;
        if (this.pod.hp <= 0) {
          const h = this.hb();
          g.bigBlast(h.x + 76, h.y - 8, 24, 12, 5);
          g.addScore(owner, 3000, h.x + 76, h.y - 10);
        } else IV.Audio.play('hit');
      } else if (part === 'core') {
        this.core.hp -= dmg;
        this.fCore = 4;
        if (this.core.hp <= 0) this.startDying(owner);
        else IV.Audio.play('hit');
      }
    }
    startDying(owner) {
      const g = this.g;
      this.st = 'dying';
      this.dT = 0;
      this.touch = false;
      g.addScore(owner, 20000, this.x, this.y - 100);
      g.eb.length = 0;
      for (const e of g.enemies) if (e instanceof E().BMissile) e.dead = true;
      IV.Audio.play('bigboom');
      g.flashT = 12;
    }
    tick() {
      const g = this.g;
      for (const k of ['fCore', 'fCan', 'fPod']) if (this[k] > 0) this[k]--;
      if (this.st === 'dying') return this.tickDying();
      const home = g.camX + g.W - 74;
      this.walking = false;
      if (this.st === 'enter') {
        this.x -= 0.7;
        this.walking = true;
        if (this.x <= home) { this.st = 'fight'; this.x = home; }
      } else {
        if (this.t % 260 === 0) this.dx = IV.rnd(-34, 4);
        const tx = home + this.dx;
        if (Math.abs(tx - this.x) > 1) { this.x += Math.sign(tx - this.x) * 0.45; this.walking = true; }
      }
      if (this.walking) {
        this.walkT++;
        if (this.walkT % 24 === 12) { IV.Audio.play('step'); g.shake = Math.max(g.shake, 2.5); }
      }
      if (this.air) {
        this.vy += 0.17;
        this.hop += this.vy;
        if (this.hop >= 0) {
          this.hop = 0; this.air = false;
          g.shake = 7;
          IV.Audio.play('step');
          IV.Audio.play('boom');
          g.eb.push(new IV.EBullet(this.x - 34, this.y, -2.3 * g.bs, 0, 'wave'));
        }
      }
      // the walker's legs are a wall: nobody gets behind it (respawns included)
      const wall = this.x - 66;
      for (const pl of g.players) if (pl.state === 'normal' && pl.x > wall) { pl.x = wall; if (pl.vx > 0) pl.vx = 0; }
      if (this.st !== 'fight') return;
      const p = this.near();
      if (!p) return;
      const both = this.cannon.hp <= 0 && this.pod.hp <= 0;
      this.enraged = both || this.core.hp < this.core.max * 0.5;
      if (this.cannon.hp > 0) {
        const pv = this.cpivot();
        let a = (Math.atan2(p.y - 12 - pv[1], p.x - pv[0]) * 180) / Math.PI;
        if (a < 0) a += 360;
        const target = IV.clamp(Math.round((a - 130) / 10), 0, 7);
        if (this.t % 5 === 0 && this.ai !== target) this.ai += Math.sign(target - this.ai);
        if (--this.cdCannon <= 0) { this.vol = 3; this.cdCannon = (this.enraged ? 100 : 135) / g.diff; }
        if (this.vol > 0 && this.t % 11 === 0) {
          this.vol--;
          const th = this.cangle(), s = this.vol % 2 ? 3 : -3, sp = 2.8 * g.bs;
          const mx = pv[0] + Math.cos(th) * 33 - Math.sin(th) * s, my = pv[1] + Math.sin(th) * 33 + Math.cos(th) * s;
          const T = Math.min(60, Math.abs((p.x - mx) / (Math.cos(th) * sp || 1)));
          g.eb.push(new IV.EBullet(mx, my, Math.cos(th) * sp, Math.sin(th) * sp - 0.025 * T, 'shell'));
          g.burst(mx, my, 5, ['#ffffff', '#ffd040', '#ff8020']);
          IV.Audio.play('cannon');
        }
      } else if (this.t % 7 === 0) g.fx.push(new IV.FX('smoke', this.cpivot()[0] + IV.rnd(-4, 4), this.cpivot()[1], { vy: -0.4, life: 30 }));
      const h = this.hb();
      if (this.pod.hp > 0) {
        if (--this.cdPod <= 0) { this.podOpen = 44; this.mq = this.enraged ? 3 : 2; this.cdPod = (this.enraged ? 190 : 250) / g.diff; }
        if (this.podOpen > 0) {
          this.podOpen--;
          if (this.mq > 0 && this.podOpen % 12 === 0) {
            g.enemies.push(new (E().BMissile)(g, h.x + 66 + (this.mq % 3) * 8, h.y - 18, { vx: IV.rnd(-0.9, -0.2), vy: -2.8 }));
            this.mq--;
            IV.Audio.play('missile');
          }
        }
      } else if (this.t % 6 === 0) g.fx.push(new IV.FX('smoke', h.x + 76 + IV.rnd(-10, 10), h.y, { vy: -0.5, life: 34 }));
      this.coreT++;
      const cycle = both ? 190 : 300, openFor = both ? 150 : 120;
      const wantOpen = this.coreT % cycle > cycle - openFor;
      this.shut = IV.clamp(this.shut + (wantOpen ? 1 : -1), 0, 12);
      if (this.shut >= 10 && --this.cdCore <= 0) {
        const c = this.center();
        const a0 = Math.atan2(p.y - 12 - c[1], p.x - c[0]);
        const n = both ? 5 : 3;
        for (let k = 0; k < n; k++) { const a = a0 + (k - (n - 1) / 2) * 0.24; g.eshot(c[0], c[1], Math.cos(a) * 2 * g.bs, Math.sin(a) * 2 * g.bs); }
        IV.Audio.play('eshot');
        this.cdCore = (both ? 42 : 60) / g.diff;
      }
      if (this.enraged && !this.air && --this.cdStomp <= 0) {
        this.air = true;
        this.vy = -3.2;
        this.cdStomp = IV.rndi(240, 340) / g.diff;
      }
    }
    tickDying() {
      const g = this.g, h = this.hb();
      this.dT++;
      if (this.dT % 5 === 0 && this.dT < 150) {
        g.explode(h.x + IV.rnd(8, 108), h.y + IV.rnd(0, 112), Math.random() < 0.35 ? 48 : 32);
        g.shake = Math.max(g.shake, 3);
      }
      if (this.dT > 60) this.hop += 0.25;
      if (this.dT === 150) { g.bigBlast(h.x + 58, h.y + 60, 70, 50, 16); g.flashT = 24; }
      if (this.dT > 170) { this.dead = true; g.onBossDefeated(this); }
    }
    draw(ctx, cam) {
      const W = S().walker, h = this.hb();
      const bx = this.x - cam, by = this.y + this.hop;
      if (this.st === 'dying' && this.dT > 150) return;
      const ph = this.walking ? Math.floor(this.walkT / 6) % 4 : 4;
      const phF = this.walking ? (ph + 2) % 4 : 4;
      const body = this.fCore > 0;
      W.far[phF].draw(ctx, bx, by, false, body);
      if (this.pod.hp > 0) W.pod[this.podOpen > 0 ? 1 : 0].draw(ctx, h.x - cam + 76, h.y + 6, false, this.fPod > 0);
      W.hull.draw(ctx, bx, by - 54, false, body);
      const cx = Math.round(h.x - cam + 36), cy = Math.round(h.y + 36);
      const pulse = [0, 1, 2, 1][(this.t >> 3) & 3];
      W.core[this.shut >= 10 ? pulse : 0].draw(ctx, cx, cy, false, this.fCore > 0);
      const c = 12 - this.shut;
      if (c > 0) {
        for (let yy = -12; yy <= 12; yy++) {
          const inTop = yy < -12 + c, inBot = yy > 12 - c;
          if (!inTop && !inBot) continue;
          const hw = Math.floor(Math.sqrt(Math.max(0, 144 - yy * yy)));
          const edge = yy === -12 + c - 1 || yy === 12 - c + 1;
          ctx.fillStyle = edge ? '#1e2638' : (yy & 3) === 0 ? '#6d84a6' : '#4a5c7c';
          ctx.fillRect(cx - hw, cy + yy, hw * 2, 1);
        }
      }
      if (this.st === 'fight' && this.shut < 10 && this.shut > 0) { ctx.fillStyle = '#ff3020'; ctx.fillRect(cx - 6, cy, 12, 1); }
      W.near[ph].draw(ctx, bx, by, false, body);
      if (this.cannon.hp > 0) {
        const pv = this.cpivot();
        W.cannon[this.ai].draw(ctx, pv[0] - cam, pv[1], false, this.fCan > 0);
        if (this.vol > 0 && this.t % 11 < 3) {
          const th = this.cangle();
          S().muz[1].draw(ctx, pv[0] + Math.cos(th) * 34 - cam, pv[1] + Math.sin(th) * 34);
        }
      }
      if (this.st === 'fight' && this.shut >= 10 && (this.t >> 2) & 1) IV.text(ctx, 'CORE', cx, cy - 20, '#ff6040', { align: 'center' });
    }
  }

  // ======================= HIVE QUEEN =======================
  class Queen extends IV.Enemies.Enemy {
    constructor(g, x, y, o) {
      super(g, x, y, o);
      this.boss = true;
      this.showBar = true;
      this.name = 'HIVE QUEEN';
      this.hp = this.maxHp = 300 + g.loop * 60;
      this.x = g.camX + g.W + 100;
      this.y = 30;
      this.ground = g.level.surfaceY(g.level.width - 40, 100) || 176;
      this.st = 'enter';
      this.atk = 120;
      this.seqI = 0;
      this.mouth = 0;
      this.expSize = 48;
    }
    barFrac() { return Math.max(0, this.hp) / this.maxHp; }
    homeX() { return this.g.camX + this.g.W - 96; }
    center() { return [this.x, this.y]; }
    boxes() {
      if (this.st === 'dying' || this.st === 'enter') return [];
      return [
        { x: this.x - 48, y: this.y - 12, w: 26, h: 24, part: 'head' },
        { x: this.x + 2, y: this.y - 14, w: 54, h: 44, part: 'abdomen' },
        { x: this.x - 22, y: this.y - 22, w: 30, h: 30, armor: true },
      ];
    }
    touchBoxes() {
      if (this.st === 'dying') return [];
      return [{ x: this.x - 46, y: this.y - 10, w: 24, h: 20 }, { x: this.x + 4, y: this.y - 12, w: 50, h: 40 }, { x: this.x - 22, y: this.y - 20, w: 30, h: 28 }];
    }
    hurt(dmg, owner, box) {
      if (this.st === 'dying' || this.st === 'enter') return;
      this.hp -= dmg * (box && box.part === 'head' ? 1.25 : 1);
      this.flash = 4;
      if (this.hp <= 0) {
        const g = this.g;
        this.st = 'dying';
        this.dT = 0;
        this.touch = false;
        g.addScore(owner, 30000, this.x, this.y - 40);
        g.eb.length = 0;
        IV.Audio.play('bigboom');
        IV.Audio.play('screech');
        g.flashT = 12;
      } else IV.Audio.play('hit');
    }
    moveTo(tx, ty, sp) {
      const dx = tx - this.x, dy = ty - this.y, d = Math.hypot(dx, dy);
      if (d <= sp) { this.x = tx; this.y = ty; return true; }
      this.x += (dx / d) * sp;
      this.y += (dy / d) * sp;
      return false;
    }
    tick() {
      const g = this.g;
      if (this.mouth > 0) this.mouth--;
      if (this.st === 'dying') return this.tickDying();
      const p = this.near();
      if (this.st === 'enter') {
        if (this.moveTo(this.homeX(), 80, 1.4)) { this.st = 'fight'; IV.Audio.play('screech'); }
        return;
      }
      if (this.st === 'fight') {
        const tx = this.homeX() + Math.sin(this.t * 0.017) * 34, ty = 80 + Math.sin(this.t * 0.031) * 26;
        this.x += (tx - this.x) * 0.04;
        this.y += (ty - this.y) * 0.04;
        if (--this.atk <= 0 && p) this.attack(p);
        if (this.burstN > 0 && this.t % 8 === 0 && p) {
          this.burstN--;
          const sx = this.x + 66, sy = this.y + 23;
          g.aimShot(sx, sy, p, 2.8);
        }
      } else if (this.st === 'prep') {
        this.st_t++;
        this.moveTo(this.homeX() + 20, 50, 1.2);
        if (this.st_t > 55) { this.st = 'sw1'; IV.Audio.play('screech'); }
      } else if (this.st === 'sw1') {
        if (this.moveTo(g.camX + g.W - 60, this.ground - 44, 3)) this.st = 'sw2';
      } else if (this.st === 'sw2') {
        this.x -= 3.1 * g.bs;
        this.y = this.ground - 44 + Math.sin(this.t * 0.2) * 2;
        if (this.t % 10 === 0) g.fx.push(new IV.FX('debris', this.x + 30, this.ground - 2, { vx: 1, vy: -1.5, col: '#e07ab4', life: 20 }));
        if (this.x < g.camX + 60) this.st = 'sw3';
      } else if (this.st === 'sw3') {
        if (this.moveTo(this.homeX(), 80, 2.2)) { this.st = 'fight'; this.atk = 60; }
      }
    }
    attack(p) {
      const g = this.g;
      const enr = this.hp < this.maxHp * 0.5;
      const seq = this.hp < this.maxHp * 0.7 ? ['acid', 'eggs', 'sting', 'swoop', 'acid', 'sting'] : ['acid', 'eggs', 'sting'];
      const a = seq[this.seqI++ % seq.length];
      if (a === 'acid') {
        const mx = this.x - 50, my = this.y + 11;
        const n = enr ? 7 : 5;
        const base = IV.clamp((p.x - mx) / 46, -3.6, -0.6);
        for (let k = 0; k < n; k++) { const o = k - (n - 1) / 2; g.eb.push(new IV.EBullet(mx, my, base + o * 0.42, -2.2 - Math.abs(o) * 0.25, 'acid')); }
        this.mouth = 24;
        IV.Audio.play('splat');
        this.atk = (enr ? 70 : 95) / g.diff;
      } else if (a === 'eggs') {
        const n = enr ? 3 : 2;
        for (let k = 0; k < n; k++) g.enemies.push(new (E().Egg)(g, this.x + 30 + k * 6, this.y + 30, { vx: IV.rnd(-1.6, -0.3) }));
        IV.Audio.play('splat');
        this.atk = (enr ? 80 : 110) / g.diff;
      } else if (a === 'sting') {
        this.burstN = enr ? 5 : 3;
        this.atk = (enr ? 70 : 90) / g.diff;
      } else if (a === 'swoop') {
        this.st = 'prep';
        this.st_t = 0;
        this.atk = 80;
        IV.Audio.play('screech');
      }
    }
    tickDying() {
      const g = this.g;
      this.dT++;
      this.y += 0.35;
      this.x += Math.sin(this.dT * 0.3) * 0.6;
      if (this.dT % 5 === 0 && this.dT < 160) { g.explode(this.x + IV.rnd(-50, 60), this.y + IV.rnd(-30, 35), Math.random() < 0.3 ? 48 : 32); g.burst(this.x, this.y, 4, ['#a4f070', '#5cc83c']); }
      if (this.dT === 160) { g.bigBlast(this.x, this.y, 80, 50, 18); g.flashT = 26; }
      if (this.dT > 180) { this.dead = true; g.onBossDefeated(this); }
    }
    draw(ctx, cam) {
      if (this.st === 'dying' && this.dT > 160) return;
      const Q = S().queen, x = this.x - cam, y = this.y;
      const wf = this.flash > 0 || (this.st === 'dying' && (this.dT & 2));
      Q.wings[[0, 1, 2, 1][(this.t >> 1) & 3]].draw(ctx, x, y);
      Q.body[this.mouth > 0 || this.st === 'prep' || this.st === 'sw2' ? 1 : 0].drawHit(ctx, x, y, false, wf, this.st === 'dying' ? 1 : 0.5);
      if (this.st === 'prep' && (this.t & 4)) {
        ctx.fillStyle = '#ffffff';
        ctx.fillRect(Math.round(x) - 43, y - 6, 5, 3);
        ctx.fillRect(Math.round(x) - 32, y - 9, 4, 2);
        IV.text(ctx, '!', x - 36, y - 40, '#ff4040', { scale: 2, align: 'center' });
      }
    }
  }

  IV.Bosses = { Walker, Queen };
})(window.IV);
