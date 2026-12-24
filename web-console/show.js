"use strict";
// Program library for the CN4 screen: preview, own clips, words and automatic start.
// The picture comes from show-engine.js, which repeats the firmware command by command.
const KN_SHOW_GROUPS = [
  ["慶祝", [[1, "煙火祝賀", "煙火加上你的祝賀詞"], [2, "彩帶生日", "彩帶落下與祝賀詞"], [3, "新年倒數", "倒數後放煙火"], [4, "拉霸機", "轉出三個 7"]]],
  ["惡搞", [[5, "假當機", "藍色當機畫面，最後揭曉"], [6, "假更新", "永遠到不了 100% 的更新"], [7, "盯著你看", "一雙會跟著按鍵轉的眼睛"], [8, "駭客雨", "綠色字母往下掉"]]],
  ["遊戲", [[10, "打地鼠", "哪個洞冒出來就按哪顆鍵"], [11, "節奏遊戲", "方塊碰到線時按下"], [12, "貪食蛇", "四顆鍵：左、下、上、右"], [13, "雙人比反應", "1、2 對 3、4，變綠才能按"]]],
  ["日常", [[14, "大時鐘", "需要網站先對時"], [15, "桌面寵物", "按鍵餵食、摸摸、玩球、關燈"], [16, "幫我決定", "從你寫的選項抽一個"], [9, "彈跳標誌", "會撞牆變色"], [17, "輪流播放", "自動換節目，包含你的影片"]]],
];
function knShowBudget(baud) { return Math.max(4, Math.floor(baud / 8100)); } // The firmware uses the same limit.
function knShowTakesKeys(id) { return KnShow.isGame(id) || id === KnShow.ID.DECIDE; }
function knShowConfigIssue(c) {
  const whole = (v, low, high)=>Number.isInteger(v) && v >= low && v <= high, last = KnShow.ID.COUNT - 1;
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
// Seconds since 1970 in local time, because the keyboard has no time zones.
function knShowLocal(date) { return Math.floor(date.getTime() / 1000) - date.getTimezoneOffset() * 60; }
if (typeof module === "object" && module.exports) {
  globalThis.KnShow = require("./show-engine.js");
  module.exports = {KN_SHOW_GROUPS, knShowBudget, knShowConfigIssue, knShowColors, knShowReadGif, knShowLocal};
} else window.KeyNestShow = (()=>{
  const $ = id=>document.getElementById(id), ID = KnShow.ID, SLOTS = 4, STEP = 100, MOST = 600, demoLimit = 0xff000;
  const wordNames = ["祝賀詞", "選項 1", "選項 2", "選項 3", "選項 4", "選項 5", "選項 6", "惡搞揭曉"], defaults = ["生日快樂", "火鍋", "拉麵", "便當", "壽司", "咖哩", "披薩", "騙你的"];
  const plain = ()=>({keys:[0, 0, 0, 0], idle:0, minutes:5, seconds:8, button:ID.SHUFFLE});
  let hooks = null, context = {online:false, demo:false, latest:null, bank:0, writing:false};
  let device = null, saved = null, draft = null, owner = null, wordsSaved = null, wordsDraft = null;
  let loading = false, failed = false, busy = "", loadedAt = 0, chosen = ID.FIREWORKS, pending = null;
  const local = [null, null, null, null]; // Clip data known to this page. The keyboard only reports names.
  const demo = {playing:0, configs:[0, 1, 2].map(plain), clips:[null, null, null, null], words:Array(8).fill(null)};
  // One name for this page: after a lost connection it may start its own upload again at once.
  const page = Array.from(crypto.getRandomValues(new Uint8Array(8)), v=>v.toString(16).padStart(2, "0")).join("");
  const supported = ()=>context.online && (context.demo || context.latest?.firmware?.show === 1);
  const configDirty = ()=>!!draft && JSON.stringify(draft) !== JSON.stringify(saved), wordsDirty = ()=>!!wordsDraft && JSON.stringify(wordsDraft) !== JSON.stringify(wordsSaved);
  const dirty = ()=>configDirty() || wordsDirty();
  const playing = ()=>context.demo ? demo.playing : context.latest?.firmware?.show_playing ?? device?.playing ?? 0;
  const active = ()=>document.body.dataset.page === "show";
  function title(id) {
    if (id >= ID.MEDIA) return `影片 ${id - ID.MEDIA + 1}` + (device?.clips?.[id - ID.MEDIA] ? "：" + device.clips[id - ID.MEDIA].name : "");
    return KN_SHOW_GROUPS.flatMap(g=>g[1]).find(p=>p[0] === id)?.[1] || "不播放";
  }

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
      const next = context.demo ? {playing:demo.playing, online:true, model:"", baud:115200, fps:30, errors:0, clock:true, storage:true, programs:true, clip_max:demoLimit,
        config:{...structuredClone(demo.configs[context.bank]), profile:context.bank}, clips:structuredClone(demo.clips), words:[...demo.words]} : await request("/api/show");
      if (!Array.isArray(next.clips) || next.clips.length !== SLOTS || !Array.isArray(next.words) || next.words.length !== 8 || knShowConfigIssue(next.config)) throw new Error("鍵盤回報的節目資料不完整。");
      device = next; loadedAt = performance.now();
      // Another keyboard, or another page, may have changed a clip.
      next.clips.forEach((clip, i)=>{ if (local[i] && (clip?.bytes !== local[i].data.length || clip.frames !== local[i].frames)) local[i] = null; });
      // The keyboard has no clock battery, so every connection sets the time.
      if (!context.demo && !quiet) await request("/api/show/time", {local:knShowLocal(new Date())});
      if (next.config.profile === context.bank && !configDirty()) {
        const {keys, idle, minutes, seconds, button} = next.config;
        saved = {keys, idle, minutes, seconds, button}; draft = structuredClone(saved); owner = context.bank;
      }
      if (!wordsDirty()) { wordsSaved = next.words.map((label, i)=>label ?? defaults[i]); wordsDraft = [...wordsSaved]; }
      fillForm();
    } catch (error) { if (!quiet) { failed = true; message("無法讀取節目庫，請重新連接鍵盤。" + error.message, true); } }
    finally { loading = false; }
    if (draft || failed) hooks.changed();
  }
  async function work(name, action) {
    if (busy) return;
    busy = name; hooks.changed();
    try { await action(); }
    catch (error) {
      message(error.status === 409 ? "鍵盤正在忙（錄音、下載或上一次傳送），或螢幕沒有連線。請過幾秒再試。" : error.message, true);
    } finally { busy = ""; hooks.changed(); }
  }
  function message(text, error = false) { $("sh-status").textContent = text; $("sh-status").classList.toggle("error", error); }
  function play(id) {
    return work("play", async()=>{
      if (context.demo) demo.playing = id;
      else { await request("/api/show/play", {id}); if (context.latest?.firmware) context.latest.firmware.show_playing = id; }
      message(!id ? "已停止，鍵盤回到原本的畫面。" : context.demo ? "展示模式 · 只在這裡播放。" : KnShow.isGame(id) ? "鍵盤上開始玩了，結束前快捷鍵會暫停。" : "鍵盤正在播放「" + title(id) + "」。");
    });
  }

  // ---- Own files ----
  const fit = (g, source, sw, sh, w, h, whole)=>{
    const k = (whole ? Math.min : Math.max)(w / sw, h / sh);
    g.imageSmoothingEnabled = true; g.imageSmoothingQuality = "high";
    g.fillStyle = "#000"; g.fillRect(0, 0, w, h); g.drawImage(source, (w - sw * k) / 2, (h - sh * k) / 2, sw * k, sh * k);
  };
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
    const close = ()=>{ video.removeAttribute("src"); video.load(); URL.revokeObjectURL(url); };
    try {
      if (video.readyState < 2) await event(video, "loadeddata", 15000, text);
      if (!Number.isFinite(video.duration)) { // Browser recordings learn their length at the end.
        video.currentTime = 1e7; await event(video, "seeked", 15000, text);
        video.currentTime = 0; await event(video, "seeked", 15000, text);
      }
      if (!video.videoWidth || !(video.duration > 0)) throw new Error(text);
    } catch (error) { close(); throw error; }
    return {w:video.videoWidth, h:video.videoHeight, length:video.duration * 1000, close, async at(t) {
      const goal = Math.min(t / 1000, Math.max(0, video.duration - .02));
      if (Math.abs(video.currentTime - goal) > .001) { video.currentTime = goal; await event(video, "seeked", 10000, "讀取影片時中斷了，請再試一次。"); }
      return video;
    }};
  }
  async function convert(file, whole, limit, progress) {
    if (file.size > 300 * 1024 * 1024) throw new Error("檔案請小於 300MB。");
    const source = await open(file);
    try {
      const still = !source.length, w = still ? 120 : 60, h = still ? 68 : 34, count = still ? 1 : Math.min(MOST, Math.max(2, Math.round(source.length / STEP)));
      const canvas = document.createElement("canvas"), g = canvas.getContext("2d", {willReadFrequently:true}), frames = [], wait = new Uint8Array(w * h);
      canvas.width = w; canvas.height = h;
      for (let i = 0; i < count; i++) {
        fit(g, await source.at(i * STEP), source.w, source.h, w, h, whole);
        frames.push(knShowColors(g.getImageData(0, 0, w, h).data, frames.at(-1), wait));
        if (i % 10 === 9) { progress((i + 1) / count); await new Promise(done=>setTimeout(done)); }
      }
      const clip = KnShow.encode(frames, w, h, still ? 1000 : STEP, limit);
      if (!clip) throw new Error("這個檔案轉換後仍然太大。");
      return {...clip, name:[...file.name.replace(/\.[^.]*$/, "")].slice(0, 40).join("") || "未命名", seconds:still ? 0 : clip.frames * STEP / 1000, whole:still || clip.frames === count && source.length <= MOST * STEP + STEP};
    } finally { source.close(); }
  }
  function choose(slot, file) {
    if (!file) return;
    return work("convert", async()=>{
      message("正在轉換「" + file.name + "」…");
      const clip = await convert(file, $("sh-whole").checked, device?.clip_max || demoLimit, part=>message(`正在轉換「${file.name}」… ${Math.round(part * 100)}%`));
      pending = {slot, clip}; select(ID.MEDIA + slot);
      message(clip.whole ? "轉換完成。先看左邊的預覽，滿意再存進鍵盤。" : `空間只夠放前 ${clip.seconds.toFixed(0)} 秒。先看左邊的預覽，滿意再存進鍵盤。`);
    });
  }
  function upload() {
    if (!pending) return;
    const {slot, clip} = pending;
    return work("upload", async()=>{
      const info = {w:clip.w, ms:clip.ms, frames:clip.frames, bytes:clip.data.length, name:clip.name};
      if (context.demo) demo.clips[slot] = info;
      else {
        let began = false;
        try {
          device.clips[slot] = null; local[slot] = null;
          await request("/api/show/upload/begin", {owner:page, slot, w:clip.w, h:clip.h, ms:clip.ms, frames:clip.frames, bytes:clip.data.length, crc32:crc(clip.data), name:clip.name}, 15000);
          began = true;
          for (let at = 0; at < clip.data.length; at += 1024) {
            const part = clip.data.subarray(at, at + 1024);
            await request("/api/show/upload/chunk", {owner:page, offset:at, data:base64(part), crc32:crc(part)}, 15000);
            const percent = Math.round((at + part.length) / clip.data.length * 100);
            $("sh-progress").value = percent; message(`正在存進鍵盤… ${percent}%，請不要拔線。聲音會斷續，存完就恢復。`);
          }
          await request("/api/show/upload/commit", {owner:page}, 15000); began = false;
        } finally { if (began) try { await request("/api/show/upload/cancel", {owner:page}); } catch {} }
      }
      device.clips[slot] = info; local[slot] = clip; pending = null; restart();
      message("已存進鍵盤第 " + (slot + 1) + " 格，拔掉電腦也能播放。");
    });
  }
  function remove(slot) {
    const name = device?.clips?.[slot]?.name;
    if (!name || !confirm(`要從鍵盤刪除「${name}」嗎？刪除後無法復原。`)) return;
    return work("delete", async()=>{
      if (context.demo) demo.clips[slot] = null; else await request("/api/show/delete", {slot});
      device.clips[slot] = null; local[slot] = null; restart(); message("已刪除「" + name + "」。");
    });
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
  function saveWords() {
    if (!wordsDirty() || wordsIssue()) return;
    return work("words", async()=>{
      for (let i = 0; i < 8; i++) {
        const label = wordsDraft[i];
        if (label === wordsSaved[i]) continue;
        const custom = label !== defaults[i], word = wordOf(label, i);
        if (context.demo) demo.words[i] = custom ? label : null;
        else await request("/api/show/text", custom ? {index:i, w:word.w, h:word.h, bits:base64(word.bits), label} : {index:i});
        wordsSaved[i] = label;
      }
      message("文字已存進鍵盤。");
    });
  }
  function saveConfig() {
    if (!configDirty() || knShowConfigIssue(draft)) return;
    const sent = structuredClone(draft), profile = owner;
    return work("config", async()=>{
      if (context.demo) demo.configs[profile] = structuredClone(sent); else await request("/api/show/config", {profile, ...sent});
      saved = sent; message(context.demo ? "展示模式 · 設定只保留在本頁。" : "自動播放設定已存進鍵盤。");
    });
  }

  // ---- Preview ----
  let show = null, clock = 0, last = 0, nextAt = 0, edges = 0, looping = false, paused = false;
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
  const clips = ()=>local.map((clip, i)=>pending?.slot === i ? pending.clip : clip);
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
    if (!show) {
      clock = 0; nextAt = now;
      g.fillStyle = "#000"; g.fillRect(0, 0, 480, 272);
      const words = wordsDraft ? wordsDraft.map(wordOf) : KnShow.words;
      show = KnShow.start({send:line=>command(g, line), words, media:clips(), local:knShowLocal(new Date())}, chosen, 0, crypto.getRandomValues(new Uint32Array(1))[0]);
      if (!known(chosen)) show.unknown = true;
    }
    if (show.unknown) {
      const slot = chosen - ID.MEDIA, filled = !!device?.clips?.[slot];
      g.fillStyle = "#0b1626"; g.fillRect(0, 0, 480, 272); g.fillStyle = "#c8d6ec"; g.textAlign = "center"; g.textBaseline = "middle"; g.font = "18px sans-serif";
      g.fillText(filled ? "這段影片存在鍵盤裡" : "第 " + (slot + 1) + " 格還沒有影片", 240, 122); g.fillText(filled ? "按「在鍵盤播放」就會出現在螢幕上" : "在右邊選一個檔案", 240, 152);
      nextAt = now + 1000; return;
    }
    show.local = knShowLocal(new Date()); sent = 0;
    show.frame(Math.floor(clock), knShowBudget(speed()), edges, when);
    edges = 0;
    // A slow link needs longer for every frame, and the preview shows that honestly.
    nextAt = Math.max(now, nextAt) + Math.max(33, (sent + 14) * 10000 / speed());
  }
  function loop(now) {
    if (!active()) { looping = false; return; }
    if (!paused && (now >= nextAt || !show)) draw(now);
    requestAnimationFrame(loop);
  }
  function press(i) {
    if (!show || show.unknown || paused) return;
    when[i] = Math.floor(clock + Math.min(250, Math.max(0, performance.now() - last))); edges |= 1 << i;
    const button = document.querySelector(`[data-sh-key="${i}"]`);
    button.classList.add("down"); setTimeout(()=>button.classList.remove("down"), 130);
  }
  function select(id) { chosen = id; restart(); render(); }

  // ---- Page ----
  function option(value, text) { return new Option(text, value); }
  function fillChoices() {
    const all = KN_SHOW_GROUPS.map(([name, list])=>[name, list.map(([id, label])=>[id, label])]).concat([["我的影片", [0, 1, 2, 3].map(i=>[ID.MEDIA + i, title(ID.MEDIA + i)])]]);
    for (const select of document.querySelectorAll("[data-sh-program]")) {
      const value = select.value, idle = select.id === "sh-idle";
      select.replaceChildren(option(0, "不播放"), ...all.map(([name, list])=>{
        const group = document.createElement("optgroup"); group.label = name;
        group.append(...list.filter(([id])=>!idle || !knShowTakesKeys(id)).map(([id, label])=>option(id, label)));
        return group;
      }).filter(group=>group.children.length));
      select.value = value || "0";
    }
  }
  function fillForm() {
    fillChoices();
    if (draft) {
      draft.keys.forEach((id, i)=>$("sh-key-" + i).value = id);
      $("sh-idle").value = draft.idle; $("sh-button").value = draft.button; $("sh-minutes").value = draft.minutes; $("sh-seconds").value = draft.seconds;
    }
    if (wordsDraft) wordsDraft.forEach((word, i)=>{ $("sh-word-" + i).value = word; });
  }
  function render() {
    const ready = supported() && !!device, idle = ready && !busy && !context.writing, now = playing(), media = chosen >= ID.MEDIA;
    for (const button of document.querySelectorAll("[data-sh-id]")) button.setAttribute("aria-pressed", String(Number(button.dataset.shId) === chosen));
    const about = KN_SHOW_GROUPS.flatMap(g=>g[1]).find(p=>p[0] === chosen);
    $("sh-title").textContent = title(chosen); $("sh-about").textContent = about ? about[2] : "你上傳的影片或圖片";
    const seen = context.demo || !!(context.latest?.firmware?.cn4_page0 ?? device?.online);
    $("sh-online").textContent = context.demo ? "展示模式" : now ? "鍵盤正在播放：" + title(now) : seen ? "螢幕已連線" : "沒有偵測到螢幕";
    $("sh-online").dataset.live = String(seen);
    $("sh-play").disabled = !idle || !seen || device.programs === false || media && !device.clips[chosen - ID.MEDIA]; $("sh-stop").disabled = !idle || !now;
    $("sh-link").textContent = context.demo ? "展示模式以 115200 的速度模擬。" : !device?.baud ? "接上螢幕後，會自動找出最快的穩定速度。" :
      `螢幕型號 ${device.model || "未回報"} · 傳輸速度 ${device.baud}` + (device.fps && now ? ` · 目前每秒 ${device.fps} 張` : "") + (device.baud < 115200 ? "。這個速度偏慢，動畫會一格一格出現。" : "。");
    $("sh-keys-help").textContent = knShowTakesKeys(chosen) ? "在鍵盤上玩的時候，四顆鍵先借給節目用。按住第 1 和第 4 顆鍵，或按板子上的 SW2 小按鈕就會結束。" : "播放時快捷鍵照常可用。這裡的四顆鍵也能用電腦的 1、2、3、4。";
    for (let i = 0; i < SLOTS; i++) {
      const clip = device?.clips?.[i], held = pending?.slot === i;
      $("sh-clip-" + i).textContent = held ? pending.clip.name + "（還沒存進鍵盤）" : clip ? clip.name : "空的";
      $("sh-size-" + i).textContent = held ? size(pending.clip.frames, pending.clip.ms, pending.clip.data.length) : clip ? size(clip.frames, clip.ms, clip.bytes) : "";
      $("sh-file-" + i).disabled = !idle || !device.storage; $("sh-pick-" + i).dataset.disabled = String(!idle || !device?.storage);
      $("sh-show-" + i).disabled = !ready || !clip && !held; $("sh-delete-" + i).disabled = !idle || !clip || held;
    }
    $("sh-storage").hidden = !device || device.storage;
    $("sh-pending").hidden = !pending; $("sh-upload").disabled = $("sh-discard").disabled = !idle; $("sh-progress").hidden = busy !== "upload";
    if (pending) $("sh-pending-text").textContent = `第 ${pending.slot + 1} 格` + (device?.clips?.[pending.slot] ? `會換掉「${device.clips[pending.slot].name}」。` : "已準備好。");
    const issue = draft ? knShowConfigIssue(draft) : "", wrong = wordsIssue();
    $("sh-auto").disabled = !idle || !draft; $("sh-words").disabled = !idle || !wordsDraft;
    $("sh-auto-title").textContent = "「" + ["日常", "會議", "影音"][context.bank] + "」情境的自動播放";
    $("sh-auto-error").textContent = issue; $("sh-auto-error").hidden = !issue; $("sh-word-error").textContent = wrong; $("sh-word-error").hidden = !wrong;
    $("sh-auto-save").disabled = !idle || !configDirty() || !!issue; $("sh-word-save").disabled = !idle || !wordsDirty() || !!wrong;
  }
  const size = (frames, ms, bytes)=>(frames > 1 ? (frames * ms / 1000).toFixed(1) + " 秒" : "圖片") + " · " + Math.max(1, Math.round(bytes / 1024)) + " KB";
  function forget() { device = saved = draft = owner = wordsSaved = wordsDraft = null; failed = false; }
  function update(next) {
    context = next;
    const tab = $("tab-show"), visible = supported();
    tab.hidden = !visible;
    if (!visible && context.online) {
      if (dirty()) hooks.toast("這把鍵盤不支援節目庫，尚未儲存的修改沒有套用。", true);
      forget(); pending = null;
      if (tab.getAttribute("aria-selected") === "true") hooks.leave();
    }
    if (!context.online) { failed = false; if (!dirty() && !busy) forget(); else device = null; }
    if (visible && owner !== null && owner !== context.bank) {
      if (configDirty()) hooks.toast("情境已改變，尚未儲存的自動播放設定沒有套用。", true);
      saved = draft = owner = null; failed = false;
    }
    if (visible && !loading && !busy) {
      if (!device || !draft && !failed) { if (!failed) void load(); }
      else if (active() && !context.demo && performance.now() - loadedAt > 4000) void load(true);
    }
    if (visible && active() && !looping) restart();
    render();
  }
  function init(callbacks) {
    hooks = callbacks;
    $("sh-list").replaceChildren(...KN_SHOW_GROUPS.map(([name, list])=>{
      const group = document.createElement("fieldset"), legend = document.createElement("legend"), box = document.createElement("div");
      group.className = "sc-group"; legend.textContent = name; box.className = "sh-programs";
      box.append(...list.map(([id, label, about])=>{ const b = document.createElement("button"); b.type = "button"; b.dataset.shId = id; b.title = about; b.textContent = label; b.onclick = ()=>select(id); return b; }));
      group.append(legend, box); return group;
    }));
    for (const button of document.querySelectorAll("[data-sh-key]")) button.addEventListener("pointerdown", ()=>press(Number(button.dataset.shKey)));
    for (const button of document.querySelectorAll("[data-sh-key]")) button.addEventListener("click", e=>{ if (!e.detail) press(Number(button.dataset.shKey)); }); // Keyboard and screen reader.
    document.addEventListener("keydown", e=>{
      if (!active() || e.repeat || e.ctrlKey || e.metaKey || e.altKey || !/^[1-4]$/.test(e.key) || e.target.closest?.("input,select,textarea,dialog")) return;
      press(Number(e.key) - 1);
    });
    $("sh-pause").onclick = ()=>{ paused = !paused; last = nextAt = performance.now(); $("sh-pause").textContent = paused ? "繼續" : "暫停"; };
    $("sh-again").onclick = restart; $("sh-play").onclick = ()=>void play(chosen); $("sh-stop").onclick = ()=>void play(0);
    for (let i = 0; i < SLOTS; i++) {
      $("sh-file-" + i).addEventListener("change", e=>{ const file = e.target.files[0]; e.target.value = ""; void choose(i, file); });
      $("sh-show-" + i).onclick = ()=>select(ID.MEDIA + i); $("sh-delete-" + i).onclick = ()=>void remove(i);
    }
    $("sh-upload").onclick = ()=>void upload(); $("sh-discard").onclick = ()=>{ pending = null; restart(); message("沒有存進鍵盤。"); render(); };
    $("sh-auto").addEventListener("input", ()=>{
      const number = id=>$(id).value.trim() === "" ? NaN : Number($(id).value);
      draft = {keys:[0, 1, 2, 3].map(i=>number("sh-key-" + i)), idle:number("sh-idle"), minutes:number("sh-minutes"), seconds:number("sh-seconds"), button:number("sh-button")};
      hooks.changed();
    });
    $("sh-words").addEventListener("input", e=>{ wordsDraft = wordNames.map((_, i)=>$("sh-word-" + i).value); if (!e.isComposing) restart(); hooks.changed(); });
    $("sh-words").addEventListener("compositionend", restart);
    $("sh-auto-save").onclick = ()=>void saveConfig(); $("sh-word-save").onclick = ()=>void saveWords();
    fillChoices();
  }
  return {init, update, get dirty() { return dirty(); }, get saving() { return !!busy && busy !== "convert" && busy !== "play"; }};
})();
