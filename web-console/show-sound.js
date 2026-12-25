"use strict";
// The sounds of the preview, and the sound track of uploaded files. It makes the same samples as
// r4/firmware/keyboard/main/show_sound.c; r4/tools/test-show.py compares both.
const KnSound = (sounds=>{
  const RATE = 48000, TICK = 480, VOICES = 12, PARTS = 6, ATTACK = 96, TRACK_RATE = 12000, BLOCK = 256, PER_BLOCK = 505;
  const TUNE = sounds.findIndex(s=>s[0] === "BIRTHDAY"), int = Math.trunc;
  const table = Array.from({length:257}, (_, i)=>Math.round(32767 * Math.sin(2 * Math.PI * i / 256)));
  const top = Array.from({length:12}, (_, i)=>Math.round(440 * 2 ** ((i + 51) / 12) / RATE * 2 ** 32));
  const sine = phase=>{ const i = phase >>> 24; return table[i] + ((table[i + 1] - table[i]) * (phase >>> 16 & 255) >> 8); };
  const stepOf = note=>{ const n = Math.max(0, Math.min(131, note)); return top[n % 12] >>> 10 - int(n / 12); };
  const times = (p, n)=>Math.imul(p, n) >>> 0;
  function mixer() {
    let voices, parts, within;
    const stop = ()=>{ voices = Array.from({length:VOICES}, ()=>({left:0})); parts = Array(PARTS).fill(null); within = 0; };
    stop();
    function strike(n, shift) {
      let at = 0;
      for (let i = 1; i < VOICES; i++) if (voices[i].left < voices[at].left) at = i;
      const [, wave, first, last, length, level] = n, samples = length * TICK, from = stepOf(first + shift), to = stepOf(last + shift);
      voices[at] = {phase:0, step:from, age:0, left:samples, scale:int(32767 * 1024 / samples), random:1, slide:int((to - from) / samples), from:0, to:0, wave, level};
    }
    function start(id, shift = 0) {
      if (!id) { stop(); return; }
      let at = 0;
      if (id < TUNE) {
        at = 1;
        for (let i = 1; i < PARTS; i++) if (parts[at] && (!parts[i] || parts[i].tick > parts[at].tick)) at = i;
      }
      parts[at] = {id, shift, next:0, tick:0};
    }
    function tick() {
      parts.forEach((p, i)=>{
        if (!p) return;
        const length = sounds[p.id][1], notes = notesOf(p.id);
        if (length && p.tick >= length) p.tick = p.next = 0;
        while (p.next < notes.length && notes[p.next][0] <= p.tick) strike(notes[p.next++], p.shift);
        p.tick++;
        if (!length && p.next >= notes.length) parts[i] = null;
      });
    }
    function sample(v) {
      const p = v.phase;
      let s;
      if (v.wave === 0) s = sine(p);
      else if (v.wave === 1) s = sine(p) * 5 + sine(times(p, 4)) * 2 + sine(times(p, 7)) >> 3;
      else if (v.wave === 2) s = sine(p) * 4 + sine(times(p, 2)) * 2 + sine(times(p, 3)) + sine(times(p, 5)) >> 3;
      else if (v.wave === 3) s = p >>> 31 ? -12000 : 12000;
      else s = v.from + ((v.to - v.from) * (p >>> 17) >> 15);
      v.phase = p + v.step >>> 0;
      if (v.wave === 4 && v.phase < p) {
        v.random = (v.random >>> 1 ^ (v.random & 1 ? 0xa3000000 : 0)) >>> 0;
        v.from = v.to; v.to = (v.random & 0x7fff) - 16384;
      }
      v.step = v.step + v.slide >>> 0;
      let gain = v.left * v.scale >>> 10;
      gain = gain * gain >> 15;
      if (v.age < ATTACK) gain = int(gain * v.age++ / ATTACK);
      v.left--;
      return (s * gain >> 15) * v.level >> 8;
    }
    function render(mix, volume) { // Adds 48 kHz samples to an Int32Array.
      for (let at = 0; at < mix.length;) {
        if (!within) tick();
        const n = Math.min(TICK - within, mix.length - at);
        for (const v of voices) for (let j = 0; j < n && v.left; j++) mix[at + j] += int(sample(v) * volume / 100);
        at += n; within = (within + n) % TICK;
      }
    }
    return {start, render};
  }
  const cache = new Map(), notesOf = id=>{
    if (!cache.has(id)) { const flat = sounds[id].slice(2), notes = []; for (let i = 0; i < flat.length; i += 6) notes.push(flat.slice(i, i + 6)); cache.set(id, notes); }
    return cache.get(id);
  };

  // ---- Sound of a clip: IMA ADPCM at 12 kHz ----
  const moves = [-1, -1, -1, -1, 2, 4, 6, 8], steps = [7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,
    190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,
    3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767];
  function advance(c, code) {
    const step = steps[c.index], change = (step >> 3) + (code & 1 ? step >> 2 : 0) + (code & 2 ? step >> 1 : 0) + (code & 4 ? step : 0);
    c.value = Math.max(-32768, Math.min(32767, c.value + (code & 8 ? -change : change)));
    c.index = Math.max(0, Math.min(88, c.index + moves[code & 7]));
  }
  function encode(samples) { // Int16 at 12 kHz.
    const blocks = Math.ceil(samples.length / PER_BLOCK), out = new Uint8Array(blocks * BLOCK), c = {value:0, index:0};
    for (let b = 0; b < blocks; b++) {
      const from = b * PER_BLOCK, to = b * BLOCK;
      c.value = samples[from];
      if (!b) { let far = 0; for (let i = 1; i < 32 && i < samples.length; i++) far = Math.max(far, Math.abs(samples[i] - samples[i - 1])); while (c.index < 88 && steps[c.index] < far) c.index++; }
      out[to] = c.value & 255; out[to + 1] = c.value >> 8 & 255; out[to + 2] = c.index;
      for (let i = 1; i < PER_BLOCK; i++) {
        const step = steps[c.index], want = (samples[from + i] ?? 0) - c.value;
        let rest = Math.abs(want), code = want < 0 ? 8 : 0;
        if (rest >= step) { code |= 4; rest -= step; }
        if (rest >= step >> 1) { code |= 2; rest -= step >> 1; }
        if (rest >= step >> 2) code |= 1;
        advance(c, code);
        out[to + 4 + (i - 1 >> 1)] |= i & 1 ? code : code << 4;
      }
    }
    return out;
  }
  function decode(bytes) {
    const out = new Int16Array(Math.floor(bytes.length / BLOCK) * PER_BLOCK);
    for (let b = 0, o = 0; b + BLOCK <= bytes.length; b += BLOCK) {
      const c = {value:(bytes[b] | bytes[b + 1] << 8) << 16 >> 16, index:Math.min(88, bytes[b + 2])};
      out[o++] = c.value;
      for (let i = 4; i < BLOCK; i++) for (const code of [bytes[b + i] & 15, bytes[b + i] >> 4]) { advance(c, code); out[o++] = c.value; }
    }
    return out;
  }
  // Plays decoded samples at 48 kHz like the keyboard.
  function track() {
    let samples = null, repeat = false, at = 0, phase = 0, from = 0, to = 0;
    return {
      start(next, again) { samples = next; repeat = again; at = 0; },
      render(mix, volume) {
        for (let i = 0; i < mix.length; i++) {
          if (!phase) {
            from = to;
            if (samples && at >= samples.length && repeat) at = 0;
            if (samples && at < samples.length) to = samples[at++];
            else if (to) to -= int(to / 16) || to;
          }
          mix[i] += int((from + int((to - from) * phase / 4)) * volume / 100);
          phase = (phase + 1) % 4;
        }
      },
    };
  }
  return {RATE, TRACK_RATE, BLOCK, PER_BLOCK, mixer, track, encode, decode};
})(typeof module === "object" && module.exports ? require("./show-sounds.js") : KN_SHOW_SOUNDS);
if (typeof module === "object" && module.exports) module.exports = KnSound;
