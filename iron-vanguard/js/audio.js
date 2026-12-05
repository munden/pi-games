'use strict';
// Synthesised sound effects and a small step-sequencer for chiptune music (all original).
(function (IV) {
  const A = (IV.Audio = { ctx: null, muted: false, trackName: null });
  try { A.muted = localStorage.getItem('iv_mute') === '1'; } catch (e) { /* ignore */ }

  A.init = function () {
    if (A.ctx) {
      if (A.ctx.state === 'suspended') A.ctx.resume();
      return;
    }
    const AC = window.AudioContext || window.webkitAudioContext;
    if (!AC) return;
    const c = (A.ctx = new AC());
    A.master = c.createGain();
    A.master.gain.value = A.muted ? 0 : 0.7;
    const comp = c.createDynamicsCompressor();
    comp.threshold.value = -14;
    comp.ratio.value = 4;
    A.master.connect(comp);
    comp.connect(c.destination);
    A.sfx = c.createGain();
    A.sfx.gain.value = 0.55;
    A.sfx.connect(A.master);
    A.mus = c.createGain();
    A.mus.gain.value = 0.3;
    A.mus.connect(A.master);
    const len = c.sampleRate;
    const buf = c.createBuffer(1, len, c.sampleRate);
    const d = buf.getChannelData(0);
    for (let i = 0; i < len; i++) d[i] = Math.random() * 2 - 1;
    A.noiseBuf = buf;
    setInterval(tick, 25);
    if (A.pending) {
      const p = A.pending;
      A.pending = null;
      A.music(p);
    }
  };

  A.setMuted = function (m) {
    A.muted = m;
    try { localStorage.setItem('iv_mute', m ? '1' : '0'); } catch (e) { /* ignore */ }
    if (A.master) A.master.gain.value = m ? 0 : 0.7;
  };
  A.duck = function (on) {
    if (A.mus) A.mus.gain.value = on ? 0.1 : 0.3;
  };

  function tone(o) {
    const c = A.ctx;
    const t = o.t || c.currentTime;
    const osc = c.createOscillator();
    osc.type = o.type || 'square';
    osc.frequency.setValueAtTime(o.f, t);
    if (o.f2) osc.frequency.exponentialRampToValueAtTime(Math.max(20, o.f2), t + o.d);
    const g = c.createGain();
    const v = o.v || 0.2;
    g.gain.setValueAtTime(0.0001, t);
    g.gain.linearRampToValueAtTime(v, t + (o.a || 0.004));
    if (o.sus) g.gain.setValueAtTime(v * 0.7, t + o.d * 0.6);
    g.gain.exponentialRampToValueAtTime(0.0001, t + o.d);
    osc.connect(g);
    g.connect(o.dest || A.sfx);
    osc.start(t);
    osc.stop(t + o.d + 0.03);
  }
  function noise(o) {
    const c = A.ctx;
    const t = o.t || c.currentTime;
    const src = c.createBufferSource();
    src.buffer = A.noiseBuf;
    src.loop = true;
    const f = c.createBiquadFilter();
    f.type = o.ft || 'lowpass';
    f.frequency.setValueAtTime(o.f || 2000, t);
    if (o.f2) f.frequency.exponentialRampToValueAtTime(Math.max(20, o.f2), t + o.d);
    f.Q.value = o.q || 1;
    const g = c.createGain();
    g.gain.setValueAtTime(0.0001, t);
    g.gain.linearRampToValueAtTime(o.v || 0.2, t + (o.a || 0.003));
    g.gain.exponentialRampToValueAtTime(0.0001, t + o.d);
    src.connect(f);
    f.connect(g);
    g.connect(o.dest || A.sfx);
    src.start(t, Math.random() * 0.5);
    src.stop(t + o.d + 0.03);
  }

  const S = {
    shot: (t) => { tone({ type: 'square', f: 1100, f2: 260, d: 0.06, v: 0.07, t }); noise({ f: 5000, d: 0.04, v: 0.05, ft: 'highpass', t }); },
    spread: (t) => { tone({ type: 'square', f: 480, f2: 110, d: 0.11, v: 0.1, t }); noise({ f: 1600, d: 0.08, v: 0.08, t }); },
    laser: (t) => { tone({ type: 'sawtooth', f: 2200, f2: 180, d: 0.18, v: 0.07, t }); tone({ type: 'square', f: 1400, f2: 300, d: 0.1, v: 0.04, t }); },
    flame: (t) => { noise({ f: 1100, f2: 300, d: 0.14, v: 0.1, ft: 'bandpass', q: 0.8, t }); },
    homing: (t) => { tone({ type: 'triangle', f: 300, f2: 1100, d: 0.14, v: 0.12, t }); noise({ f: 2600, d: 0.12, v: 0.05, ft: 'bandpass', t }); },
    eshot: (t) => { tone({ type: 'square', f: 360, f2: 180, d: 0.07, v: 0.05, t }); },
    cannon: (t) => { noise({ f: 900, f2: 80, d: 0.3, v: 0.25, t }); tone({ type: 'sine', f: 160, f2: 50, d: 0.25, v: 0.25, t }); },
    hit: (t) => { tone({ type: 'square', f: 1400, f2: 700, d: 0.03, v: 0.04, t }); },
    clank: (t) => { tone({ type: 'triangle', f: 2600, f2: 1900, d: 0.05, v: 0.06, t }); noise({ f: 6000, d: 0.03, v: 0.04, ft: 'highpass', t }); },
    boom: (t) => { noise({ f: 2000, f2: 90, d: 0.42, v: 0.32, t }); tone({ type: 'sine', f: 130, f2: 40, d: 0.32, v: 0.28, t }); },
    bigboom: (t) => {
      noise({ f: 2600, f2: 60, d: 1.3, v: 0.5, t });
      tone({ type: 'sine', f: 95, f2: 25, d: 1.1, v: 0.45, t });
      noise({ f: 900, f2: 50, d: 0.9, v: 0.3, t: t + 0.18 });
    },
    die: (t) => { for (let i = 0; i < 6; i++) tone({ type: 'square', f: 700 - i * 95, f2: 560 - i * 90, d: 0.09, v: 0.12, t: t + i * 0.075 }); },
    power: (t) => { for (let i = 0; i < 6; i++) tone({ type: 'square', f: 523 * Math.pow(2, (i * 4) / 12), d: 0.09, v: 0.1, t: t + i * 0.05 }); },
    extend: (t) => { [0, 4, 7, 12, 7, 12].forEach((s, i) => tone({ type: 'square', f: 659 * Math.pow(2, s / 12), d: 0.1, v: 0.1, t: t + i * 0.07 })); },
    step: (t) => { noise({ f: 400, f2: 50, d: 0.25, v: 0.4, t }); tone({ type: 'sine', f: 70, f2: 30, d: 0.25, v: 0.4, t }); },
    alarm: (t) => { for (let i = 0; i < 4; i++) { tone({ type: 'square', f: 880, d: 0.17, v: 0.09, t: t + i * 0.42, sus: 1 }); tone({ type: 'square', f: 622, d: 0.17, v: 0.09, t: t + i * 0.42 + 0.21, sus: 1 }); } },
    select: (t) => { tone({ type: 'square', f: 660, f2: 1320, d: 0.08, v: 0.1, t }); },
    pause: (t) => { tone({ type: 'square', f: 988, d: 0.06, v: 0.08, t }); tone({ type: 'square', f: 1318, d: 0.08, v: 0.08, t: t + 0.07 }); },
    missile: (t) => { noise({ f: 700, f2: 2600, d: 0.3, v: 0.12, ft: 'bandpass', q: 2, t }); },
    screech: (t) => { tone({ type: 'sawtooth', f: 700, f2: 1500, d: 0.25, v: 0.1, t }); tone({ type: 'sawtooth', f: 1500, f2: 500, d: 0.45, v: 0.09, t: t + 0.22 }); },
    splat: (t) => { noise({ f: 700, f2: 200, d: 0.12, v: 0.12, t }); },
    shield: (t) => { tone({ type: 'sine', f: 300, f2: 1200, d: 0.4, v: 0.14, t }); },
  };
  const TH = { shot: 0.05, hit: 0.04, clank: 0.05, boom: 0.06, bigboom: 0.25, eshot: 0.05, flame: 0.08, splat: 0.06, step: 0.1 };
  const last = {};
  A.play = function (name) {
    if (!A.ctx || A.muted || !S[name]) return;
    const now = A.ctx.currentTime;
    const th = TH[name] || 0.02;
    if (last[name] && now - last[name] < th) return;
    last[name] = now;
    S[name](now);
  };

  // ---------- music ----------
  const SEMI = { C: 0, D: 2, E: 4, F: 5, G: 7, A: 9, B: 11 };
  function freq(n) {
    const m = /^([A-G])(#|b)?(-?\d)$/.exec(n);
    if (!m) return 0;
    const midi = 12 * (+m[3] + 1) + SEMI[m[1]] + (m[2] === '#' ? 1 : m[2] === 'b' ? -1 : 0);
    return 440 * Math.pow(2, (midi - 69) / 12);
  }
  function seq(str) {
    const tok = str.trim().split(/\s+/);
    const ev = new Array(tok.length).fill(null);
    for (let i = 0; i < tok.length; i++) {
      const t = tok[i];
      if (t === '-' || t === '.') continue;
      let len = 1;
      while (tok[i + len] === '-') len++;
      ev[i] = { n: t, f: freq(t), len };
    }
    return ev;
  }
  const rep = (s, n) => Array(n).fill(s).join(' ');
  const arp = (chords) => chords.map((c) => rep(c, 4)).join(' ');

  const TRACKS = {
    title: {
      bpm: 112,
      lead: 'E4 - B4 - - - A4 - G4 - F#4 - G4 - - - E4 - B4 - - - D5 - C5 - B4 - A4 - - - ' +
        'C5 - - - B4 - - - A4 - - - G4 - F#4 - G4 - - - - - - - F#4 - - - D#4 - - -',
      bass: 'E2 - - - E2 - - - E3 - - - E2 - - - C2 - - - C2 - - - C3 - - - C2 - - - ' +
        'A1 - - - A1 - - - A2 - - - A1 - - - B1 - - - B1 - - - B2 - - - B1 - - -',
      arp: arp(['E4 G4 B4 G4', 'C4 E4 G4 E4', 'A3 C4 E4 C4', 'B3 D#4 F#4 D#4']),
      drums: 'K . . . H . . . S . . . H . . . K . . . H . K . S . . . H . H .',
    },
    stage1: {
      bpm: 142,
      lead:
        'E4 - - - G4 - A4 - B4 - - - A4 - G4 - E4 - - - - - D4 - E4 - - - G4 - - - ' +
        'F#4 - - - A4 - B4 - D5 - - - B4 - A4 - B4 - - - - - - - D#5 - - - F#5 - - - ' +
        'E5 - - - D5 - B4 - D5 - - - B4 - A4 - G4 - - - A4 - B4 - G4 - E4 - - - - - ' +
        'A4 - - - B4 - C5 - D5 - - - C5 - B4 - B4 - - - A4 - G4 - F#4 - - - D#4 - - -',
      bass:
        'E2 . E2 . E3 . E2 . E2 . E2 . D3 . E3 . C2 . C2 . C3 . C2 . C2 . C2 . B2 . C3 . ' +
        'D2 . D2 . D3 . D2 . D2 . D2 . C3 . D3 . B1 . B1 . B2 . B1 . B1 . B1 . A2 . B2 . ' +
        'E2 . E2 . E3 . E2 . E2 . E2 . D3 . E3 . C2 . C2 . C3 . C2 . C2 . C2 . B2 . C3 . ' +
        'A1 . A1 . A2 . A1 . A1 . A1 . G2 . A2 . B1 . B1 . B2 . B1 . B1 . B1 . A2 . B2 .',
      arp: arp(['E5 G5 B5 G5', 'C5 E5 G5 E5', 'D5 F#5 A5 F#5', 'B4 D#5 F#5 D#5', 'E5 G5 B5 G5', 'C5 E5 G5 E5', 'A4 C5 E5 C5', 'B4 D#5 F#5 D#5']),
      drums: 'K . H . S . H K K . H . S . H H',
    },
    stage2: {
      bpm: 128,
      lead:
        'A4 - - - - - C5 - B4 - - - E4 - - - F4 - - - - - E4 - D4 - E4 - - - - - ' +
        'A4 - - - C5 - D5 - E5 - - - D5 - C5 - D#5 - - - - - - - E5 - - - - - - - ' +
        'A5 - - - G5 - E5 - G5 - - - F5 - E5 - F5 - - - E5 - D5 - C5 - B4 - - - - - ' +
        'C5 - - - D5 - E5 - F5 - - - E5 - D5 - E5 - - - - - - - G#4 - - - - - - -',
      bass:
        'A1 . . A1 . . A2 . A1 . . A1 . . G2 . F1 . . F1 . . F2 . F1 . . F1 . . E2 . ' +
        'D2 . . D2 . . D3 . D2 . . D2 . . C3 . E1 . . E1 . . E2 . E1 . . E1 . . D2 . ' +
        'A1 . . A1 . . A2 . A1 . . A1 . . G2 . F1 . . F1 . . F2 . F1 . . F1 . . E2 . ' +
        'D2 . . D2 . . D3 . D2 . . D2 . . C3 . E1 . . E1 . . E2 . E1 . . E1 . . D2 .',
      arp: arp(['A4 C5 E5 C5', 'F4 A4 C5 A4', 'D4 F4 A4 F4', 'E4 G#4 B4 G#4']),
      drums: 'K . . H S . . H K . K H S . H .',
    },
    boss: {
      bpm: 168,
      lead:
        'B4 - C5 - B4 - A#4 - B4 - - - E5 - - - D5 - C5 - B4 - C5 - B4 - A4 - G4 - F#4 - ' +
        'B4 - C5 - B4 - A#4 - B4 - - - G5 - - - F#5 - E5 - D#5 - E5 - F#5 - - - B4 - - -',
      bass:
        'E2 . E3 . E2 . E3 . F2 . F3 . F2 . F3 . E2 . E3 . E2 . E3 . G2 . G3 . F#2 . F#3 . ' +
        'E2 . E3 . E2 . E3 . F2 . F3 . F2 . F3 . B1 . B2 . B1 . B2 . B1 . B2 . A#1 . B2 .',
      drums: 'K . H K S . H . K K H . S . S S',
    },
    clear: {
      bpm: 150, once: true,
      lead: 'E5 - G5 - B5 - E6 - - - D6 - E6 - - - - - - - - - - -',
      bass: 'E3 - - - - - - - C3 - - - D3 - E3 - - - - - - - - -',
      drums: 'K . . . S . . . K . K . S . . . K . . . . . . .',
    },
    over: {
      bpm: 96, once: true,
      lead: 'E4 - D4 - C4 - B3 - - - - - A3 - - - - - - -',
      bass: 'A2 - - - - - - - E2 - - - - - A1 - - - - - -',
    },
    ending: {
      bpm: 104,
      lead: 'E5 - - - B4 - - - C5 - D5 - E5 - - - G5 - - - F#5 - E5 - D5 - - - B4 - - - ' +
        'C5 - - - D5 - E5 - D5 - C5 - B4 - - - A4 - B4 - C5 - D5 - B4 - - - - - - -',
      bass: 'E2 - - - - - - - C2 - - - - - - - G1 - - - - - - - D2 - - - - - - - ' +
        'A1 - - - - - - - C2 - - - - - - - D2 - - - - - - - B1 - - - - - - -',
      arp: ['E4 G4 B4 G4', 'C4 E4 G4 E4', 'G3 B3 D4 B3', 'D4 F#4 A4 F#4', 'A3 C4 E4 C4', 'C4 E4 G4 E4', 'D4 F#4 A4 F#4', 'B3 D#4 F#4 D#4'].map((c) => rep(c, 2)).join(' '),
      drums: 'K . . . H . . . S . . . H . . .',
    },
  };
  const compiled = {};
  function compile(name) {
    if (compiled[name]) return compiled[name];
    const t = TRACKS[name];
    const ch = {};
    let len = 0;
    for (const k of ['lead', 'bass', 'arp', 'drums']) {
      if (!t[k]) continue;
      ch[k] = k === 'drums' ? t[k].trim().split(/\s+/) : seq(t[k]);
      len = Math.max(len, ch[k].length);
    }
    return (compiled[name] = { bpm: t.bpm, once: !!t.once, ch, len });
  }

  A.music = function (name) {
    if (!A.ctx) { A.pending = name; return; }
    if (A.trackName === name && A.track) return;
    A.trackName = name;
    A.track = name ? compile(name) : null;
    A.step = 0;
    A.nextT = A.ctx.currentTime + 0.06;
  };
  A.stopMusic = function () { A.track = null; A.trackName = null; A.pending = null; };

  function playNote(kind, ev, t, sd) {
    const d = ev.len * sd;
    if (kind === 'lead') {
      tone({ type: 'square', f: ev.f, d: d * 0.95, v: 0.075, t, dest: A.mus, sus: 1, a: 0.01 });
      tone({ type: 'triangle', f: ev.f * 2, d: d * 0.6, v: 0.025, t, dest: A.mus });
    } else if (kind === 'bass') {
      tone({ type: 'sawtooth', f: ev.f, d: Math.max(sd * 0.9, d * 0.9), v: 0.11, t, dest: A.mus, sus: 1 });
      tone({ type: 'triangle', f: ev.f, d: Math.max(sd * 0.9, d * 0.9), v: 0.16, t, dest: A.mus, sus: 1 });
    } else if (kind === 'arp') {
      tone({ type: 'square', f: ev.f, d: sd * 0.8, v: 0.022, t, dest: A.mus });
    }
  }
  function drum(k, t) {
    if (k === 'K') { tone({ type: 'sine', f: 160, f2: 40, d: 0.14, v: 0.5, t, dest: A.mus }); }
    else if (k === 'S') { noise({ f: 1900, d: 0.13, v: 0.22, ft: 'bandpass', q: 0.7, t, dest: A.mus }); tone({ type: 'triangle', f: 220, f2: 120, d: 0.08, v: 0.15, t, dest: A.mus }); }
    else if (k === 'H') { noise({ f: 7500, d: 0.035, v: 0.07, ft: 'highpass', t, dest: A.mus }); }
  }
  function tick() {
    if (!A.ctx || !A.track) return;
    const tr = A.track, sd = 60 / tr.bpm / 4;
    if (A.nextT < A.ctx.currentTime - 0.3) A.nextT = A.ctx.currentTime + 0.05;
    while (A.nextT < A.ctx.currentTime + 0.15) {
      for (const k in tr.ch) {
        const arr = tr.ch[k];
        const ev = arr[A.step % arr.length];
        if (!ev) continue;
        if (k === 'drums') { if (ev !== '.') drum(ev, A.nextT); }
        else if (ev.f) playNote(k, ev, A.nextT, sd);
      }
      A.nextT += sd;
      A.step++;
      if (tr.once && A.step >= tr.len) { A.track = null; break; }
    }
  }
})(window.IV);
