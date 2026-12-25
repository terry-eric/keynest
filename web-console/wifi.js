// The keyboard sets its own clock over Wi-Fi. Functions first, then the panel on the program library page.
const KnWifi = (()=>{
  const CHANGES = 8, DAY = 86400, seconds = date=>-date.getTimezoneOffset() * 60;
  // The keyboard knows no time zones. It gets the offset of this computer and the coming changes to and from summer time.
  function zone(from = Date.now(), offsetAt = seconds) {
    const at = t=>offsetAt(new Date(t * 1000)), start = Math.floor(from / 1000), changes = [], offset = at(start);
    for (let t = start, now = offset; t < start + 6 * 366 * DAY && changes.length < CHANGES;) {
      let low = t, high = t + 7 * DAY;
      const later = at(high);
      if (later !== now) {
        while (high - low > 1) { const middle = Math.floor((low + high) / 2); if (at(middle) === now) low = middle; else high = middle; }
        now = at(high); changes.push([high, now]);
      }
      t = high;
    }
    return {offset, changes};
  }
  // Does the keyboard still know everything that this computer knows?
  function current(stored, fresh = zone(), from = Date.now()) {
    if (!stored) return true;
    const now = from / 1000, past = stored.changes.filter(c=>c[0] <= now);
    return JSON.stringify({offset:past.length ? past.at(-1)[1] : stored.offset, changes:stored.changes.filter(c=>c[0] > now)}) === JSON.stringify(fresh);
  }
  function issue(ssid, password, lock = 1) {
    if (!ssid) return "請選擇或輸入 Wi‑Fi 名稱。";
    if (new TextEncoder().encode(ssid).length > 32 || /[\x00-\x1f\x7f]/.test(ssid)) return "這個 Wi‑Fi 名稱太長，或含有不能用的字元。";
    if (lock === 2) return "這種需要帳號登入的 Wi‑Fi 不能用，請選家用的 Wi‑Fi 或手機熱點。";
    if (!password) return lock === 1 ? "請輸入密碼。" : "";
    if (/[^\x20-\x7e]/.test(password)) return "密碼只能有英文、數字和符號。";
    if (password.length < 8 || password.length > 64 || password.length === 64 && /[^0-9a-f]/i.test(password)) return "Wi‑Fi 密碼是 8 到 63 個字。";
    return "";
  }
  function trouble(result, name) {
    return {missing:`找不到「${name}」。鍵盤只能用 2.4 GHz 的 Wi‑Fi，請確認名稱，或離分享器近一點再試。`,
      password:`連不上「${name}」，密碼可能不對。`,
      address:`連上了「${name}」，但沒有拿到網路位址，請檢查分享器。`,
      time:`連上了「${name}」，但拿不到時間。這個網路可能要先登入網頁，或擋住了對時。`,
      failed:`「${name}」連線失敗，請再試一次。`}[result] || "";
  }
  function ago(value) { return value < 60 ? "剛剛" : value < 3600 ? `${Math.floor(value / 60)} 分鐘前` : value < 2 * DAY ? `${Math.floor(value / 3600)} 小時前` : `${Math.floor(value / DAY)} 天前`; }
  function valid(info) {
    return !!info && ["idle", "scan", "join", "time"].includes(info.step) && typeof info.ssid === "string" && typeof info.synced === "number" && Array.isArray(info.networks) &&
      info.networks.every(n=>typeof n.ssid === "string" && [0, 1, 2].includes(n.lock)) && (!info.zone || Array.isArray(info.zone.changes));
  }

  function attach({request, changed, synced, demo}) {
    const $ = id=>document.getElementById(id), OTHER = "\n", rest = ms=>new Promise(done=>setTimeout(done, ms));
    let info = null, acting = "", trying = "", failure = "", open = false, listed = "";
    const network = ()=>info?.networks.find(n=>n.ssid === $("sh-wifi-name").value), other = ()=>$("sh-wifi-name").value === OTHER;
    const chosen = ()=>other() ? $("sh-wifi-other").value : $("sh-wifi-name").value, lock = ()=>other() ? $("sh-wifi-password").value ? 1 : 0 : network()?.lock ?? 1;
    const pretend = {step:"idle", result:"none", ssid:"", synced:-1, scans:0, networks:[]};
    async function read() {
      const next = demo() ? structuredClone(pretend) : await request("/api/wifi");
      if (!valid(next)) throw new Error("鍵盤回報的 Wi‑Fi 狀態不完整。");
      info = next;
    }
    async function load() {
      try {
        await read();
        const fresh = zone();
        if (info.ssid && !demo() && info.step === "idle" && !current(info.zone, fresh)) await request("/api/wifi/zone", fresh);
      } catch { info = null; }
      changed();
    }
    // Starts a job on the keyboard and follows it to the end.
    async function act(kind, path, body, name = "") {
      if (acting) return false;
      acting = kind; trying = name; failure = ""; changed();
      try {
        if (demo()) {
          await rest(700);
          if (kind === "scan") { pretend.networks = [{ssid:"示範的 Wi‑Fi", rssi:-48, lock:1}, {ssid:"Guest", rssi:-70, lock:0}]; pretend.scans++; }
          else if (kind === "forget") Object.assign(pretend, {ssid:"", synced:-1, result:"none"});
          else Object.assign(pretend, {ssid:name, synced:0, result:"ok"});
          await read();
        } else {
          await request(path, body);
          const end = performance.now() + 60000;
          do { await rest(kind === "forget" ? 0 : 600); await read(); changed(); } while (info.step !== "idle" && performance.now() < end);
          if (info.step !== "idle") throw new Error("鍵盤太久沒有完成，請再試一次。");
        }
        if (kind === "scan" && !info.networks.length) failure = "沒有找到 Wi‑Fi。鍵盤只能用 2.4 GHz 的 Wi‑Fi，也可以自己輸入名稱。";
        if (kind === "join" || kind === "sync") failure = trouble(info.result, name);
        return !failure;
      } catch (error) { failure = error.status === 409 ? "鍵盤正在忙（錄音、通話或上一次連線），請過幾秒再試。" : error.message; return false; }
      finally { acting = ""; if (!info) failure = ""; changed(); } // Unplugged: another page state tells it.
    }
    function fill() {
      const key = JSON.stringify([info.networks, info.scans]);
      if (key === listed) return; // Rebuilding would close an open list.
      listed = key;
      const select = $("sh-wifi-name"), value = other() && !$("sh-wifi-other").value ? "" : select.value; // The strongest first, unless something is chosen.
      select.replaceChildren(...info.networks.map(n=>new Option(n.ssid + (n.lock === 2 ? "（要帳號，不能用）" : n.lock ? "" : "（沒有密碼）") + (n.rssi < -78 ? " · 訊號弱" : ""), n.ssid)), new Option("其他（自己輸入名稱）", OTHER));
      select.value = [...select.options].some(o=>o.value === value) && value ? value : select.options[0].value;
    }
    function state() {
      if (acting === "scan") return "正在搜尋附近的 Wi‑Fi，大約 3 秒…";
      if (acting === "forget") return "正在忘記…";
      if (acting) return info?.step === "time" ? `已連上「${trying}」，正在取得時間…` : `正在連線「${trying}」，最多半分鐘…`;
      if (!info?.ssid) return "還沒有設定 Wi‑Fi。";
      return `會用 Wi‑Fi「${info.ssid}」自動對時` + (info.synced >= 0 ? `，上次對時：${ago(info.synced)}。` : info.result === "none" ? "。" : "，但這次開機還沒成功。") + (info.synced < 0 && !failure ? trouble(info.result, info.ssid) : "");
    }
    function render(ready, capable) {
      $("sh-wifi").hidden = $("sh-wifi-state").hidden = $("sh-wifi-why").hidden = ready && !capable;
      $("sh-wifi-old").hidden = !ready || capable;
      if (ready && capable && info) fill();
      const idle = ready && capable && !!info && !acting;
      $("sh-wifi-state").textContent = ready && capable ? state() : "";
      $("sh-wifi").disabled = !idle; $("sh-wifi-scan").textContent = open ? "重新搜尋" : info?.ssid ? "換一個 Wi‑Fi" : "搜尋附近的 Wi‑Fi";
      $("sh-wifi-sync").hidden = $("sh-wifi-forget").hidden = !info?.ssid;
      $("sh-wifi-form").hidden = !open; $("sh-wifi-other-label").hidden = !other(); $("sh-wifi-password-label").hidden = $("sh-wifi-peek-label").hidden = !other() && lock() !== 1;
      $("sh-wifi-error").textContent = failure; $("sh-wifi-error").hidden = !failure;
    }
    const clean = ()=>{ $("sh-wifi-password").value = ""; $("sh-wifi-peek").checked = false; $("sh-wifi-password").type = "password"; };
    function init() {
      $("sh-wifi-scan").onclick = async()=>{ await act("scan", "/api/wifi/scan", {}); if (info) { open = true; changed(); } };
      $("sh-wifi-sync").onclick = async()=>{ if (await act("sync", "/api/wifi/sync", {}, info.ssid)) synced(); };
      $("sh-wifi-forget").onclick = async()=>{ if (await act("forget", "/api/wifi/forget", {})) { open = false; clean(); changed(); } };
      $("sh-wifi-peek").onchange = ()=>{ $("sh-wifi-password").type = $("sh-wifi-peek").checked ? "text" : "password"; };
      $("sh-wifi-name").onchange = ()=>{ failure = ""; clean(); changed(); };
      $("sh-wifi-password").onkeydown = e=>{ if (e.key === "Enter") { e.preventDefault(); $("sh-wifi-join").click(); } };
      $("sh-wifi-join").onclick = async()=>{
        const ssid = chosen(), password = lock() ? $("sh-wifi-password").value : "";
        failure = issue(ssid, password, lock());
        if (failure) return changed();
        if (await act("join", "/api/wifi", {ssid, password, zone:zone()}, ssid)) { open = false; clean(); synced(); changed(); }
      };
    }
    function forget() { info = null; open = false; failure = ""; listed = ""; clean(); }
    return {init, load, render, forget, known:()=>!!info, name:()=>info?.ssid || ""};
  }
  return {zone, current, issue, trouble, ago, valid, attach};
})();
if (typeof module === "object" && module.exports) module.exports = KnWifi;
