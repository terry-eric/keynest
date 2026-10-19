"use strict";
document.addEventListener("DOMContentLoaded",()=>{
  const $=id=>document.getElementById(id), core=window.KeyNestFirmware, runtime=window.PCB2Transport, dialog=$("firmware-dialog");
  const demo=new URLSearchParams(location.search).get("demo")==="1", supported=!!navigator.serial&&window.isSecureContext;
  let release=null, image=null, session=null, phase="idle", lastCheck=0, checkTask=null, idleTimer=null, updatePorts=[];
  const busy=()=>["preparing","selecting","writing"].includes(phase);
  const message=(text,error=false)=>{$("firmware-message").textContent=text;$("firmware-message").dataset.error=String(error);};
  const previousChange=runtime.onChange;
  runtime.onChange=()=>{previousChange?.();render();};
  const previousFetch=runtime.fetch.bind(runtime);
  runtime.fetch=(...args)=>runtime.maintenance?Promise.resolve(new Response(JSON.stringify({error:"鍵盤正在更新韌體。"}),{status:503})):previousFetch(...args);
  function render(){
    const identity=runtime.connected?core.runtimeIdentity(runtime.lastState):null, status=core.updateStatus(identity,release);
    $("firmware-device").textContent=identity?"已辨識 KeyNest":"尚未連接";
    $("firmware-current").textContent=identity?identity.version||"舊版未回報版本；可升級版本辨識":"用上方「連接鍵盤」讀取版本";
    $("firmware-latest").textContent=release?.version||"尚未取得";
    const descriptions={unavailable:"無法取得更新清單，請重新檢查。",offline:"連接 KeyNest 後，會自動比較版本。",unknown:"此舊版未回報版本。可安裝最新版，之後有更新會自動提示。",available:`有新版本 ${release?.version}，準備好後即可更新。`,current:"已是最新版本。",newer:"板上的版本比網站更新，保留目前版本即可。"};
    $("firmware-availability").textContent=demo?"展示模式不會連線或燒錄。":descriptions[status];
    $("firmware-notice").hidden=demo||!["available","unknown"].includes(status)||!!runtime.maintenance;
    $("firmware-notice-title").textContent=status==="unknown"?"讓 KeyNest 支援版本與更新提示":"KeyNest 有新韌體";
    $("firmware-notice-copy").textContent=status==="unknown"?`可安裝 ${release?.version}，保留原本設定與音檔。`:`${identity?.version} → ${release?.version}；原本設定與音檔會保留。`;
    $("firmware-open").dataset.update=String(["available","unknown"].includes(status));
    $("firmware-prepare").disabled=demo||!supported||busy()||!release||!identity||runtime.busy||!!session;
    $("firmware-select").disabled=demo||!supported||busy()||!release||!!session||runtime.busy||runtime.connected;
    $("firmware-install").disabled=demo||busy()||!session?.identity||!image;
    $("firmware-install").textContent=phase==="writing"?"正在燒錄…":"開始燒錄";
    $("firmware-close").disabled=busy(); $("firmware-check").disabled=busy()||!!session;
    if(!busy()&&phase!=="complete")$("firmware-progress-area").hidden=true;
    if(!supported&&!demo)message("請用電腦版 Chrome 或 Edge 開啟，才能透過 USB 更新。",true);
  }
  async function check(){
    if(checkTask||session||busy())return checkTask;
    checkTask=(async()=>{
      try{
        const response=await fetch(new URL("firmware-release.json",location.href),{cache:"no-store",signal:AbortSignal.timeout(15000)});
        if(!response.ok)throw new Error("更新伺服器暫時無法使用，請稍後重新檢查。");
        const next=core.validateRelease(await response.json());
        if(next.image.sha256!==release?.image.sha256)image=null;
        release=next;lastCheck=Date.now();
        $("firmware-notes").replaceChildren(...(release.notes||[]).slice(0,6).map(text=>{const li=document.createElement("li");li.textContent=String(text);return li;}));
      }catch(error){release=null;image=null;$("firmware-notes").replaceChildren();message(error.message,true);}
      finally{checkTask=null;render();}
    })();
    return checkTask;
  }
  function progress(stage,percent){
    $("firmware-progress-area").hidden=false;
    $("firmware-progress-label").textContent={download:"下載及核對韌體",identify:"正在讀取 KeyNest 身分",preserve:"核對原有設定與音檔",write:`正在燒錄 · ${percent}%`,verify:"校驗板上韌體及保留資料"}[stage];
    if(stage==="write"||stage==="verify"&&percent===100)$("firmware-progress").value=percent;
    else $("firmware-progress").removeAttribute("value");
  }
  async function download(){
    if(!release)throw new Error("請先檢查更新。");
    if(!image){
      progress("download",0);
      const response=await fetch(new URL(release.image.path,location.href),{cache:"no-store",signal:AbortSignal.timeout(30000)});
      if(!response.ok)throw new Error("韌體下載失敗，尚未進入燒錄。");
      const bytes=new Uint8Array(await response.arrayBuffer());await core.validateImage(bytes,release);image=bytes;
    }
  }
  function ensureIdle(){
    if(runtime.busy)throw new Error("請先完成錄音、下載或音效上傳，再更新韌體。");
    if(!$("offline-draft").hidden||/未儲存|設定已修改|尚未套用|尚未保存|重啟後還不會保留/.test($("save-summary").textContent+$("save-state").textContent))
      throw new Error("這頁有尚未儲存的設定。請先關閉更新視窗並儲存到鍵盤，再繼續。");
  }
  function reserve(){runtime.autoConnectPaused=true;runtime.maintenance=true;runtime.onChange();}
  function releaseRuntime(){runtime.maintenance=false;runtime.onChange();}
  async function closeSession(restart=true){clearTimeout(idleTimer);const active=session;if(active)await active.close({restart});session=null;}
  async function fail(error){
    try{await closeSession();}catch{message("USB 關閉未完成，請關閉這個測試分頁再重試。",true);phase="error";render();return;}
    releaseRuntime();phase="error";message(error.name==="NotFoundError"?"已取消選擇；沒有燒錄。":error.message,true);render();
  }
  async function prepare(){
    try{
      ensureIdle();phase="preparing";render();await download();
      if(!runtime.connected||!core.runtimeIdentity(runtime.lastState))throw new Error("請先連接並辨識 KeyNest，或依 BOOT／RESET 說明手動進入更新模式。");
      reserve();await runtime.rpc("/api/device/restart",{mode:"bootloader"});await runtime.disconnect();
      phase="idle";message("已切換更新模式。按「選擇更新裝置」，選擇 ESP32-S3；網站會再辨識板上的專案。");render();
    }catch(error){await fail(error);}
  }
  async function select(){
    // Request permission synchronously from this click; never auto-open a ROM device.
    if(busy()||session||demo)return;
    let permission;
    try{ensureIdle();if(runtime.connected)throw new Error("請先將已連線的 KeyNest 切換到更新模式。");permission=updatePorts.length===1?Promise.resolve(updatePorts[0]):navigator.serial.requestPort({filters:[{usbVendorId:0x303a,usbProductId:0x1001}]});}
    catch(error){message(error.message,true);return;}
    phase="selecting";render();
    try{
      const port=await permission;ensureIdle();await download();reserve();await runtime.disconnect();progress("identify",0);
      const library=await import("./esptool-js-0.7.0.js");session=new core.FlashSession({library,progress});
      const identity=await session.inspect(port,release);
      $("firmware-recognized").textContent=`已辨識 KeyNest · ${identity.project} · ${identity.version} · ESP32-S3`;
      phase="ready";message(`已確認是 KeyNest。按「開始燒錄」安裝 ${release.version}；目前尚未寫入韌體。`);render();
      idleTimer=setTimeout(async()=>{if(phase==="ready")try{await closeSession();releaseRuntime();phase="idle";message("等待超過兩分鐘，已嘗試重啟並釋放更新連線。如未回到鍵盤模式，放開 BOOT，只按一下 RESET。");render();}catch(error){await fail(error);}},120000);
    }catch(error){await fail(error);}
  }
  async function install(){
    if(!session?.identity||!image||busy())return;
    clearTimeout(idleTimer);phase="writing";render();
    message("正在更新，請勿拔除 USB 或關閉網頁。完成後會自行釋放連線。");
    try{
      await session.flash(image);session=null;phase="complete";releaseRuntime();
      $("firmware-recognized").textContent=`KeyNest · ${release.version} · 寫入與校驗通過`;
      message(`已安裝 ${release.version}，韌體及保留資料校驗通過，USB 已釋放。若鍵盤沒有重啟，放開 BOOT，只按一下 RESET。要修改按鍵時，再按「連接鍵盤」。`);
      render();
    }catch(error){await fail(error);}
  }
  function open(){if(!dialog.open){dialog.showModal();document.body.classList.add("firmware-dialog-open");}render();void check();}
  async function close(){if(busy())return;try{await closeSession();releaseRuntime();phase="idle";$("firmware-recognized").textContent="尚未辨識更新裝置";message("接上 USB 資料線，準備好後再開始。燒錄期間請保持連線。");dialog.close();document.body.classList.remove("firmware-dialog-open");render();}catch(error){message(error.message,true);}}
  $("firmware-open").addEventListener("click",open);$("firmware-notice-open").addEventListener("click",open);
  $("firmware-close").addEventListener("click",()=>void close());$("firmware-check").addEventListener("click",()=>void check());
  $("firmware-prepare").addEventListener("click",()=>void prepare());$("firmware-select").addEventListener("click",()=>void select());$("firmware-install").addEventListener("click",()=>void install());
  dialog.addEventListener("cancel",event=>{event.preventDefault();void close();});
  window.addEventListener("beforeunload",event=>{if(busy()){event.preventDefault();event.returnValue="";}});
  window.addEventListener("pagehide",()=>{void closeSession(false);});
  document.addEventListener("visibilitychange",()=>{if(!document.hidden&&Date.now()-lastCheck>600000)void check();});
  async function refreshPorts(){try{updatePorts=(await navigator.serial.getPorts()).filter(port=>{const info=port.getInfo();return info.usbVendorId===0x303a&&info.usbProductId===0x1001;});}catch{updatePorts=[];}}
  if(supported){navigator.serial.addEventListener("connect",()=>void refreshPorts());navigator.serial.addEventListener("disconnect",()=>void refreshPorts());void refreshPorts();}
  setInterval(()=>{if(!document.hidden&&Date.now()-lastCheck>600000)void check();},600000);
  render();void check();
});
