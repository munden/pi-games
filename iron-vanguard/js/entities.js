'use strict';
// Player, bullets, pickups and visual effects.
(function (IV) {
  const S = () => IV.Sprites;
  const DIRS = {
    f: (fc) => [fc, 0], u: () => [0, -1], uf: (fc) => [fc * 0.7071, -0.7071], df: (fc) => [fc * 0.7071, 0.7071], d: () => [0, 1],
  };

  // ======================= weapons =======================
  const WEAPONS = {
    N: { cd: 7, max: 7, sfx: 'shot', fire(g, p, x, y, dx, dy) { g.pb.push(new PBullet(p, 'n', x, y, dx * 5.6, dy * 5.6, 1)); } },
    S: {
      cd: 15, max: 15, sfx: 'spread',
      fire(g, p, x, y, dx, dy) {
        const a = Math.atan2(dy, dx);
        for (const o of [-0.32, -0.16, 0, 0.16, 0.32]) g.pb.push(new PBullet(p, 's', x, y, Math.cos(a + o) * 4.6, Math.sin(a + o) * 4.6, 1));
      },
    },
    L: { cd: 15, max: 3, sfx: 'laser', fire(g, p, x, y, dx, dy) { g.pb.push(new PBullet(p, 'l', x, y, dx * 7.5, dy * 7.5, 3)); } },
    F: {
      cd: 4, max: 26, sfx: 'flame',
      fire(g, p, x, y, dx, dy) {
        const a = Math.atan2(dy, dx) + IV.rnd(-0.1, 0.1);
        g.pb.push(new PBullet(p, 'f', x, y, Math.cos(a) * 3.6, Math.sin(a) * 3.6, 0.55));
      },
    },
    H: { cd: 13, max: 4, sfx: 'homing', fire(g, p, x, y, dx, dy) { g.pb.push(new PBullet(p, 'h', x, y, dx * 2.6, dy * 2.6, 2.2)); } },
  };
  IV.WEAPONS = WEAPONS;

  // ======================= player =======================
  class Player {
    constructor(idx) {
      this.idx = idx;
      this.pal = idx === 0 ? 'p1' : 'p2';
      this.lives = 3;
      this.score = 0;
      this.nextExtend = 20000;
      this.weapon = 'N';
      this.state = 'wait';
      this.x = 0;
      this.y = 0;
      this.w = 10;
      this.h = 24;
      this.reset();
    }
    reset() {
      this.vx = 0; this.vy = 0; this.onGround = false; this.onPlat = false;
      this.facing = 1; this.aim = 'f'; this.prone = false; this.spin = false;
      this.fireCd = 0; this.invuln = 0; this.shield = 0; this.t = 0; this.runT = 0; this.drop = 0; this.flash = 0; this.deadT = 0;
    }
    get alive() { return this.state === 'normal'; }
    spawn(x) {
      this.reset();
      this.state = 'normal';
      this.x = x;
      this.y = -8;
      this.vy = 1.5;
      this.invuln = 150;
    }
    hurtbox() {
      if (this.spin) return { x: this.x - 6, y: this.y - 21, w: 12, h: 13 };
      if (this.prone) return { x: this.x - 9 + this.facing * 2, y: this.y - 8, w: 18, h: 8 };
      return { x: this.x - 4, y: this.y - 24, w: 8, h: 22 };
    }
    pose() {
      if (this.spin) return 'spin';
      if (this.prone) return 'prone';
      if (!this.onGround) return 'fall';
      return this.vx ? 'run' : 'stand';
    }
    muzzle() {
      const st = this.pose();
      if (st === 'spin') {
        const d = DIRS[this.aim](this.facing);
        return [this.x + d[0] * 10, this.y - 15 + d[1] * 10];
      }
      const aim = this.aim === 'd' ? 'f' : this.aim;
      const m = S().muzzle(st === 'fall' ? 'stand' : st, aim, Math.floor(this.runT / 5));
      return [this.x + m[0] * this.facing, this.y + m[1]];
    }
    update(g) {
      this.t++;
      if (this.flash > 0) this.flash--;
      if (this.state === 'out' || this.state === 'wait') return;
      if (this.state === 'dead') return this.updateDead(g);
      const k = IV.Input.p[this.idx];
      if (this.invuln > 0) this.invuln--;
      if (this.shield > 0) this.shield--;
      const hx = (k.r ? 1 : 0) - (k.l ? 1 : 0);
      if (hx) this.facing = hx;
      if (k.jp && this.onGround) {
        if (k.d && !hx && this.onPlat) { this.drop = 14; this.y += 1; this.onGround = false; }
        else { this.vy = -4.8; this.onGround = false; this.spin = true; }
      }
      this.prone = this.onGround && !!k.d && !hx;
      let mv = hx * 1.3;
      if (this.onGround && (this.prone || (k.u && !hx))) mv = 0;
      this.vx = mv;
      if (k.u) this.aim = hx ? 'uf' : 'u';
      else if (k.d) this.aim = this.onGround ? (hx ? 'df' : 'f') : hx ? 'df' : 'd';
      else this.aim = 'f';
      this.vy = Math.min(this.vy + 0.2, 5);
      g.level.move(this, this.drop > 0);
      if (this.drop > 0) this.drop--;
      if (this.onGround) this.spin = false;
      const minX = g.camX + 6, maxX = g.camX + g.W - 6;
      if (this.x < minX) this.x = minX;
      if (this.x > maxX) this.x = maxX;
      if (this.onGround && mv) this.runT++;
      if (this.fireCd > 0) this.fireCd--;
      if ((k.fire || k.fp) && this.fireCd <= 0) this.shoot(g);
      if (this.y > g.H + 30) this.die(g, true);
    }
    shoot(g) {
      const W = WEAPONS[this.weapon] || WEAPONS.N;
      let n = 0;
      for (const b of g.pb) if (b.owner === this && !b.dead) n++;
      if (n >= W.max) return;
      const d = DIRS[this.aim](this.facing);
      const m = this.muzzle();
      W.fire(g, this, m[0], m[1], d[0], d[1]);
      this.fireCd = W.cd;
      this.flash = 3;
      IV.Audio.play(W.sfx);
    }
    hit(g) {
      if (this.state !== 'normal' || this.invuln > 0 || this.shield > 0 || g.godMode) return false;
      this.die(g, false);
      return true;
    }
    die(g, pit) {
      if (this.state !== 'normal') return;
      this.state = 'dead';
      this.deadT = 0;
      this.pit = pit;
      this.vy = pit ? 0 : -3.4;
      this.vx = -this.facing * 1.1;
      this.spin = false;
      this.prone = false;
      this.weapon = 'N';
      this.shield = 0;
      IV.Audio.play('die');
      if (!pit) g.burst(this.x, this.y - 14, 10, ['#ffffff', '#ffd040', '#ff5030']);
    }
    updateDead(g) {
      this.deadT++;
      if (!this.pit) {
        if (!this.onGround) {
          this.vy = Math.min(this.vy + 0.2, 5);
          g.level.move(this, false);
          if (this.onGround) this.vx = 0;
        }
        if (this.y > g.H + 30) this.pit = true;
      }
      if (this.deadT > 80) {
        if (this.lives > 0) {
          this.lives--;
          const other = g.players.find((p) => p !== this && p.alive);
          let x = other ? other.x : g.camX + 50;
          x = g.findSpawnX(IV.clamp(x, g.camX + 30, g.camX + g.W - 30));
          this.spawn(x);
        } else {
          this.state = 'out';
          this.x = -999;
        }
      }
    }
    draw(ctx, cam) {
      if (this.state === 'out' || this.state === 'wait') return;
      if (this.state === 'normal' && this.invuln > 0 && this.invuln < 140 && (this.t & 4)) return;
      const Sp = S();
      let spr, flip = this.facing < 0;
      if (this.state === 'dead') {
        if (this.pit) return;
        if (this.deadT > 50 && (this.deadT & 2)) return;
        spr = this.onGround ? Sp.soldier(this.pal, 'dead', 0) : Sp.soldier(this.pal, 'spin', (this.deadT >> 2) & 3);
      } else {
        const st = this.pose();
        if (st === 'spin') spr = Sp.soldier(this.pal, 'spin', (this.t >> 2) & 3);
        else if (st === 'prone') spr = Sp.soldier(this.pal, 'prone', 0);
        else if (st === 'run') spr = Sp.soldier(this.pal, 'run', Math.floor(this.runT / 5) % 6, this.aim === 'd' ? 'f' : this.aim);
        else spr = Sp.soldier(this.pal, st, 0, this.aim === 'df' || this.aim === 'd' ? (st === 'fall' ? 'df' : 'f') : this.aim);
      }
      spr.draw(ctx, this.x - cam, this.y, flip);
      if (this.state === 'normal' && this.flash > 0 && !this.spin) {
        const m = this.muzzle();
        Sp.muz[this.t & 1].draw(ctx, m[0] - cam, m[1]);
      }
      if (this.shield > 0 && this.state === 'normal') {
        if (this.shield > 120 || this.t & 4) {
          ctx.strokeStyle = this.t & 2 ? '#e0b0ff' : '#9a60ff';
          ctx.beginPath();
          ctx.arc(Math.round(this.x - cam) + 0.5, Math.round(this.y - 13) + 0.5, 17, 0, Math.PI * 2);
          ctx.stroke();
        }
      }
      if (this.state === 'normal' && this.invuln > 100 && IV.Game.numP > 1) {
        IV.text(ctx, this.idx ? '2P' : '1P', this.x - cam, this.y - 42, this.idx ? '#ff8a8a' : '#8ab8ff', { align: 'center' });
      }
    }
  }
  IV.Player = Player;

  // ======================= player bullets =======================
  class PBullet {
    constructor(owner, kind, x, y, vx, vy, dmg) {
      this.owner = owner; this.kind = kind; this.x = x; this.y = y; this.vx = vx; this.vy = vy; this.dmg = dmg;
      this.life = 0; this.dead = false;
      this.pierce = kind === 'l' || kind === 'f';
      this.hits = this.pierce ? new Set() : null;
    }
    update(g) {
      this.life++;
      const k = this.kind;
      if (k === 'f') {
        this.vx *= 0.94; this.vy = this.vy * 0.94 - 0.04;
        if (this.life > 24) this.dead = true;
      } else if (k === 'h') {
        if (!this.target || this.target.dead || this.target.dying) this.target = g.nearestEnemy(this.x, this.y);
        const sp = Math.min(4.6, 2.6 + this.life * 0.08);
        let a = Math.atan2(this.vy, this.vx);
        if (this.target && this.life > 4) {
          const c = this.target.center();
          const ta = Math.atan2(c[1] - this.y, c[0] - this.x);
          let da = ta - a;
          while (da > Math.PI) da -= Math.PI * 2;
          while (da < -Math.PI) da += Math.PI * 2;
          a += IV.clamp(da, -0.13, 0.13);
        }
        this.vx = Math.cos(a) * sp; this.vy = Math.sin(a) * sp;
        if (this.life % 3 === 0) g.fx.push(new FX('smoke', this.x, this.y, { life: 14 }));
        if (this.life > 200) this.dead = true;
      }
      this.x += this.vx;
      this.y += this.vy;
      if (this.x < g.camX - 20 || this.x > g.camX + g.W + 20 || this.y < -20 || this.y > g.H + 20) this.dead = true;
    }
    box() {
      switch (this.kind) {
        case 's': { const r = this.life > 8 ? 4 : 3; return { x: this.x - r, y: this.y - r, w: r * 2, h: r * 2 }; }
        case 'l': return { x: this.x - 5, y: this.y - 5, w: 10, h: 10 };
        case 'f': { const r = 3 + Math.min(5, this.life * 0.25); return { x: this.x - r, y: this.y - r, w: r * 2, h: r * 2 }; }
        case 'h': return { x: this.x - 4, y: this.y - 4, w: 8, h: 8 };
        default: return { x: this.x - 3, y: this.y - 3, w: 6, h: 6 };
      }
    }
    draw(ctx, cam) {
      const Sp = S(), x = this.x - cam, y = this.y;
      switch (this.kind) {
        case 's': (this.life > 8 ? Sp.b.s2 : Sp.b.s1).draw(ctx, x, y); break;
        case 'l': {
          const len = 3;
          for (const [w, col] of [[5, '#1a78c8'], [3, '#60e0ff'], [1, '#ffffff']]) {
            ctx.strokeStyle = col;
            ctx.lineWidth = w;
            ctx.beginPath();
            ctx.moveTo(Math.round(x - this.vx * len), Math.round(y - this.vy * len));
            ctx.lineTo(Math.round(x), Math.round(y));
            ctx.stroke();
          }
          break;
        }
        case 'f': Sp.flame[Math.min(5, Math.floor(this.life / 4))].draw(ctx, x, y); break;
        case 'h': {
          ctx.save();
          ctx.translate(Math.round(x), Math.round(y));
          ctx.rotate(Math.round(Math.atan2(this.vy, this.vx) / (Math.PI / 8)) * (Math.PI / 8));
          Sp.b.h.draw(ctx, 0, 0);
          ctx.restore();
          break;
        }
        default: Sp.b.n.draw(ctx, x, y);
      }
    }
  }
  IV.PBullet = PBullet;

  // ======================= enemy bullets =======================
  class EBullet {
    constructor(x, y, vx, vy, kind, o) {
      this.x = x; this.y = y; this.vx = vx; this.vy = vy; this.kind = kind || 'e';
      this.life = 0; this.dead = false;
      this.grav = this.kind === 'shell' ? 0.05 : this.kind === 'acid' ? 0.1 : this.kind === 'bomb' ? 0.14 : 0;
      this.r = { e: 2.5, shell: 4, acid: 3, bomb: 3, wave: 6 }[this.kind] || 3;
      Object.assign(this, o || {});
    }
    update(g) {
      this.life++;
      this.vy += this.grav;
      this.x += this.vx;
      this.y += this.vy;
      if (this.kind === 'wave') {
        if (this.life > 160) this.dead = true;
        if (this.life % 4 === 0) g.fx.push(new FX('debris', this.x, this.y - 2, { vx: IV.rnd(-0.5, 0.5), vy: IV.rnd(-2, -1), col: '#a08060', life: 20 }));
        if (!g.level.groundAt(this.x, this.y + 2)) this.dead = true;
      } else if (this.grav && g.level.groundAt(this.x, this.y + this.r) && this.vy > 0) {
        this.dead = true;
        if (this.kind === 'acid') { IV.Audio.play('splat'); g.burst(this.x, this.y, 5, ['#a4f070', '#5cc83c', '#2e9426']); }
        else { g.explode(this.x, this.y - 4, 16); }
      }
      if (this.x < g.camX - 30 || this.x > g.camX + g.W + 30 || this.y < -60 || this.y > g.H + 20) this.dead = true;
    }
    box() {
      if (this.kind === 'wave') return { x: this.x - 7, y: this.y - 11, w: 14, h: 11 };
      return { x: this.x - this.r, y: this.y - this.r, w: this.r * 2, h: this.r * 2 };
    }
    draw(ctx, cam, t) {
      const Sp = S(), x = this.x - cam;
      switch (this.kind) {
        case 'shell': Sp.b.shell.draw(ctx, x, this.y); break;
        case 'acid': Sp.b.acid.draw(ctx, x, this.y); break;
        case 'bomb': Sp.b.bomb.draw(ctx, x, this.y); break;
        case 'wave': Sp.b.wave[(t >> 2) & 1].draw(ctx, x, this.y); break;
        default: Sp.b.e[(t >> 2) & 1].draw(ctx, x, this.y);
      }
    }
  }
  IV.EBullet = EBullet;

  // ======================= pickups =======================
  class Pickup {
    constructor(x, y, kind) {
      this.x = x; this.y = y; this.kind = kind; this.vx = IV.rnd(-0.4, 0.4); this.vy = -3.2;
      this.w = 12; this.h = 12; this.t = 0; this.dead = false; this.bounces = 0;
    }
    update(g) {
      this.t++;
      if (!this.onGround) {
        this.vy = Math.min(this.vy + 0.14, 3);
        g.level.move(this, false);
        if (this.onGround && this.bounces < 1) { this.vy = -1.8; this.onGround = false; this.bounces++; }
        if (this.onGround) this.vx = 0;
      }
      if (this.y > g.H + 20 || this.x < g.camX - 30) this.dead = true;
    }
    box() { return { x: this.x - 9, y: this.y - 15, w: 18, h: 15 }; }
    draw(ctx, cam) {
      const s = S().pick[this.kind];
      const bob = this.onGround ? Math.round(Math.sin(this.t * 0.1)) : 0;
      s.draw(ctx, this.x - cam, this.y + bob - 1, false, (this.t % 40) < 3);
    }
  }
  IV.Pickup = Pickup;

  // ======================= effects =======================
  class FX {
    constructor(type, x, y, o) {
      this.type = type; this.x = x; this.y = y; this.t = 0; this.dead = false;
      this.vx = 0; this.vy = 0;
      Object.assign(this, o || {});
      if (type === 'exp') { this.size = this.size || 32; this.rate = this.rate || 3; this.life = 8 * this.rate; }
      if (!this.life) this.life = 20;
    }
    update() {
      this.t++;
      if (this.delay > 0) { this.delay--; this.t--; return; }
      this.x += this.vx;
      this.y += this.vy;
      if (this.type === 'debris' || this.type === 'chunk') this.vy += 0.15;
      if (this.type === 'smoke') { this.vy -= 0.02; this.vx *= 0.96; }
      if (this.type === 'spark') { this.vx *= 0.9; this.vy *= 0.9; }
      if (this.t >= this.life) this.dead = true;
    }
    draw(ctx, cam) {
      if (this.delay > 0) return;
      const x = Math.round(this.x - cam), y = Math.round(this.y);
      switch (this.type) {
        case 'exp': S().exp(this.size, Math.min(7, Math.floor(this.t / this.rate))).draw(ctx, x, y); break;
        case 'spark': ctx.fillStyle = this.t < 3 ? '#ffffff' : this.col || '#ffd040'; ctx.fillRect(x, y, 1, 1); break;
        case 'debris': ctx.fillStyle = this.col || '#c8a080'; ctx.fillRect(x, y, this.sz || 1, this.sz || 1); break;
        case 'chunk': ctx.fillStyle = this.t & 4 ? '#ffd040' : this.col || '#6a7080'; ctx.fillRect(x - 1, y - 1, 3, 2); break;
        case 'smoke': {
          const f = this.t / this.life;
          ctx.fillStyle = f < 0.3 ? '#9a8a88' : f < 0.65 ? '#5e5054' : '#3a3036';
          const r = 1 + Math.floor(f * 3);
          ctx.fillRect(x - r, y - r, r * 2, r * 2);
          break;
        }
        case 'hitflash': ctx.fillStyle = this.t < 2 ? '#ffffff' : '#ffd040'; ctx.fillRect(x - 2, y - 2, 4, 4); break;
        case 'text': IV.text(ctx, this.txt, x, y - this.t * 0.3, this.t & 4 ? '#ffffff' : this.col || '#ffd040', { align: 'center' }); break;
        default: break;
      }
    }
  }
  IV.FX = FX;
})(window.IV);
