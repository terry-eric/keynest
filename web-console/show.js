"use strict";
// Program library for the CN4 screen: preview, holidays with their own clips, programs, own files and settings.
// Settings are saved by themselves a moment after a change.
// Picture, sound and calendar come from show-engine.js, show-sound.js and show-days.js, which repeat the firmware.
const KN_SHOW_GROUPS = [
  ["慶祝", [[1, "煙火祝賀", "煙火加上你的祝賀詞"], [2, "彩帶慶祝", "彩帶落下，配上祝賀詞和音樂"], [3, "新年倒數", "倒數後放煙火"], [4, "拉霸機", "轉出三個 7"]]],
  ["惡搞", [[5, "假當機", "藍色當機畫面，最後揭曉"], [6, "假更新", "永遠到不了 100% 的更新"], [7, "盯著你看", "一雙會跟著按鍵轉的眼睛"], [8, "駭客雨", "綠色字母往下掉"]]],
  ["遊戲", [[10, "打地鼠", "哪個洞冒出來就按哪顆鍵"], [11, "節奏遊戲", "方塊碰到線時按下"], [12, "貪食蛇", "四顆鍵：左、下、上、右"], [13, "雙人比反應", "1、2 對 3、4，變綠才能按"]]],
  ["日常", [[14, "大時鐘", "顯示時間和日期"], [15, "桌面寵物", "按鍵餵食、摸摸、玩球、關燈"], [16, "幫我決定", "從你寫的選項抽一個"], [9, "彈跳標誌", "會撞牆變色"], [17, "輪流播放", "自動換節目，包含你的檔案"]]],
];
function knShowBudget(baud) { return Math.max(4, Math.floor(baud / 8100)); } // The firmware uses the same limit.
function knShowUsesKeys(id) { return knShowTakesKeys(id) || id === KnShow.ID.EYES || id === KnShow.ID.PET; }
function knShowTakesKeys(id) { return KnShow.isGame(id) || id === KnShow.ID.DECIDE; }
function knShowConfigIssue(c) {
  const whole = (v, low, high)=>Number.isInteger(v) && v >= low && v <= high, last = KnShow.ID.CHOICES - 1;
  if (!c || !Array.isArray(c.keys) || c.keys.length !== 4 || !c.keys.every(id=>whole(id, 0, last)) || !whole(c.idle, 0, last) || !whole(c.button, 0, last)) return "自動播放設定格式不正確。";
  if (knShowTakesKeys(c.idle)) return "沒有人操作時不能自動開啟遊戲。";
  if (!whole(c.minutes, 1, 120)) return "閒置時間請填 1 到 120 分鐘。";
  if (!whole(c.seconds, 2, 120)) return "播放時間請填 2 到 120 秒。";
  return "";
}
// Fewer colours and no tiny changes: long clips stay small and quick to draw.
// wait counts for how many frames a cell has kept an inexact colour, so nothing leaves a trail.
function knShowColors(rgba, before, wait) {
  const step = v=>Math.round(v / 17) * 17, out = new Uint16Array(rgba.length / 4);
  for (let i = 0; i < out.length; i++) {
    const r = rgba[i * 4], g = rgba[i * 4 + 1], b = rgba[i * 4 + 2], old = before ? before[i] : 0;
    // The kept colour may be a little more than one half step away, so noise cannot flip it back and forth.
    const near = before && Math.abs((old >> 11) * 255 / 31 - r) < 15 && Math.abs((old >> 5 & 63) * 255 / 63 - g) < 15 && Math.abs((old & 31) * 255 / 31 - b) < 15;
    const color = KnShow.rgb(step(r), step(g), step(b));
    if (wait) wait[i] = near && color !== old ? wait[i] + 1 : 0;
    out[i] = near && !(wait?.[i] > 2) ? old : color;
  }
  return out;
}
// Small GIF reader, so animated files work in every browser. Times are in milliseconds.
function knShowReadGif(b) {
  const bad = ()=>new Error("這個 GIF 檔案已損壞。");
  if (b.length < 14 || String.fromCharCode(...b.subarray(0, 4)) !== "GIF8") throw bad();
  let p = 6, delay = 100, clear = -1, dispose = 0, at = 0;
  const u16 = ()=>(p += 2, b[p - 2] | b[p - 1] << 8), W = u16(), H = u16(), flags = b[p], frames = [];
  const table = n=>{ const t = b.subarray(p, p + n * 3); p += n * 3; return t; };
  p += 3;
  if (!W || !H || W * H > 4e6) throw new Error("這個 GIF 尺寸太大，請先縮小。");
  const shared = flags & 128 ? table(2 << (flags & 7)) : null, pixels = new Uint8ClampedArray(W * H * 4);
  while (p < b.length && frames.length < 600 && at < 60000) {
    const kind = b[p++];
    if (kind === 0x3b) break;
    if (kind === 0x21) {
      if (b[p++] === 0xf9) {
        const f = b[p + 1];
        dispose = f >> 2 & 7; delay = (b[p + 2] | b[p + 3] << 8) * 10; clear = f & 1 ? b[p + 4] : -1;
        if (delay < 20) delay = 100;
      }
      while (b[p]) p += b[p] + 1;
      p++; continue;
    }
    if (kind !== 0x2c) throw bad();
    const x = u16(), y = u16(), w = u16(), h = u16(), f = b[p++], colors = f & 128 ? table(2 << (f & 7)) : shared, min = b[p++], data = [];
    if (!colors || !w || !h || w * h > 4e6 || min < 2 || min > 8) throw bad();
    while (b[p]) { for (let i = 1; i <= b[p]; i++) data.push(b[p + i]); p += b[p] + 1; }
    p++;
    const index = new Uint8Array(w * h), end = (1 << min) + 1, prefix = new Int16Array(4096), suffix = new Uint8Array(4096), stack = [];
    let size = min + 1, next = end + 1, old = -1, first = 0, bits = 0, hold = 0, o = 0, done = false;
    for (const v of data) {
      hold |= v << bits; bits += 8;
      while (!done && bits >= size && o < index.length) {
        let code = hold & (1 << size) - 1;
        hold >>= size; bits -= size;
        if (code === end - 1) { size = min + 1; next = end + 1; old = -1; continue; }
        if (code === end) { done = true; break; }
        if (old < 0) { index[o++] = first = code; old = code; continue; }
        const raw = code;
        if (code > next) throw bad();
        if (code === next) { stack.push(first); code = old; }
        while (code > end) { stack.push(suffix[code]); code = prefix[code]; }
        first = code; stack.push(code);
        while (stack.length && o < index.length) index[o++] = stack.pop();
        stack.length = 0;
        if (next < 4096) { prefix[next] = old; suffix[next++] = first; if (next === 1 << size && size < 12) size++; }
        old = raw;
      }
    }
    const keep = dispose === 3 ? pixels.slice() : null, rows = [];
    if (f & 64) for (const [from, by] of [[0, 8], [4, 8], [2, 4], [1, 2]]) for (let r = from; r < h; r += by) rows.push(r);
    for (let r = 0; r < h; r++) {
      const row = y + (f & 64 ? rows[r] : r);
      for (let c = 0; c < w; c++) {
        const v = index[r * w + c], q = (row * W + x + c) * 4;
        if (v === clear || row >= H || x + c >= W) continue;
        pixels[q] = colors[v * 3]; pixels[q + 1] = colors[v * 3 + 1]; pixels[q + 2] = colors[v * 3 + 2]; pixels[q + 3] = 255;
      }
    }
    frames.push({at, data:pixels.slice()}); at += delay;
    if (dispose === 2) for (let r = y; r < Math.min(H, y + h); r++) pixels.fill(0, (r * W + x) * 4, (r * W + Math.min(W, x + w)) * 4);
    if (keep) pixels.set(keep);
  }
  if (!frames.length) throw bad();
  return {w:W, h:H, frames, length:at};
}
// The keyboard keeps clips in blocks. One sector of the first block names the clip.
function knShowBlocks(info, block) { return info ? Math.ceil((4096 + info.bytes + (info.audio || 0)) / block) : 0; }
// How large a clip may be in this place, which can use the blocks of the clip that it replaces.
function knShowLimit(d, old) { return d.room === undefined ? d.clip_max : Math.min(d.clip_max, d.room + knShowBlocks(old, d.block) * d.block - 4096); }
// Where a picture lies on the screen. zoom 1 just fills the screen, x and y name the point of the picture in the middle of it.
function knShowWhole(sw, sh, w = 480, h = 272) { return Math.min(w / sw, h / sh) / Math.max(w / sw, h / sh); } // The zoom that shows everything.
function knShowPlace(view, sw, sh, w = 480, h = 272) {
  const k = Math.max(w / sw, h / sh) * view.zoom, side = (size, box, at)=>Math.min(Math.max(0, box - size), Math.max(Math.min(0, box - size), box / 2 - at * size)); // No gap where the picture is large enough.
  const width = sw * k, height = sh * k, x = side(width, w, view.x), y = side(height, h, view.y);
  return {x, y, w:width, h:height, view:{...view, x:(w / 2 - x) / width, y:(h / 2 - y) / height}};
}
// Says what the shape of the file means for the picture.
function knShowShape(view, sw, sh, kind = "影片") {
  const {w, h} = knShowPlace(view, sw, sh), off = v=>(n=>n > 1 ? n : 0)(Math.round((1 - Math.min(1, v)) * 100)), wide = off(480 / w), tall = off(272 / h), ratio = sw / sh * 272 / 480;
  const shape = ratio > .985 && ratio < 1.015 ? `${kind}的比例和螢幕一樣` : ratio < 1 ? `${kind}比螢幕瘦高` : `${kind}比螢幕扁長`;
  const cut = wide && tall ? `四周會裁掉一些（左右 ${wide}%、上下 ${tall}%）` : wide ? `左右會裁掉 ${wide}%` : tall ? `上下會裁掉 ${tall}%` : "", bars = w < 478 ? "左右會留黑邊" : h < 271 ? "上下會留黑邊" : "";
  return shape + "，" + ([cut, bars].filter(Boolean).join("，") || "剛好填滿") + "。";
}
// A fine picture needs four times as many cells. The screen must still be able to draw its busiest second in time.
function knShowSmooth(clip, baud) {
  const counts = [], second = Math.max(1, Math.round(1000 / clip.ms));
  for (let at = 0; at < clip.data.length;) { const n = clip.data[at] | clip.data[at + 1] << 8; counts.push(n); at += 2 + n * 5; }
  let most = 0;
  for (let i = 1, sum = 0; i < counts.length; i++) { sum += counts[i]; if (i > second) sum -= counts[i - second]; most = Math.max(most, sum); } // The first picture may take its time.
  return most * 27 * 10 <= baud * .8; // About 27 characters for each rectangle.
}
// Seconds since 1970 in local time, because the keyboard has no time zones.
function knShowLocal(date) { return Math.floor(date.getTime() / 1000) - date.getTimezoneOffset() * 60; }
if (typeof module === "object" && module.exports) {
  globalThis.KnShow = require("./show-engine.js");
  module.exports = {KN_SHOW_GROUPS, knShowBudget, knShowConfigIssue, knShowColors, knShowReadGif, knShowLocal, knShowBlocks, knShowLimit, knShowWhole, knShowPlace, knShowShape, knShowSmooth};
} else window.KeyNestShow = (()=>{
  const $ = id=>document.getElementById(id), ID = KnShow.ID, DAYS = KnShowDays, FILES = 4, SLOTS = FILES + DAYS.COUNT, STEP = 100, MOST = 1800, TYPICAL = 21 * 1024; // At most 3 minutes. A film with sound takes about this many bytes a second.
  const wordNames = ["祝賀詞", "選項 1", "選項 2", "選項 3", "選項 4", "選項 5", "選項 6", "惡搞揭曉"], defaults = ["生日快樂", "火鍋", "拉麵", "便當", "壽司", "咖哩", "披薩", "騙你的"];
  const tunes = ["生日快樂歌", "聖誕鈴聲", "驪歌", "喜慶鑼鼓", "卡農", "月光小調", "萬聖怪聲"], weekdays = "日一二三四五六", LOUD = 35, COUNTED = 5000;
  const plain = ()=>({keys:[0, 0, 0, 0], idle:0, minutes:5, seconds:8, button:ID.SHUFFLE});
  let hooks = null, context = {online:false, demo:false, latest:null, bank:0, writing:false};
  let device = null, saved = null, draft = null, owner = null, wordsSaved = null, wordsDraft = null;
  let daysSaved = null, daysDraft = null, greetSaved = null, greetDraft = null, allDays = false, clockBase = null, waitingFile = null, chosenDay = -1, openDay = -1;
  let loading = false, failed = false, busy = "", loadedAt = 0, chosen = ID.FIREWORKS, pending = null, job = null, stopping = false, looked = false;
  // Files first, then one clip for each holiday. Clip data known to this page: the keyboard only reports names.
  const local = Array(SLOTS).fill(null), sources = new Map();
  const demo = {playing:0, configs:[0, 1, 2].map(plain), clips:Array(SLOTS).fill(null), words:Array(8).fill(null), days:DAYS.defaults(), greetings:Array(DAYS.OWN).fill(null)};
  // One name for this page: after a lost connection it may start its own upload again at once.
  const page = Array.from(crypto.getRandomValues(new Uint8Array(8)), v=>v.toString(16).padStart(2, "0")).join("");
  const wifi = KnWifi.attach({request:(...a)=>request(...a), changed:()=>hooks.changed(), synced:()=>void load(true)});
  const canWifi = ()=>!context.demo && context.latest?.firmware?.wifi === 1;
  const supported = ()=>context.online && (context.demo || context.latest?.firmware?.show === 1);
  const modern = ()=>context.demo || !!device?.days; // Holidays and sound need newer firmware.
  const canOwn = ()=>!!device?.day_clips; // So do clips for each holiday.
  const daysDirty = ()=>!!daysDraft && (JSON.stringify(daysDraft) !== JSON.stringify(daysSaved) || JSON.stringify(greetDraft) !== JSON.stringify(greetSaved));
  const configDirty = ()=>!!draft && JSON.stringify(draft) !== JSON.stringify(saved), wordsDirty = ()=>!!wordsDraft && JSON.stringify(wordsDraft) !== JSON.stringify(wordsSaved);
  const dirty = ()=>configDirty() || wordsDirty() || daysDirty();
  const playing = ()=>context.demo ? demo.playing : context.latest?.firmware?.show_playing ?? device?.playing ?? 0;
  const active = ()=>document.body.dataset.page === "show";
  const stored = slot=>(slot < FILES ? device?.clips?.[slot] : device?.day_clips?.[slot - FILES]) || null;
  const ownChosen = day=>!!daysDraft?.mine?.[day] && !!stored(FILES + day);
  const usual = day=>daysDraft.show[day] || rows[day]?.last || DAYS.defaults().show[day]; // Also for a day that is switched off.
  const program = day=>job?.clip && job.day === day || ownChosen(day) ? ID.CHOICES + day : usual(day);
  function title(id) {
    if (id >= ID.CHOICES) return "我的影片";
    if (id >= ID.MEDIA) return (pending?.slot === id - ID.MEDIA ? pending.clip.name : stored(id - ID.MEDIA)?.name) || `檔案 ${id - ID.MEDIA + 1}（空的）`;
    return KN_SHOW_GROUPS.flatMap(g=>g[1]).find(p=>p[0] === id)?.[1] || "不播放";
  }

  const themed = (day, id)=>!!KnShowDays.scene(day, id); // A built-in program that a holiday plays as its own picture.
  const dayTitle = (day, id)=>themed(day, id) ? "節日主題畫面" : title(id);
  const dayName = (day, words = greetDraft)=>day < DAYS.OWN ? words?.[day]?.trim() || DAYS.name(day) : DAYS.name(day);
  const dateText = n=>{ const d = new Date(n * 864e5); return `${d.getUTCMonth() + 1}/${d.getUTCDate()}（${weekdays[d.getUTCDay()]}）`; };
  const hereNow = ()=>knShowLocal(new Date()), keyboardNow = ()=>clockBase ? clockBase.local + Math.floor((performance.now() - clockBase.at) / 1000) : 0;

  // ---- Keyboard ----
  async function request(path, body, timeout = 5000) {
    const response = await window.PCB2Transport.fetch(path, {method:body ? "POST" : "GET", headers:body ? {"Content-Type":"application/json", "X-PCB2-Control":"1"} : {},
      body:body ? JSON.stringify(body) : undefined, signal:AbortSignal.timeout(timeout)});
    const result = await response.json();
    if (!response.ok) throw Object.assign(new Error(result.error || "鍵盤沒有接受這次操作。"), {status:response.status});
    return result;
  }
  function crc(bytes) {
    let value = 0xffffffff;
    for (const b of bytes) { value ^= b; for (let i = 0; i < 8; i++) value = value >>> 1 ^ (value & 1 ? 0xedb88320 : 0); }
    return (value ^ 0xffffffff) >>> 0;
  }
  function base64(bytes) { return btoa(String.fromCharCode(...bytes)); }
  async function load(quiet = false) {
    loading = true;
    try {
      const next = context.demo ? {playing:demo.playing, online:true, model:"", baud:921600, fps:30, errors:0, clock:true, storage:true, programs:true, clip_max:0x3ff000, block:65536, room:(64 - demo.clips.reduce((n, clip)=>n + knShowBlocks(clip, 65536), 0)) * 65536, local:hereNow(), days:structuredClone(demo.days), day_words:[...demo.greetings],
        config:{...structuredClone(demo.configs[context.bank]), profile:context.bank}, clips:structuredClone(demo.clips.slice(0, FILES)), day_clips:structuredClone(demo.clips.slice(FILES)), words:[...demo.words]} : await request("/api/show");
      if (!Array.isArray(next.clips) || next.clips.length !== FILES || next.day_clips && (!Array.isArray(next.day_clips) || next.day_clips.length !== DAYS.COUNT) || !Array.isArray(next.words) || next.words.length !== 8 || knShowConfigIssue(next.config) || next.days && (DAYS.issue(next.days) || next.day_words?.length !== DAYS.OWN)) throw new Error("鍵盤回報的節目資料不完整。");
      device = next; loadedAt = performance.now();
      // Another keyboard, or another page, may have changed a clip.
      [...next.clips, ...next.day_clips || []].forEach((clip, i)=>{ if (local[i] && (clip?.bytes !== local[i].data.length || clip.frames !== local[i].frames || (clip.audio || 0) !== (local[i].audio?.length || 0))) { local[i] = null; sources.delete(i); } });
      // The keyboard has no clock battery, so every connection sets the time.
      clockBase = next.local ? {local:next.local, at:performance.now()} : null;
      if (!context.demo && (!quiet || next.days && Math.abs(next.local - hereNow()) > 2)) {
        const local = hereNow();
        await request("/api/show/time", {local}); clockBase = {local, at:performance.now()};
      }
      if (next.config.profile === context.bank && !configDirty()) {
        const {keys, idle, minutes, seconds, button} = next.config;
        saved = {keys, idle, minutes, seconds, button}; draft = structuredClone(saved); owner = context.bank;
      }
      if (!wordsDirty()) { wordsSaved = next.words.map((label, i)=>label ?? defaults[i]); wordsDraft = [...wordsSaved]; }
      if (!daysDirty()) {
        daysSaved = next.days ? structuredClone(next.days) : null; daysDraft = structuredClone(daysSaved);
        greetSaved = next.days ? next.day_words.map(label=>label ?? defaults[0]) : null; greetDraft = greetSaved && [...greetSaved];
      }
      fillForm();
      if (!looked) { looked = true; const next = daysDraft && nextDay(); if (next) select(program(next.day), next.day, false); } // Start with the holiday that comes next.
      if (!wifi.known() && canWifi()) void wifi.load();
    } catch (error) { if (!quiet) { failed = true; message("無法讀取節目庫，請重新連接鍵盤。" + error.message, true); } }
    finally { loading = false; }
    if (draft || failed) hooks.changed();
  }
  async function work(name, action, say = message) {
    if (busy) return;
    busy = name; hooks.changed();
    try { await saving; await action(); }
    catch (error) {
      say(error.status === 409 ? "鍵盤正在忙（錄音、下載或上一次傳送），或螢幕沒有連線。請過幾秒再試。" : error.status === 503 ? "鍵盤的儲存空間不夠，請先刪掉一些影片。" : error.message, !error.stopped);
    } finally { busy = ""; stopping = false; if (dirty()) edited(0); hooks.changed(); }
  }
  function message(text, error = false) { $("sh-status").textContent = text; $("sh-status").classList.toggle("error", error); }
  function play(id, day = -1) {
    return work("play", async()=>{
      if (dirty()) { await flush(); if (saveError) throw new Error(saveError); }
      if (context.demo) demo.playing = id;
      else if (day >= 0) { await request("/api/show/day", {day}); if (context.latest?.firmware) context.latest.firmware.show_playing = id; }
      else { await request("/api/show/play", {id}); if (context.latest?.firmware) context.latest.firmware.show_playing = id; }
      message(!id ? "已停止，鍵盤回到原本的畫面。" : context.demo ? "展示模式 · 只在這裡播放。" : day >= 0 ? `鍵盤正在播「${dayName(day)}」，當天就是這樣。` : KnShow.isGame(id) ? "鍵盤上開始玩了，結束前快捷鍵會暫停。" : "鍵盤正在播放「" + title(id) + "」。");
    });
  }

  // ---- Settings save themselves ----
  // A change is sent once the person has paused. What cannot be sent yet stays on the page and is tried again.
  let saveTimer = 0, saving = null, saveError = "", savedOnce = false, retryAt = 0;
  const groups = [[daysDirty, daysIssue, sendDays], [configDirty, ()=>draft ? knShowConfigIssue(draft) : "", sendConfig], [wordsDirty, wordsIssue, sendWords]];
  const unsaved = ()=>groups.some(([changed, issue])=>changed() && !issue());
  function edited(wait = 500) {
    clearTimeout(saveTimer);
    saveTimer = setTimeout(()=>{ saveTimer = 0; if (!busy) void flush(); }, wait);
    hooks.changed();
  }
  function flush() {
    clearTimeout(saveTimer); saveTimer = 0;
    if (!unsaved()) return Promise.resolve();
    return saving ||= (async()=>{
      await null; hooks.changed();
      try {
        for (const [changed, issue, send] of groups) for (let i = 0; i < 5 && changed() && !issue(); i++) await send();
        saveError = ""; savedOnce = true;
      } catch (error) {
        saveError = error.status === 409 ? "鍵盤正在忙，等一下會自動再存。" : "還沒存好，等一下會自動再試。"; retryAt = performance.now() + 4000;
      } finally { saving = null; if (!saveError && unsaved()) edited(0); hooks.changed(); }
    })();
  }

  // ---- Own files ----
  const fit = (g, picture, source, view, w, h)=>{
    const at = knShowPlace(view, source.w, source.h, w, h);
    g.imageSmoothingEnabled = true; g.imageSmoothingQuality = "high";
    g.fillStyle = "#000"; g.fillRect(0, 0, w, h); g.drawImage(picture, at.x, at.y, at.w, at.h);
  };
  const minutes = s=>{ const v = Math.round(s); return `${Math.floor(v / 60)}:${String(v % 60).padStart(2, "0")}`; }, spoken = s=>s < 59.95 ? `${+s.toFixed(1)} 秒` : `${Math.floor(Math.round(s) / 60)} 分${Math.round(s) % 60 ? ` ${Math.round(s) % 60} 秒` : "鐘"}`;
  const event = (target, name, ms, text)=>new Promise((done, fail)=>{
    const timer = setTimeout(()=>stop(fail, new Error(text)), ms);
    const good = ()=>stop(done), wrong = ()=>stop(fail, new Error(text));
    function stop(then, value) { clearTimeout(timer); target.removeEventListener(name, good); target.removeEventListener("error", wrong); then(value); }
    target.addEventListener(name, good); target.addEventListener("error", wrong);
  });
  // Every kind of file becomes a picture for a moment in time.
  async function open(file) {
    if (file.type === "image/gif") {
      const gif = knShowReadGif(new Uint8Array(await file.arrayBuffer())), canvas = document.createElement("canvas");
      canvas.width = gif.w; canvas.height = gif.h;
      return {w:gif.w, h:gif.h, length:gif.frames.length > 1 ? gif.length : 0, close() {}, async at(t) {
        canvas.getContext("2d").putImageData(new ImageData((gif.frames.findLast(f=>f.at <= t) || gif.frames[0]).data, gif.w, gif.h), 0, 0);
        return canvas;
      }};
    }
    if (file.type.startsWith("image/")) {
      let bitmap;
      try { bitmap = await createImageBitmap(file); } catch { throw new Error("這張圖片打不開，請換成 PNG 或 JPG。"); }
      return {w:bitmap.width, h:bitmap.height, length:0, close() { bitmap.close(); }, at:async()=>bitmap};
    }
    const video = document.createElement("video"), url = URL.createObjectURL(file), text = "這個影片在瀏覽器打不開，請換成 MP4（H.264）或 WebM。";
    video.muted = video.playsInline = true; video.preload = "auto"; video.src = url;
    const close = ()=>{ video.pause(); video.removeAttribute("src"); video.load(); URL.revokeObjectURL(url); };
    try {
      if (video.readyState < 2) await event(video, "loadeddata", 15000, text);
      if (!Number.isFinite(video.duration)) { // Browser recordings learn their length at the end.
        video.currentTime = 1e7; await event(video, "seeked", 15000, text);
        video.currentTime = 0; await event(video, "seeked", 15000, text);
      }
      if (!video.videoWidth || !(video.duration > 0)) throw new Error(text);
    } catch (error) { close(); throw error; }
    const at = async t=>{
      const goal = Math.min(t / 1000, Math.max(0, video.duration - .02));
      if (Math.abs(video.currentTime - goal) > .001) { video.currentTime = goal; await event(video, "seeked", 10000, "讀取影片時中斷了，請再試一次。"); }
      return video;
    };
    // Playing fast is much quicker than jumping to every picture. A picture that was missed is played again more slowly.
    // Returns how many pictures it got: a hidden page, for example, gets too few of them.
    const race = async (from, count, take)=>{
      let i = 0, timer = 0, ticket = 0;
      video.muted = true;
      try {
        for (const rate of video.requestVideoFrameCallback ? [4, 4, 3, 2, 1.5, 1] : []) {
          if (i >= count) break;
          const start = i; await at(from + i * STEP); take(i++, video);
          if (i >= count) break;
          video.playbackRate = rate; await video.play();
          await new Promise((done, fail)=>{
            const wait = ()=>{ clearTimeout(timer); timer = setTimeout(done, 700); };
            const next = (_, {mediaTime})=>{
              const t = mediaTime * 1000 - from;
              if (t > (i + 1.5) * STEP && t < (count - 1) * STEP) { done(); return; }
              try { while (i < count && i * STEP <= t + STEP / 2) take(i++, video); } catch (error) { fail(error); return; }
              if (i >= count) done(); else { wait(); ticket = video.requestVideoFrameCallback(next); }
            };
            wait(); ticket = video.requestVideoFrameCallback(next);
          });
          clearTimeout(timer); video.cancelVideoFrameCallback(ticket); video.pause(); // Nothing may arrive after this.
          if (i - start < 3 && rate < 3) break;
        }
      } catch (error) { if (error.name !== "NotAllowedError" && error.name !== "AbortError") throw error; }
      finally { clearTimeout(timer); video.cancelVideoFrameCallback?.(ticket); video.pause(); video.playbackRate = 1; }
      return i;
    };
    return {w:video.videoWidth, h:video.videoHeight, length:video.duration * 1000, video, close, at, race};
  }
  // One loudness for every file. sum: all channels added up.
  function level(sum, channels, whole) {
    let peak = 0;
    for (const v of sum) peak = Math.max(peak, Math.abs(v));
    if (peak < .005 * channels) return null;
    const gain = Math.min(4 / channels, .9 / peak);
    return {pcm:Int16Array.from(sum, v=>Math.round(v * gain * 32767)), whole};
  }
  // A part of the sound as 12 kHz samples. null: silent, undefined: this browser cannot read it. Times are in milliseconds.
  async function hear(file, from = 0, length = MOST * STEP) {
    let audio;
    try { audio = await new OfflineAudioContext(1, 1, KnSound.TRACK_RATE).decodeAudioData(await file.arrayBuffer()); } catch { return undefined; }
    const start = Math.round(from * KnSound.TRACK_RATE / 1000), mix = new Float32Array(Math.max(0, Math.min(Math.round(length * KnSound.TRACK_RATE / 1000), audio.length - start)));
    for (let c = 0; c < audio.numberOfChannels; c++) { const channel = audio.getChannelData(c); for (let i = 0; i < mix.length; i++) mix[i] += channel[start + i]; }
    return level(mix, audio.numberOfChannels, start + mix.length >= audio.length);
  }
  // A large or long film does not fit in memory at once. Its sound is recorded while the chosen part plays silently.
  async function listen(source, from, length, progress) {
    const {video} = source, audio = new AudioContext({sampleRate:KnSound.TRACK_RATE}), parts = [];
    try {
      await audio.resume(); await source.at(from);
      const input = audio.createMediaElementSource(video), tap = audio.createScriptProcessor(4096, 2, 1), most = Math.round(length * KnSound.TRACK_RATE / 1000);
      let count = 0;
      tap.onaudioprocess = ({inputBuffer:b})=>{ if (video.paused || count >= most) return; const l = b.getChannelData(0), r = b.getChannelData(1); parts.push(Float32Array.from(l, (v, i)=>v + r[i])); count += l.length; };
      input.connect(tap); tap.connect(audio.destination);
      video.muted = false; video.volume = 1; await video.play();
      for (let still = 0, old = -1; count < most && !video.ended && still < 50; still = count === old ? still + 1 : 0) { old = count; await new Promise(done=>setTimeout(done, 100)); check(); progress(Math.min(1, count / most)); }
      const sum = new Float32Array(Math.min(count, most));
      let at = 0;
      for (const part of parts) { sum.set(part.subarray(0, sum.length - at), at); at += Math.min(part.length, sum.length - at); }
      return level(sum, 2, true);
    } finally { video.pause(); video.muted = true; void audio.close(); }
  }
  // Music has no picture, so it gets one: its loudness and its name.
  function cover(pcm, name) {
    const canvas = document.createElement("canvas"), g = canvas.getContext("2d", {willReadFrequently:true}), bars = 20, part = Math.floor(pcm.length / bars) || 1;
    canvas.width = 120; canvas.height = 68;
    g.fillStyle = "#101a3c"; g.fillRect(0, 0, 120, 68);
    const loud = Array.from({length:bars}, (_, b)=>{ let sum = 0; for (let i = b * part; i < (b + 1) * part && i < pcm.length; i += 7) sum += Math.abs(pcm[i]); return sum; }), top = Math.max(1, ...loud);
    loud.forEach((v, b)=>{ const h = 3 + Math.round(v / top * 31); g.fillStyle = ["#ff5566", "#ffaa33", "#ffdd44", "#44e088", "#44ccff"][b % 5]; g.fillRect(5 + b * 5.5, 62 - h, 4, h); });
    g.fillStyle = "#fff"; g.textAlign = "center"; g.textBaseline = "middle"; g.font = '700 14px "Noto Sans TC","Microsoft JhengHei",sans-serif';
    g.fillText(g.measureText(name).width > 114 ? name.slice(0, 7) + "…" : name, 60, 13);
    return knShowColors(g.getImageData(0, 0, 120, 68).data);
  }
  // Picture and sound share one slot. A film keeps both at the same length, so they start again together.
  function assemble(raw, sound, limit) {
    const {frames, fine, w, h, ms, name} = raw, still = frames.length === 1, {BLOCK, PER_BLOCK, TRACK_RATE} = KnSound;
    const pack = (list, w, h, ms)=>KnShow.encode(list, w, h, ms, limit, n=>sound && !still ? Math.ceil(n * ms * TRACK_RATE / 1000 / PER_BLOCK) * BLOCK : 0);
    let clip = pack(frames, w, h, ms), slower = false;
    if (clip && fine) { const sharp = pack(fine, 120, 68, ms); if (sharp?.frames === frames.length && knShowSmooth(sharp, speed())) clip = sharp; }
    if (clip && clip.frames < frames.length) { // Fewer pictures a second leave room for more of the film.
      const thin = pack(frames.filter((_, i)=>i % 2 === 0), w, h, ms * 2);
      if (thin && thin.frames * 2 > clip.frames) { clip = thin; slower = true; }
    }
    if (!clip) throw new Error(limit < device.clip_max ? "鍵盤的空間不夠了，請先刪掉一些影片。" : "這個檔案轉換後仍然太大。");
    let samples = null;
    if (sound && still) samples = sound.pcm.subarray(0, Math.floor((limit - clip.data.length) / BLOCK) * PER_BLOCK);
    else if (sound) { samples = new Int16Array(clip.frames * clip.ms * TRACK_RATE / 1000); samples.set(sound.pcm.subarray(0, samples.length)); }
    const audio = samples ? KnSound.encode(samples) : null, seconds = still ? samples ? samples.length / TRACK_RATE : 0 : clip.frames * clip.ms / 1000;
    return {...clip, name, audio, samples:audio && KnSound.decode(audio), slower, seconds, whole:still ? !sound || sound.whole && samples.length === sound.pcm.length : clip.frames * clip.ms >= frames.length * ms};
  }
  const HUGE = 400 * 1024 * 1024;
  const isAudio = file=>file.type.startsWith("audio/") || !file.type && /\.(mp3|m4a|wav|ogg|flac|aac)$/i.test(file.name);
  const check = ()=>{ if (!device) throw new Error("鍵盤中斷了，請重新連接。"); if (stopping) throw Object.assign(new Error("已取消。"), {stopped:true}); };
  const named = file=>[...file.name.replace(/\.[^.]*$/, "")].slice(0, 40).join("") || "未命名";
  async function convertMusic(file) {
    if (!modern()) throw new Error("這把鍵盤的韌體還不能放音樂，請先更新韌體。");
    if (file.size > HUGE) throw new Error("這個音樂檔太大了，請小於 400MB。");
    const sound = await hear(file), name = named(file);
    if (!sound) throw new Error("這個音樂檔打不開或沒有聲音，請換成 MP3、M4A 或 WAV。");
    return {raw:{frames:[cover(sound.pcm, name)], w:120, h:68, ms:1000, name}, sound};
  }
  async function convert(file, source, view, progress) {
    const still = !source.length, count = still ? 1 : Math.max(2, Math.round(view.length / STEP)), sizes = still ? [[120, 68]] : [[60, 34], [120, 68]];
    // Reading a file twice as large as the memory of a phone would fail, so such a film is played once for its sound.
    const loud = modern() && !!source.video, live = loud && (file.size > HUGE || source.length > 1800000), share = live ? .5 : 1;
    const layers = sizes.map(([w, h])=>{ const canvas = Object.assign(document.createElement("canvas"), {width:w, height:h}); return {w, h, canvas, g:canvas.getContext("2d", {willReadFrequently:true}), frames:[], wait:new Uint8Array(w * h)}; });
    const take = (i, picture)=>{
      check(); fit(layers.at(-1).g, picture, source, view, 120, 68);
      if (!still) { const {g} = layers[0]; g.imageSmoothingQuality = "high"; g.drawImage(layers[1].canvas, 0, 0, 60, 34); }
      for (const l of layers) l.frames.push(knShowColors(l.g.getImageData(0, 0, l.w, l.h).data, l.frames.at(-1), l.wait));
      if (i % 10 === 9) progress((i + 1) / count * share);
    };
    for (let i = await source.race?.(view.from, count, take) || 0; i < count; i++) { take(i, await source.at(view.from + i * STEP)); if (i % 10 === 9) await new Promise(done=>setTimeout(done)); }
    let sound = null;
    if (loud && !live) sound = await hear(file, view.from, view.length);
    // Some files play but cannot be read in one piece.
    if (live || loud && sound === undefined && (source.video.webkitAudioDecodedByteCount || source.video.mozHasAudio)) sound = await listen(source, view.from, view.length, part=>progress(1 - share + part * share));
    return {raw:{frames:layers[0].frames, fine:layers[1]?.frames, w:layers[0].w, h:layers[0].h, ms:still ? 1000 : STEP, name:named(file)}, sound:sound || null};
  }
  // How much is left, in seconds of an ordinary film.
  const roomText = (used, whole)=>`影片空間用了 ${Math.round(used / whole * 100)}%，` + (used >= whole ? "已經滿了。" : `大約還能放 ${spoken(Math.round((device?.room || 0) / TYPICAL))}。`);
  const room = slot=>knShowLimit(device, stored(slot));
  const cutText = clip=>(clip.slower ? "空間不多，所以改成每秒 5 張。" : "") + (clip.whole ? "" : `空間只夠前 ${clip.seconds.toFixed(0)} 秒，後面的沒有放進去。`);
  // Sends a clip in small pieces. The older clip in this place is gone once the keyboard has agreed.
  async function transfer(slot, clip, progress) {
    const info = {w:clip.w, ms:clip.ms, frames:clip.frames, bytes:clip.data.length, name:clip.name, ...(clip.audio ? {audio:clip.audio.length} : {})}, old = stored(slot);
    const keep = value=>{ if (slot < FILES) device.clips[slot] = value; else device.day_clips[slot - FILES] = value; };
    const data = new Uint8Array(clip.data.length + (clip.audio?.length || 0));
    data.set(clip.data); if (clip.audio) data.set(clip.audio, clip.data.length);
    if (context.demo) { for (let i = 1; i < 11; i++) { check(); progress(i / 10); await new Promise(done=>setTimeout(done, 60)); } demo.clips[slot] = info; }
    else {
      let began = false;
      try {
        await request("/api/show/upload/begin", {owner:page, slot, h:clip.h, ...info, crc32:crc(data)}, 15000);
        began = true; local[slot] = null; keep(null);
        for (let at = 0; at < data.length; at += 1024) {
          check();
          const part = data.subarray(at, at + 1024);
          await request("/api/show/upload/chunk", {owner:page, offset:at, data:base64(part), crc32:crc(part)}, 15000);
          progress((at + part.length) / data.length);
        }
        await request("/api/show/upload/commit", {owner:page}, 15000); began = false;
      } finally { if (began) try { await request("/api/show/upload/cancel", {owner:page}); } catch {} }
    }
    if (device.room !== undefined) device.room += (knShowBlocks(old, device.block) - knShowBlocks(info, device.block)) * device.block;
    keep(info); local[slot] = clip;
  }
  async function erase(slot) {
    const old = stored(slot);
    if (context.demo) demo.clips[slot] = null; else await request("/api/show/delete", {slot});
    if (device.room !== undefined) device.room += knShowBlocks(old, device.block) * device.block;
    if (slot < FILES) device.clips[slot] = null; else device.day_clips[slot - FILES] = null;
    local[slot] = null; sources.delete(slot);
  }
  // ---- Place a picture on the screen ----
  // The frame is the screen. What lies outside is shown darker and will be cut off.
  const EDGE = {w:640, h:400, x:80, y:64}, ZOOM = 4;
  let editing = null;
  const usualView = source=>({zoom:(r=>r < .5 ? r : 1)(knShowWhole(source.w, source.h)), x:.5, y:.5, from:0, length:Math.min(MOST * STEP, source.length)}); // Filling the screen would cut off more than half of some pictures.
  function adjust(source, file, view, slot, action) {
    const dialog = $("sh-edit"), kind = source.length ? "影片" : "圖片";
    return new Promise(done=>{
      const e = editing = {source, view:{...usualView(source), ...view}, slot, kind, picture:null, busy:false, wish:null, playing:false, least:knShowWhole(source.w, source.h), was:paused, done};
      e.want = e.view.length;
      if (!paused) $("sh-pause").click();
      hush();
      $("sh-edit-name").textContent = file.name + (source.length ? " · " + spoken(source.length / 1000) : ""); $("sh-edit-go").textContent = action;
      $("sh-edit-time").hidden = source.length < 1500; $("sh-edit-play").hidden = !source.video;
      $("sh-edit-from").max = Math.max(0, source.length - 1000); $("sh-edit-length").max = Math.min(MOST * STEP, source.length);
      dialog.returnValue = ""; dialog.showModal(); $("sh-edit-stage").focus({preventScroll:true}); renderEdit(); look(e.view.from);
    });
  }
  function closeEdit() {
    const e = editing; if (!e) return;
    editing = null; if (e.source.video) { e.source.video.pause(); e.source.video.muted = true; }
    if (!e.was && paused) $("sh-pause").click();
    e.done($("sh-edit").returnValue === "go" ? e.view : null);
  }
  async function look(t) { // Shows one moment. Moving a slider fast skips the moments in between.
    const e = editing; if (!e) return;
    e.wish = t; if (e.busy) return;
    e.busy = true;
    try { while (editing === e && e.wish !== null) { const at = e.wish; e.wish = null; e.picture = await e.source.at(at); if (editing === e) paintEdit(); } }
    catch (error) { if (editing === e) $("sh-edit-fit").textContent = error.message; }
    finally { e.busy = false; }
  }
  function paintEdit() {
    const e = editing; if (!e?.picture) return;
    const canvas = $("sh-edit-stage"), scale = Math.min(2, devicePixelRatio || 1);
    if (canvas.width !== EDGE.w * scale) { canvas.width = EDGE.w * scale; canvas.height = EDGE.h * scale; }
    const g = canvas.getContext("2d"), at = knShowPlace(e.view, e.source.w, e.source.h), draw = ()=>g.drawImage(e.picture, EDGE.x + at.x, EDGE.y + at.y, at.w, at.h);
    g.setTransform(scale, 0, 0, scale, 0, 0); g.imageSmoothingQuality = "high";
    g.fillStyle = "#1b2432"; g.fillRect(0, 0, EDGE.w, EDGE.h); g.globalAlpha = .3; draw(); g.globalAlpha = 1;
    g.save(); g.beginPath(); g.rect(EDGE.x, EDGE.y, 480, 272); g.clip(); g.fillStyle = "#000"; g.fillRect(EDGE.x, EDGE.y, 480, 272); draw(); g.restore();
    g.strokeStyle = "#fff"; g.lineWidth = 2; g.strokeRect(EDGE.x - 1, EDGE.y - 1, 482, 274);
    // The same picture in the large pixels of the keyboard.
    const [w, h] = e.source.length ? [60, 34] : [120, 68], small = $("sh-edit-small"), real = $("sh-edit-real").getContext("2d"), s = small.getContext("2d", {willReadFrequently:true});
    small.width = w; small.height = h; fit(s, e.picture, e.source, e.view, w, h);
    const colors = knShowColors(s.getImageData(0, 0, w, h).data), size = 240 / w;
    for (let i = 0; i < colors.length; i++) { real.fillStyle = color(colors[i]); real.fillRect(i % w * size, Math.floor(i / w) * size, size, size); }
  }
  function renderEdit() {
    const e = editing; if (!e) return;
    const {source, view, least} = e; Object.assign(view, knShowPlace(view, source.w, source.h).view);
    const centred = Math.abs(view.x - .5) < .002 && Math.abs(view.y - .5) < .002;
    $("sh-edit-fill").setAttribute("aria-pressed", String(Math.abs(view.zoom - 1) < .002)); $("sh-edit-whole").setAttribute("aria-pressed", String(Math.abs(view.zoom - least) < .002)); $("sh-edit-whole").hidden = least > .985;
    $("sh-edit-centre").disabled = centred;
    $("sh-edit-zoom").value = Math.round(Math.log(view.zoom / least) / Math.log(ZOOM / least) * 100); $("sh-edit-zoom").setAttribute("aria-valuetext", Math.round(view.zoom * 100) + "%");
    $("sh-edit-fit").textContent = knShowShape(view, source.w, source.h, e.kind);
    if (source.length) {
      view.length = Math.max(Math.min(1000, source.length), Math.min(e.want, source.length - view.from));
      const from = view.from / 1000, seconds = view.length / 1000, all = seconds * 1000 > source.length - 150;
      $("sh-edit-from").value = view.from; $("sh-edit-length").value = view.length;
      $("sh-edit-from-text").textContent = minutes(from); $("sh-edit-length-text").textContent = spoken(seconds);
      $("sh-edit-from").setAttribute("aria-valuetext", spoken(from)); $("sh-edit-length").setAttribute("aria-valuetext", spoken(seconds));
      const free = device ? Math.max(0, room(e.slot)) : Infinity, fits = free / TYPICAL, whole = device?.clip_max ? Math.max(1, Math.round(Math.min(1, seconds * TYPICAL / Math.max(free, 1)) * 100)) : 0;
      $("sh-edit-room").textContent = (all ? "整支都會放進去。" : `會播 ${minutes(from)} 到 ${minutes(from + seconds)} 這一段。`) + (source.length > MOST * STEP + 150 ? "一支最長 3 分鐘。" : "") +
        (fits < seconds ? `空間大約只夠 ${spoken(Math.max(1, Math.round(fits)))}，可以選短一點，或先刪掉其他影片。` : whole ? `大約會用掉剩餘空間的 ${whole}%。` : "");
      $("sh-edit-room").dataset.tight = String(fits < seconds);
    } else { $("sh-edit-room").textContent = ""; }
    $("sh-edit-play").textContent = e.playing ? "停止" : "▶ 播這一段"; paintEdit();
  }
  function zoomTo(zoom, px = 240, py = 136) { // The point under the pointer stays where it is.
    const e = editing; if (!e) return;
    const {source, view, least} = e, at = knShowPlace(view, source.w, source.h), k = Math.min(ZOOM, Math.max(least, zoom)) / view.zoom, w = at.w * k, h = at.h * k;
    Object.assign(view, {zoom:view.zoom * k, x:(240 - (px - (px - at.x) * k)) / w, y:(136 - (py - (py - at.y) * k)) / h}); renderEdit();
  }
  function moveBy(dx, dy) { const e = editing; if (!e) return; const at = knShowPlace(e.view, e.source.w, e.source.h); e.view.x -= dx / at.w; e.view.y -= dy / at.h; renderEdit(); }
  async function playEdit(on) {
    const e = editing, video = e?.source.video; if (!video || e.playing === on) return;
    if (!on) { e.playing = false; video.pause(); video.muted = true; renderEdit(); look(e.view.from); return; }
    e.playing = true; renderEdit();
    try { await e.source.at(e.view.from); video.muted = false; video.volume = .5; await video.play(); e.picture = video; } catch { if (editing === e) { e.playing = false; renderEdit(); } return; }
    const step = ()=>{ if (editing !== e || !e.playing) return; if (video.ended || video.currentTime * 1000 >= e.view.from + e.view.length) { void playEdit(false); return; } paintEdit(); requestAnimationFrame(step); };
    step();
  }
  function initEdit() {
    const stage = $("sh-edit-stage"), fingers = new Map(), at = event=>{ const box = stage.getBoundingClientRect(), k = EDGE.w / box.width; return {x:(event.clientX - box.left) * k - EDGE.x, y:(event.clientY - box.top) * k - EDGE.y}; };
    stage.addEventListener("pointerdown", event=>{ stage.setPointerCapture(event.pointerId); fingers.set(event.pointerId, at(event)); });
    stage.addEventListener("pointermove", event=>{
      const old = fingers.get(event.pointerId); if (!old) return;
      const now = at(event), other = [...fingers].find(([id])=>id !== event.pointerId)?.[1];
      fingers.set(event.pointerId, now);
      if (!other) { moveBy(now.x - old.x, now.y - old.y); return; }
      const far = p=>Math.max(20, Math.hypot(p.x - other.x, p.y - other.y)); // Two fingers.
      zoomTo(editing.view.zoom * far(now) / far(old), (now.x + other.x) / 2, (now.y + other.y) / 2); moveBy((now.x - old.x) / 2, (now.y - old.y) / 2);
    });
    for (const name of ["pointerup", "pointercancel"]) stage.addEventListener(name, event=>fingers.delete(event.pointerId));
    stage.addEventListener("wheel", event=>{ event.preventDefault(); const p = at(event); zoomTo(editing.view.zoom * Math.exp(-event.deltaY * (event.deltaMode ? .05 : .0015)), p.x, p.y); }, {passive:false});
    stage.addEventListener("keydown", event=>{
      const n = event.shiftKey ? 40 : 6, by = {ArrowLeft:[-n, 0], ArrowRight:[n, 0], ArrowUp:[0, -n], ArrowDown:[0, n]}[event.key], zoom = {"+":1.08, "=":1.08, "-":1 / 1.08}[event.key];
      if (by) moveBy(...by); else if (zoom) zoomTo(editing.view.zoom * zoom); else return;
      event.preventDefault();
    });
    $("sh-edit-zoom").oninput = event=>{ const {least} = editing; zoomTo(least * (ZOOM / least) ** (event.target.value / 100)); };
    $("sh-edit-fill").onclick = ()=>{ Object.assign(editing.view, {zoom:1, x:.5, y:.5}); renderEdit(); }; $("sh-edit-whole").onclick = ()=>{ Object.assign(editing.view, {zoom:editing.least, x:.5, y:.5}); renderEdit(); };
    $("sh-edit-centre").onclick = ()=>{ Object.assign(editing.view, {x:.5, y:.5}); renderEdit(); $("sh-edit-stage").focus({preventScroll:true}); };
    $("sh-edit-from").oninput = event=>{ void playEdit(false); editing.view.from = Number(event.target.value); renderEdit(); look(editing.view.from); };
    $("sh-edit-length").oninput = event=>{ void playEdit(false); editing.want = Number(event.target.value); renderEdit(); look(editing.view.from + editing.view.length - STEP); }; // Shows where it ends.
    $("sh-edit-length").onchange = ()=>look(editing?.view.from || 0);
    $("sh-edit-play").onclick = ()=>void playEdit(!editing.playing);
    $("sh-edit-go").onclick = ()=>$("sh-edit").close("go"); $("sh-edit-stop").onclick = ()=>$("sh-edit").close(""); $("sh-edit").addEventListener("close", closeEdit);
  }
  // Opens a file, asks for its place on the screen and turns it into a clip. null: the person changed their mind.
  async function prepare(file, view, slot, action, progress) {
    if (isAudio(file)) return convertMusic(file);
    const source = await open(file);
    try {
      const chosen = await adjust(source, file, view, slot, action);
      if (!chosen) return null;
      check(); progress(0);
      return {...await convert(file, source, chosen, progress), view:chosen};
    } finally { source.close(); }
  }
  // Files: look and listen first, then save. music: a sound that the person has added to the same file.
  function choose(slot, file, view = null, music = null) {
    waitingFile = null;
    return work("convert", async()=>{
      message("正在打開「" + file.name + "」…");
      const made = await prepare(file, view, slot, "轉換並預覽", part=>message(`正在轉換「${file.name}」… ${Math.round(part * 100)}%`));
      if (!made) { message(view ? "沒有調整，維持原樣。" : "沒有上傳。"); return; }
      const sound = music || made.sound;
      pending = {slot, raw:made.raw, file, view:made.view, sound, music, clip:assemble(made.raw, sound, room(slot))}; select(ID.MEDIA + slot);
      message(cutText(pending.clip) + "先看預覽，滿意再存進鍵盤。");
    });
  }
  // One button for every kind of file: it takes a free place, or asks which file to replace.
  function add(file) {
    if (!file || !device) return;
    speak();
    const free = pending ? pending.slot : device.clips.findIndex(clip=>!clip);
    if (free >= 0) return choose(free, file);
    waitingFile = file; render(); $("sh-full-0").focus();
  }
  function addSound(file) {
    if (!file || !pending) return;
    speak();
    return work("convert", async()=>{
      message("正在讀取「" + file.name + "」的聲音…");
      if (file.size > HUGE) throw new Error("這個檔案太大了，請小於 400MB。");
      const sound = await hear(file);
      if (!sound) throw new Error("這個檔案沒有聲音或打不開，請換成 MP3、M4A 或 WAV。");
      pending.sound = pending.music = sound;
      const clip = pending.clip = assemble(pending.raw, sound, room(pending.slot)), short = clip.samples.length < sound.pcm.length || !sound.whole;
      restart(); message("聲音加好了" + (!short ? "" : clip.frames > 1 ? "，會播到影片結束" : `，只放得下前 ${clip.seconds.toFixed(0)} 秒`) + "。先聽聽看，滿意再存進鍵盤。");
    });
  }
  function upload() {
    if (!pending) return;
    const {slot, clip, file, view, music} = pending;
    return work("upload", async()=>{
      await transfer(slot, clip, part=>{ const percent = Math.round(part * 100); $("sh-progress").value = percent; message(`正在存進鍵盤… ${percent}%，請不要拔線。聲音會斷續，存完就恢復。`); });
      if (view) sources.set(slot, {file, view, music}); else sources.delete(slot);
      pending = null; restart(); message((context.demo ? "展示模式 · 只留在這個網頁，沒有存進鍵盤。" : "已存進鍵盤。") + "可以到「設定」指定給按鍵，或讓節日播它。");
    });
  }
  function remove(slot) {
    const name = stored(slot)?.name;
    if (!name || !confirm(`要從鍵盤刪除「${name}」嗎？刪除後無法復原。`)) return;
    return work("delete", async()=>{ await erase(slot); if (chosen === ID.MEDIA + slot && chosenDay < 0) chosen = ID.FIREWORKS; restart(); message("已刪除「" + name + "」。"); });
  }
  // A clip for one holiday: choose a file, and everything else follows.
  function uploadDay(day, file, view = null) {
    if (!file || !canOwn() || busy) return;
    const slot = FILES + day, tell = (text, part = null)=>{ job = {...job, text, part}; renderJob(rows[day]); };
    job = {day, text:"正在打開檔案…", clip:null}; openDay = day; stopping = false;
    return work("convert", async()=>{
      if (room(slot) < 4096) throw new Error("鍵盤的空間不夠了，請先刪掉一些影片。");
      const made = await prepare(file, view, slot, "存進鍵盤", part=>tell(`正在轉換影片… ${Math.round(part * 100)}%`, part * .4));
      if (!made) { job = null; return; }
      check();
      const clip = job.clip = assemble(made.raw, made.sound, room(slot));
      busy = "upload"; select(ID.CHOICES + day, day, false);
      await transfer(slot, clip, part=>tell(`正在存進鍵盤… ${Math.round(part * 100)}%，請不要拔線。`, .4 + part * .6));
      sources.set(slot, {file, view:made.view});
      daysDraft.show[day] ||= usual(day); daysDraft.mine[day] = 1;
      const start = DAYS.next(daysDraft, day, hereNow());
      job = {day, text:(context.demo ? "展示模式 · 只留在這個網頁，沒有存進鍵盤。" : "已存進鍵盤，" + (start < 0 ? "選好日期後，當天就會播這支影片。" : "當天會播這支影片。")) + cutText(clip), part:null, good:true};
      await flush();
    }, (text, error)=>{ job = {day, text, part:null, error}; if (chosenDay === day) select(program(day), day, false); });
  }
  function removeDay(day) {
    const slot = FILES + day, name = stored(slot)?.name;
    if (!name || !confirm(`要從鍵盤刪除${dayName(day)}的影片「${name}」嗎？刪除後無法復原。`)) return;
    return work("delete", async()=>{
      await erase(slot); daysDraft.mine[day] = 0; job = {day, text:"影片刪掉了，當天會播預設節目。", part:null, good:true};
      select(program(day), day, false); await flush();
    }, (text, error)=>{ job = {day, text, part:null, error}; });
  }

  // ---- Words and settings ----
  // The screen font has no Chinese, so this computer turns words into small pictures.
  function raster(label) {
    if (!label.trim()) return {w:0, h:0, bits:new Uint8Array()};
    const canvas = document.createElement("canvas"), g = canvas.getContext("2d", {willReadFrequently:true});
    canvas.width = 260; canvas.height = 40;
    let size = 22;
    const font = ()=>{ g.font = `700 ${size}px "Noto Sans TC","Microsoft JhengHei","PingFang TC","Noto Sans CJK TC",sans-serif`; };
    font();
    while (g.measureText(label).width > 218 && size > 9) { size--; font(); }
    g.fillStyle = "#fff"; g.textBaseline = "middle"; g.fillText(label, 6, 20);
    const image = g.getImageData(0, 0, 260, 40).data, on = (x, y)=>image[(y * 260 + x) * 4 + 3] > 110;
    let left = 260, right = -1, top = 40, bottom = -1;
    for (let y = 0; y < 40; y++) for (let x = 0; x < 260; x++) if (on(x, y)) { left = Math.min(left, x); right = Math.max(right, x); top = Math.min(top, y); bottom = Math.max(bottom, y); }
    if (right < 0) return {w:0, h:0, bits:new Uint8Array()};
    const w = Math.min(220, right - left + 1), h = Math.min(24, bottom - top + 1), row = w + 7 >> 3, bits = new Uint8Array(row * h);
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) if (on(left + x, top + y)) bits[y * row + (x >> 3)] |= 128 >> x % 8;
    return {w, h, bits};
  }
  const glyphs = new Map(), wordOf = (label, i)=>{
    if (label === defaults[i]) return KnShow.words[i];
    if (!glyphs.has(label)) glyphs.set(label, raster(label));
    return glyphs.get(label);
  };
  function wordsIssue() {
    const long = wordsDraft?.findIndex(w=>new TextEncoder().encode(w).length > 48) ?? -1; // The keyboard stores 48 bytes.
    return long >= 0 ? `「${wordNames[long]}」太長了，最多 16 個中文字。` : wordsDraft && !wordsDraft.slice(1, 7).some(w=>w.trim()) ? "「幫我決定」至少要留一個選項。" : "";
  }
  async function sendWords() {
    for (let i = 0; i < 8; i++) {
      const label = wordsDraft[i];
      if (label === wordsSaved[i]) continue;
      const custom = label !== defaults[i], word = wordOf(label, i);
      if (context.demo) demo.words[i] = custom ? label : null;
      else await request("/api/show/text", custom ? {index:i, w:word.w, h:word.h, bits:base64(word.bits), label} : {index:i});
      wordsSaved[i] = label;
    }
  }
  async function sendConfig() {
    const sent = structuredClone(draft), profile = owner;
    if (context.demo) demo.configs[profile] = structuredClone(sent); else await request("/api/show/config", {profile, ...sent});
    if (owner === profile) saved = sent;
  }
  function daysIssue() {
    if (!daysDraft) return "";
    const long = greetDraft.findIndex((w, i)=>daysDraft.month[i] && new TextEncoder().encode(w).length > 48);
    return DAYS.issue(daysDraft) || (long >= 0 ? `「${greetDraft[long]}」太長了，最多 16 個中文字。` : "");
  }
  async function sendDays() {
    const sent = structuredClone(daysDraft), words = [...greetDraft];
    for (let i = 0; i < DAYS.OWN; i++) {
      if (words[i] === greetSaved[i]) continue;
      const custom = words[i] !== defaults[0], word = wordOf(words[i], 0), index = 8 + i;
      if (context.demo) demo.greetings[i] = custom ? words[i] : null;
      else await request("/api/show/text", custom ? {index, w:word.w, h:word.h, bits:base64(word.bits), label:words[i]} : {index});
      greetSaved[i] = words[i];
    }
    if (context.demo) demo.days = structuredClone(sent); else await request("/api/show/days", sent);
    daysSaved = sent; if (device) device.days = structuredClone(sent);
  }

  // ---- Sound of the preview ----
  // Browsers allow sound only after a click, so choosing a program turns it on, unless it was switched off.
  let speaker = null, wanted = null;
  const heard = ()=>!!wanted && !!speaker && modern();
  function speak(on = wanted ?? true) {
    wanted = on;
    if (on && !speaker) try {
      const ctx = new AudioContext({sampleRate:KnSound.RATE});
      speaker = {ctx, mixer:KnSound.mixer(), track:KnSound.track(), at:0};
    } catch { wanted = false; }
    if (on) void speaker?.ctx.resume();
    $("sh-mute").textContent = "聲音：" + (wanted ? "開" : "關"); $("sh-mute").setAttribute("aria-pressed", String(!!wanted));
  }
  function pump() {
    if (!speaker || speaker.ctx.state !== "running") return;
    const {ctx, mixer, track} = speaker, level = heard() ? LOUD : 0;
    if (speaker.at < ctx.currentTime) speaker.at = ctx.currentTime + .02;
    while (speaker.at < ctx.currentTime + .12) {
      const mix = new Int32Array(960), buffer = ctx.createBuffer(1, mix.length, KnSound.RATE), out = buffer.getChannelData(0), source = ctx.createBufferSource();
      mixer.render(mix, level); track.render(mix, level);
      for (let i = 0; i < out.length; i++) out[i] = Math.max(-1, Math.min(1, mix[i] / 32768));
      source.buffer = buffer; source.connect(ctx.destination); source.start(speaker.at); speaker.at += mix.length / KnSound.RATE;
    }
  }
  function hush() { speaker?.mixer.start(0); speaker?.track.start(null, false); }
  const playTrack = (slot, repeat)=>speaker?.track.start(clips()[slot]?.samples || null, repeat);

  // ---- Preview ----
  let show = null, running = 0, clock = 0, last = 0, nextAt = 0, edges = 0, looping = false, paused = false;
  const when = [0, 0, 0, 0];
  const paint = {
    cls:(g, n)=>{ g.fillStyle = color(n[0]); g.fillRect(0, 0, 480, 272); },
    fill:(g, n)=>{ g.fillStyle = color(n[4]); g.fillRect(n[0], n[1], n[2], n[3]); },
    cirs:(g, n)=>{ g.fillStyle = color(n[3]); g.beginPath(); g.arc(n[0] + .5, n[1] + .5, n[2] + .5, 0, Math.PI * 2); g.fill(); },
  };
  const color = value=>knScreenColor(Number(value));
  let sent = 0;
  function command(g, line) {
    sent += line.length + 3;
    const space = line.indexOf(" "), name = line.slice(0, space), rest = line.slice(space + 1);
    if (paint[name]) { paint[name](g, rest.split(",").map(Number)); return; }
    const n = rest.split(",", 10).map(Number), value = rest.slice(rest.indexOf('"') + 1, -1), [x, y, w, h] = n;
    g.fillStyle = color(n[6]); g.fillRect(x, y, w, h);
    g.fillStyle = color(n[5]); g.font = "20px Consolas,Menlo,monospace"; g.textBaseline = "middle"; g.textAlign = ["left", "center", "right"][n[7]];
    g.fillText(value, n[7] === 1 ? x + w / 2 : n[7] === 2 ? x + w : x, y + h / 2 + 1);
  }
  const clips = ()=>local.map((clip, i)=>pending?.slot === i ? pending.clip : job?.clip && FILES + job.day === i ? job.clip : clip);
  const known = id=>id < ID.MEDIA || !!clips()[id - ID.MEDIA];
  const speed = ()=>device?.baud || 115200;
  function restart() {
    show = null; edges = 0; paused = false; $("sh-pause").textContent = "暫停";
    if (active()) draw(performance.now());
    if (!looping) { looping = true; requestAnimationFrame(loop); }
  }
  function draw(now) {
    const g = $("sh-lcd").getContext("2d");
    clock += Math.min(250, Math.max(0, now - last)); last = now; // A hidden tab pauses the program.
    // New Year's Eve counts the last five seconds before its own clip, like the keyboard.
    const counts = chosenDay === DAYS.COUNTDOWN && chosen >= ID.CHOICES, id = counts && clock < COUNTED ? ID.COUNTDOWN : chosen;
    if (!show || counts && running !== id && clock >= COUNTED) {
      if (!show) clock = 0;
      const now0 = Math.floor(clock), first = counts && !show ? ID.COUNTDOWN : id;
      nextAt = now; running = first;
      g.fillStyle = "#000"; g.fillRect(0, 0, 480, 272);
      const words = wordsDraft ? wordsDraft.map(wordOf) : [...KnShow.words], day = chosenDay, clip = clips()[first - ID.MEDIA];
      const music = day >= 0 ? DAYS.music(daysDraft, day, !!clip?.audio) : {tune:0, clip:-1, effects:true, track:true};
      if (day >= 0) words[0] = DAYS.greeting(day) || wordOf(greetDraft[day], 0);
      hush();
      if (music.clip >= 0) playTrack(music.clip, true);
      show = KnShow.start({send:line=>command(g, line), words, media:clips(), local:hereNow(), theme:day >= 0 ? DAYS.theme(day) : null, scene:day >= 0 ? DAYS.scene(day, first) : 0, tune:music.tune,
        sound:music.effects ? (id, shift)=>speaker?.mixer.start(id, shift) : null, track:music.track ? playTrack : null}, first, now0, crypto.getRandomValues(new Uint32Array(1))[0]);
      if (!known(first)) show.unknown = true;
    }
    if (show.unknown) {
      const filled = !!stored(chosen - ID.MEDIA);
      g.fillStyle = "#0b1626"; g.fillRect(0, 0, 480, 272); g.fillStyle = "#c8d6ec"; g.textAlign = "center"; g.textBaseline = "middle"; g.font = "18px sans-serif";
      g.fillText(filled ? "影片存在鍵盤裡，這裡沒有備份" : "還沒有檔案", 240, 122); g.fillText(filled ? "按「在鍵盤播放」就會出現在螢幕上" : "", 240, 152);
      nextAt = now + 1000; return;
    }
    show.local = hereNow(); sent = 0;
    show.frame(Math.floor(clock), knShowBudget(speed()), edges, when);
    edges = 0;
    // A slow link needs longer for every frame, and the preview shows that honestly.
    nextAt = Math.max(now, nextAt) + Math.max(33, (sent + 14) * 10000 / speed());
  }
  function loop(now) {
    if (!active()) { looping = false; hush(); return; }
    if (!paused) pump();
    if (!paused && (now >= nextAt || !show)) draw(now);
    requestAnimationFrame(loop);
  }
  function press(i) {
    if (!show || show.unknown || paused) return;
    when[i] = Math.floor(clock + Math.min(250, Math.max(0, performance.now() - last))); edges |= 1 << i;
    const button = document.querySelector(`[data-sh-key="${i}"]`);
    button.classList.add("down"); setTimeout(()=>button.classList.remove("down"), 130);
  }
  function select(id, day = -1, scroll = true) {
    chosen = id; chosenDay = day; restart(); render();
    const box = $("sh-lcd").getBoundingClientRect();
    if (scroll && active() && (box.bottom < 60 || box.top > innerHeight - 60)) $("sh-title").scrollIntoView({block:"start"});
  }

  // ---- Holidays ----
  const rows = [];
  const make = (tag, props = {}, ...children)=>{ const e = Object.assign(document.createElement(tag), props); e.append(...children); return e; };
  const button = (text, use, className = "quiet")=>{ const b = make("button", {type:"button", className, textContent:text}); b.onclick = use; return b; };
  let picking = -1; // The holiday for which a file is being chosen.
  function show1(day) { openDay = day; if (job && !busy && job.day !== day) job = null; select(program(day), day, false); }
  function use(day, mine) { // Default or own clip. Choosing also switches the day on.
    daysDraft.show[day] ||= usual(day);
    if (daysDraft.mine) daysDraft.mine[day] = +mine;
    if (!busy) job = null;
    fillDays(); show1(day); edited(0);
  }
  function dayRow(day) {
    const own = day < DAYS.OWN, body = "sh-day-body-" + day, row = {day, adding:false, last:0};
    row.name = make("strong"); row.about = make("small");
    row.open = button("", ()=>{ if (openDay === day) { openDay = -1; render(); } else show1(day); }, "sh-day-open"); row.open.append(row.name, row.about); row.open.setAttribute("aria-controls", body);
    row.on = make("input", {type:"checkbox", className:"sh-switch", id:"sh-day-on-" + day}); row.on.setAttribute("role", "switch");
    row.on.onchange = ()=>{ if (row.on.checked) daysDraft.show[day] = usual(day); else { row.last = daysDraft.show[day]; daysDraft.show[day] = 0; } if (chosenDay === day) select(program(day), day, false); edited(0); };
    const pick = ()=>{ picking = day; $("sh-day-file").click(); };
    row.usual = button("預設", ()=>use(day, false), ""); row.mine = button("我的影片", ()=>use(day, true), ""); row.pick = button("＋ 上傳影片", pick, "");
    row.source = make("div", {className:"sh-source"}, row.usual, row.mine, row.pick); row.source.setAttribute("role", "group");
    // Details, shown for one day at a time.
    row.note = make("p", {className:"sh-day-note"});
    row.file = make("p", {className:"sh-day-file"}); row.hint = make("p", {className:"sh-day-note", textContent:"想調整畫面位置，請按「更換影片」再選一次原本的檔案。"}); row.fit = button("調整畫面", ()=>{ const s = sources.get(FILES + day); void uploadDay(day, s.file, s.view); }); row.drop = button("刪除影片", ()=>void removeDay(day)); row.again = button("更換影片", pick);
    row.clip = make("div", {className:"sh-day-clip"}, row.file, row.hint, make("div", {className:"sh-row"}, row.fit, row.again, row.drop));
    row.said = make("p", {}); row.said.setAttribute("role", "status"); row.bar = make("progress", {max:1, value:0, ariaLabel:"上傳進度"}); row.stop = button("取消", ()=>{ stopping = true; row.stop.disabled = true; });
    row.job = make("div", {className:"sh-day-job"}, row.said, row.stop, row.bar);
    row.program = make("select", {id:"sh-day-show-" + day}); row.sound = make("select", {id:"sh-day-sound-" + day});
    row.program.onchange = ()=>{ daysDraft.show[day] = Number(row.program.value); if (daysDraft.mine) daysDraft.mine[day] = 0; show1(day); edited(0); };
    row.sound.onchange = ()=>{ daysDraft.sound[day] = Number(row.sound.value); show1(day); edited(0); };
    row.programLabel = make("label", {}, "節目", row.program); const grid = make("div", {className:"sh-grid"}, row.programLabel, make("label", {}, "聲音", row.sound));
    row.look = button("看預覽", ()=>$("sh-title").scrollIntoView({block:"start", behavior:"smooth"})); row.look.classList.add("sh-look");
    const more = make("div", {className:"sh-row"}, row.look);
    row.body = make("div", {id:body, className:"sh-day-body"}, row.job, row.clip, grid, row.note, more);
    if (own) {
      row.month = make("select", {id:"sh-day-month-" + day}, new Option("月", 0), ...Array.from({length:12}, (_, i)=>new Option(i + 1 + " 月", i + 1)));
      row.date = make("select", {id:"sh-day-date-" + day}, new Option("日", 0), ...Array.from({length:31}, (_, i)=>new Option(i + 1 + " 日", i + 1)));
      row.word = make("input", {type:"text", id:"sh-day-word-" + day, maxLength:24, autocomplete:"off", placeholder:"例如：媽媽生日快樂"});
      const dated = ()=>{ const month = Number(row.month.value), date = Number(row.date.value), both = month && date; daysDraft.month[day] = both ? month : 0; daysDraft.date[day] = both ? date : 0; row.adding = true; edited(0); }; // Half a date is not a mistake yet.
      row.month.onchange = row.date.onchange = dated;
      row.word.oninput = e=>{ greetDraft[day] = row.word.value; if (!e.isComposing) { if (chosenDay === day) restart(); edited(1500); } }; row.word.addEventListener("compositionend", ()=>{ restart(); edited(1500); }); row.word.onchange = ()=>edited(0);
      more.append(button("移除這一天", ()=>{ row.adding = false; daysDraft.month[day] = daysDraft.date[day] = 0; openDay = -1; fillDays(); edited(0); }));
      grid.prepend(make("label", {}, "月份", row.month), make("label", {}, "日期", row.date), make("label", {className:"sh-day-word"}, "祝賀詞", row.word));
    }
    row.item = make("li", {}, make("div", {className:"sh-day-head"}, ...(own ? [] : [row.on]), row.open, row.source), row.body);
    row.item.dataset.shDay = day;
    return row;
  }
  // The nearest holiday first. Own days stay on top.
  function sortDays() {
    if (!daysSaved) return;
    const now = hereNow(), at = row=>row.day < DAYS.OWN ? row.day - 100 : (n=>n < 0 ? 1e9 : n)(DAYS.next(daysSaved, row.day, now)) * 100 + row.day;
    const list = $("sh-day-list"), order = [...rows].sort((a, b)=>at(a) - at(b)).map(row=>row.item);
    if (order.some((item, i)=>list.children[i] !== item)) list.replaceChildren(...order);
  }
  function fillDays() {
    if (!daysDraft) return;
    const put = (field, value)=>{ if (field !== document.activeElement || field.tagName === "SELECT") field.value = value; };
    for (const row of rows) {
      const {day} = row;
      row.on.checked = !!daysDraft.show[day]; row.program.value = usual(day); row.sound.value = daysDraft.sound[day];
      if (day < DAYS.OWN) { if (!row.adding || daysDraft.month[day] && daysDraft.date[day]) { row.month.value = daysDraft.month[day]; row.date.value = daysDraft.date[day]; } if (row.word.value !== greetDraft[day]) row.word.value = greetDraft[day]; }
    }
    put($("sh-hourly"), daysDraft.hourly); put($("sh-from"), daysDraft.from); put($("sh-to"), daysDraft.to); put($("sh-day-seconds"), daysDraft.seconds); put($("sh-volume"), daysDraft.volume);
  }
  function renderJob(row) {
    const mine = job?.day === row.day ? job : null, on = mine?.part !== null && mine?.part !== undefined;
    row.job.hidden = !mine?.text; if (!mine) return;
    row.said.textContent = mine.text; row.job.dataset.kind = mine.error ? "error" : mine.good ? "good" : ""; row.bar.hidden = row.stop.hidden = !on;
    if (on) { row.bar.value = mine.part; row.stop.disabled = stopping; }
  }
  function renderDays(ready, idle) {
    if (!daysDraft) return;
    const now = hereNow(), today = Math.floor(now / 86400), able = canOwn();
    let shown = 0;
    for (const item of $("sh-day-list").children) {
      const row = rows[Number(item.dataset.shDay)], {day} = row, own = day < DAYS.OWN, start = DAYS.next(daysDraft, day, now), off = !daysDraft.show[day], here = start >= 0 && start <= today, open = openDay === day, clip = stored(FILES + day), mine = ownChosen(day), name = dayName(day);
      const near = !own && shown++ < 5;
      item.hidden = !(own ? row.adding || !!daysDraft.month[day] || !!daysDraft.date[day] : allDays || near || open || !!clip);
      if (item.hidden) continue;
      item.dataset.off = String(off); item.dataset.today = String(here && !off); item.dataset.open = String(open); row.body.hidden = !open; row.open.setAttribute("aria-expanded", String(open));
      row.name.textContent = name; row.about.textContent = (start < 0 ? "還沒選日期" : here ? "今天" : dateText(start)) + " · " + (off ? "已關閉" : dayTitle(day, mine ? ID.CHOICES + day : usual(day)));
      row.on.setAttribute("aria-label", "播放" + name); row.on.disabled = !ready;
      row.source.setAttribute("aria-label", name + "播什麼"); row.source.hidden = !able;
      row.usual.setAttribute("aria-pressed", String(!off && !mine)); row.mine.setAttribute("aria-pressed", String(!off && mine)); row.mine.hidden = !clip; row.pick.hidden = !!clip;
      row.usual.disabled = row.mine.disabled = !ready || busy === "upload" && job?.day === day; row.pick.disabled = row.again.disabled = row.drop.disabled = row.fit.disabled = !idle || !device.storage;
      row.pick.setAttribute("aria-label", `上傳${name}的影片`);
      renderJob(row);
      if (!open) continue;
      const source = sources.get(FILES + day);
      row.clip.hidden = !clip || !mine; if (clip) row.file.textContent = `${clip.name} · ${size(clip.frames, clip.ms, clip.bytes, clip.audio)}`;
      row.fit.hidden = !source; row.hint.hidden = !!source;
      row.programLabel.hidden = mine || day === DAYS.COUNTDOWN; row.sound.options[0].textContent = !mine ? "搭配節目" : clip.audio ? "影片的聲音" : "節日音樂";
      const other = off || start < 0 || day === DAYS.COUNTDOWN ? DAYS.COUNT : DAYS.today(daysDraft, start * 86400);
      row.note.textContent = off ? "這個節日關閉了，當天不會播。" : day === DAYS.COUNTDOWN ? `跨年前 5 秒開始倒數，午夜一到就${mine ? "播你的影片" : "放煙火"}。` : other < DAYS.COUNT && other !== day ? `和${dayName(other)}同一天，當天會播${dayName(other)}。` : "";
      row.note.hidden = !row.note.textContent;
    }
    const builtIn = DAYS.COUNT - DAYS.OWN, used = [...device?.clips || [], ...device?.day_clips || []].reduce((n, clip)=>n + knShowBlocks(clip, device.block || 65536), 0), whole = used + (device?.room || 0) / (device?.block || 65536);
    $("sh-day-all").textContent = allDays ? "只看最近的節日" : `看全部 ${builtIn} 個節日`;
    $("sh-day-add").hidden = rows.slice(0, DAYS.OWN).every(row=>!row.item.hidden);
    $("sh-room").textContent = !able ? "更新鍵盤韌體後，每個節日都能放自己的影片。" : `影片、GIF、圖片都可以，檔案大小和比例不限，上傳前可以調整畫面。每支最長 3 分鐘，會轉成像素風。${roomText(used, whole)}`;
    $("sh-volume-text").textContent = daysDraft.volume ? daysDraft.volume + "%" : "靜音";
  }

  // ---- When does it play? ----
  const list = names=>names.slice(0, 3).join("、") + (names.length > 3 ? `等 ${names.length} 個節日` : "");
  const hoursText = ()=>`${daysDraft.from} 點到 ${daysDraft.to} 點，` + (daysDraft.hourly ? "每個整點播一次" : "開機後播一次");
  function nextDay() {
    const now = hereNow(), today = DAYS.today(daysDraft, now);
    if (today < DAYS.COUNT) return {day:today, today:true};
    let best = null;
    for (let day = 0; day < DAYS.COUNT; day++) { const start = daysDraft.show[day] ? DAYS.next(daysDraft, day, now) : -1; if (start >= 0 && (!best || start < best.start)) best = {day, start}; }
    return best;
  }
  function nextText() {
    const best = nextDay();
    return best?.today ? `今天是${dayName(best.day)}，${hoursText()}。` : best ? `下一個節日：${dateText(best.start)}${dayName(best.day)}，${best.day === DAYS.COUNTDOWN ? "午夜前開始倒數" : hoursText()}。` : "所有節日都關閉了，不會自己播。";
  }
  function whenText(id, day) {
    if (day >= 0) return "";
    const ways = [];
    if (daysSaved) { const days = daysSaved.show.map((show, i)=>show === id && !ownChosen(i) && (i >= DAYS.OWN || daysSaved.month[i]) ? dayName(i) : "").filter(Boolean); if (days.length) ways.push(list(days)); }
    if (saved) {
      saved.keys.forEach((key, i)=>{ if (key === id) ways.push(`按第 ${i + 1} 顆鍵`); });
      if (saved.button === id) ways.push("短按 SW2");
      if (saved.idle === id) ways.push(`沒人用 ${saved.minutes} 分鐘`);
    }
    return ways.length ? "會自己播的時機：" + ways.join("、") + "。" : "";
  }
  function renderSettings() { // One line under every heading says what is set, so most visits need no opening.
    const now = keyboardNow(), d = new Date(now * 1000), two = n=>String(n).padStart(2, "0");
    if (daysDraft) $("sh-sum-days").textContent = `${hoursText()} · 音量 ${daysDraft.volume ? daysDraft.volume + "%" : "關"}`;
    $("sh-sum-time").textContent = (wifi.name() ? `用 Wi‑Fi「${wifi.name()}」` : "只有開著這個網頁時") + (now ? ` · 鍵盤時間 ${dateText(Math.floor(now / 86400))}${two(d.getUTCHours())}:${two(d.getUTCMinutes())}` : " · 鍵盤還沒對時");
    if (draft) {
      const keys = draft.keys.map((id, i)=>id ? `第 ${i + 1} 顆：${title(id)}` : "").filter(Boolean);
      $("sh-sum-keys").textContent = [keys.length ? keys.join("、") : "按鍵沒有指定節目", "SW2：" + title(draft.button), "閒置：" + title(draft.idle)].join(" · ");
    }
    if (wordsDraft) $("sh-sum-words").textContent = `祝賀詞「${wordsDraft[0] || "空的"}」`;
  }

  // ---- Page ----
  const VIEWS = ["days", "list", "set"];
  let view = "days";
  function showView(name, focus = false) {
    view = name;
    for (const id of VIEWS) { const tab = $("sh-tab-" + id), on = id === view; tab.setAttribute("aria-selected", String(on)); tab.tabIndex = on ? 0 : -1; $("sh-view-" + id).hidden = !on; if (on && focus) tab.focus(); }
  }
  function option(value, text) { return new Option(text, value); }
  let choicesShown = "";
  function fillChoices() {
    const files = [0, 1, 2, 3].filter(stored).map(i=>[i, stored(i).name]), names = JSON.stringify(files);
    if (names === choicesShown) return; // Rebuilding would close an open list.
    choicesShown = names;
    const group = (name, items)=>{ const g = make("optgroup", {label:name}); g.append(...items); return g; };
    const refill = (select, value, items)=>{ select.replaceChildren(...items.filter(item=>item.tagName !== "OPTGROUP" || item.children.length)); select.value = value; };
    for (const row of rows) refill(row.sound, row.sound.value || "0", [option(0, "搭配節目"), option(DAYS.SOUND_OFF, "不出聲"), group("音樂", tunes.map((name, i)=>option(DAYS.SOUND_TUNE + i, name))), group("我的檔案的聲音", files.map(([i, name])=>option(DAYS.SOUND_CLIP + i, name)))]);
    for (const select of [...document.querySelectorAll("[data-sh-program]"), ...rows.map(row=>row.program)]) {
      const day = select.id.startsWith("sh-day-show-"), idle = day || select.id === "sh-idle", own = day ? DAYS.defaults().show[Number(select.id.slice(12))] : -1;
      refill(select, select.value || (day ? own : "0"), [...(day ? [option(own, "節日主題畫面")] : [option(0, "不播放")]), ...KN_SHOW_GROUPS.map(([name, list])=>group(name, list.filter(([id])=>id !== own && (!idle || !knShowTakesKeys(id))).map(([id, label])=>option(id, label)))), group("我的檔案", files.map(([i, name])=>option(ID.MEDIA + i, name)))]);
    }
  }
  // A setting may still name a file that was deleted. It stays visible, so nothing changes by itself.
  function put(select, value) {
    if (![...select.options].some(o=>o.value === String(value))) select.add(option(value, "已刪除的檔案"));
    select.value = value;
  }
  function fillForm() {
    fillChoices();
    if (daysDraft) for (const row of rows) { put(row.program, usual(row.day)); put(row.sound, daysDraft.sound[row.day]); }
    fillDays(); sortDays();
    if (draft) {
      draft.keys.forEach((id, i)=>put($("sh-key-" + i), id)); put($("sh-idle"), draft.idle); put($("sh-button"), draft.button);
      if (!configDirty()) { $("sh-minutes").value = draft.minutes; $("sh-seconds").value = draft.seconds; }
    }
    if (wordsDraft) wordsDraft.forEach((word, i)=>{ if ($("sh-word-" + i).value !== word) $("sh-word-" + i).value = word; });
  }
  const error = (id, text)=>{ $(id).textContent = text; $(id).hidden = !text; };
  function render() {
    const ready = supported() && !!device, idle = ready && !busy && !context.writing, now = playing(), media = chosen >= ID.MEDIA, latest = modern() && !!daysDraft, trial = chosenDay >= 0;
    for (const b of document.querySelectorAll("[data-sh-id]")) b.setAttribute("aria-pressed", String(!trial && Number(b.dataset.shId) === chosen));
    // Preview.
    const about = KN_SHOW_GROUPS.flatMap(g=>g[1]).find(p=>p[0] === chosen), seen = context.demo || !!(context.latest?.firmware?.cn4_page0 ?? device?.online);
    $("sh-title").textContent = trial ? dayName(chosenDay) : title(chosen);
    $("sh-about").textContent = trial ? `${dayTitle(chosenDay, chosen)}${daysDraft?.show[chosenDay] ? "，當天就是這樣播。" : "。這個節日關閉了。"}` : [about ? about[2] + "。" : "", knShowTakesKeys(chosen) ? "在鍵盤上玩時，四顆鍵先借給節目用；按住第 1 和第 4 顆鍵，或按 SW2 小按鈕結束。" : "", ready ? whenText(chosen, chosenDay) : ""].join("");
    $("sh-online").textContent = context.demo ? "展示模式" : now ? "鍵盤正在播放" : seen ? "螢幕已連線" : "沒有偵測到螢幕"; $("sh-online").dataset.live = String(seen);
    $("sh-keys").hidden = !knShowUsesKeys(chosen);
    const same = !!now && (now === chosen || trial && now === ID.COUNTDOWN && chosenDay === DAYS.COUNTDOWN);
    $("sh-play").hidden = same; $("sh-play").disabled = !idle || !seen || device.programs === false || media && !stored(chosen - ID.MEDIA) || trial && !daysDraft?.show[chosenDay];
    $("sh-stop").hidden = !now; $("sh-stop").disabled = !idle; $("sh-mute").hidden = ready && !latest;
    // Views.
    $("sh-old").hidden = !ready || latest; $("sh-tab-days").hidden = ready && !latest; if (ready && !latest && view === "days") showView("list");
    error("sh-days-error", daysDraft && openDay >= 0 ? daysIssue() : ""); if (daysDraft) $("sh-next").textContent = nextText();
    $("sh-clock-tip").hidden = !ready || !canWifi() || !wifi.known() || !!wifi.name();
    renderDays(ready && latest, idle);
    // Files.
    for (let i = 0; i < FILES; i++) {
      const clip = stored(i);
      $("sh-slot-" + i).hidden = !clip; $("sh-clip-" + i).textContent = clip?.name || ""; $("sh-size-" + i).textContent = clip ? size(clip.frames, clip.ms, clip.bytes, clip.audio) : "";
      $("sh-show-" + i).setAttribute("aria-pressed", String(!trial && !pending && chosen === ID.MEDIA + i)); $("sh-delete-" + i).setAttribute("aria-label", `刪除「${clip?.name || ""}」`);
      $("sh-full-" + i).textContent = clip?.name || "空的"; $("sh-full-" + i).disabled = !idle; $("sh-delete-" + i).disabled = !idle || pending?.slot === i;
      $("sh-adjust-" + i).hidden = !sources.has(i); $("sh-adjust-" + i).disabled = !idle || !!pending; $("sh-adjust-" + i).setAttribute("aria-label", `調整「${clip?.name || ""}」的畫面`);
    }
    $("sh-slots").hidden = ![0, 1, 2, 3].some(stored); $("sh-storage").hidden = !device || device.storage;
    $("sh-add").hidden = !!pending || !!waitingFile; $("sh-add-file").disabled = !idle || !device.storage; $("sh-add").dataset.disabled = String(!idle || !device?.storage);
    $("sh-full").hidden = !waitingFile; $("sh-full-name").textContent = waitingFile?.name || "";
    $("sh-pending").hidden = !pending; $("sh-upload").disabled = $("sh-discard").disabled = $("sh-silent").disabled = $("sh-fit").disabled = $("sh-sound-file").disabled = !idle; $("sh-progress").hidden = busy !== "upload" || !pending;
    $("sh-sound").hidden = !latest; $("sh-sound").dataset.disabled = String(!idle);
    if (pending) {
      const {clip, slot} = pending, old = stored(slot);
      $("sh-pending-name").textContent = clip.name; $("sh-pending-text").textContent = size(clip.frames, clip.ms, clip.data.length, clip.audio?.length) + (old ? `。會換掉「${old.name}」` : "") + "。存的時候聲音會斷續。";
      $("sh-sound").firstChild.textContent = clip.audio ? "換音樂" : "加上音樂"; $("sh-silent").hidden = !clip.audio; $("sh-fit").hidden = !pending.view;
    }
    // Settings.
    renderSettings(); wifi.render(ready, canWifi(), context.demo);
    for (const id of ["sh-set-days", "sh-set-time", "sh-words-help"]) $(id).hidden = ready && !latest;
    $("sh-days").disabled = !ready || !latest; $("sh-auto").disabled = !ready || !draft || context.writing; $("sh-words").disabled = !ready || !wordsDraft;
    $("sh-auto-title").textContent = "按鍵與閒置（" + ["日常", "會議", "影音"][context.bank] + "情境）";
    const issues = [daysIssue(), draft ? knShowConfigIssue(draft) : "", wordsIssue()];
    error("sh-hours-error", issues[0]); error("sh-auto-error", issues[1]); error("sh-word-error", issues[2]);
    const wrong = [daysDirty(), configDirty(), wordsDirty()].some((changed, i)=>changed && issues[i]);
    $("sh-saved").textContent = !ready ? "" : saveError || (wrong ? "有一項還沒填好" : dirty() ? "儲存中…" : context.demo ? "展示模式 · 不會存進鍵盤" : savedOnce ? "已儲存" : "修改會自動儲存"); $("sh-saved").dataset.kind = saveError || wrong ? "error" : dirty() || context.demo ? "" : savedOnce ? "good" : "";
    $("sh-link").textContent = context.demo ? "展示模式 · 修改只留在這個網頁。" : !device?.baud ? "接上螢幕後，會自動找出最快的穩定速度。" :
      `螢幕 ${device.model || "型號未回報"} · 傳輸速度 ${device.baud}` + (device.fps && now ? ` · 每秒 ${device.fps} 張` : "") + (device.baud < 115200 ? "。這個速度偏慢，動畫會一格一格出現。" : "");
  }
  const size = (frames, ms, bytes, audio = 0)=>(frames > 1 ? (frames * ms / 1000).toFixed(1) + " 秒" + (audio ? "，有聲音" : "，沒有聲音") : audio ? `圖片加 ${Math.round(audio / KnSound.BLOCK * KnSound.PER_BLOCK / KnSound.TRACK_RATE)} 秒聲音` : "圖片") + " · " + Math.max(1, Math.round((bytes + audio) / 1024)) + " KB";
  function forget() { wifi.forget(); clearTimeout(saveTimer); saveTimer = 0; saveError = ""; savedOnce = false; daysSaved = daysDraft = greetSaved = greetDraft = clockBase = job = null; openDay = -1; if (chosenDay >= 0) { chosenDay = -1; chosen = ID.FIREWORKS; show = null; } device = saved = draft = owner = wordsSaved = wordsDraft = null; failed = false; }
  function update(next) {
    context = next;
    const tab = $("tab-show"), visible = supported();
    tab.hidden = !visible;
    if (!visible && context.online) {
      if (dirty()) hooks.toast("這把鍵盤不支援節目庫，尚未儲存的修改沒有套用。", true);
      forget(); pending = waitingFile = null;
      if (tab.getAttribute("aria-selected") === "true") hooks.leave();
    }
    if (!context.online) {
      failed = false;
      if (busy) { device = clockBase = null; wifi.forget(); }
      else { if (dirty()) hooks.toast("鍵盤中斷了，最後的修改還沒存到。", true); forget(); }
    }
    if (visible && owner !== null && owner !== context.bank) {
      if (configDirty()) hooks.toast("情境已改變，尚未儲存的自動播放設定沒有套用。", true);
      saved = draft = owner = null; failed = false;
    }
    if (visible && !loading && !busy && !saving && !saveTimer) {
      if (saveError && unsaved()) { if (performance.now() > retryAt) void flush(); }
      else if (!device || !draft && !failed) { if (!failed) void load(); }
      else if (active() && !context.demo && performance.now() - loadedAt > 4000) void load(true);
    }
    if (visible && active() && !looping) restart();
    render();
  }
  function init(callbacks) {
    hooks = callbacks; wifi.init(); initEdit();
    $("sh-list").replaceChildren(...KN_SHOW_GROUPS.map(([name, list])=>{
      const group = document.createElement("fieldset"), legend = document.createElement("legend"), box = document.createElement("div");
      group.className = "sc-group"; legend.textContent = name; box.className = "sh-programs";
      box.append(...list.map(([id, label, about])=>{ const b = document.createElement("button"); b.type = "button"; b.dataset.shId = id; b.title = about; b.textContent = label; b.onclick = ()=>{ speak(); select(id); }; return b; }));
      group.append(legend, box); return group;
    }));
    for (const key of document.querySelectorAll("[data-sh-key]")) {
      key.addEventListener("pointerdown", ()=>press(Number(key.dataset.shKey)));
      key.addEventListener("click", e=>{ if (!e.detail) press(Number(key.dataset.shKey)); }); // Keyboard and screen reader.
    }
    document.addEventListener("keydown", e=>{
      if (!active() || e.repeat || e.ctrlKey || e.metaKey || e.altKey || !/^[1-4]$/.test(e.key) || e.target.closest?.("input,select,textarea,dialog")) return;
      press(Number(e.key) - 1);
    });
    VIEWS.forEach((name, i)=>{
      const tab = $("sh-tab-" + name);
      tab.onclick = ()=>showView(name);
      tab.onkeydown = e=>{ const by = {ArrowRight:1, ArrowLeft:2}[e.key]; if (!by) return; e.preventDefault(); let at = i; do at = (at + by) % 3; while ($("sh-tab-" + VIEWS[at]).hidden); showView(VIEWS[at], true); };
    });
    $("sh-pause").onclick = ()=>{ paused = !paused; last = nextAt = performance.now(); $("sh-pause").textContent = paused ? "繼續" : "暫停"; };
    $("sh-play").onclick = ()=>void play(chosen, chosenDay); $("sh-stop").onclick = ()=>void play(0); $("sh-mute").onclick = ()=>speak(!wanted);
    for (let i = 0; i < FILES; i++) {
      $("sh-full-" + i).onclick = ()=>void choose(i, waitingFile);
      $("sh-show-" + i).onclick = ()=>{ speak(); select(ID.MEDIA + i); }; $("sh-delete-" + i).onclick = ()=>void remove(i);
      $("sh-adjust-" + i).onclick = ()=>{ const s = sources.get(i); void choose(i, s.file, s.view, s.music); };
    }
    const picked = (id, use)=>$(id).addEventListener("change", e=>{ const file = e.target.files[0]; e.target.value = ""; void use(file); });
    picked("sh-add-file", add); picked("sh-sound-file", addSound); picked("sh-day-file", file=>uploadDay(picking, file));
    $("sh-full-cancel").onclick = ()=>{ waitingFile = null; render(); };
    $("sh-silent").onclick = ()=>{ pending.sound = pending.music = null; pending.clip = assemble(pending.raw, null, room(pending.slot)); restart(); render(); };
    $("sh-fit").onclick = ()=>void choose(pending.slot, pending.file, pending.view, pending.music);
    $("sh-upload").onclick = ()=>void upload(); $("sh-discard").onclick = ()=>{ if (chosen === ID.MEDIA + pending.slot && !stored(pending.slot)) chosen = ID.FIREWORKS; pending = null; restart(); message("沒有存進鍵盤。"); render(); };
    // Holidays.
    rows.push(...Array.from({length:DAYS.COUNT}, (_, day)=>dayRow(day))); $("sh-day-list").replaceChildren(...rows.map(row=>row.item));
    $("sh-day-all").onclick = ()=>{ allDays = !allDays; render(); };
    $("sh-day-add").onclick = ()=>{ const row = rows.slice(0, DAYS.OWN).find(row=>row.item.hidden); if (row) { row.adding = true; row.month.value = row.date.value = 0; show1(row.day); row.month.focus(); } };
    $("sh-clock-go").onclick = ()=>{ showView("set"); $("sh-set-time").open = true; $("sh-set-time").scrollIntoView({block:"nearest", behavior:"smooth"}); $("sh-wifi-scan").focus({preventScroll:true}); };
    // Settings: typing waits for a pause, a finished choice is saved at once.
    const number = id=>$(id).value.trim() === "" ? NaN : Number($(id).value);
    const watch = (id, read)=>{ $(id).addEventListener("input", e=>{ read(e); edited(1500); }); $(id).addEventListener("change", e=>{ read(e); edited(100); }); };
    watch("sh-days", ()=>Object.assign(daysDraft, {volume:number("sh-volume"), hourly:number("sh-hourly"), from:number("sh-from"), to:number("sh-to"), seconds:number("sh-day-seconds")}));
    watch("sh-auto", ()=>{ draft = {keys:[0, 1, 2, 3].map(i=>number("sh-key-" + i)), idle:number("sh-idle"), minutes:number("sh-minutes"), seconds:number("sh-seconds"), button:number("sh-button")}; });
    watch("sh-words", e=>{ wordsDraft = wordNames.map((_, i)=>$("sh-word-" + i).value); if (!e.isComposing && e.type === "input") restart(); });
    $("sh-words").addEventListener("compositionend", restart);
    fillChoices();
  }
  return {init, update, get dirty() { return dirty(); }, get saving() { return !!saving || !!busy && busy !== "convert" && busy !== "play"; }};
})();
