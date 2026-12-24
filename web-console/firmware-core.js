"use strict";
// Board identity and app-only flashing rules. All device I/O is injected for tests.
(function(root) {
  const BOARD = "keynest-pcb2-s3", PROJECT = "pcb2_keypad", OFFSET = 0x10000, APP_SIZE = 0x200000;
  function requireValue(condition, message) { if (!condition) throw new Error(message); }
  const hex = bytes => [...new Uint8Array(bytes)].map(b=>b.toString(16).padStart(2,"0")).join("");
  async function sha256(bytes) { return hex(await globalThis.crypto.subtle.digest("SHA-256", bytes)); }
  function imageIdentity(bytes) {
    requireValue(bytes instanceof Uint8Array && bytes.length >= 256, "韌體標頭不完整，未進行燒錄。");
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    requireValue(bytes[0] === 0xe9 && view.getUint16(12,true) === 9 && view.getUint32(32,true) === 0xabcd5432,
      "不是支援的 ESP32-S3 應用程式，未進行燒錄。");
    const text = offset => new TextDecoder().decode(bytes.subarray(offset,offset+32)).split("\0")[0];
    const identity = {version:text(48), project:text(80)};
    requireValue(identity.project === PROJECT, "這個裝置／韌體不是 KeyNest 專案，未進行燒錄。");
    return identity;
  }
  function validateRelease(value) {
    requireValue(value?.schema === 1 && value.board === BOARD && value.project === PROJECT && value.target === "esp32s3" &&
      /^keynest-v[1-9][0-9]*$/.test(value.version) && value.flash_size === "4MB" &&
      value.image?.path === "firmware.bin" && value.image.offset === OFFSET &&
      Number.isSafeInteger(value.image.bytes) && value.image.bytes >= 256 && value.image.bytes <= APP_SIZE && value.image.bytes % 4 === 0 &&
      /^[a-f0-9]{64}$/.test(value.image.sha256) && /^[a-f0-9]{32}$/.test(value.image.md5) &&
      value.partition?.bytes === 3072 && /^[a-f0-9]{64}$/.test(value.partition.sha256), "更新清單不適用這塊 KeyNest，請重新檢查更新。");
    return value;
  }
  async function validateImage(bytes, release) {
    validateRelease(release);
    requireValue(bytes.length === release.image.bytes && await sha256(bytes) === release.image.sha256,
      "下載的韌體校驗失敗，請重新檢查更新；尚未寫入板子。");
    requireValue((bytes[3]>>4)===2,"映像不是原版 4 MB，未進行燒錄。");
    const identity = imageIdentity(bytes);
    requireValue(identity.version === release.version, "韌體版本與更新清單不符，尚未寫入板子。");
    return identity;
  }
  function runtimeIdentity(state) {
    if (state?.device !== "PCB2 Keypad" || !state.config || !state.recording) return null;
    if (state.firmware && (state.firmware.board !== BOARD || state.firmware.project !== PROJECT || state.firmware.target !== "esp32s3")) return null;
    return {name:"KeyNest", version:state.firmware?.version || null};
  }
  function updateStatus(identity, release) {
    if (!release) return "unavailable";
    if (!identity) return "offline";
    const current = /^keynest-v([1-9][0-9]*)$/.exec(identity.version || "");
    if (!current) return "unknown";
    const latest = Number(release.version.slice(9)), version = Number(current[1]);
    return version < latest ? "available" : version === latest ? "current" : "newer";
  }
  class FlashSession {
    constructor({library, progress = ()=>{}}) { this.library=library; this.progress=progress; this.transport=null; this.loader=null; this.identity=null; this.release=null; }
    async inspect(port, release) {
      requireValue(!this.transport, "請先結束上一個更新連線。"); validateRelease(release);
      const info=port.getInfo(); requireValue(info.usbVendorId===0x303a && info.usbProductId===0x1001,
        "請選擇更新模式的 ESP32-S3；先將 KeyNest 切換至更新模式。");
      try {
        const rom=typeof module==="object" && module.exports?require("./rom-connect.js"):root.KeyNestROM;
        if(!rom)throw new Error("USB 連線工具尚未載入。請重新整理此頁再試。");
        await rom.connect(this,this.library,port);
        return await this.inspectConnected(release);
      } catch(error) { await this.close(); throw error; }
    }
    async inspectConnected(release){
        requireValue(this.loader.chip?.CHIP_NAME === "ESP32-S3", "晶片不是 ESP32-S3，已停止更新。");
        requireValue(await this.loader.detectFlashSize() === "4MB", "Flash 容量與這塊 KeyNest 不符，已停止更新。");
        const partition=await this.loader.readFlash(0x8000,release.partition.bytes);
        requireValue(await sha256(partition) === release.partition.sha256,
          "分割區與 KeyNest v9 以後的配置不同。請使用專案更新工具處理，網頁不會覆寫分割區。");
        this.identity=imageIdentity(await this.loader.readFlash(OFFSET,256)); this.release=release;
        return this.identity;
    }
    async flash(bytes) {
      requireValue(this.identity && this.loader && this.release, "請先辨識 KeyNest，再開始燒錄。");
      try {
        await validateImage(bytes,this.release);
        this.progress("preserve",0);
        const before=await this.preservedHashes();
        this.progress("write",0);
        await this.loader.writeFlash({fileArray:[{data:bytes,address:OFFSET}],flashMode:"keep",flashFreq:"keep",flashSize:"keep",
          eraseAll:false,compress:true,reportProgress:(_i,written,total)=>this.progress("write",Math.floor(written/total*100))});
        this.progress("verify",0);
        requireValue((await this.loader.flashMd5sum(OFFSET,bytes.length)).toLowerCase() === this.release.image.md5,
          "板上的韌體校驗未通過。請保持 USB 連接，重新選擇更新裝置後再燒錄。");
        const after=await this.preservedHashes();
        requireValue(before.every((hash,i)=>hash===after[i]), "資料區校驗不同，請保留板子現況並聯絡維護者。");
        this.progress("verify",100);
        let restarted=true;
        try { await this.restart(); } catch { restarted=false; }
        return {version:this.release.version,verified:true,preserved:true,restarted};
      } finally { await this.close(); }
    }
    async preservedHashes() {
      const hashes=[await this.loader.flashMd5sum(0,0x10000),await this.loader.flashMd5sum(0x210000,0x180000)];
      requireValue(hashes.every(hash=>typeof hash==="string"&&/^[a-f0-9]{32}$/i.test(hash)),"資料區校驗回應不正確，已停止更新。");
      return hashes.map(hash=>hash.toLowerCase());
    }
    async restart() {
      requireValue(this.identity && this.loader?.chip?.CHIP_NAME === "ESP32-S3", "尚未辨識 KeyNest，不能重啟。");
      // Match Espressif's ESP32-S3 hard_reset: clear only FORCE_DOWNLOAD_BOOT.
      // The app sets this RTC bit when entering ROM; otherwise a reset can stay in ROM.
      await this.loader.writeReg(0x6000812c,0,1);
      await this.loader.after("custom_reset",false,"D0|R1|W200|R0");
    }
    async close({restart=false}={}) {
      const transport=this.transport, known=!!this.identity;
      if (restart && known) try { await this.restart(); } catch {}
      if (transport) try { await transport.disconnect(); } catch(error) {
        if (!transport.device || transport.device.readable || transport.device.writable) throw error;
      }
      this.transport=null; this.loader=null; this.identity=null; this.release=null;
    }
  }
  const api={BOARD,PROJECT,OFFSET,APP_SIZE,sha256,imageIdentity,validateRelease,validateImage,runtimeIdentity,updateStatus,FlashSession};
  if(typeof module==="object"&&module.exports)module.exports=api;else root.KeyNestFirmware=api;
})(typeof window!=="undefined"?window:globalThis);
