"use strict";
// Shared one-click updater. The manual recovery paths remain independent.
(function(root){
  const pause=ms=>new Promise(r=>setTimeout(r,ms));
  const names={4:"PCB2 · 4 MB",8:"R4 · 8 MB",0:"PCB2 / R4"};
  const project={4:"pcb2_keypad",8:"keynest_r4_v8"};
  // The two boards are released separately. Keep each number equal to its published image.
  const latest={4:18,8:24};
  const news={
    4:"v18 可混搭鋼琴和上傳音檔，分鍵調整音量、音高、延音與殘響。",
    8:"v24 節日自動播放主題畫面，也能換成自己的影片。可用按鍵調整音量、燈光和麥克風。",
    0:"原版 PCB2 為 v18，R4 為 v24，連接後自動選擇對應版本。"
  };
  const action=size=>"一鍵燒錄"+(size?" v"+latest[size]:"最新版");
  const empty4="2b7a70fa59f8173635bcbe956bad56c6";
  const filters=[0x4005,0x4015,0x1001].map(usbProductId=>({usbProductId,usbVendorId:0x303a}));
  function check(ok,message){if(!ok)throw new Error(message);}
  function pid(p){
    const info=p?.getInfo();
    return info?.usbVendorId===0x303a && p.connected!==false?info.usbProductId:0;
  }
  const isRom=p=>pid(p)===0x1001;
  const isApp=p=>[0x4005,0x4015].includes(pid(p));
  function board(s){
    const fw=s?.firmware;
    if(fw?.target!=="esp32s3")return 0;
    if(fw.board==="keynest-pcb2-s3" && fw.project===project[4])return 4;
    if(fw.board==="keynest-r4-v8-n8r2" && fw.project===project[8])return 8;
    return 0;
  }
  function validateRuntime(s,target){
    check(s?.device==="PCB2 Keypad" && s.config && s.recording && s.usb_auto_download===true,
      "目前韌體未回報自動下載功能。請選可用的 ESP32-S3 下載埠，或改用下方救援。");
    const size=board(s);
    const current=/^keynest-v(\d+)(?:-|$)/.exec(s.firmware?.version);
    check(!s.firmware || size,"無法確認板型，未要求重啟。");
    check(!current||Number(current[1])<=latest[size],"板上韌體較新，已停止降版。");
    check(!target || !size || size===target,"已連接的是 "+names[size]+"。請開啟對應板型的更新頁。");
    check(!s.dirty&&!s.keys&&!s.macros?.busy&&!s.custom_sound?.uploading&&!s.recording.mounting&&!s.recording.downloading&&
      [0,4].includes(s.recording.state),"請儲存設定、放開按鍵並停止錄音或檔案傳輸，再重試。");
    return size;
  }
  async function get(path){
    const response=await fetch(path,{cache:"no-store",signal:AbortSignal.timeout(30000)});
    check(response.ok,"韌體下載失敗。請檢查網路後重試。");
    return response;
  }
  async function binary(path){return new Uint8Array(await (await get(path)).arrayBuffer());}
  async function bundle(size){
    if(size===8)return root.KeyNestR4.download();
    const core=root.KeyNestFirmware;
    const release=core.validateRelease(await (await get("./firmware-release.json")).json());
    check(release.version==="keynest-v"+latest[4],"版本清單已變更，請重新整理頁面。");
    const app=await binary("./"+release.image.path);
    await core.validateImage(app,release);
    return {release,app};
  }
  async function factory4(link,data,progress,begin){
    const core=root.KeyNestFirmware;
    const [table,boot]=await Promise.all([binary("./pcb2-v18-partitions.bin"),binary("./pcb2-v18-bootloader.bin")]);
    check(table.length===3072 && await core.sha256(table)===data.release.partition.sha256 &&
      boot[0]===0xe9 && boot[12]===9 && boot[13]===0 && boot[3]>>4===2 &&
      await core.sha256(boot)==="c24e2ec8003500bdc7533dca573a872398090552bb81d7de97d19957ac0ca8ce","原版空板映像校驗失敗。");
    check(await link.digest(0,0x400000)===empty4,"Flash 內容已改變，未繼續安裝。");
    begin();
    for(const [address,bytes,label] of [[65536,data.app,"firmware"],[32768,table,"partitions"],[0,boot,"bootloader"]]){
      progress(label,0);
      await link.loader.writeFlash({fileArray:[{address,data:bytes}],flashMode:"keep",flashFreq:"keep",flashSize:"keep",
        eraseAll:false,compress:true,reportProgress:(_,n,t)=>{if(t)progress(label,Math.floor(n/t*100));}});
      progress("verify");
      const read=await link.loader.readFlash(address,bytes.length);
      check(read.length===bytes.length && await core.sha256(read)===await core.sha256(bytes),"空板寫入後校驗失敗，請保持連接。");
    }
    try{
      await link.loader.writeReg(0x6000812c,0,1);
      await link.loader.after("custom_reset",false,"D0|R1|W200|R0");
      return true;
    }catch{return false;}
  }
  async function handoff(serial,before,old,authorize){
    const deadline=Date.now()+4800;
    // Only automate the transition to a single newly arrived download port.
    // Do not reuse another board that was already in download mode.
    while(Date.now()<deadline){
      await pause(200);
      const ports=await serial.getPorts();
      const fresh=ports.filter(p=>isRom(p)&&!before.has(p));
      if(fresh.length>1)break;
      if(fresh.length===1 && !ports.some(p=>p===old && isApp(p)))return fresh[0];
    }
    const p=await authorize();
    check(isRom(p)&&!before.has(p),"請只接一塊板子，重新選擇這次出現的 ESP32-S3 下載埠。");
    return p;
  }
  async function run({runtime,serial,target,progress,authorize,confirmBlank,guard,begin}){
    const ports=(await serial.getPorts()).filter(p=>isApp(p)||isRom(p));
    const chosen=runtime.downloadPort;
    if(chosen)check(!runtime.connected&&ports.includes(chosen)&&isRom(chosen),"下載埠已改變。請關閉視窗，重新連接 KeyNest。");
    let port=chosen||(runtime.connected?runtime.port:ports.length===1?ports[0]:await serial.requestPort({filters}));
    check(isApp(port)||isRom(port),"請選擇 KeyNest 或 USB JTAG/serial。");
    const lib=await import("./esptool-js-0.7.0.js");
    const fromRuntime=isApp(port);
    let size=target,files=null,previous=null,openedHere=false,session=null,blank=false;
    try{
      if(isApp(port)){
        progress("identify");
        if(!runtime.connected){await runtime.connect(port);openedHere=true;}
        check(runtime.port===port && runtime.connected,"鍵盤連線已變更，請重試。");
        const s=await runtime.rpc("/api/state");
        size=validateRuntime(s,target)||target;
        previous=s.firmware||null;
        progress("download");
        if(size)files=await bundle(size);
        const before=new Set((await serial.getPorts()).filter(isRom));
        guard();
        const fresh=await runtime.rpc("/api/state");
        check(validateRuntime(fresh,target)===board(s) && fresh.firmware?.version===previous?.version && runtime.port===port,
          "更新前裝置或版本已變更，請重新連線。");
        progress("restart");
        await runtime.rpc("/api/device/restart",{mode:"bootloader"});
        await runtime.disconnect();openedHere=false;
        progress("wait");
        port=await handoff(serial,before,port,authorize);
        await pause(250);
      }
      progress("sync");
      session=new root.KeyNestR4.Session(lib,progress);
      await root.KeyNestROM.connect(session,lib,port);
      const loader=session.loader;
      check(loader.chip?.CHIP_NAME==="ESP32-S3" && loader.IS_STUB && !loader.secureDownloadMode,"無法確認一般 ESP32-S3 下載模式。");
      const info=await loader.getSecurityInfo();
      check(info?.chipId===9 && info.flashCryptCnt===0 && info.parsedFlags?.SECURE_BOOT_EN===false &&
        info.parsedFlags.SECURE_DOWNLOAD_ENABLE===false,"無法確認裝置安全設定，已停止。");
      const capacity=await loader.detectFlashSize();
      const actual=capacity==="4MB"?4:capacity==="8MB"?8:0;
      check(actual && (!size||size===actual),"Flash 容量不符，請核對板型和連接埠。");
      size=actual;
      if(!files){progress("download");files=await bundle(size);}
      progress("probe");
      if(size===8)blank=(await session.inspectConnected())==="blank";
      else blank=(await session.digest(0,0x400000))===empty4;
      if(blank){
        check(!fromRuntime,"切換後讀到空白裝置，與原鍵盤不符，已停止。");
        // Capacity alone cannot establish that a blank S3 is a KeyNest.
        if(!target)await confirmBlank(size);
      }else{
        const header=await loader.readFlash(0x10000,256);
        check(header?.length===256,"無法讀取板上程式。");
        const field=n=>new TextDecoder().decode(header.slice(n,n+32)).split("\0")[0];
        check(field(80)===project[size] && (!previous||field(48)===previous.version),"板上程式不是對應的 KeyNest，或連接埠已變更。已保留原資料。");
        const ver=/^keynest-v(\d+)(?:-|$)/.exec(field(48));
        check(!ver||Number(ver[1])<=latest[size],"板上韌體較新，已停止降版。");
        if(size===8)check(session.kind==="keynest","分割表不相容，已停止以保護板上資料。");
        else{
          const pcb2=new root.KeyNestFirmware.FlashSession({library:lib,progress});
          pcb2.loader=loader;pcb2.transport=session.transport;
          session=pcb2;
          await session.inspectConnected(files.release);
        }
      }
      let restarted;
      if(size===8){
        restarted=await session.install(files,true,blank?"blank":"keep",false);
      }else if(blank){
        restarted=await factory4(session,files,progress,begin);
      }else{
        restarted=(await session.flash(files.app)).restarted;
      }
      return {size,blank,restarted};
    }finally{
      if(openedHere)await runtime.disconnect();
      if(session)await session.close();
    }
  }
  const labels={identify:"確認鍵盤與儲存狀態",download:"下載並核對韌體",restart:"切換下載模式",wait:"等待 USB 重新連線",
    sync:"同步 ESP32-S3","usb-retry":"USB 自動重試",probe:"核對板型與現有資料",preserve:"核對設定與音檔區",
    firmware:"寫入主程式",write:"寫入主程式",partitions:"寫入分割表",bootloader:"寫入啟動程式",verify:"讀回校驗"};
  function mount({runtime,target,guard=()=>{},lock,canStart}){
    const box=document.getElementById("quick-flash");
    box.innerHTML='<div class="q-head"><strong>自動辨識板型</strong><span id="q-board"></span></div>'+
      '<p id="q-info"></p>'+
      '<div class="piano-audition"><div><strong>試聽原聲鋼琴</strong><span>單音 · 連彈 · 和弦</span></div>'+
      '<audio id="q-piano" aria-label="試聽鋼琴音色" controls preload="none" src="./piano-v17.wav"></audio>'+
      '<small>取樣自 <a href="https://github.com/Tonejs/audio/tree/master/salamander" target="_blank" rel="noopener noreferrer">Salamander Grand Piano</a> · Alexander Holm · <a href="https://creativecommons.org/licenses/by/3.0/" target="_blank" rel="noopener noreferrer">CC BY 3.0</a>，經剪輯、重採樣與調音。</small></div>'+
      '<div class="q-actions"><button type="button" id="q-go"></button>'+
      '<button type="button" id="q-stop" hidden>取消</button></div>'+
      '<progress id="q-progress" aria-label="燒錄進度" hidden max="100"></progress>'+
      '<p role="status" id="q-status"></p>';
    const el=id=>document.getElementById("q-"+id), go=el("go"),bar=el("progress"),note=el("status");
    const allowed=!!(navigator.serial&&isSecureContext&&crypto.subtle&&!new URLSearchParams(location.search).has("demo"));
    let active=false,wrote=false,awaiting=null,selected=0;
    const report=(msg,tone="")=>{note.textContent=msg;box.dataset.tone=tone;};
    function refresh(){
      if(active)return;
      const size=target||board(runtime.lastState);
      el("board").textContent=runtime.downloadPort?"已選擇下載埠":names[size];
      go.textContent=action(size);
      el("info").textContent=news[size]+"請只接一塊板子，更新會保留相容鍵盤的設定和音檔。"+
        (target?"若為全空白板，按下即確認安裝 "+names[target]+"。":"空板會先請你確認板型。");
      go.disabled=!allowed||runtime.connecting||runtime.busy||!canStart();
    }
    function progress(step,n){
      const writing=["write","firmware","partitions","bootloader"].includes(step);
      if(writing)wrote=true;
      bar.hidden=false;
      if(writing && Number.isFinite(n))bar.value=n;else bar.removeAttribute("value");
      report((labels[step]||"處理中")+(writing && Number.isFinite(n)?" · "+n+"%":"")+"，請保持 USB 連接。");
    }
    function promptAction(label,message,accept){
      bar.hidden=true;el("stop").hidden=false;
      report(message);
      go.textContent=label;go.disabled=false;
      return new Promise((ok,no)=>{
        const timer=setTimeout(()=>finish(null,new Error("等待逾時，請重新開始。")),90000);
        function finish(value,error){
          if(awaiting!==cancel)return;
          clearTimeout(timer);awaiting=null;el("stop").hidden=true;
          go.disabled=true;go.textContent="更新中…";go.onclick=start;
          if(error)no(error);else ok(value);
        }
        const cancel=()=>finish(null,new DOMException("已取消","AbortError"));
        awaiting=cancel;
        el("stop").onclick=cancel;
        go.onclick=async()=>{
          if(go.disabled||awaiting!==cancel)return;
          go.disabled=true;
          try{finish(await accept());}catch(e){finish(null,e);}
        };
      });
    }
    function authorize(){
      return promptAction("授權下載埠並繼續","鍵盤已切換模式。請選剛出現的 USB JTAG/serial 或 ESP32-S3。",
        ()=>navigator.serial.requestPort({filters:[filters[2]]}));
    }
    function confirmBlank(size){
      el("board").textContent=names[size];
      return promptAction("確認是 "+names[size]+"，安裝 v"+latest[size],
        "偵測到 "+size+" MB 空板。容量無法證明板型，請核對手上的板子。若不是這款 KeyNest，請取消。",()=>true);
    }
    async function start(){
      if(active||go.disabled||!canStart()||!allowed)return;
      try{guard();}catch(e){report(e.message,"error");return;}
      selected=target||board(runtime.lastState);
      player.pause();
      box.setAttribute("aria-busy","true");active=true;wrote=false;go.disabled=true;go.textContent="更新中…";
      const paused=runtime.autoConnectPaused;
      runtime.autoConnectPaused=true;runtime.maintenance=true;lock(true);
      runtime.onChange?.();
      try{
        progress("identify");
        const result=await run({runtime,serial:navigator.serial,target:selected,progress,authorize,confirmBlank,guard,begin:()=>{wrote=true;}});
        report(names[result.size]+" · v"+latest[result.size]+" 校驗通過。"+(result.blank?"已完成空板安裝。":"設定與音檔區校驗一致。")+
          (result.restarted?"已送出重啟指令，稍後可重新連接鍵盤。":"請重新插拔 USB，確認鍵盤啟動。"),"ok");
      }catch(e){
        const msg=["AbortError","NotFoundError"].includes(e.name)?"已取消選擇。":e.message;
        report((wrote?"燒錄未完成，請保留現況。":"未寫入 Flash。")+msg,"error");
      }finally{
        box.removeAttribute("aria-busy");active=false;bar.hidden=true;
        runtime.maintenance=false;runtime.autoConnectPaused=paused;
        lock(false);runtime.onChange?.();refresh();
      }
    };
    const player=el("piano");
    box.closest("dialog")?.addEventListener("close",()=>player.pause());
    go.onclick=start;
    function reset(){
      if(active)return;
      if(!allowed)report("請使用桌面版 Chrome 或 Edge，展示模式不會寫入。");
      else if(runtime.downloadPort)report("已選擇下載埠，尚未寫入。請確認只接了一塊 KeyNest。");
      else report("免按 BOOT。首次使用請授權 KeyNest。空板或下載模式請選 USB JTAG/serial 或 ESP32-S3。");
    }
    reset();
    window.addEventListener("beforeunload",e=>{if(active){e.preventDefault();e.returnValue="";}});
    window.addEventListener("pagehide",()=>awaiting?.());
    refresh();
    return {refresh,reset};
  }
  root.KeyNestQuick={mount,latest};
})(globalThis);
