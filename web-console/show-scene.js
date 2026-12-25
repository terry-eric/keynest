"use strict";
// Holiday scenes for the CN4 screen. It repeats r4/firmware/keyboard/main/show_scene.c in integer
// arithmetic; r4/tools/test-show.py compares both outputs command by command.
// A scene is painted into 240x136 cells and only the changed cells are sent, as rectangles.
const KnScene = (art=>{
  const W = 240, H = 136, CELLS = W * H, FIELDS = 14, SPRITE = 0, FALL = 1, TWINKLE = 2, LIGHTS = 3, FIRE = 4, SHOOT = 5, TILE = 6, TEXT = 7, DIGIT = 8;
  const INK_W = 224, INK_H = 46, STEP = 66, int = Math.trunc, clamp = (v, low, high)=>v < low ? low : v > high ? high : v;
  const bytes = text=>Uint8Array.from(atob(text), c=>c.charCodeAt(0));
  let data = null, words = null;
  const quarter = [0,3,6,9,12,16,19,22,25,28,31,34,37,40,43,46,49,51,54,57,60,63,65,68,71,73,76,78,81,83,85,88,
    90,92,94,96,98,100,102,104,106,107,109,111,112,113,115,116,117,118,120,121,122,122,123,124,125,125,126,126,126,127,127,127,127];
  const wave = angle=>{ const part = angle & 63, v = angle & 64 ? quarter[64 - part] : quarter[part]; return angle & 128 ? -v : v; };
  const hash = v=>{ v = Math.imul(v ^ v >>> 15, 0x2c1b3c6d); v = Math.imul(v ^ v >>> 12, 0x297a2d39); return (v ^ v >>> 15) >>> 0; };
  const mix = (a, b, k)=>(a >> 11) + int(((b >> 11) - (a >> 11)) * k / 16) << 11 | (a >> 5 & 63) + int(((b >> 5 & 63) - (a >> 5 & 63)) * k / 16) << 5 | (a & 31) + int(((b & 31) - (a & 31)) * k / 16);

  // Everything is drawn as rows of cells. The touched part of each row is remembered.
  function run(u, x, y, n, color) {
    if (y < 0 || y >= H) return;
    if (x < 0) { n += x; x = 0; }
    if (x + n > W) n = W - x;
    if (n <= 0) return;
    u.want.fill(color, y * W + x, y * W + x + n);
    if (x < u.lo[y]) u.lo[y] = x;
    if (x + n > u.hi[y]) u.hi[y] = x + n;
  }
  const box = (u, x, y, w, h, color)=>{ for (let j = 0; j < h; j++) run(u, x, y + j, w, color); };
  const under = (u, x, y)=>x < 0 || x >= W || y < 0 || y >= H ? 0 : u.base[y * W + x];
  const dim = (u, x, y, n, color, k)=>{ if (k > 0) box(u, x, y, n, n, mix(under(u, x, y), color, k)); }; // k: 0 to 16
  function picture(u, id, x, y, flip, swing) { // swing: how far the lowest row moves aside.
    const [w, h, color, from] = art.images[id];
    let at = from;
    for (let j = 0; j < h; j++) {
      const left = x + int(swing * j / h);
      for (let i = 0; i < w;) {
        const v = data[at++], n = (v & 3) < 3 ? (v & 3) + 1 : data[at++] + 4;
        if (v >> 2) run(u, flip ? left + w - i - n : left + i, y + j, n, art.colors[color + (v >> 2) - 1]);
        i += n;
      }
    }
  }
  const wrap = (v, span)=>{ v %= span; return v < 0 ? v + span : v; };

  function sprite(u, p, t) {
    const [, image, frames, ms, x0, y0, vx, vy, ax, ay, period, phase, swing, more] = p, id = image + int(t / ms) % frames, [w, h] = art.images[id], gap = more >> 1;
    const turn = int(t % period * 256 / period) + phase;
    let x = x0, y = y0;
    if (vx) x = wrap(x0 + w + int(vx * t / 1000), W + w + gap) - w;
    if (vy) y = wrap(y0 + h + int(vy * t / 1000), H + h + gap) - h;
    picture(u, id, x + int(ax * wave(turn + 64) / 127), y + int(ay * wave(turn) / 127), more & 1 ^ (vx < 0), int(swing * wave(turn) / 127));
  }
  function fall(u, p, t) {
    const [, most, style, size, tint, tints, slow, fast, sway, x0, x1, seed, image, frames] = p, count = clamp(int(most * u.rate / 16), 1, most);
    for (let i = 0; i < count; i++) {
      const h = hash(seed * 1000 + i), speed = slow + (h >>> 8) % (fast - slow + 1), spin = int(t / 9) + (h >>> 16) & 255;
      const x = x0 + h % (x1 - x0) + int(sway * wave(int(t / (11 + i % 7)) + (h >>> 20) & 255) / 127), y = wrap((h >>> 12) % (H + 16) + int(speed * t / 1000), H + 16) - 14;
      const color = art.tints[tint + i % tints];
      if (style === 0) box(u, x, y, size, size, color);
      else if (style === 1) {
        if (i % 5 === 0) { box(u, x - 1, y, 3, 1, color); box(u, x, y - 1, 1, 3, color); }
        else { const n = i % 3 ? 1 : size; box(u, x, y, n, n, color); }
      } else if (style === 2) {
        if (spin < 85) box(u, x, y, size, 1, color); else if (spin < 170) box(u, x, y, 2, 2, color); else box(u, x, y, 1, size, color);
      } else if (style === 3) {
        const v = wave(spin), n = 1 + int(Math.abs(v) * (size - 1) / 127);
        box(u, x - (n >> 1), y, n, size, v < 0 ? mix(color, 0, 5) : color);
      } else picture(u, image + (frames ? int(t / 130 + i) % frames : i % 4), x, y, 0, 0); // Turning, or four different pictures.
    }
  }
  function twinkle(u, p, t) {
    const [, count, x0, y0, x1, y1, tint, tints, period, seed] = p;
    for (let i = 0; i < count; i++) {
      const h = hash(seed * 1000 + i), k = wave(int(t * 256 / (period + (h >>> 20) % period)) + (h >>> 8) & 255);
      if (k < 20) continue;
      const x = x0 + h % (x1 - x0), y = y0 + (h >>> 12) % (y1 - y0), color = art.tints[tint + i % tints];
      if (k > 105 && i % 3 === 0) { dim(u, x - 2, y, 1, color, 7); dim(u, x + 2, y, 1, color, 7); dim(u, x, y - 2, 1, color, 7); dim(u, x, y + 2, 1, color, 7); }
      if (k > 80) { dim(u, x - 1, y, 1, color, 11); dim(u, x + 1, y, 1, color, 11); dim(u, x, y - 1, 1, color, 11); dim(u, x, y + 1, 1, color, 11); }
      run(u, x, y, 1, k > 60 ? color : mix(under(u, x, y), color, 9));
    }
  }
  function lights(u, p, t) {
    const [, from, count, ms, tint, tints, size, mode] = p;
    for (let i = 0; i < count; i++) {
      const x = art.points[(from + i) * 2], y = art.points[(from + i) * 2 + 1], h = hash(from + i);
      if (mode) { // Windows: each one changes at its own moment.
        const v = hash((from + i) * 64 + int((t + h % ms) / ms)) % 8;
        box(u, x - (size >> 1), y - (size >> 1), size, size, art.tints[tint + (v < 5 ? h % (tints - 1) : tints - 1)]);
        continue;
      }
      const color = art.tints[tint + (i + int(t / ms)) % tints], lit = int(t / ms + i) % 3;
      if (lit) dim(u, x - 1, y, size + 2, color, 3);
      box(u, x, y, size, size, lit ? color : mix(color, 0, 7));
    }
  }
  function spark(shape, a, i) { // The direction of one spark, 127 for the edge of the round shape.
    let x = wave(a + 64), y = wave(a);
    if (shape === 3) { // Heart.
      const v = wave(a);
      x = int(int(v * v / 127) * v / 127); y = -int((13 * wave(a + 64) - 5 * wave(2 * a + 64) - 2 * wave(3 * a + 64) - wave(4 * a + 64)) / 17);
    } else if (shape === 4) { const k = 100 + int(28 * wave(5 * a) / 127); x = int(x * k / 128); y = int(y * k / 128); }
    else if (shape === 0 && i & 1) { x = int(x * 5 / 9); y = int(y * 5 / 9); }
    return [x, y];
  }
  function fire(u, p, t, ring) {
    const [, launchers, tint, tints, top, depth, ground, shapes, radius, seed, x0, x1] = p, RISE = 700, OPEN = 1500;
    for (let j = 0; j < launchers; j++) {
      const period = 2500 + j * 410, at = t + (seed + j * 3) % 7 * 330 + j * 900, cycle = int(at / period), v = at % period, h = hash(cycle * 31 + j * 977 + seed * 7919);
      const lane = int((x1 - x0) / launchers), x = x0 + (j * 2 + cycle) % launchers * lane + h % lane, y = top + (h >>> 8) % depth, color = art.tints[tint + (h >>> 14) % tints], second = art.tints[tint + (h >>> 17) % tints];
      if (v < RISE) {
        if (u.fired[j] !== cycle * 2 + 1) { u.fired[j] = cycle * 2 + 1; ring("LAUNCH", int(x / 30) - 4); }
        const q = RISE - v, r = y + int((ground - y) * int(q * 64 / RISE) * int(q * 64 / RISE) / 4096);
        for (let k = 3; k > 0; k--) dim(u, x, r + k * 2, 1, color, 12 - k * 3);
        box(u, x, r, 1, 2, 65535);
        continue;
      }
      if (v >= RISE + OPEN) continue;
      if (u.fired[j] !== cycle * 2 + 2) { u.fired[j] = cycle * 2 + 2; ring("BOOM", h % 7 - 3); }
      let shape = (h >>> 20) % 6;
      while (!(shapes >> shape & 1)) shape = (shape + 1) % 6;
      const w = int((v - RISE) * 256 / OPEN), wide = radius - 3 + (h >>> 24) % 8, count = clamp(int((shape === 5 ? 14 : 32) * u.rate / 16), 6, 32);
      if (w < 14) for (let k = -3; k <= 3; k++) run(u, x - 3 + Math.abs(k), y + k, 7 - 2 * Math.abs(k), 65535);
      for (let back = shape === 2 || shape === 5 ? 4 : 3; back >= 0; back--) { // The trail first, then the spark.
        const q = 256 - (w - back * (shape === 2 ? 22 : 15));
        if (q > 256) continue;
        const go = 256 - int(int(q * q / 256) * q / 256), pull = shape === 2 ? 30 : shape === 5 ? 22 : 12, sink = int(pull * (256 - q) * (256 - q) / 65536), fade = clamp(int((256 - w) / 6), 0, 16);
        for (let i = 0; i < count; i++) {
          if (w > 150 && (i + int(t / 70)) % 3 === 0) continue; // The last sparks glitter.
          const [dx, dy] = spark(shape, int(i * 256 / count) + h % 32, i), px = x + int(dx * wide * go / 32512), py = y + int(dy * wide * go / 32512) + sink;
          if (py >= ground) continue;
          const tone = shape === 2 ? 65184 : i & 1 ? second : color;
          if (back) dim(u, px, py, back === 1 && w < 110 ? 2 : 1, tone, int(fade * (6 - back) / 7));
          else dim(u, px, py, w < 190 ? 2 : 1, w < 40 ? 65535 : tone, fade);
        }
      }
    }
  }
  function shoot(u, p, t) {
    const [, period, tint, , seed] = p, cycle = int(t / period), v = t % period, h = hash(cycle * 17 + seed);
    if (v > 620) return;
    const x = 40 + h % 170 + int(v / 8), y = 4 + (h >>> 8) % 26 + int(v / 18);
    for (let k = 14; k >= 0; k--) dim(u, x - k * 2, y - int(k * 8 / 9), k ? 1 : 2, art.tints[tint], 16 - k);
  }
  function tile(u, p, t) {
    const [, image, , y, vx, ay, period, phase] = p, w = art.images[image][0], from = -wrap(int(vx * t / 1000), w);
    for (let x = from; x < W; x += w) picture(u, image, x, y + int(ay * wave(int(t % period * 256 / period) + phase) / 127), 0, 0);
  }
  // Small words are drawn twice as large, with round corners instead of steps.
  function letters(u, word) {
    const twice = word.w * 2 <= INK_W && word.h * 2 <= INK_H, k = twice ? 2 : 1, row = word.w + 7 >> 3;
    const dot = (x, y)=>x < 0 || y < 0 || x >= word.w || y >= word.h ? 0 : word.bits[y * row + (x >> 3)] >> (7 - (x & 7)) & 1;
    u.ink = new Uint8Array(INK_W * INK_H); u.inkW = Math.min(word.w * k, INK_W); u.inkH = Math.min(word.h * k, INK_H);
    for (let y = 0; y < u.inkH; y++) for (let x = 0; x < u.inkW; x++) {
      let v = dot(int(x / k), int(y / k));
      if (twice) {
        const i = x >> 1, j = y >> 1, side = dot(i + (x & 1 ? 1 : -1), j), end = dot(i, j + (y & 1 ? 1 : -1)), far = dot(i + (x & 1 ? -1 : 1), j), foot = dot(i, j + (y & 1 ? -1 : 1));
        if (side === end && side !== foot && end !== far) v = side;
      }
      u.ink[y * INK_W + x] = v;
    }
  }
  function text(u, p, t) {
    const [, middle, tint] = p, w = u.inkW, h = u.inkH, x = W - w >> 1, y = middle - (h >> 1), open = t < 900 ? int(w * t / 900) : w;
    if (!w) return;
    const [top, half, low, edge, shine] = art.tints.slice(tint, tint + 5), beam = int(t % 4200 / 9) - 40;
    const each = use=>{ for (let j = 0; j < h; j++) for (let i = 0; i < open;) {
      if (!u.ink[j * INK_W + i]) { i++; continue; }
      let n = 1;
      while (i + n < open && u.ink[j * INK_W + i + n]) n++;
      use(i, j, n); i += n;
    } };
    each((i, j, n)=>{ for (let k = -1; k < 3; k++) run(u, x + i - 1, y + j + k, n + 2, edge); });
    each((i, j, n)=>{
      run(u, x + i, y + j, n, j * 2 < h ? mix(top, half, int(int(j * 2 * 5 / h) * 16 / 5)) : mix(half, low, int(int((j * 2 - h) * 5 / h) * 16 / 5)));
      const from = Math.max(i, beam - (j >> 1)), to = Math.min(i + n, beam - (j >> 1) + 7);
      if (to > from) run(u, x + from, y + j, to - from, shine);
    });
  }
  function digit(u, p, t, ring) { // Five seconds until midnight.
    const [, image, x, y, radius, tint] = p, second = Math.min(int(t / 1000), 4), part = t % 1000, [w, h] = art.images[image + 4 - second];
    if (u.fired[0] !== second + 1) { u.fired[0] = second + 1; ring("BEEP", 0); }
    for (let i = 0; i < 40; i++) {
      const lit = i < int(part * 41 / 1000), a = int(i * 256 / 40) - 64 & 255, px = x + int(wave(a + 64) * radius / 127), py = y + int(wave(a) * radius / 127);
      box(u, px - 1, py - 1, 3, 3, art.tints[tint + (lit ? 0 : 1)]);
      if (lit && i === int(part * 41 / 1000) - 1) box(u, px - 2, py - 2, 5, 5, art.tints[tint + 2]);
    }
    picture(u, image + 4 - second, x - (w >> 1), y - (h >> 1) + (part < 120 ? int((120 - part) / 20) : 0), 0, 0);
  }

  function start(u, id, word) { // u: state. id: from 1.
    data ||= bytes(art.data);
    const [image] = art.scenes[id - 1], known = u.image === image;
    u.id = id; u.at = -1;
    if (!known) {
      const [w, h, color, from] = art.images[image];
      u.image = image; u.row = u.late = 0; u.done = u.painted = false;
      u.base ||= new Uint16Array(CELLS); u.want ||= new Uint16Array(CELLS); u.have ||= new Uint16Array(CELLS);
      let at = from, o = 0;
      while (o < w * h) { const v = data[at++], n = (v & 3) < 3 ? (v & 3) + 1 : data[at++] + 4; u.base.fill(art.colors[color + (v >> 2) - 1], o, o + n); o += n; }
      u.want.set(u.base); u.have.fill(0);
      u.lo = new Uint8Array(H).fill(255); u.hi = new Uint8Array(H); u.from = new Uint8Array(H); u.to = new Uint8Array(H).fill(W);
    }
    u.fired = [0, 0, 0, 0, 0]; letters(u, word);
  }
  function widen(u, y) { // The part of a row that may differ from the screen.
    if (u.from[y] >= u.to[y]) { u.from[y] = u.lo[y]; u.to[y] = u.hi[y]; return; }
    if (u.lo[y] < u.from[y]) u.from[y] = u.lo[y];
    if (u.hi[y] > u.to[y]) u.to[y] = u.hi[y];
  }
  // Draws one moment. send(x, y, w, h, color) takes screen pixels, "most" limits how often it is called.
  // The picture moves 15 times a second. Frames in between finish what did not fit.
  function frame(u, t, n, most, send, ring) {
    t = int(t % 3600000 / STEP) * STEP;
    if (t !== u.at) { // Too much for the screen: draw a little less.
      if (u.painted) u.late = clamp(u.late + (u.done ? -1 : 1), 0, 80);
      u.at = t; compose(u, t, n, ring);
    }
    transmit(u, most, send);
  }
  function compose(u, t, n, ring) {
    u.rate = clamp(int(n * (16 - int(u.late / 8)) / 100), 2, 16); // Fewer moving parts when the link is slow.
    for (let y = 0; y < H; y++) if (u.lo[y] < u.hi[y]) { // Take away what moved.
      u.want.set(u.base.subarray(y * W + u.lo[y], y * W + u.hi[y]), y * W + u.lo[y]);
      widen(u, y);
      u.lo[y] = 255; u.hi[y] = 0;
    }
    const [, first, count] = art.scenes[u.id - 1];
    for (let i = first; i < first + count; i++) {
      const p = art.rows[i];
      [sprite, fall, twinkle, lights, fire, shoot, tile, text, digit][p[0]](u, p, t, ring);
    }
    for (let y = 0; y < H; y++) if (u.lo[y] < u.hi[y]) widen(u, y);
  }
  // Send only what differs from the screen, and continue there next time.
  function transmit(u, most, send) {
    const {want, have} = u;
    for (let step = 0; step < H; step++) {
      const j = (u.row + step) % H;
      for (let i = u.from[j]; i < u.to[j]; i++) {
        const color = want[j * W + i];
        if (have[j * W + i] === color) continue;
        if (!most--) { u.row = j; u.from[j] = i; u.done = false; return; }
        let wide = 1, last = 1, tall = 1;
        while (i + wide < W && want[j * W + i + wide] === color) { wide++; if (have[j * W + i + wide - 1] !== color) last = wide; }
        wide = last;
        for (; j + tall < H; tall++) {
          let same = true, change = false;
          for (let k = 0, at = (j + tall) * W + i; k < wide; k++, at++) { if (want[at] !== color) { same = false; break; } if (have[at] !== color) change = true; }
          if (!same || !change) break;
        }
        for (let y = 0; y < tall; y++) have.fill(color, (j + y) * W + i, (j + y) * W + i + wide);
        send(i * 2, j * 2, wide * 2, tall * 2, color);
      }
      u.from[j] = 255; u.to[j] = 0;
    }
    u.row = 0; u.done = u.painted = true;
  }
  const ID = Object.fromEntries(art.names.map((name, i)=>[name.toUpperCase(), i + 1]));
  // The greeting of a holiday scene, or undefined.
  const word = id=>{ words ||= art.words.map(([w, h, bits])=>({w, h, bits:bytes(bits)})); return words[id - ID.NEW_YEAR]; };
  return {ID, COUNT:art.names.length, start, frame, word, W, H};
})(typeof module === "object" && module.exports ? require("./show-scenes.js") : KN_SHOW_SCENES);
if (typeof module === "object" && module.exports) module.exports = KnScene;
