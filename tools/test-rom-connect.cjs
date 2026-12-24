// Exercise the shipped esptool-js SLIP, Web Serial read loop, timeouts and USB reset.
// The port is entirely in memory. Stop immediately at chip identification.
const assert=require("node:assert/strict"),fs=require("node:fs"),path=require("node:path");
const rom=require("../web-console/rom-connect.js");
const bundle=fs.readFileSync(path.join(__dirname,"../web-console/vendor/esptool-js-0.7.0.js"));
const lib=import('data:text/javascript;base64,'+bundle.toString('base64'));
function port(mode){
  const p={opened:0,closed:0,signals:[],writes:0,initial:0,getInfo(){return {usbVendorId:0x303a,usbProductId:0x1001}},
    async open(opts){
      if(mode==='busy')throw new DOMException("busy","InvalidStateError");
      assert.equal(opts.baudRate,115200);assert.equal(opts.bufferSize,65536);
      this.opened++;
      const self=this;
      let sink;
      this.readable=new ReadableStream({start(c){sink=c}});
      this.writable=new WritableStream({write(bytes){
        assert.equal(bytes[0],192);assert.equal(bytes[2],8);assert.equal(bytes.at(-1),192);
        self.writes++;if(!self.signals.length)self.initial++;
        if(mode==='silent'||(mode==='recover'&&!self.signals.length))return;
        const wire=Uint8Array.from(Array.from({length:mode==="partial"?1:8},()=>[192,1,8,4,0,1,0,0,0,0,0,0,0,192]).flat());
        setTimeout(()=>sink.enqueue(wire),mode==='slow'?182:5);
      }});
    },
    async setSignals(signals){this.signals.push(signals);},
    async close(){assert(!this.readable.locked&&!this.writable.locked);this.closed++;this.readable=this.writable=null;}
  };
  return p;
}
(async()=>{
  const library=await lib;
  class Stop extends library.ESPLoader {
    async identifyChip(){throw Error('SYNC-OK');}
  }
  const driver={ESPLoader:Stop,Transport:library.Transport};
  await Promise.all(['fast','slow','recover','silent','partial','busy'].map(async mode=>{
    const p=port(mode),steps=[],session={progress:step=>steps.push(step)};
    const error=await rom.connect(session,driver,p).then(()=>null,e=>e);
    if(session.transport)await session.transport.disconnect();
    const expected={silent:"KN-SYNC",partial:"KN-PARTIAL",busy:"KN-BUSY"}[mode];
    if(expected)assert.equal(error?.code,expected,error?.message);else assert.equal(error?.message,'SYNC-OK');
    const retry=['recover','silent','partial'].includes(mode);
    assert.equal(p.opened,mode==='busy'?0:retry?2:1);
    assert.equal(p.closed,p.opened);assert.equal(p.initial,mode==='busy'?0:retry?5:1);
    assert.equal(p.writes,mode==='busy'?0:retry?mode==='recover'?6:10:1);
    assert.equal(p.signals.filter(x=>x.dataTerminalReady===true && x.requestToSend===undefined).length>0,retry);
    assert.deepEqual(steps,retry?['usb-retry']:[]);
    console.log('PASS',mode,'opens',p.opened,'SYNC',p.writes,'closed',p.closed);
  }));
})().catch(e=>{console.error(String(e).slice(0,220));process.exitCode=1});
