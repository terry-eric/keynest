"use strict";
(()=>{
  const $=id=>document.getElementById(id);
  const pick=$("pick"),write=$("write"),confirm=$("confirm"),cancel=$("cancel");
  const demo=new URLSearchParams(location.search).has("demo");
  const supported=!!(isSecureContext && navigator.serial && crypto.subtle && window.KeyNestR4) && !demo;
  let quick=null,phase="idle",session=null,files=null,port=null,timer;
  function show(title,detail,tone="",value=null){
    $("stage").textContent=title;
    $("note").textContent=detail;
    $("box").dataset.tone=tone;
    $("progress").hidden=value===null;
    if(value===-1)$("progress").removeAttribute("value");
    else if(value!==null)$("progress").value=value;
  }
  function set(next){
    phase=next;
    pick.disabled=!supported || phase!=="idle";
    pick.hidden=["ready","write","done","locked"].includes(phase);
    $("confirm-area").hidden=phase!=="ready";
    cancel.hidden=phase!=="ready" && phase!=="locked";
    $("finish").hidden=phase!=="done";
    updateAction();quick?.refresh();
  }
  function mode(){
    if (session?.kind==="blank") return "blank";
    if ($("erase").checked) return "erase";
    return session?.kind==="keynest" && $("keep").checked ? "keep" : null;
  }
  function updateAction(){
    const action=mode(),erase=action==="erase";
    $("loss").hidden=!erase;
    write.dataset.erase=String(erase);
    write.textContent=erase ? "清除全部資料並重裝" : action==="keep" ? "覆蓋韌體並保留資料" : "開始燒錄 v19";
    write.disabled=phase!=="ready" || !confirm.checked || !action || (erase && !$("consent").checked);
  }
  function resetOptions(){
    for(const id of ["keep","erase","confirm","consent"]) $(id).checked=false;
  }
  function progress(step,n){
    if(step==="usb-retry")show("USB 重試 · 2 / 2","第一次同步未完成，正在重置所選的 USB 連接埠。請保持連接，無須按鍵。","",-1);
    else if(step==="probe")show("檢查 8 MB Flash","正在核對裝置與現有資料，請保持連線。","",-1);
    else if(step==="erase")show("正在清除整片 Flash","清除後會重新安裝韌體。請勿拔除 USB 或關閉分頁。","",-1);
    else if(step==="preserve")show("核對保留資料","正在比對設定和音檔區。","",-1);
    else if(step==="verify")show("讀回校驗 · "+(n+1)+" / 3","正在比對板上的資料，請勿拔線或關閉網頁。","",-1);
    else show("寫入"+({bootloader:"開機程式",partitions:"分割表",firmware:"主程式"})[step]+" · "+n+"%",
      "請勿拔除 USB、重新整理網頁或關閉分頁。","",n);
  }
  async function cleanup(){
    clearTimeout(timer);
    try{await session?.close();}
    catch{
      set("locked");cancel.textContent="重試釋放 USB";
      show("連線尚未釋放",session?.verified?"三檔已校驗。請重試中斷連線，再按 RESET。":"請重試中斷連線，必要時關閉分頁。","error");
      return false;
    }
    session=null; files=null; port=null; resetOptions();
    cancel.textContent="取消並中斷連線";
    return true;
  }
  async function fail(error){
    const wrote=session?.started;
    if(!await cleanup())return;
    set("idle");
    if(error.name==="NotFoundError")return show("尚未選擇裝置","請依照 BOOT 與 RESET 步驟進入下載模式，再選擇裝置。");
    const hint=/[\u4e00-\u9fff]/.test(error.message)?error.message:
      phaseBeforeError(error);
    const title={"KN-SYNC":"晶片未同步","KN-PARTIAL":"同步回覆不完整","KN-LINK":"連線已中斷","KN-OPEN":"無法開啟連接埠","KN-BUSY":"連接埠使用中","KN-RESET":"USB 重置未完成"}[error.code];
    show(wrote?"燒錄未完成，請保留現況":(title||"檢查未完成")+"，未寫入 Flash",hint,"error");
  }
  function phaseBeforeError(error){
    return /fetch|timeout|import/i.test(error.message)?"下載或連線逾時，請檢查網路和 USB 連線。":
      "請關閉其他序列工具，按 BOOT 和 RESET 後再選擇。"+String(error.message).slice(0,135);
  }
  async function release(note){
    if(!["locked","ready"].includes(phase))return;
    const completed=session?.verified;
    set("checking");
    if(!await cleanup())return;
    set(completed?"done":"idle");
    if(completed)show("已完成校驗","放開 BOOT，按一下 RESET，再前往控制台連接鍵盤。","ok");
    else show("連線已中斷",note);
  }
  pick.addEventListener("click",async()=>{
    if(!supported || phase!=="idle")return;
    set("checking");
    show("選擇下載裝置","選取 USB JTAG/serial 或 ESP32-S3。");
    try{
      port=await navigator.serial.requestPort({filters:[{usbVendorId:0x303a,usbProductId:0x1001}]});
      show("取得 v19","正在下載三個映像並核對 SHA-256。","",-1);
      const [library,bundle]=await Promise.all([import("./esptool-js-0.7.0.js"),KeyNestR4.download()]);
      files=bundle;
      session=new KeyNestR4.Session(library,progress);
      show("下載模式同步 · 1 / 2","請保持 USB 連接，現在不用按 RESET。","",-1);
      const kind=await session.inspect(port);
      resetOptions();
      $("choices").hidden=kind==="blank";
      $("keep-option").hidden=kind!=="keynest";
      $("keep").disabled=kind!=="keynest";
      $("keep").checked=kind==="keynest";
      if(kind==="blank")show("ESP32-S3 · 8 MB · 空白","可直接安裝 v19。請在兩分鐘內確認板型。","ok");
      else if(kind==="keynest")show("已辨識相容的 KeyNest 分割表","預設保留資料。若要恢復出廠設定，請選擇清除整片 Flash。","ok");
      else show("ESP32-S3 · 8 MB · 已有資料","無法確認現有分割表與程式相容，無法保留資料升級。若確定可刪除舊資料，請選擇清除後重裝。");
      set("ready");
      timer=setTimeout(()=>void release("等待超過兩分鐘，請重新選擇裝置。"),120000);
      (kind==='blank'?confirm:$('choices')).scrollIntoView({block:'nearest'});
    }catch(error){await fail(error);}
  });
  for(const id of ["keep","erase"]) $(id).addEventListener("change",()=>{
    $("consent").checked=false;
    confirm.checked=false;
    updateAction();
  });
  for(const id of ["confirm","consent"]) $(id).addEventListener("change",updateAction);
  write.addEventListener("click",async()=>{
    updateAction();
    if(write.disabled || !session?.ready)return;
    const action=mode(),consent=$("consent").checked;
    clearTimeout(timer);
    set("write");
    try{
      const restarted=await session.install(files,confirm.checked,action,consent);
      if(!await cleanup())return;
      set("done");
      show(action==="keep"?"韌體與保留資料校驗通過":action==="erase"?"已清除並重裝 v19，校驗通過":"v19 寫入及校驗完成",restarted?
        "已送出重啟指令。請在電腦音效設定選 KeyNest Audio 作為輸入和輸出。控制台需重新選取鍵盤，若找不到裝置請放開 BOOT 再按 RESET。":
        "USB 已釋放。放開 BOOT，按一下 RESET，再前往控制台連接鍵盤。","ok",100);
    }catch(error){await fail(error);}
  });
  cancel.addEventListener("click",()=>void release("已取消。如需重試，請再次進入下載模式。"));
  navigator.serial?.addEventListener("disconnect",e=>{
    if((e.target===port || e.port===port) && phase==="ready")void release("裝置已拔除，請重新接上再檢查。");
  });
  window.addEventListener("beforeunload",e=>{
    if(phase==="write"){e.preventDefault();e.returnValue="";}
  });
  window.addEventListener("pagehide",()=>{clearTimeout(timer);if(phase!=="write")void cleanup();});
  window.addEventListener("pageshow",e=>{if(e.persisted)location.reload();});
  if(new URLSearchParams(location.search).get("recovery")==="1"){
    $("r4-rescue").open=true;
    $("quick-flash").hidden=true;
  }
  quick=window.KeyNestQuick.mount({runtime:new PCB2SerialTransport(),target:8,
    canStart:()=>phase==="idle"&&!demo,lock:on=>set(on?"quick":"idle")});
  resetOptions();
  set("idle");
  if(!supported)show("目前無法燒錄",demo?"展示模式已停用寫入。":"請直接以電腦版 Chrome 或 Edge 開啟 HTTPS 網址，並允許序列埠存取。","error");
})();
