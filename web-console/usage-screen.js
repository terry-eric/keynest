"use strict";
// The AI usage page of the CN4 screen. knUsageCommands mirrors a full repaint by usage_draw() in the
// R4 firmware (panel_usage.h); r4/tools/test-screen.py compares both outputs command by command.
const KN_USAGE_GLYPHS = typeof module === "object" && module.exports ? require("./usage-glyphs.js") : KN_USAGE_FONTS;
const KN_USAGE = {STALE:900, LATE:420, LIVE:0x2fae6b, TOP:0xf1f2f4, INK:0x343946, SOFT:0x707788, LABEL:0x505665, WHITE:0xffffff, WARN:0xf49628, DANGER:0xe84858,
  ACCENTS:[0x129e78, 0x2d6cfa, 0xec7828, 0xe2548c, 0x5c6476, 0xd97757], LOW:[0xcde8e0, 0xc9d6f6, 0xf6deca, 0xf6d4e2, 0xd6dae2, 0xf3dacd], CLAUDE:5,
  ORDER:[1, 9, 5, 13, 3, 11, 7, 15], STRENGTH:[7, 20, 40, 64, 90], WEEKS:26};

function knUsageCommands(view) {
  const K = KN_USAGE, F = KN_USAGE_GLYPHS, u = view.data, whole = Math.floor, out = [`dim=${view.dim}`];
  const stale = Boolean(u) && view.age >= K.STALE, claude = card=>card.name.startsWith("Claude");
  // The account that fills the page; without the chosen one it is the first. Page 0 is Codex, 1 Claude, 2 both.
  const wanted = card=>view.page === 1 ? claude(card) : card.name.startsWith("Codex");
  const chosen = u && !(view.page === 2 && u.cards.length > 1) ? u.cards.find(wanted) || u.cards[0] : null, one = chosen?.activity;
  const theme = stale ? 4 : one && claude(chosen) ? K.CLAUDE : view.theme, GRADIENT = -1;
  const fill = (x, y, w, h, color)=>out.push(`fill ${x},${y},${w},${h},${color}`);
  const mix = (a, b, part, of)=>[16, 8, 0].reduce((sum, s)=>
    sum | whole(((a >> s & 255) * (of - part) + (b >> s & 255) * part + whole(of / 2)) / of) << s, 0);
  const code = (c, round = 8)=>{
    const [r, g, b] = [16, 8, 0].map(s=>whole(((c >> s & 255) * 496 + round * 255) / 4080));
    return r << 11 | (g * 2 + (g >> 4)) << 5 | b;
  };
  const rowColor = y=>{
    const t = whole(y * 256 / 271);
    return mix(K.TOP, K.LOW[theme], whole(t * t * (768 - 2 * t) / 65536), 256);
  };
  const gradient = (x, y, w, h)=>{
    let from = y, color = code(rowColor(y), K.ORDER[y & 7]);
    for (let at = y + 1; at <= y + h; at++) {
      const next = at < y + h ? code(rowColor(at), K.ORDER[at & 7]) : -1;
      if (next === color) continue;
      fill(x, from, w, at - from, color);
      from = at; color = next;
    }
  };
  const cover = (i, j, w, h, r)=>{
    const x = i * 8, y = j * 8, right = w * 8 - r, low = h * 8 - r;
    if (x >= r && x + 8 <= right || y >= r && y + 8 <= low) return 16;
    let n = 0;
    for (let b = 1; b < 8; b += 2) for (let a = 1; a < 8; a += 2) {
      const dx = Math.max(r - x - a, x + a - right, 0), dy = Math.max(r - y - b, y + b - low, 0);
      if (dx * dx + dy * dy <= r * r) n++;
    }
    return n > 13 ? 16 : n < 3 ? 0 : n;
  };
  const shape = (x, y, w, h, radius, inside, around, filled = 0, color = 0)=>{
    const flat = code(inside), end = Math.min(72, filled * 4);
    let from = 0, last = null;
    for (let j = 0; j <= h; j++) {
      let next = null;
      if (j < h) {
        const base = around === GRADIENT ? rowColor(y + j) : around, row = [];
        let skip = 0;
        for (let i = 0; i < w; i++) {
          const c = cover(i, j, w, h, radius);
          row[i] = flat;
          if (!c) { if (i < whole(w / 2)) skip = i + 1; continue; }
          const inner = i < filled ? mix(inside, color, cover(i + 40, j, filled + 40, h, end), 16) : inside;
          if (c < 16 || i < filled) row[i] = code(mix(base, inner, c, 16));
        }
        next = {row, skip, key:`${skip}:${row}`};
        if (!last) last = next;
        if (last.key === next.key) continue;
      }
      for (let a = last.skip, b; a < w - last.skip; a = b) {
        for (b = a + 1; b < w - last.skip && last.row[b] === last.row[a];) b++;
        fill(x + a, y + from, b - a, j - from, last.row[a]);
      }
      from = j; last = next;
    }
  };
  const glyphs = (font, text)=>[...text].map(letter=>font.letters[letter.codePointAt(0)]).filter(Boolean);
  const width = (font, text)=>glyphs(font, text).reduce((sum, glyph)=>sum + glyph[0], 0);
  // The background is "from" up to the column "edge" and "back" after it.
  const write = (font, x, y, ink, back, text, from = back, edge = 0)=>{
    for (const [advance, hex] of glyphs(font, text)) {
      for (let i = 0; i < hex.length; i += 8) {
        const [a, dy, w, h] = [0, 2, 4, 6].map(at=>parseInt(hex.slice(i + at, i + at + 2), 16));
        const start = x + (a & 31), end = start + w, cut = Math.min(end, Math.max(start, edge));
        if (cut > start) fill(start, y + dy, cut - start, h, code(mix(from, ink, a >> 5, 7)));
        if (end > cut) fill(cut, y + dy, end - cut, h, code(mix(back, ink, a >> 5, 7)));
      }
      x += advance;
    }
    return x;
  };
  const cut = (name, most)=>{ while (width(F.name, name) > most) name = name.slice(0, -1); return name; };
  const left = (s, narrow)=>{
    const d = whole(s / 86400), h = whole(s / 3600) % 24, m = whole(s / 60) % 60;
    if (d) return d > 1 || narrow ? `${d}天` : `1天${h}小時`;
    return h ? narrow ? `${h}小時` : `${h}小時${m}分` : s ? `${m || 1}分` : "已重置";
  };
  const limit = (card, w, x, y, size, around)=>{
    const narrow = size < 200, rest = around === GRADIENT, pad = !narrow ? 15 : rest ? 10 : 13;
    if (!w && around !== GRADIENT) { fill(x, y, size, 36, code(around)); return; }
    const used = w ? Math.min(100, w.used) : 0, shown = rest ? 100 - used : used;
    const filled = w && shown ? Math.max(6, whole(size * shown / 100)) : 0;
    const track = mix(around === GRADIENT ? rowColor(y + 18) : around, K.WHITE, 55, 100);
    const color = mix(track, stale ? K.SOFT : used >= 85 ? K.DANGER : used >= 60 ? K.WARN : K.ACCENTS[claude(card) ? K.CLAUDE : theme], 34, 100);
    shape(x, y, size, 36, 144, track, around, filled, color);
    if (!w) return;
    const wait = w.left === null ? "" : left(Math.max(0, w.left - view.age), narrow) + (!narrow && w.left > view.age ? "後重置" : "");
    const next = write(F.small, x + pad, y + 8, K.LABEL, track, (w.kind ? "每週" : "5小時") + (rest ? narrow ? "剩" : "剩餘" : ""), color, x + filled);
    write(F.mid, next + 6, y + 6, K.INK, track, `${shown}%`, color, x + filled);
    write(F.small, x + size - pad - width(F.small, wait), y + 8, K.LABEL, track, wait, color, x + filled);
  };

  gradient(0, 0, 480, 272);
  if (!u) {
    ["等待電腦傳送用量資料", "請在電腦執行 usage-feed"].forEach((text, i)=>
      write(F.small, 240 - whole(width(F.small, text) / 2), 112 + 24 * i, i ? K.SOFT : K.INK, rowColor(121 + 24 * i), text));
    return out;
  }
  const dot = (ok, x, y, around)=>shape(x, y, 8, 8, 32, !ok || stale ? K.DANGER : view.age >= K.LATE ? K.WARN : K.LIVE, around);
  if (!one) {
    const top = whole((262 - 82 * u.cards.length) / 2);
    gradient(300, 251, 160, 21);
    u.cards.forEach((card, i)=>{
      const y = top + 82 * i, color = mix(rowColor(y + 37), K.WHITE, 42, 100);
      shape(20, y, 440, 74, 128, color, GRADIENT);
      fill(31, y + 7, 98, 60, code(color));
      dot(card.ok, 5 + write(F.name, 31, card.ok ? y + 22 : y + 12, K.INK, color, cut(card.name, 85)), card.ok ? y + 31 : y + 21, color);
      if (!card.ok) write(F.small, 31, y + 40, K.DANGER, color, "讀不到用量");
      for (let kind = 0; kind < 2; kind++) limit(card, card.windows.find(w=>w.kind === kind), 136 + 159 * kind, y + 19, 151, color);
    });
    return out;
  }
  const card = chosen, windows = [...card.windows].sort((a, b)=>a.kind - b.kind);
  gradient(20, 4, 116, 52);
  dot(card.ok, 6 + write(F.name, 22, 18, K.INK, rowColor(32), cut(card.name, 100)), 27, GRADIENT);
  if (windows.length === 2) windows.forEach((w, k)=>limit(card, w, 138 + 166 * k, 14, 156, GRADIENT));
  else limit(card, windows[0], 138, 14, 322, GRADIENT);
  one.totals.forEach((total, i)=>{
    const x = 20 + 150 * i, color = mix(rowColor(94), K.WHITE, 55, 100);
    shape(x, 64, 140, 60, 96, color, GRADIENT);
    write(F.small, x + 14, 69, K.SOFT, color, [one.yesterday ? "昨天" : "今天", "7天", "30天"][i]);
    write(F.big, x + 14, 84, K.INK, color, total);
  });
  for (let week = 0; week < K.WEEKS; week++) {
    const days = one.days.slice(week * 7, week * 7 + 7), x = 20 + 17 * week;
    if (days.length < 7) gradient(x, 140, 14, 116);
    [...days].forEach((level, i)=>{
      const y = 140 + 17 * i, color = mix(rowColor(y + 7), level === "0" ? K.INK : K.ACCENTS[theme], K.STRENGTH[level], 100);
      shape(x, y, 14, 14, 28, color, GRADIENT);
    });
  }
  return out;
}
// Made-up numbers for the preview. The website never sees the real ones.
function knUsageSample() {
  const days = shift=>Array.from({length:180}, (_, i)=>i % 7 > 4 && i % 3 ? 0 : (i * 7 + (i >> 3) * 5 + shift) % 5).join("");
  return {at:"16:52", cards:[
    {name:"Claude", ok:true, windows:[{kind:0, used:38, left:9000}, {kind:1, used:24, left:434000}], activity:{yesterday:false, totals:["89M", "350M", "1.2B"], days:days(2)}},
    {name:"Codex", ok:true, windows:[{kind:1, used:15, left:579600}], activity:{yesterday:false, totals:["174M", "1.9B", "4.5B"], days:days(0)}}]};
}
// The page for one of the layouts 4 to 6. The browser scales the many thin rows and would let a dark
// background shine through between them, so a colour from the middle of the gradient goes below.
function knUsagePreview(style) {
  const commands = knUsageCommands({data:knUsageSample(), page:style.layout - 4, age:0, dim:style.dim, theme:style.theme});
  const rows = commands.filter(line=>/^fill 0,\d+,480,/.test(line));
  return [commands[0], "cls " + rows[rows.length >> 1].split(",").pop(), ...commands.slice(1)];
}
// The user gives this to an AI assistant on their own computer. It sets up usage-feed.pyz, which the
// build makes from r4/tools/usage-feed.py and puts beside this page.
const knUsagePrompt = url=>`# 設定 KeyNest 鍵盤的「AI 用量」畫面

## 目標
讓鍵盤螢幕顯示我的 Codex 和 Claude 用量，並在我登入 Windows 後自動更新。只有其中一個也可以。
鍵盤已用 USB 接上，韌體是 v25 以上。請直接在這台電腦上操作，一步一步做，每一步都告訴我結果。

## 步驟
1. 檢查環境：用 codex login status 和 claude auth status 看哪些已安裝並登入，至少要有一個。
   Claude 需要 Pro、Max 等訂閱帳號。只要告訴我有沒有登入，不用顯示帳號資料。
   再找一個 Python 3.10 以上，python、py 或 uv 提供的都可以，但不要用 Microsoft Store 版。
   缺少的話先告訴我，我同意後再用合適的方式安裝。
2. 下載程式：把 ${url} 下載到暫存資料夾。它是 ZIP 格式的 Python 程式，不需要其他套件。
   請先閱讀裡面的 __main__.py 和 keypad_usb.py，用三句話告訴我它會做什麼。
3. 試傳一次：用 Python 執行 usage-feed.pyz --once，確認顯示「已傳送」，並告訴我送了哪些帳號。
4. 設定自動更新（目前只支援 Windows）：先問我要不要。我同意後，執行 usage-feed.pyz --install。
5. 確認結果：如果有安裝，執行 usage-feed.pyz --status，確認是「執行中」而且最近狀態是「已傳送」。
   請我在 KeyNest 網頁的「螢幕」頁選「AI 用量」並儲存，再看鍵盤螢幕，名稱右邊應該有綠點。
   最後把安裝時顯示的移除指令告訴我，再刪掉暫存資料夾裡的檔案。

## 規則
- 不要開啟、顯示或傳送 auth.json 或任何登入憑證。
- 不要自己另外建立排程或修改程式。遇到錯誤時，把訊息告訴我。
- 如果顯示鍵盤正被其他程式使用，先等 10 秒再試一次；還是不行，就請我在 KeyNest 網頁中斷連線或關閉分頁。
- 中途停下來時，暫存檔先留著，等全部完成再刪。`;
if (typeof module === "object" && module.exports) module.exports = {knUsageCommands, knUsageSample, knUsagePreview, KN_USAGE, knUsagePrompt};
