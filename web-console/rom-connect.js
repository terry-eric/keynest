"use strict";
// Shared handshake for the two KeyNest web installers, pinned to esptool-js 0.7.0.
// Never select another port or retry identification, erase, programming or verification.
(function(root){
  const pause=ms=>new Promise(resolve=>setTimeout(resolve,ms));
  function failure(code,message){
    const error=new Error(message+" 〔"+code+"〕");
    error.code=code;
    return error;
  }
  function selected(port){
    const id=port.getInfo();
    return id.usbVendorId===0x303a && id.usbProductId===0x1001;
  }
  const unplug=()=>failure("KN-LINK","USB 連線已中斷。拔掉 USB，按住 BOOT 再插回，等兩秒放開，重新選擇剛出現的連接埠。");
  async function connect(session,library,port){
    if(!selected(port))throw failure("KN-PORT","請選下載模式的 ESP32-S3 或 USB JTAG/serial。");
    if(port.readable || port.writable)throw failure("KN-BUSY","這個連接埠已開啟。請先中斷控制台連線或關閉其他燒錄分頁。");
    let received=false;
    class Serial extends library.Transport {
      async connect(...args){
        try {await super.connect(...args);this.opened=true;}
        catch(error){this.openFailed=true;throw error;}
      }
      // The stock transport keeps the writer locked if USB disappears during write.
      async write(data){
        const output=this.device.writable;
        if(!output)throw unplug();
        const writer=output.getWriter();
        try {await writer.write(this.slipWriter(data));}
        finally {writer.releaseLock();}
      }
      async read(timeout){
        const packet=await super.read(timeout);
        if(packet?.length)received=true;
        return packet;
      }
    }
    class Loader extends library.ESPLoader {
      // Each detectChip attempt already sends up to five SYNC commands.
      // One batch per mode avoids seven repeated resets on a quiet USB port.
      detectChip(mode){return super.detectChip(mode,1);}
      async openAndSync(mode,attempts){
        // A later reconnect inside chip detection must never repeat the reset.
        await super.openAndSync(this.synced?"no_reset":mode,attempts);
        this.synced=true;
      }
      readPacket(op,timeout){
        return super.readPacket(op,op===8 && timeout===100 ? 350 : timeout);
      }
    }
    for(const mode of ["no_reset","usb_reset"]){
      if(!selected(port))throw unplug();
      const transport=new Serial(port,false);
      session.transport=transport;
      const loader=session.loader=new Loader({transport,baudrate:115200,romBaudrate:115200,
        serialOptions:{bufferSize:65536,flowControl:"none"},debugLogging:false,
        terminal:{clean(){},write(){},writeLine(){}}});
      try {
        await loader.main(mode);
        return;
      } catch(error){
        if(transport.openFailed){
          session.transport=session.loader=null; // This page never owned the port.
          if(error.name==="InvalidStateError")throw failure("KN-BUSY","連接埠已開啟。請先關閉其他控制台與序列監控，再重新選擇。");
          throw failure("KN-OPEN","電腦無法開啟連接埠。請關閉其他控制台、燒錄器與序列監控，再拔插 USB 並重新選擇。");
        }
        if(loader.synced)throw error;
        if(transport.opened && (!port.readable || !port.writable))throw unplug();
        if(!/Failed to connect with the device/i.test(error.message)){
          if(mode==="usb_reset" && /signal|control transfer|setDTR|setRTS/i.test(error.message))
            throw failure("KN-RESET","此連接埠未接受 USB 重置。請先拔掉 USB，按住 BOOT 插回，兩秒後放開，再選擇新出現的連接埠。");
          throw error;
        }
        if(mode==="usb_reset"){
          throw failure(received?"KN-PARTIAL":"KN-SYNC",
            (received?"收到部分回覆，未完成同步。":"兩次連線都未取得有效同步回覆。")+
            "先拔掉 USB，按住 BOOT 插回電腦，等兩秒再放開。不要再按 RESET。重新選剛出現的 USB JTAG/serial，仍失敗請換資料線或直連另一個 USB 埠。");
        }
        // Release the old reader and buffered data before issuing the vendor's
        // native USB-JTAG reset on the exact same user-selected port.
        await transport.disconnect();
        session.transport=session.loader=null;
        session.progress?.("usb-retry",0);
        await pause(300);
      }
    }
  }
  const api={connect};
  if(typeof module==="object" && module.exports)module.exports=api;
  else root.KeyNestROM=api;
})(globalThis);
