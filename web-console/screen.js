"use strict";
// CN4 screen page. knScreenCommands mirrors panel_draw() in the R4 firmware;
// r4/tools/test-screen.py compares both outputs command by command.
const KN_LAYOUT = {KEYS:0, MIC:1, MIX:2, NOTE:3, USAGE:4}, KN_SHOW = {TOP:1, LIT:2, FOOT:4};
const KN_ACCENTS = [30681, 23903, 64904, 64469, 63390];
const KN_SOURCES = ["OFF", "CLICK", "PIANO", "RETRO", "BUBBLE", "CUSTOM"];

function knScreenDefaults(profile) {
  return {layout:profile === 1 ? KN_LAYOUT.MIC : profile === 2 ? KN_LAYOUT.MIX : KN_LAYOUT.KEYS,
    theme:0, dim:100, show:7, names:["", "", "", ""], note:""};
}
function knScreenTextIssue(text, max) {
  if (typeof text !== "string" || /[^\x20-\x7e]/.test(text)) return "螢幕目前只有英數字型，請改用英文、數字或半形符號。";
  if (/["\\]/.test(text)) return "螢幕文字不能使用 \" 和 \\。";
  return text.length > max ? `最多 ${max} 個字。` : "";
}
function knScreenIssue(style) {
  const whole = (value, low, high) => Number.isInteger(value) && value >= low && value <= high;
  if (!style || !whole(style.layout, 0, 6) || !whole(style.theme, 0, 4) || !whole(style.dim, 10, 100) || !whole(style.show, 0, 7) ||
      !Array.isArray(style.names) || style.names.length !== 4) return "螢幕設定格式不正確。";
  for (const [i, name] of style.names.entries()) { const issue = knScreenTextIssue(name, 8); if (issue) return `第 ${i + 1} 顆鍵：${issue}`; }
  const issue = knScreenTextIssue(style.note, 16);
  return issue ? "留言：" + issue : "";
}
function knScreenLabel(view, i) {
  const k = view.code[i];
  if (view.style.names[i]) return view.style.names[i];
  if (view.macro & (1 << i)) return "MACRO";
  if (!k && !view.mod[i]) return "OFF";
  if (view.mod[i]) return "COMBO";
  if (k >= 104 && k <= 115) return "F" + (k - 91);
  if (k >= 58 && k <= 69) return "F" + (k - 57);
  if (k >= 4 && k <= 29) return String.fromCharCode(61 + k);
  return "HID " + k.toString(16).toUpperCase().padStart(2, "0");
}
function knScreenCommands(view) {
  const s = view.style, accent = KN_ACCENTS[s.theme], out = [`dim=${s.dim}`, "cls 2180"];
  const text = (x, y, w, h, ink, back, align, value) => out.push(`xstr ${x},${y},${w},${h},0,${ink},${back},${align},1,1,"${value}"`);
  const fill = (x, y, w, h, color) => out.push(`fill ${x},${y},${w},${h},${color}`);
  if (s.show & KN_SHOW.TOP) {
    text(16, 8, 200, 44, 65535, 2180, 0, "KEYNEST  " + ["DAILY", "MEETING", "MEDIA"][view.profile]);
    fill(16, 54, 448, 2, accent);
    text(216, 8, 248, 44, accent, 2180, 2, `${view.usb ? "USB ON" : "USB --"}   ${view.sd ? "SD ON" : "SD --"}`);
  }
  if (s.layout === KN_LAYOUT.MIC) {
    const [ink, back, value] = [[65535, 6472, "MIC IDLE"], [2180, accent, "MIC ON"], [65535, 49511, "MIC MUTED"]][view.mic];
    text(16, 78, 448, 104, ink, back, 1, value);
  } else if (s.layout === KN_LAYOUT.MIX) for (let i = 0; i < 4; i++) {
    const x = 16 + 114 * i, level = Math.min(100, view.level[i]), width = Math.floor(82 * level / 100);
    text(x, 78, 106, 40, 33842, 6472, 1, KN_SOURCES[view.source[i]] || "OFF");
    text(x, 118, 106, 64, 65535, 6472, 1, level + "%");
    if (width) fill(x + 12, 166, width, 8, accent);
    if (width < 82) fill(x + 12 + width, 166, 82 - width, 8, 12976);
  } else if (s.layout === KN_LAYOUT.NOTE) text(16, 78, 448, 104, accent, 6472, 1, s.note || "KEYNEST");
  for (let i = 0; i < 4; i++) {
    const x = 16 + 114 * i;
    if (s.layout === KN_LAYOUT.KEYS) {
      text(x, 78, 106, 40, 33842, 6472, 1, "0" + (i + 1));
      text(x, 118, 106, 64, 65535, 6472, 1, knScreenLabel(view, i));
    }
    if (s.show & KN_SHOW.LIT) fill(x, 182, 106, 12, view.keys & (1 << i) ? accent : 12976);
  }
  if (s.show & KN_SHOW.FOOT) text(16, 210, 448, 48, view.rec ? 64168 : 50744, 2180, 1,
    `VOL ${view.volume}   RGB ${Math.floor((view.brightness * 100 + 127) / 255)}%   ${view.rec === 4 ? "REC ERR" : view.rec ? "REC" : view.dirty ? "UNSAVED" : "READY"}`);
  return out;
}
function knScreenColor(value) {
  const part = (raw, max) => Math.round(raw * 255 / max).toString(16).padStart(2, "0");
  return "#" + part(value >> 11, 31) + part(value >> 5 & 63, 63) + part(value & 31, 31);
}
// Accepts the device state reported by /api/state.
function knScreenView(style, state, profile) {
  const config = state?.config, mic = state?.usb_audio?.mic, mix = config?.mix;
  return {style, profile, usb:state ? !!state.usb_connected : true, sd:!!state?.recording?.sd_ready, dirty:!!state?.dirty,
    rec:state?.recording?.state || 0, volume:config?.volume ?? 10, brightness:config?.brightness ?? 64, keys:state?.keys || 0,
    macro:state?.macros?.enabled || 0, code:config?.keycodes || [104, 105, 106, 107], mod:config?.modifiers || [0, 0, 0, 0],
    mic:mic?.muted || mic?.db <= -128 ? 2 : mic?.active ? 1 : 0,
    source:[0, 1, 2, 3].map(i=>mix && mix[i * 5] < 6 ? mix[i * 5] : config?.sound ?? 2), level:[0, 1, 2, 3].map(i=>mix ? mix[i * 5 + 1] : 100)};
}
if (typeof module === "object" && module.exports) module.exports = {knScreenDefaults, knScreenTextIssue, knScreenIssue, knScreenCommands, knScreenColor, knScreenView};
else window.KeyNestScreen = (()=>{
  const $ = id=>document.getElementById(id), svgNS = "http://www.w3.org/2000/svg";
  const layoutNames = ["按鍵提示", "會議狀態", "彈奏混音", "桌面留言牌", "AI 用量 Codex", "AI 用量 Claude", "AI 用量並排"], demoStyles = [0, 1, 2].map(knScreenDefaults);
  let hooks = null, context = {online:false, demo:false, latest:null, bank:0, writing:false};
  let saved = null, draft = null, owner = null, loading = false, failed = false, saving = false;
  const dirty = ()=>!!draft && JSON.stringify(draft) !== JSON.stringify(saved);
  const supported = ()=>context.online && (context.demo || context.latest?.firmware?.screen === 1);

  async function request(body) {
    const response = await window.PCB2Transport.fetch("/api/screen", {method:body ? "POST" : "GET", headers:body ? {"Content-Type":"application/json", "X-PCB2-Control":"1"} : {},
      body:body ? JSON.stringify(body) : undefined, signal:AbortSignal.timeout(5000)});
    const result = await response.json();
    if (!response.ok) throw Object.assign(new Error(result.error || "鍵盤沒有接受這次設定。"), {status:response.status});
    return result;
  }
  function message(text, error = false) { $("sc-status").textContent = text; $("sc-status").classList.toggle("error", error); }
  let drawn = "";
  function draw() {
    const svg = $("sc-preview"), nodes = [];
    const add = (tag, attributes, text)=>{ const node = document.createElementNS(svgNS, tag); for (const [key, value] of Object.entries(attributes)) node.setAttribute(key, value); if (text !== undefined) node.textContent = text; nodes.push(node); };
    const view = knScreenView(draft, context.demo ? null : context.latest, context.bank);
    let dim = 100; const words = [], usage = draft.layout >= KN_LAYOUT.USAGE;
    const commands = usage ? knUsagePreview(draft) : knScreenCommands(view), key = commands.join();
    if (key === drawn) return; // The usage page has about two thousand parts, and the state arrives often.
    drawn = key;
    if (usage) words.push("數字是範例");
    for (const command of commands) {
      if (command.startsWith("dim=")) { dim = Number(command.slice(4)); continue; }
      const n = command.slice(command.indexOf(" ") + 1).split(",");
      if (command.startsWith("cls")) add("rect", {x:0, y:0, width:480, height:272, fill:knScreenColor(Number(n[0]))});
      else if (command.startsWith("fill")) add("rect", {x:n[0], y:n[1], width:n[2], height:n[3], fill:knScreenColor(Number(n[4]))});
      else {
        const [x, y, w, h] = n.slice(0, 4).map(Number), align = Number(n[7]), value = command.slice(command.indexOf('"') + 1, -1);
        add("rect", {x, y, width:w, height:h, fill:knScreenColor(Number(n[6]))});
        add("text", {x:align === 1 ? x + w / 2 : align === 2 ? x + w : x, y:y + h / 2, fill:knScreenColor(Number(n[5])), "text-anchor":["start", "middle", "end"][align],
          "dominant-baseline":"central", "font-size":20, "font-family":"Consolas,Menlo,monospace"}, value);
        words.push(value.trim());
      }
    }
    add("rect", {x:0, y:0, width:480, height:272, fill:"#000", opacity:((100 - dim) * .0075).toFixed(3)});
    svg.replaceChildren(...nodes);
    svg.setAttribute("aria-label", `螢幕預覽，${layoutNames[draft.layout]}：${words.join("、")}`);
  }
  function fillForm() {
    for (const input of document.getElementsByName("sc-layout")) input.checked = Number(input.value) === Math.min(KN_LAYOUT.USAGE, draft.layout);
    for (const input of document.getElementsByName("sc-usage-page")) input.checked = Number(input.value) === Math.max(KN_LAYOUT.USAGE, draft.layout);
    for (const input of document.getElementsByName("sc-theme")) input.checked = Number(input.value) === draft.theme;
    for (const input of document.querySelectorAll("[data-sc-show]")) input.checked = !!(draft.show & Number(input.dataset.scShow));
    draft.names.forEach((name, i)=>$("sc-name-" + i).value = name);
    $("sc-note").value = draft.note; $("sc-dim").value = draft.dim;
  }
  function render() {
    const active = supported() && !!draft, issue = active ? knScreenIssue(draft) : "", changed = dirty();
    $("sc-fields").disabled = !active || saving || context.writing;
    $("sc-error").textContent = issue; $("sc-error").hidden = !issue;
    $("sc-save").disabled = !active || !changed || !!issue || saving || context.writing;
    $("sc-reset").disabled = !active || !changed || saving;
    $("sc-save").textContent = saving ? "正在儲存…" : "儲存螢幕設定";
    const seen = context.latest?.firmware?.cn4_page0;
    $("sc-online").textContent = context.demo ? "展示模式" : seen ? "螢幕已連線" : "沒有偵測到螢幕";
    $("sc-online").dataset.live = String(!!seen);
    $("sc-offline-note").hidden = context.demo || !!seen;
    if (!active) return;
    $("sc-title").textContent = "「" + ["日常", "會議", "影音"][context.bank] + "」情境的螢幕";
    $("sc-dim-value").textContent = draft.dim + "%";
    $("sc-names").hidden = draft.layout !== KN_LAYOUT.KEYS; $("sc-note-row").hidden = draft.layout !== KN_LAYOUT.NOTE;
    $("sc-mic-help").hidden = draft.layout !== KN_LAYOUT.MIC; $("sc-mix-help").hidden = draft.layout !== KN_LAYOUT.MIX;
    const usage = draft.layout >= KN_LAYOUT.USAGE;
    $("sc-usage-help").hidden = !usage; $("sc-usage-option").hidden = !context.demo && !(context.latest?.firmware?.usage >= 3);
    $("sc-show-group").hidden = usage;
    const automatic = knScreenView({...draft, names:["", "", "", ""]}, context.demo ? null : context.latest, context.bank);
    draft.names.forEach((_, i)=>$("sc-name-" + i).placeholder = knScreenLabel(automatic, i));
    if (!issue) draw();
  }
  function adopt(style, profile) {
    const {layout, theme, dim, show, names, note} = style;
    saved = {layout, theme, dim, show, names:[...names], note}; draft = structuredClone(saved); owner = profile; fillForm();
  }
  async function load() {
    if (context.demo) { adopt(demoStyles[context.bank], context.bank); return; }
    loading = true;
    try {
      const style = await request();
      if (knScreenIssue(style)) throw new Error("鍵盤回報的螢幕設定不完整。");
      if (style.profile === context.bank) { adopt(style, style.profile); message("目前設定已保存在鍵盤。"); }
    } catch (error) { failed = true; message("無法讀取螢幕設定，請重新連接鍵盤。" + error.message, true); }
    finally { loading = false; }
    // A profile mismatch waits for the next state poll instead of reading in a tight loop.
    if (draft || failed) hooks.changed();
  }
  function update(next) {
    context = next;
    const tab = $("tab-screen"), show = supported();
    tab.hidden = !show;
    // Stay on this page while offline, but not with a keyboard that has no screen settings.
    if (!show && context.online) {
      if (dirty()) hooks.toast("這把鍵盤不支援螢幕設定，尚未儲存的螢幕修改沒有套用。", true);
      saved = draft = owner = null; failed = false;
      if (tab.getAttribute("aria-selected") === "true") hooks.leave();
    }
    if (!context.online) { failed = false; if (!dirty()) { saved = draft = owner = null; } }
    // SW2 can change the profile while the page is disconnected.
    if (show && owner !== null && owner !== context.bank) {
      if (dirty()) hooks.toast("情境已改變，尚未儲存的螢幕修改沒有套用。", true);
      saved = draft = owner = null; failed = false;
    }
    if (show && !draft && !loading && !failed) void load();
    render();
  }
  function edited() {
    const layout = Number(document.querySelector("[name=sc-layout]:checked").value);
    draft = {layout:layout === KN_LAYOUT.USAGE ? Number(document.querySelector("[name=sc-usage-page]:checked").value) : layout, theme:Number(document.querySelector("[name=sc-theme]:checked").value),
      dim:Number($("sc-dim").value), show:[...document.querySelectorAll("[data-sc-show]")].reduce((sum, input)=>sum | (input.checked ? Number(input.dataset.scShow) : 0), 0),
      names:[0, 1, 2, 3].map(i=>$("sc-name-" + i).value), note:$("sc-note").value};
    message(dirty() ? "有尚未儲存的螢幕設定。" : "目前設定已保存在鍵盤。"); hooks.changed();
  }
  async function save() {
    if (saving || !dirty() || knScreenIssue(draft)) return;
    const sent = structuredClone(draft), profile = owner;
    saving = true; hooks.changed();
    try {
      if (context.demo) demoStyles[profile] = structuredClone(sent);
      else await request({profile, ...sent});
      saved = sent; message(context.demo ? "展示模式 · 設定只保留在本頁。" : "已儲存到鍵盤，螢幕會立即更新。");
    } catch (error) {
      message(error.status === 409 ? "鍵盤正在錄音或情境已改變，請稍後再儲存。" : "儲存失敗，修改仍保留在這裡。" + error.message, true);
    } finally { saving = false; hooks.changed(); }
  }
  const prompt = ()=>knUsagePrompt(new URL("usage-feed.pyz", location.href).href);
  async function copyPrompt() {
    let done = false;
    try { await navigator.clipboard.writeText(prompt()); done = true; } catch { $("sc-usage-prompt").parentElement.open = true; }
    $("sc-usage-copied").textContent = done ? "已複製，請貼到 Codex 或 Claude Code。" : "無法自動複製，請選取下面的文字。";
  }
  function init(callbacks) {
    hooks = callbacks;
    $("sc-usage-prompt").textContent = prompt();
    $("sc-usage-copy").addEventListener("click", ()=>void copyPrompt());
    $("sc-fields").addEventListener("input", edited);
    $("sc-save").addEventListener("click", ()=>void save());
    $("sc-reset").addEventListener("click", ()=>{ draft = structuredClone(saved); fillForm(); message("已放棄修改。"); hooks.changed(); });
  }
  return {init, update, get dirty() { return dirty(); }, get saving() { return saving; }};
})();
