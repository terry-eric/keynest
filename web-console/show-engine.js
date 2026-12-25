"use strict";
// The preview of every CN4 program. It repeats r4/firmware/keyboard/main/show.c in integer
// arithmetic; r4/tools/test-show.py compares both outputs command by command.
const KN_SHOW_ID = {STOP:0, FIREWORKS:1, CONFETTI:2, COUNTDOWN:3, JACKPOT:4, CRASH:5, UPDATE:6, EYES:7, MATRIX:8, BOUNCE:9,
  WHACK:10, RHYTHM:11, SNAKE:12, DUEL:13, CLOCK:14, PET:15, DECIDE:16, SHUFFLE:17, MEDIA:18, CHOICES:22, COUNT:41}; // From 18: four files. From 22: one clip for each holiday.
const KnShow = ((glyphs, sounds, scenes)=>{
  const ID = KN_SHOW_ID, CELLS = 120 * 68, RUN = 5;
  const int = Math.trunc, clamp = (v, low, high)=>v < low ? low : v > high ? high : v;
  const RGB = (r, g, b)=>r >> 3 << 11 | g >> 2 << 5 | b >> 3;
  const BLACK = 0, WHITE = 65535, RED = RGB(255, 70, 80), ORANGE = RGB(255, 160, 50), YELLOW = RGB(255, 222, 70), GREEN = RGB(70, 230, 130),
    CYAN = RGB(70, 210, 255), PINK = RGB(255, 110, 200), NAVY = RGB(24, 32, 60);
  const FX = Object.fromEntries(sounds.map(([name], i)=>[name, i]));
  const party = [RED, ORANGE, YELLOW, GREEN, CYAN, PINK], lanes = [PINK, CYAN, GREEN, YELLOW];
  const quarter = [0,3,6,9,12,16,19,22,25,28,31,34,37,40,43,46,49,51,54,57,60,63,65,68,71,73,76,78,81,83,85,88,
    90,92,94,96,98,100,102,104,106,107,109,111,112,113,115,116,117,118,120,121,122,122,123,124,125,125,126,126,126,127,127,127,127];
  const wave = angle=>{ const part = angle & 63, v = angle & 64 ? quarter[64 - part] : quarter[part]; return angle & 128 ? -v : v; };
  const glyph = ([w, h, hex])=>({w, h, bits:Uint8Array.from(hex.match(/../g), v=>parseInt(v, 16))});
  const words = glyphs.slice(0, 8).map(glyph), digits = glyphs.slice(8, 18).map(glyph), sad = glyph(glyphs[18]), greetings = glyphs.slice(19).map(glyph);

  function rnd(s, low, high) {
    let x = s.rng;
    x ^= x << 13; x ^= x >>> 17; x ^= x << 5;
    s.rng = x >>> 0;
    return low + s.rng % (high - low);
  }
  const clear = (s, color)=>s.send(`cls ${color}`);
  function fill(s, x, y, w, h, color) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > 480) w = 480 - x;
    if (y + h > 272) h = 272 - y;
    if (w > 0 && h > 0) s.send(`fill ${x},${y},${w},${h},${color}`);
  }
  const disc = (s, x, y, r, color)=>s.send(`cirs ${x},${y},${r},${color}`);
  const text = (s, x, y, w, h, ink, back, align, value)=>s.send(`xstr ${x},${y},${w},${h},0,${ink},${back},${align},1,1,"${value}"`);
  const bar = (s, ink, back, value)=>text(s, 0, 0, 480, 32, ink, back, 1, value);
  function runAt(t, x, y) {
    if (y < 0 || y >= t.h) return 0;
    const row = y * (t.w + 7 >> 3), dot = i=>t.bits[row + (i >> 3)] >> (7 - i % 8) & 1;
    if (!dot(x) || x && dot(x - 1)) return 0;
    let n = 1;
    while (x + n < t.w && dot(x + n)) n++;
    return n;
  }
  function stamp(s, t, x, y, cell, color) {
    for (let j = 0; j < t.h; j++) for (let i = 0; i < t.w; i++) {
      const n = runAt(t, i, j);
      if (!n || runAt(t, i, j - 1) === n) continue;
      let rows = 1;
      while (runAt(t, i, j + rows) === n) rows++;
      fill(s, x + i * cell, y + j * cell, n * cell, rows * cell, color);
    }
  }
  const cellFor = (t, width, height)=>!t.w || !t.h ? 1 : clamp(Math.min(int(width / t.w), int(height / t.h)), 1, 12);
  function place(s, t, middle, width, height, color) {
    const cell = cellFor(t, width, height);
    stamp(s, t, 240 - int(t.w * cell / 2), middle - int(t.h * cell / 2), cell, color);
    return t.h * cell;
  }
  const ring = (s, id, shift = 0)=>s.sound?.(id, shift), colors = s=>s.theme?.colors || party;
  function again(s) { s.t0 = s.now; s.first = true; s.u = null; }

  // Holidays, fireworks, confetti and the countdown are painted scenes.
  function sceneOf(s, t) {
    if (s.plain || s.run > ID.COUNTDOWN) return 0;
    const id = s.scene && s.run === s.id ? s.scene : s.run === ID.FIREWORKS ? scenes.ID.CITY : s.run === ID.CONFETTI && !s.word ? scenes.ID.PARTY : s.run === ID.COUNTDOWN ? scenes.ID.COUNT : 0;
    return id === scenes.ID.COUNT && t >= 5000 ? scenes.ID.CITY : id;
  }
  function scene(s, first, t, n) {
    const id = sceneOf(s, t);
    if (!id) return false;
    if (first) { clear(s, BLACK); s.stage.image = -1; }
    if (first || id !== s.stage.id) {
      if (!first) { ring(s, FX.GO); ring(s, s.tune || FX.AULD); } // Midnight.
      s.since = t;
      scenes.start(s.stage, id, scenes.word(s.scene === scenes.ID.COUNT ? scenes.ID.NEW_YEAR : id) || s.words[0]);
    }
    scenes.frame(s.stage, t - s.since, n, clamp(int(n * 15 / 10), 6, 600), (x, y, w, h, color)=>s.send(`fill ${x},${y},${w},${h},${color}`), (name, shift)=>ring(s, FX[name], shift));
    return true;
  }

  const newSky = ()=>({list:[], up:[], next:0});
  function sparks(s, k, bottom, t, n) {
    const cap = clamp(int(n * 10 / 23), 6, 150);
    if (t > k.next && k.list.length < int(cap * 6 / 10) && k.up.length < 4) {
      const r = {x:rnd(s, 60, 420), y:bottom - 7}; r.to = rnd(s, 25, int(bottom / 2)); r.color = colors(s)[rnd(s, 0, 6)];
      ring(s, FX.LAUNCH, int(r.x / 60) - 4);
      k.up.push(r); k.next = t + rnd(s, 250, 900);
    }
    k.up = k.up.filter(r=>{
      fill(s, r.x, r.y, 3, 7, BLACK);
      r.y -= 9;
      if (r.y > r.to) { fill(s, r.x, r.y, 3, 7, YELLOW); return true; }
      ring(s, FX.BOOM, int(r.x / 7) % 7 - 3);
      const speed = rnd(s, 192, 346), m = Math.min(clamp(int(cap * 10 / 22), 6, 46), cap - k.list.length);
      for (let j = 0; j < m; j++) {
        const v = int(speed * rnd(s, 55, 100) / 100), a = int(j * 256 / m);
        k.list.push({x:r.x * 64, y:r.y * 64, vx:int(wave(a + 64) * v / 127), vy:int(wave(a) * v / 127), life:rnd(s, 16, 30), color:r.color, size:4, on:false});
      }
      return false;
    });
    k.list = k.list.filter(p=>{
      if (p.on) fill(s, p.x >> 6, p.y >> 6, p.size, p.size, BLACK);
      p.x += p.vx; p.y += p.vy; p.vy += 8; p.vx -= int(p.vx / 32);
      if (--p.life < 9) p.size = 2;
      const x = p.x >> 6, y = p.y >> 6;
      p.on = x > 0 && x < 476 && y >= 0 && y < bottom - p.size;
      if (!p.life || !p.on && y >= 0) return false;
      if (p.on) fill(s, x, y, p.size, p.size, p.color);
      return true;
    });
  }
  function fireworks(s, first, t, n) {
    const word = s.words[0], u = s.u ||= {sky:newSky(), last:0, hue:0};
    if (first) { clear(s, BLACK); place(s, word, 232, 440, 64, colors(s)[2]); }
    if (t - u.last > 2600 && n > 60) {
      u.hue = (u.hue + 1) % 6;
      place(s, word, 232, 440, 64, colors(s)[u.hue]);
      u.last = t;
    }
    sparks(s, u.sky, 192, t, n);
  }
  function confetti(s, first, t, n) {
    const back = s.theme?.back ?? RGB(20, 24, 60), u = s.u ||= {list:[], top:0, bottom:0};
    if (first) {
      clear(s, back);
      const h = place(s, s.words[s.word], 136, 400, 100, WHITE);
      u.top = 130 - int(h / 2); u.bottom = 142 + int(h / 2);
    }
    const cap = clamp(int(n * 10 / 21), 6, 110);
    while (u.list.length < cap) {
      const p = {x:rnd(s, 0, 470) * 64, y:rnd(s, -250, -10) * 64, v:rnd(s, 128, 352)};
      p.w = rnd(s, 5, 10); p.h = rnd(s, 7, 14); p.color = colors(s)[rnd(s, 0, 6)]; p.phase = rnd(s, 0, 256); p.on = false;
      u.list.push(p);
    }
    while (u.list.length > cap) { const p = u.list.pop(); if (p.on) fill(s, p.ox, p.oy, p.w, p.h, back); }
    for (const p of u.list) {
      if (p.on) fill(s, p.ox, p.oy, p.w, p.h, back);
      p.y += p.v;
      p.x = clamp(p.x + int(wave((int(t / 7) & 255) + p.phase) * 102 / 127), 0, 470 * 64);
      if (p.y > 272 * 64) { p.y = rnd(s, -60, -14) * 64; p.x = rnd(s, 0, 470) * 64; }
      const y = p.y >> 6;
      p.on = y >= 0 && y + p.h < 272 && (y + p.h < u.top || y > u.bottom);
      if (p.on) { p.ox = p.x >> 6; p.oy = y; fill(s, p.ox, p.oy, p.w, p.h, p.color); }
    }
  }
  function countdown(s, first, t, n) {
    const u = s.u ||= {sky:newSky(), last:t, left:6};
    if (!u.left) { sparks(s, u.sky, 185, t, n); return; }
    if (!first && t - u.last < 1000) return;
    u.last = t;
    clear(s, BLACK);
    if (--u.left) { ring(s, FX.BEEP); place(s, digits[u.left], 136, 400, 200, party[u.left % 6]); }
    else { ring(s, FX.GO); ring(s, s.tune || FX.AULD); place(s, s.words[0], 230, 440, 72, YELLOW); }
  }
  function jackpot(s, first, t) {
    const stops = [1500, 2300, 3300], back = RGB(90, 14, 40), box = RGB(30, 38, 70), u = s.u ||= {last:0, win:0, done:[false, false, false]};
    if (first) { clear(s, back); text(s, 0, 8, 480, 34, YELLOW, back, 1, "LUCKY KEYNEST"); }
    if (first || t - u.last > 90) {
      u.last = t;
      if (!u.done[2]) ring(s, FX.TICK);
      for (let i = 0; i < 3; i++) if (!u.done[i]) {
        const stop = u.done[i] = t > stops[i], d = digits[stop ? 7 : rnd(s, 0, 10)];
        fill(s, 42 + i * 138, 58, 120, 150, box);
        stamp(s, d, 102 + i * 138 - d.w * 3, 133 - d.h * 3, 6, stop ? YELLOW : WHITE);
        if (stop) ring(s, i < 2 ? FX.DING : FX.WIN, i * 4);
      }
    }
    if (u.done[2] && t - u.win > 260) {
      u.win = t;
      const lit = int(t / 260) % 2;
      text(s, 0, 224, 480, 36, lit ? BLACK : YELLOW, lit ? YELLOW : back, 1, "*** JACKPOT ***");
    }
    if (t > 12000) again(s);
  }
  function crash(s, first, t) {
    const back = RGB(0, 90, 170), u = s.u ||= {last:0, percent:0};
    if (first) {
      clear(s, back);
      ring(s, FX.ERROR);
      stamp(s, sad, 36, 14, 5, WHITE);
      text(s, 36, 150, 430, 28, WHITE, back, 0, "YOUR KEYBOARD RAN INTO A");
      text(s, 36, 178, 430, 28, WHITE, back, 0, "PROBLEM AND NEEDS COFFEE.");
    }
    if (u.percent === 100) { if (t - u.last > 1100) { s.run = ID.CONFETTI; s.word = 7; again(s); ring(s, FX.TADA); } }
    else if (first || t - u.last > 170) {
      u.last = t;
      u.percent = clamp(u.percent + rnd(s, 0, 7), 0, 100);
      text(s, 36, 220, 300, 28, WHITE, back, 0, `${u.percent}% COMPLETE`);
    }
  }
  function update(s, first, t) {
    const back = RGB(0, 70, 130), pale = RGB(170, 200, 230), u = s.u ||= {last:0, spin:-1, percent:8700};
    if (first) { clear(s, back); text(s, 0, 214, 480, 30, pale, back, 1, "DO NOT TURN OFF YOUR KEYBOARD"); ring(s, FX.BLIP); }
    const k = int(t / 90);
    if (k !== u.spin) {
      const dots = [WHITE, pale, RGB(90, 140, 190), back, back, back, back, back];
      u.spin = k;
      for (let i = 0; i < 8; i++) disc(s, 240 + int(wave(i * 32 + 64) * 34 / 127), 84 + int(wave(i * 32) * 34 / 127), 5, dots[k - i & 7]);
    }
    if (first || t - u.last > (u.percent < 9900 ? 260 : 900)) {
      u.last = t;
      if (u.percent === 9800) ring(s, FX.FAIL);
      const p = u.percent = u.percent < 9900 ? u.percent + 100 : clamp(u.percent + 1, 0, 9999);
      text(s, 0, 150, 480, 40, WHITE, back, 1, `INSTALLING UPDATES  ${p <= 9900 ? int(p / 100) : int(p / 100) + "." + String(p % 100).padStart(2, "0")}%`);
    }
  }
  function eyes(s, first, t, keys) {
    const look = [-36, -13, 13, 36], back = RGB(255, 205, 60), line = RGB(120, 70, 20);
    const u = s.u ||= {next:0, blink:1800, x:0, y:0, tx:0, ty:0, px:0, py:0, shut:false, seen:false};
    if (first) { clear(s, back); disc(s, 150, 128, 74, WHITE); disc(s, 330, 128, 74, WHITE); fill(s, 200, 232, 80, 8, line); }
    if (keys) {
      for (let i = 0; i < 4; i++) if (keys >> i & 1) { u.tx = look[i] * 16; ring(s, FX.SQUEAK, i * 3 - 4); }
      u.ty = 22 * 16; u.next = t + 1500;
    } else if (t > u.next) { u.tx = rnd(s, -34, 35) * 16; u.ty = rnd(s, -24, 25) * 16; u.next = t + rnd(s, 700, 2200); }
    if (u.shut) {
      if (t < u.blink) return;
      u.shut = false; u.blink = t + rnd(s, 1600, 4200); u.seen = false;
      disc(s, 150, 128, 74, WHITE); disc(s, 330, 128, 74, WHITE);
    } else if (t > u.blink) {
      u.shut = true; u.blink = t + 150;
      for (const x of [150, 330]) { disc(s, x, 128, 74, RGB(230, 170, 40)); fill(s, x - 66, 126, 132, 6, line); }
      return;
    }
    u.x += int((u.tx - u.x) * 3 / 10);
    u.y += int((u.ty - u.y) * 3 / 10);
    const x = u.x + 8 >> 4, y = u.y + 8 >> 4;
    if (u.seen && x === u.px && y === u.py) return;
    for (const c of [150, 330]) {
      if (u.seen) disc(s, c + u.px, 128 + u.py, 31, WHITE);
      disc(s, c + x, 128 + y, 30, RGB(30, 30, 40));
      disc(s, c + x + 10, 118 + y, 8, WHITE);
    }
    u.px = x; u.py = y; u.seen = true;
  }
  function matrixDot(s, column, row, color) {
    if (row < 0 || row >= 11) return;
    const v = rnd(s, 0, 36);
    s.send(`xstr ${column * 16},${row * 24 + 4},16,24,0,${color},0,1,1,1,"${String.fromCharCode(v < 10 ? 48 + v : 55 + v)}"`);
  }
  function matrix(s, first, n) {
    const u = s.u ||= {y:[], length:[], at:0};
    if (first) {
      clear(s, BLACK);
      for (let i = 0; i < 30; i++) { u.y[i] = rnd(s, -14, 1); u.length[i] = rnd(s, 4, 9); }
    }
    for (let k = clamp(int(n * 10 / 26), 1, 14); k > 0; k--) {
      const i = u.at = (u.at + 7) % 30, y = u.y[i], tail = y - u.length[i];
      if (!y && i % 10 === 0) ring(s, FX.BLIP, int(i / 2) - 5);
      matrixDot(s, i, y - 1, RGB(0, 190, 70));
      matrixDot(s, i, y, RGB(210, 255, 220));
      if (tail >= 0 && tail < 11) fill(s, i * 16, tail * 24 + 4, 16, 24, BLACK);
      if (tail + 1 > 11) { u.y[i] = rnd(s, -8, 1); u.length[i] = rnd(s, 4, 9); }
      else u.y[i] = y + 1;
    }
  }
  function bounce(s, first) {
    const W = 120, H = 52, u = s.u ||= {vx:3, vy:2, hue:0};
    if (first) { clear(s, BLACK); u.x = rnd(s, 20, 340); u.y = rnd(s, 20, 200); }
    const ox = u.x, oy = u.y;
    let x = ox + u.vx, y = oy + u.vy;
    const side = x <= 0 || x >= 480 - W, edge = y <= 0 || y >= 272 - H;
    if (side || edge) ring(s, side && edge ? FX.TADA : FX.BOING, u.hue % 5 - 2);
    if (side) { u.vx = -u.vx; x = clamp(x, 0, 480 - W); u.hue = u.hue + 1 & 255; }
    if (edge) { u.vy = -u.vy; y = clamp(y, 0, 272 - H); u.hue = u.hue + 1 & 255; }
    text(s, x, y, W, H, BLACK, party[u.hue % 6], 1, "KEYNEST");
    if (x > ox) fill(s, ox, oy, x - ox, H, BLACK);
    if (x < ox) fill(s, x + W, oy, ox - x, H, BLACK);
    if (y > oy) fill(s, ox, oy, W, y - oy, BLACK);
    if (y < oy) fill(s, ox, y + H, W, oy - y, BLACK);
    u.x = x; u.y = y;
  }

  function whack(s, first, t, keys) {
    const holes = [66, 182, 298, 414], said = ["HIT THE MOLE", "NICE!", "MISS"], back = RGB(60, 130, 60), hole = RGB(50, 32, 22);
    const u = s.u ||= {at:0, next:700, end:0, up:-1, last:-1, flash:-1, over:false, dirty:false, said:0, score:0, left:-1};
    if (first) {
      clear(s, back);
      for (let i = 0; i < 4; i++) { disc(s, holes[i], 158, 48, hole); text(s, holes[i] - 30, 220, 60, 32, WHITE, back, 1, i + 1); }
    }
    if (u.over) { if (keys && t - u.end > 1200) again(s); return; }
    for (let i = 0; i < 4; i++) if (keys >> i & 1) {
      u.dirty = true;
      if (i === u.up) { u.score++; u.said = 1; ring(s, FX.HIT); disc(s, holes[i], 158, 40, YELLOW); u.flash = i; u.up = -1; u.next = t + 260; }
      else { if (u.score) u.score--; u.said = 2; ring(s, FX.MISS); }
    }
    if (u.up < 0 && t > u.next) {
      if (u.flash >= 0) disc(s, holes[u.flash], 158, 48, hole);
      u.flash = -1;
      let i;
      do i = rnd(s, 0, 4); while (i === u.last);
      u.last = u.up = i; u.at = t;
      ring(s, FX.POP, i * 2);
      const x = holes[i];
      disc(s, x, 158, 40, RGB(170, 110, 60));
      disc(s, x - 14, 146, 6, BLACK); disc(s, x + 14, 146, 6, BLACK); disc(s, x, 164, 9, PINK);
      fill(s, x - 6, 176, 5, 9, WHITE); fill(s, x + 1, 176, 5, 9, WHITE);
    } else if (u.up >= 0 && t - u.at > clamp(1150 - u.score * 35, 480, 1150)) {
      disc(s, holes[u.up], 158, 48, hole);
      u.up = -1; u.next = t + rnd(s, 150, 500);
    }
    const left = 20 - clamp(int(t / 1000), 0, 20);
    if (left !== u.left || u.dirty) { u.left = left; u.dirty = false; bar(s, WHITE, NAVY, `SCORE ${u.score}   TIME ${left}   ${said[u.said]}`); }
    if (!left) {
      u.over = true; u.end = t;
      ring(s, u.score ? FX.WIN : FX.FAIL);
      clear(s, NAVY);
      const tens = clamp(int(u.score / 10), 0, 9);
      let x = tens ? 146 : 198;
      if (tens) { stamp(s, digits[tens], x, 50, 6, YELLOW); x += 104; }
      stamp(s, digits[u.score % 10], x, 50, 6, YELLOW);
      text(s, 0, 214, 480, 36, WHITE, NAVY, 1, "PRESS ANY KEY TO PLAY AGAIN");
    }
  }
  function rhythm(s, first, t, keys) {
    const LINE = 222, said = ["READY", "PERFECT", "GOOD", "MISS"], gaps = [360, 360, 540, 720], back = RGB(14, 14, 30), pad = RGB(50, 54, 90);
    const lane = i=>32 + i * 106, u = s.u ||= {list:[], next:600, glow:[0, 0, 0, 0], combo:0, best:0, said:0};
    let lines = 0, show = first;
    if (first) { clear(s, back); for (let i = 0; i < 4; i++) fill(s, lane(i), LINE + 20, 98, 24, pad); lines = 15; }
    if (t > u.next) {
      const at = rnd(s, 0, 4), two = rnd(s, 0, 100) < 18 ? 1 : 0;
      for (let i = 0; i <= two && u.list.length < 24; i++) u.list.push({born:t, y:-1, lane:(at + i * 2) % 4, dead:false});
      u.next = t + gaps[rnd(s, 0, 4)];
    }
    for (let i = 0; i < 4; i++) if (keys >> i & 1) {
      let best = null, gap = 99;
      for (const q of u.list) if (q.lane === i && !q.dead && q.y >= 0) { const d = Math.abs(q.y - LINE); if (d < gap) { gap = d; best = q; } }
      const hit = best && gap < 30;
      if (hit) { best.dead = true; if (++u.combo > u.best) u.best = u.combo; u.said = gap < 12 ? 1 : 2; }
      else { u.combo = 0; u.said = 3; }
      show = true; u.glow[i] = t + 120;
      ring(s, hit ? FX.NOTE : FX.MISS, hit ? [0, 4, 7, 12][i] : 0);
      fill(s, lane(i), LINE + 20, 98, 24, hit ? lanes[i] : RGB(130, 40, 60));
    }
    for (let i = 0; i < 4; i++) if (u.glow[i] && t > u.glow[i]) { u.glow[i] = 0; fill(s, lane(i), LINE + 20, 98, 24, pad); }
    u.list = u.list.filter(q=>{
      const x = lane(q.lane), y = 34 + int((t - q.born) * 11 / 100);
      if (q.dead || y > LINE + 7) {
        if (q.y >= 0) { fill(s, x, q.y, 98, 12, back); lines |= 1 << q.lane; }
        if (!q.dead) { u.combo = 0; u.said = 3; show = true; }
        return false;
      }
      if (q.y < 0) fill(s, x, y, 98, 12, lanes[q.lane]);
      else if (y > q.y) { const d = clamp(y - q.y, 1, 12); fill(s, x, q.y, 98, d, back); fill(s, x, y + 12 - d, 98, d, lanes[q.lane]); }
      if (y + 12 >= LINE - 4) lines |= 1 << q.lane;
      q.y = y;
      return true;
    });
    for (let i = 0; i < 4; i++) if (lines >> i & 1) fill(s, lane(i), LINE + 4, 98, 2, WHITE);
    if (show) bar(s, WHITE, NAVY, `COMBO ${u.combo}   BEST ${u.best}   ${said[u.said]}`);
  }
  function snake(s, first, t, keys) {
    const dx = [-1, 0, 0, 1], dy = [0, -1, 1, 0], back = RGB(12, 30, 24);
    const u = s.u ||= {body:[[8, 7], [7, 7], [6, 7]], last:t, end:0, score:0, food:null, dir:3, want:3, over:false};
    const cell = (x, y, color)=>fill(s, x * 16 + 1, y * 16 + 33, 14, 14, color), on = (x, y)=>u.body.some(p=>p[0] === x && p[1] === y);
    const food = ()=>{ let x, y; do { x = rnd(s, 0, 30); y = rnd(s, 0, 14); } while (on(x, y)); u.food = [x, y]; disc(s, x * 16 + 8, y * 16 + 40, 6, RED); };
    if (keys && (!s.playing && !first || u.over && t - u.end > 1000)) { s.playing = true; again(s); return; }
    if (first) {
      clear(s, back);
      fill(s, 0, 256, 480, 16, NAVY);
      for (const [x, y] of u.body) cell(x, y, GREEN);
      food();
      bar(s, WHITE, NAVY, s.playing ? "SCORE 0" : "PRESS A KEY TO START");
    }
    if (u.over) return;
    for (let i = 0; i < 4; i++) if (s.playing && keys >> i & 1) u.want = i;
    if (t - u.last < (s.playing ? clamp(170 - u.score * 4, 85, 170) : 90)) return;
    u.last = t;
    const [hx, hy] = u.body[0];
    if (!s.playing) {
      let best = 999;
      for (let i = 0; i < 4; i++) {
        const x = (hx + dx[i] + 30) % 30, y = (hy + dy[i] + 14) % 14, far = Math.abs(x - u.food[0]) + Math.abs(y - u.food[1]);
        if (far < best && !on(x, y)) { best = far; u.want = i; }
      }
    }
    if (u.want !== 3 - u.dir) u.dir = u.want;
    const x = (hx + dx[u.dir] + 30) % 30, y = (hy + dy[u.dir] + 14) % 14, [ox, oy] = u.body[u.body.length - 1], tail = ox === x && oy === y;
    if (on(x, y) && !tail || u.body.length >= 410) {
      if (!s.playing) { again(s); return; }
      u.over = true; u.end = t;
      ring(s, FX.FAIL);
      for (const p of u.body) cell(p[0], p[1], RED);
      bar(s, YELLOW, NAVY, `GAME OVER   SCORE ${u.score}   PRESS A KEY`);
      return;
    }
    const last = u.body.pop();
    u.body.unshift([x, y]);
    cell(hx, hy, GREEN); cell(x, y, RGB(190, 255, 200));
    if (x === u.food[0] && y === u.food[1]) {
      u.body.push(last); u.score++;
      food();
      if (s.playing) { bar(s, WHITE, NAVY, `SCORE ${u.score}`); ring(s, FX.EAT); }
    } else if (!tail) cell(ox, oy, back);
  }
  function duel(s, t, keys, when) {
    const dark = RGB(60, 60, 70), stop = RGB(150, 30, 40), u = s.u ||= {mode:"setup", out:0, go:0, at:0};
    const say = (ink, back, value)=>text(s, 0, 210, 480, 58, ink, back, 1, value);
    const column = (i, color)=>{ const d = digits[i + 1]; fill(s, i * 120 + 4, 36, 112, 166, color); stamp(s, d, i * 120 + 60 - int(d.w * 5 / 2), 119 - int(d.h * 5 / 2), 5, BLACK); };
    if (u.mode === "setup") {
      clear(s, BLACK);
      bar(s, WHITE, NAVY, "FIRST KEY AFTER GO WINS");
      for (let i = 0; i < 4; i++) column(i, lanes[i]);
      say(WHITE, stop, "WAIT ...");
      u.out = 0; u.go = t + rnd(s, 1600, 4200); u.mode = "wait";
      return;
    }
    if (u.mode === "wait" && t >= u.go) { u.mode = "go"; say(BLACK, GREEN, "GO !!!"); u.at = t; ring(s, FX.GO); }
    while (keys) {
      let i = -1, at = 0;
      for (let k = 0; k < 4; k++) if (keys >> k & 1) { const down = when[k] > s.t0 ? when[k] - s.t0 : 0; if (i < 0 || down < at) { i = k; at = down; } }
      keys &= ~(1 << i);
      if (u.out >> i & 1 || u.mode === "done") continue;
      if (u.mode === "wait" || at < u.at) {
        u.out |= 1 << i;
        column(i, dark);
        ring(s, FX.MISS);
        say(WHITE, stop, `PLAYER ${i + 1} TOO EARLY`);
        if (u.out === 15) { u.mode = "done"; u.at = t; say(BLACK, ORANGE, "NOBODY WINS"); }
      } else {
        u.mode = "done";
        for (let k = 0; k < 4; k++) if (k !== i) column(k, dark);
        ring(s, FX.WIN);
        say(BLACK, YELLOW, `PLAYER ${i + 1} WINS   ${clamp(at - u.at, 1, 9999)} MS`);
        u.at = t;
      }
    }
    if (u.mode === "go" && t - u.at > 5000 || u.mode === "done" && t - u.at > 2800) u.mode = "setup";
  }

  function clock(s, first) {
    const masks = [0x77, 0x24, 0x5d, 0x6d, 0x2e, 0x6b, 0x7b, 0x25, 0x7f, 0x6f], left = [22, 122, 266, 366], on = CYAN, off = RGB(16, 30, 50);
    const parts = [[12,0,60,12], [0,12,12,52], [72,12,12,52], [12,64,60,12], [0,76,12,52], [72,76,12,52], [12,128,60,12]];
    const local = s.local, u = s.u ||= {second:-1, day:-1, digit:[-1, -1, -1, -1], known:!!local};
    const part = (i, k, color)=>fill(s, left[i] + parts[k][0], 58 + parts[k][1], parts[k][2], parts[k][3], color);
    if (!first && u.known !== !!local) { again(s); return; }
    if (first) {
      clear(s, BLACK);
      fill(s, 20, 226, 440, 10, off);
      for (let i = 0; i < 4; i++) for (let k = 0; k < 7; k++) part(i, k, off);
      if (!local) text(s, 0, 8, 480, 32, ORANGE, BLACK, 1, "OPEN THE KEYNEST PAGE TO SET TIME");
    }
    if (!local) return;
    const day = int(local / 86400), second = local % 60, minute = int(local / 60) % 60, hour = int(local / 3600) % 24;
    if (day !== u.day) {
      const date = new Date(day * 86400000);
      u.day = day;
      text(s, 0, 8, 480, 32, ORANGE, BLACK, 1, "SUNMONTUEWEDTHUFRISAT".substr(date.getUTCDay() * 3, 3) + ", " +
        "JANFEBMARAPRMAYJUNJULAUGSEPOCTNOVDEC".substr(date.getUTCMonth() * 3, 3) + " " + date.getUTCDate());
    }
    [int(hour / 10), hour % 10, int(minute / 10), minute % 10].forEach((value, i)=>{
      if (value === u.digit[i]) return;
      const was = u.digit[i] < 0 ? 0 : masks[u.digit[i]], now = masks[value];
      for (let k = 0; k < 7; k++) if ((was ^ now) >> k & 1) part(i, k, now >> k & 1 ? on : off);
      u.digit[i] = value;
    });
    if (second !== u.second) {
      u.second = second;
      if (!second) fill(s, 20, 226, 440, 10, off);
      fill(s, 20, 226, int(440 * second / 59), 10, on);
      fill(s, 230, 96, 14, 14, second % 2 ? on : off); fill(s, 230, 146, 14, 14, second % 2 ? on : off);
    }
  }
  function pet(s, first, t, keys) {
    const IDLE = 0, EAT = 1, LOVE = 2, BALL = 3, SLEEP = 4, OPEN = 0, HAPPY = 1, SHUT = 2;
    const names = ["HELLO", "YUMMY", "HAPPY", "CATCH IT", "GOOD NIGHT"], back = RGB(40, 50, 96), skin = RGB(255, 170, 90), line = RGB(60, 34, 20);
    const u = s.u ||= {since:0, blink:1500, face:0, step:-1, ox:0, oy:0, mode:IDLE, shut:false, has:false, joy:3, status:true};
    const eyesTo = (kind, dx)=>{
      const face = 1 + kind * 100 + dx + 20;
      if (face === u.face) return;
      u.face = face;
      fill(s, 186, 112, 108, 34, skin);
      for (const x of [208, 272]) {
        if (kind === OPEN) { disc(s, x + dx, 128, 11, line); disc(s, x + dx + 4, 124, 3, WHITE); }
        else if (kind === HAPPY) { fill(s, x - 10, 128, 5, 8, line); fill(s, x - 6, 122, 12, 6, line); fill(s, x + 5, 128, 5, 8, line); }
        else fill(s, x - 11, 128, 22, 4, line);
      }
    };
    const mouth = open=>{ fill(s, 216, 150, 48, 24, skin); if (open) disc(s, 240, 161, 10, RGB(150, 40, 50)); else fill(s, 228, 160, 24, 4, line); };
    const toy = (x, y, color)=>{ if (u.has) disc(s, u.ox, u.oy, 14, back); u.has = x >= 0; if (x >= 0) { u.ox = x; u.oy = y; disc(s, x, y, 13, color); } };
    const sides = ()=>{ fill(s, 0, 0, 150, 230, back); fill(s, 330, 0, 150, 230, back); };
    const change = mode=>{ toy(-1, 0, 0); sides(); mouth(false); u.mode = mode; u.since = t; u.step = -1; u.status = true; };
    if (first) {
      clear(s, back);
      fill(s, 172, 56, 30, 44, skin); fill(s, 278, 56, 30, 44, skin);
      disc(s, 240, 146, 74, skin); disc(s, 190, 160, 8, PINK); disc(s, 290, 160, 8, PINK);
      mouth(false);
    }
    for (let i = 0; i < 4; i++) if (keys >> i & 1) { u.joy = clamp(u.joy + 1, 0, 9); change(EAT + i); }
    const time = t - u.since;
    if (u.mode !== IDLE && u.mode !== SLEEP && time > 4200) change(IDLE);
    if (u.status) { u.status = false; text(s, 0, 236, 480, 32, WHITE, back, 1, `${names[u.mode]}   LOVE ${u.joy}`); }
    if (u.mode === IDLE) {
      if (t > u.blink) { u.shut = !u.shut; u.blink = t + (u.shut ? 140 : rnd(s, 1200, 3200)); }
      eyesTo(u.shut ? SHUT : OPEN, u.shut ? 0 : int(t / 1700) % 3 * 4 - 4);
    } else if (u.mode === EAT) {
      eyesTo(HAPPY, 0);
      if (time < 1300) toy(clamp(20 + int(time * 9 / 100), 20, 134), 168, RGB(200, 130, 60));
      else if (u.has) toy(-1, 0, 0);
      const step = int(time / 180);
      if (time > 1200 && step !== u.step) { u.step = step; mouth(step % 2); if (step % 2) ring(s, FX.EAT, -5); }
    } else if (u.mode === LOVE) {
      eyesTo(HAPPY, 0);
      const step = int(time / 260);
      if (step !== u.step) {
        const x = step % 2 ? 60 : 400, y = 170 - step % 6 * 26;
        u.step = step;
        ring(s, FX.NOTE, step % 6 * 2);
        disc(s, x - 7, y, 8, RED); disc(s, x + 7, y, 8, RED); fill(s, x - 8, y + 3, 16, 10, RED);
        if (step % 6 === 5) sides();
      }
    } else if (u.mode === BALL) {
      const p = time % 4000, q = p < 2000 ? p : 4000 - p, x = q < 1000 ? 30 + int(q * 2 / 25) : 350 + int((q - 1000) / 10);
      const y = 190 - Math.abs(int(wave(int(time * 256 / 1319)) * 110 / 127));
      eyesTo(OPEN, x < 240 ? -10 : 10);
      toy(x, y, CYAN);
      const step = int(time * 2 / 1319);
      if (step !== u.step) { if (step) ring(s, FX.BOING); u.step = step; }
    } else {
      eyesTo(SHUT, 0);
      const step = int(time / 700) % 4;
      if (step !== u.step) { u.step = step; text(s, 336, 40, 120, 40, WHITE, back, 0, [" ", "Z", "ZZ", "ZZZ"][step]); if (step === 1) ring(s, FX.SNORE); }
    }
  }
  function decide(s, first, t, keys) {
    const back = RGB(60, 24, 90);
    if (keys && !first) { again(s); return; }
    if (first) {
      clear(s, back);
      bar(s, YELLOW, RGB(40, 14, 64), "WHAT SHOULD I PICK ?");
      s.u = {gap:60, at:rnd(s, 0, 6)}; s.u.stop = rnd(s, 330, 480); s.u.next = t; s.u.end = false;
    }
    const u = s.u;
    if (u.end || t < u.next) return;
    u.gap = int(u.gap * 113 / 100);
    u.end = u.gap > u.stop;
    let tries = 0;
    do u.at = (u.at + 1) % 6; while (!s.words[1 + u.at].w && ++tries < 6);
    u.next = t + u.gap;
    ring(s, u.end ? FX.DING : FX.TICK);
    fill(s, 20, 52, 440, 172, back);
    if (s.words[1 + u.at].w) place(s, s.words[1 + u.at], 138, 420, 160, u.end ? YELLOW : WHITE);
    if (u.end) text(s, 0, 232, 480, 34, back, YELLOW, 1, "THAT IS IT !");
  }

  function media(s, first, t, n) {
    const slot = s.run - ID.MEDIA;
    if (first) {
      clear(s, BLACK);
      const m = s.media[slot];
      if (!m || m.w !== 60 && m.w !== 120 || m.h !== m.w * 17 / 30 || !m.frames || !m.ms) {
        s.u = {dead:true};
        text(s, 0, 110, 480, 48, WHITE, BLACK, 1, `CLIP ${slot + 1} IS EMPTY`);
        return;
      }
      s.u = {m, offset:0, loop:0, next:0, frame:0, row:0, want:new Uint16Array(m.w * m.h), have:new Uint16Array(m.w * m.h)};
    }
    const u = s.u;
    if (u.dead) return;
    const {m, want, have} = u, w = m.w, rows = m.h, cells = w * rows, size = 480 / w, data = m.data;
    if (t - u.next > 1000) u.next = t;
    for (let step = 0; step < 8 && t >= u.next && (m.frames > 1 || !u.frame); step++) {
      let at = u.offset, good = at + 2 <= data.length;
      const runs = good ? data[at] | data[at + 1] << 8 : 0;
      at += 2;
      if (at + runs * RUN > data.length) good = false;
      for (let i = 0; good && i < runs; i++, at += RUN) {
        const from = data[at] | data[at + 1] << 8, length = data[at + 2];
        if (from + length > cells) { good = false; break; }
        want.fill(data[at + 3] | data[at + 4] << 8, from, from + length);
      }
      if (!good) { u.dead = true; text(s, 0, 110, 480, 48, WHITE, BLACK, 1, "CLIP CANNOT BE READ"); return; }
      if (!u.frame) u.loop = at;
      u.offset = at; u.next += m.ms;
      if (++u.frame === 1 || u.frame > m.frames) s.track?.(slot, m.frames === 1);
      if (u.frame > m.frames) { u.frame = 1; u.offset = u.loop; }
    }
    let budget = clamp(int(n * 24 / 10), 4, 400);
    for (let step = 0; step < rows; step++) {
      const j = (u.row + step) % rows;
      for (let i = 0; i < w; i++) {
        const color = want[j * w + i];
        if (have[j * w + i] === color) continue;
        if (!budget--) { u.row = j; return; }
        let wide = 1, tall = 1;
        while (i + wide < w && want[j * w + i + wide] === color) wide++;
        for (; j + tall < rows; tall++) {
          let same = true, change = false;
          for (let k = 0, at = (j + tall) * w + i; k < wide; k++, at++) { if (want[at] !== color) same = false; if (have[at] !== color) change = true; }
          if (!same || !change) break;
        }
        for (let y = 0; y < tall; y++) have.fill(color, (j + y) * w + i, (j + y) * w + i + wide);
        fill(s, i * size, j * size, wide * size, tall * size, color);
      }
    }
    u.row = 0;
  }

  function begin(s, fresh) {
    again(s);
    s.track?.(ID.COUNT - ID.MEDIA, false);
    if (!fresh && s.tune) return;
    ring(s, FX.STOP);
    if (s.id === ID.COUNTDOWN || s.run === ID.COUNTDOWN && !s.tune) return;
    if (s.tune) ring(s, s.tune); else if (s.run === ID.CONFETTI) ring(s, FX.BIRTHDAY);
  }
  function shuffle(s, fresh) {
    if (!s.list.length) {
      s.list = [ID.FIREWORKS, ID.CONFETTI, ID.COUNTDOWN, ID.JACKPOT, ID.CRASH, ID.UPDATE, ID.EYES, ID.MATRIX, ID.BOUNCE, ID.PET, ID.DECIDE];
      if (s.local) s.list.push(ID.CLOCK);
      s.media.forEach((m, i)=>{ if (m && ID.MEDIA + i < ID.CHOICES) s.list.push(ID.MEDIA + i); });
      for (let i = s.list.length - 1; i > 0; i--) { const j = rnd(s, 0, i + 1); [s.list[i], s.list[j]] = [s.list[j], s.list[i]]; }
    }
    s.run = s.list.pop();
    s.word = 0;
    s.until = s.now + (s.run === ID.COUNTDOWN || s.run >= ID.MEDIA ? 14000 : s.run === ID.CRASH ? 16000 : 8000);
    begin(s, fresh);
  }
  // host: send(command), words[8], media[] by slot and local seconds. Words use the {w, h, bits} shape.
  // Optional: scene (the picture of a holiday), plain (no scenes), theme {back, colors}, tune, sound(id, shift) and track(slot, repeat).
  function start(host, id, now, seed) {
    const s = {send:host.send, words:host.words || words, media:host.media || [null, null, null, null], local:host.local || 0, rng:seed >>> 0 || 1,
      theme:host.theme, scene:host.scene || 0, plain:!!host.plain, stage:{}, since:0, tune:host.tune || 0, sound:host.sound, track:host.track, id, run:id, now, t0:now, word:0, first:true, u:null, list:[], until:0, playing:false};
    if (id === ID.SHUFFLE) shuffle(s, true); else begin(s, true);
    s.frame = (time, budget, keys = 0, when = [0, 0, 0, 0])=>{
      s.now = time;
      if (s.id === ID.SHUFFLE && time >= s.until) shuffle(s, false);
      const t = time - s.t0, first = s.first;
      s.first = false;
      if (scene(s, first, t, budget)) return;
      switch (s.run) {
        case ID.FIREWORKS: fireworks(s, first, t, budget); break;
        case ID.CONFETTI: confetti(s, first, t, budget); break;
        case ID.COUNTDOWN: countdown(s, first, t, budget); break;
        case ID.JACKPOT: jackpot(s, first, t); break;
        case ID.CRASH: crash(s, first, t); break;
        case ID.UPDATE: update(s, first, t); break;
        case ID.EYES: eyes(s, first, t, keys); break;
        case ID.MATRIX: matrix(s, first, budget); break;
        case ID.BOUNCE: bounce(s, first); break;
        case ID.WHACK: whack(s, first, t, keys); break;
        case ID.RHYTHM: rhythm(s, first, t, keys); break;
        case ID.SNAKE: snake(s, first, t, keys); break;
        case ID.DUEL: duel(s, t, keys, when); break;
        case ID.CLOCK: clock(s, first); break;
        case ID.PET: pet(s, first, t, keys); break;
        case ID.DECIDE: decide(s, first, t, keys); break;
        default: if (s.run >= ID.MEDIA && s.run < ID.COUNT) media(s, first, t, budget);
      }
    };
    return s;
  }

  // Clip encoder. frames: Uint16Array of w*h colours each. Returns null when it cannot fit.
  // reserve: bytes that the sound of that many frames needs.
  function encode(frames, w, h, ms, limit = Infinity, reserve = ()=>0) {
    const cells = w * h, lists = [], one = (from, to)=>{
      const runs = [];
      for (let i = 0; i < cells;) {
        if (from ? from[i] === to[i] : !to[i]) { i++; continue; }
        let n = 1;
        // Runs may cross rows and repeat unchanged cells, but end on a changed one.
        for (let k = 1; k < 255 && i + k < cells && to[i + k] === to[i]; k++) if (from ? from[i + k] !== to[i + k] : to[i + k]) n = k + 1;
        runs.push(i & 255, i >> 8, n, to[i] & 255, to[i] >> 8);
        i += n;
      }
      const count = runs.length / RUN;
      return Uint8Array.from([count & 255, count >> 8, ...runs]);
    };
    let bytes = 0, back = null, used = 0;
    for (const frame of frames) {
      const list = one(used ? frames[used - 1] : null, frame), loop = used ? one(frame, frames[0]) : null;
      if (bytes + list.length + (loop ? loop.length : 0) + reserve(used + 1) > limit) break;
      lists.push(list); bytes += list.length; back = loop; used++;
    }
    if (!used) return null;
    if (back) { lists.push(back); bytes += back.length; }
    const data = new Uint8Array(bytes);
    let at = 0;
    for (const list of lists) { data.set(list, at); at += list.length; }
    return {w, h, ms, frames:used, data};
  }
  return {ID, FX, start, encode, words, greetings, rgb:RGB, isGame:id=>id >= ID.WHACK && id <= ID.DUEL};
})(typeof module === "object" && module.exports ? require("./show-glyphs.js") : KN_SHOW_GLYPHS, typeof module === "object" && module.exports ? require("./show-sounds.js") : KN_SHOW_SOUNDS, typeof module === "object" && module.exports ? require("./show-scene.js") : KnScene);
if (typeof module === "object" && module.exports) module.exports = KnShow;
