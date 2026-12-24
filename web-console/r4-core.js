// First install, compatible overwrite and explicit factory reinstall. The old PCB2 updater never receives an R4 image.
"use strict";
(function(root) {
  const size = 8 * 1024 * 1024;
  // esptool's SPI_FLASH_MD5 response for 8 MiB of erased (0xff) flash.
  const erased = "316cad424069d1cae53626baf766affa";
  const images = [
    ["firmware", 0x10000, 1044480, "d356cd50e00c979417044945fed04f6a6533af89ed0de2c2117c12d0b64564c1"],
    ["partitions", 0x8000, 3072, "04892c488e68ae0bf14c6139b74cf2e687949960fb9b7d46c0bf70916f2bb3a6"],
    ["bootloader", 0, 21376, "d4f5b16e6b23cf98a31b296832d563dacb9ac962c3e746e1228ce19b0bda2377"]
  ];
  function ensure(ok, message) { if (!ok) throw new Error(message); }
  async function hash(data) {
    const digest = await crypto.subtle.digest("SHA-256",data);
    return Array.from(new Uint8Array(digest),v=>v.toString(16).padStart(2,"0")).join("");
  }
  async function validate(data, i) {
    const [name,,length,sha] = images[i];
    ensure(data instanceof Uint8Array && data.length===length && await hash(data)===sha,
      name+" 檔案校驗失敗，請重新載入頁面。");
    if (name!=="partitions") {
      ensure(data[0]===0xe9 && data[12]===9 && data[13]===0 && (data[3]>>4)===3,"映像不適用於 ESP32-S3 8 MB。");
    }
    if (name==="firmware") {
      const field=off=>new TextDecoder().decode(data.slice(off,off+32)).split("\0")[0];
      ensure(field(48)==="keynest-v21" && field(80)==="keynest_r4_v8","板型或版本不符。");
    }
    return data;
  }
  async function download(get=fetch) {
    return Promise.all(images.map(async ([name],i)=>{
      const response=await get("./r4-v21-"+name+".bin",{cache:"no-store",signal:AbortSignal.timeout(30000)});
      ensure(response.ok,"無法下載 "+name+"，請檢查網路後重試。");
      return validate(new Uint8Array(await response.arrayBuffer()),i);
    }));
  }
  class Session {
    constructor(library,progress=()=>{}) {
      this.lib=library;
      this.progress=progress;
      this.ready=false;
      this.started=false;
      this.verified=false;
    }
    async probe() {
      const loader=this.loader;
      ensure(loader.chip?.CHIP_NAME==="ESP32-S3","晶片不符，只支援 ESP32-S3。");
      ensure(loader.IS_STUB && !loader.secureDownloadMode,"無法使用標準燒錄模式，請按 BOOT 和 RESET 重新進入。");
      const info=await loader.getSecurityInfo();
      ensure(info?.chipId===9 && info.flashCryptCnt===0 && info.parsedFlags?.SECURE_BOOT_EN===false &&
        info.parsedFlags.SECURE_DOWNLOAD_ENABLE===false,"無法確認裝置安全設定，已停止。");
      ensure(await loader.detectFlashSize()==="8MB","容量不符，只接受 8 MB。原版 4 MB 請回控制台更新。");
      this.progress("probe");
      return this.digest(0,size);
    }
    async digest(address,bytes) {
      const result=await this.loader.flashMd5sum(address,bytes);
      ensure(typeof result==="string" && /^[0-9a-f]{32}$/i.test(result),"無法核對 Flash 狀態，請重新進入下載模式。");
      return result.toLowerCase();
    }
    async compatible() {
      const table=await this.loader.readFlash(0x8000,3072);
      ensure(table?.length===3072,"分割表讀取失敗，請重新連接。");
      if(await hash(table)!==images[1][3]) return false;
      const app=await this.loader.readFlash(0x10000,256);
      ensure(app?.length===256,"程式標頭讀取失敗，請重新連接。");
      const view=new DataView(app.buffer,app.byteOffset,app.byteLength);
      const project=new TextDecoder().decode(app.slice(80,112)).split("\0")[0];
      return app[0]===0xe9 && view.getUint16(12,true)===9 && view.getUint32(32,true)===0xabcd5432 &&
        ["keynest_r4_v8","pcb2_keypad"].includes(project);
    }
    async userData() {
      // NVS + PHY, then recordings, sounds and the remaining reserved flash.
      return [await this.digest(0x9000,0x7000),await this.digest(0x210000,size-0x210000)];
    }
    async inspect(port) {
      ensure(!this.transport && !this.started,"請先結束前一個連線。");
      const id=port.getInfo();
      ensure(id.usbVendorId===0x303a && id.usbProductId===0x1001,"請選擇下載模式的 ESP32-S3。");
      try {
        const rom=typeof module==="object" && module.exports?require("./rom-connect.js"):root.KeyNestROM;
        if(!rom)throw new Error("USB 連線工具尚未載入。請重新整理此頁再試。");
        await rom.connect(this,this.lib,port);
        return await this.inspectConnected();
      } catch (e) {await this.close();throw e;}
    }
    async inspectConnected(){
        this.snapshot=await this.probe();
        this.kind=this.snapshot===erased ? "blank" : await this.compatible() ? "keynest" : "other";
        this.ready=true;
        return this.kind;
    }
    async install(files,confirmed,mode="blank",eraseConsent=false) {
      ensure(this.ready && !this.started && confirmed===true,"請先檢查裝置並確認板型。");
      const wipe=mode==="erase" && eraseConsent===true && ["keynest","other"].includes(this.kind);
      const keep=mode==="keep" && this.kind==="keynest";
      ensure(wipe || keep || mode==="blank" && this.kind==="blank","未確認有效的燒錄方式，未寫入資料。");
      this.ready=false;
      try {
        ensure(files?.length===3,"燒錄需要三份映像。");
        const fileArray=await Promise.all(images.map(async ([,address],i)=>({
          address, data:await validate(files[i].slice(),i)
        })));
        ensure(await this.probe()===this.snapshot,"Flash 內容已改變，請重新檢查裝置。");
        if (keep) ensure(await this.compatible(),"分割表或程式已變更，未寫入。");
        const before=keep ? await this.userData() : null;
        if(wipe) {
          this.progress("erase");
          this.started=true;
          await this.loader.eraseFlash();
          ensure(await this.digest(0,size)===erased,"清除後校驗失敗，未繼續寫入。");
        }
        // Always keep eraseAll false in the per-image loop. Erase at most once.
        this.started=true;
        const total=images.reduce((sum,a)=>sum+a[2],0);
        let done=0;
        for (const [i,file] of fileArray.entries()) {
          const [name,address,length,sha]=images[i];
          this.progress(name,Math.floor(100*done/total));
          await this.loader.writeFlash({fileArray:[file],flashMode:"keep",flashFreq:"keep",flashSize:"keep",
            eraseAll:false,compress:true,reportProgress:(_,sent,count)=>{
              if(count) this.progress(name,Math.min(99,Math.floor(100*(done+length*sent/count)/total)));
            }});
          this.progress("verify",i);
          const data=await this.loader.readFlash(address,length);
          ensure(data.length===length && await hash(data)===sha,name+" 寫入後讀回校驗失敗，請保留現況。");
          done+=length;
        }
        if (keep) {
          this.progress("preserve");
          const after=await this.userData();
          ensure(before.every((v,i)=>v===after[i]),"設定或音檔區校驗不一致，請保留板子現況。");
        }
        this.verified=true;
        try {
          await this.loader.writeReg(0x6000812c,0,1);
          await this.loader.after("custom_reset",false,"D0|R1|W200|R0");
          return true;
        } catch {return false;}
      } finally { await this.close(); }
    }
    async close() {
      this.ready=false;
      if (this.transport) {
        try {await this.transport.disconnect();}
        catch(e) {if(this.transport.device?.readable || this.transport.device?.writable) throw e;}
      }
      this.loader=null;
      this.transport=null;
    }
  }
  const api={download,Session};
  if(typeof module==="object" && module.exports) module.exports=api;
  else root.KeyNestR4=api;
})(globalThis);
