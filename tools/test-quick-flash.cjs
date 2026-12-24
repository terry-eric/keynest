const fs=require('node:fs'),path=require('node:path'),http=require('node:http'),assert=require('node:assert/strict'),{chromium}=require('playwright-core');
const root=path.resolve('dist-web/keynest');
const server=http.createServer((req,res)=>{
 const name=path.basename(new URL(req.url,'http://localhost').pathname)||'index.html';
 const file=path.join(root,req.url.startsWith('/keynest/?')||req.url==='/keynest/'?'index.html':name);
 if(!fs.existsSync(file)||!fs.statSync(file).isFile()){res.writeHead(404);return res.end()}
 res.setHeader('Content-Type',({'.html':'text/html; charset=utf-8','.js':'text/javascript','.css':'text/css'})[path.extname(file)]||'application/octet-stream');
 res.setHeader('Content-Security-Policy',"default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; object-src 'none'");
 res.end(fs.readFileSync(file))
});
(async()=>{
 await new Promise(r=>server.listen(0,'127.0.0.1',r));
 const browser=await chromium.launch({channel:'chrome',headless:true});
 try{
 const base=process.argv[2]||'http://127.0.0.1:'+server.address().port+'/keynest/';
 const page=await browser.newPage({viewport:{width:1152,height:840}});
 const errors=[];page.on('pageerror',e=>errors.push(e.message));
 const mode=process.argv[3]||'pcb', r4=['r4','auto8','current8','newer8','blankLive8','blankHome','blank8','auth'].includes(mode), blank=mode.startsWith('blank');
 const failed=['wrong','dirty','other','cancel','blankCancel','newer','newer8','protected'].includes(mode);
 await page.addInitScript(({mode,r4,blank})=>{
   const serial=new EventTarget(), usb=usbProductId=>({usbVendorId:0x303a,usbProductId});
   const state={device:'PCB2 Keypad',config:{},recording:{state:0},usb_auto_download:true,dirty:mode==='dirty',keys:0,
     firmware:{target:'esp32s3',project:r4?'keynest_r4_v8':'pcb2_keypad',board:r4?'keynest-r4-v8-n8r2':'keynest-pcb2-s3',version:mode==='newer'?'keynest-v19':mode==='newer8'?'keynest-v21':mode==='current8'?'keynest-v20':['auto8','connected','auth','home'].includes(mode)?'keynest-v17':r4?'keynest-v14':'keynest-v12'}};
   window.calls={restarts:0,requests:0,writes:[],exits:0};window.state=state;
   let romVisible=blank,permission=!['auth','cancel','blankHome','home'].includes(mode);
   const rom={getInfo:()=>usb(0x1001)};
   const app={getInfo:()=>usb(state.firmware.version==='keynest-v17'?0x4015:0x4005),
     async open(){let stream;
       this.readable=new ReadableStream({start(c){stream=c}});
       this.writable=new WritableStream({write:b=>{
         const {id,path,body}=JSON.parse(new TextDecoder().decode(b).slice(6));
         if(path==='/api/device/restart'){
           if(body.mode!=='bootloader')throw Error('bad command');
           calls.restarts++;setTimeout(()=>{romVisible=true;serial.dispatchEvent(new Event('connect'));},100);
         }else if(path!=='/api/state')throw Error(path);
         stream.enqueue(new TextEncoder().encode('PCB2_RPC '+JSON.stringify({protocol:1,id,status:200,data:path==='/api/state'?state:{ok:true}})+'\n'));
       }});
     },async setSignals(){},async close(){this.readable=this.writable=null}};
   serial.getPorts=async()=>permission?[romVisible?rom:app]:[];
   serial.requestPort=async({filters})=>{
     if(['home','blankHome'].includes(mode))permission=true;
     calls.requests++;
     const p=romVisible?rom:app;
     if(!filters.some(f=>f.usbProductId===p.getInfo().usbProductId&&f.usbVendorId===0x303a))throw Error('bad filters');
     return p;
   };
   Object.defineProperty(navigator,'serial',{value:serial});
   localStorage.setItem('pcb2-auto-connect',String(mode==='connected'));
 },{mode,r4,blank});
 page.setDefaultTimeout(18000);
 await page.goto(base+(['home','blankHome'].includes(mode)?'':['r4','blank8','wrong'].includes(mode)?'r4.html':mode==='blank4'?'?update=pcb2':'?update=auto'),{waitUntil:'domcontentloaded'});
 if(['home','blankHome'].includes(mode)){
   assert.equal(await page.locator('#firmware-open').count(),1);
   assert.equal(await page.locator('.usb-primary-actions button:visible').count(),1);
   await page.click('#serial-choose');
   if(mode==='home'){
     await page.waitForFunction(()=>PCB2Transport.connected);
     assert.equal(await page.locator('#firmware-dialog').isVisible(),false);
     await page.click('#firmware-open');
   }else await page.waitForSelector('#firmware-dialog[open]');
   assert.equal(await page.evaluate(()=>calls.restarts),0);
   if(mode==='blankHome'){
     assert.equal(await page.evaluate(()=>!!PCB2Transport.downloadPort),true);
     await page.click('#firmware-close');
     await page.waitForFunction(()=>!PCB2Transport.downloadPort);
     await page.click('#serial-choose');
     await page.waitForSelector('#firmware-dialog[open]');
   }
 }
 await page.waitForSelector('#q-go:enabled');
 assert.equal(await page.locator('#quick-flash button:visible').count(),1);
 assert.equal(await page.locator('#firmware-select:visible,#pick:visible,.r4-entry:visible').count(),0);
 for (const width of [375,1152]){
   await page.setViewportSize({width,height:840});
   assert.ok(await page.evaluate(()=>{const rect=document.querySelector('#q-go').getBoundingClientRect();return rect.left>=0&&rect.right<=innerWidth&&rect.bottom<=innerHeight;}));
 }
 await page.evaluate(async({r4,mode,blank})=>{
   const {Transport,ESPLoader}=await import('./esptool-js-0.7.0.js');
   const img=async p=>new Uint8Array(await (await fetch(p)).arrayBuffer());
   const table=await img('./pcb2-v18-partitions.bin');
   const old=(r4?(await KeyNestR4.download())[0]:await img('./firmware.bin')).slice(0,256);
   old.fill(0,48,80);old.set(new TextEncoder().encode(state.firmware.version),48);
   if(mode==='other')old[80]=65;
   const memory=new Map([[32768,table],[65536,old]]);
   Transport.prototype.disconnect=async()=>{};
   Object.assign(ESPLoader.prototype,{
     async main(m){if(m!=='no_reset')throw Error(m);this.chip={CHIP_NAME:'ESP32-S3'};this.IS_STUB=true},
     async getSecurityInfo(){return {chipId:9,flashCryptCnt:0,parsedFlags:{SECURE_BOOT_EN:mode==='protected',SECURE_DOWNLOAD_ENABLE:false}}},
     async detectFlashSize(){return r4?'8MB':'4MB'},
     async flashMd5sum(a,n){
       if(!a&&blank)return r4?'316cad424069d1cae53626baf766affa':'2b7a70fa59f8173635bcbe956bad56c6';
       if(a===65536&&calls.writes.length)return '01200cb82ceabb5b447d8bffcab9fe8a';
       return 'c'.repeat(32);
     },
     async readFlash(a,n){return memory.get(a).slice(0,n)},
     async writeFlash({eraseAll,fileArray,reportProgress}){
       if(eraseAll!==false)throw Error('erase');const [{address,data}]=fileArray;
       calls.writes.push(address);memory.set(address,data.slice());reportProgress(0,data.length,data.length);
     },
     async writeReg(){},async after(){calls.exits++}
   });
 },{r4,mode,blank});
 assert.deepEqual((await page.evaluate(()=>calls)).writes,[]);
 await page.click('#q-go');
 await page.waitForFunction(()=>!!document.querySelector('#quick-flash').dataset.tone||!document.getElementById('q-stop').hidden);
 if(!await page.locator('#q-stop').isHidden()){
   assert.deepEqual((await page.evaluate(()=>calls)).writes,[]);
   assert.match(await page.locator('#q-go').textContent(),blank?(r4?/R4 · 8 MB/:/PCB2 · 4 MB/):/授權下載埠/);
   await page.click(['cancel','blankCancel'].includes(mode)?'#q-stop':'#q-go');
 }else assert.ok(!['blankAuto','blankLive8','blankHome','blankCancel','auth','cancel'].includes(mode));
 await page.waitForFunction(()=>!!document.querySelector('#quick-flash').dataset.tone);
 const info=await page.evaluate(()=>({tone:document.querySelector('#quick-flash').dataset.tone,msg:document.querySelector('#q-status').textContent,...calls}));
 console.log(info,errors);
 assert.equal(info.tone,failed?'error':'ok');
 if(!failed)assert.match(info.msg,r4?/R4 · 8 MB · v20 校驗通過/:/PCB2 · 4 MB · v18 校驗通過/);
 assert.equal(info.restarts,blank||['wrong','dirty','newer','newer8'].includes(mode)?0:1);
 assert.deepEqual(info.writes,failed?[]:r4||blank?[65536,32768,0]:[65536]);
 assert.equal(info.requests,mode==='auth'?2:['cancel','home','blankHome'].includes(mode)?1:0);
 assert.equal(info.exits,failed?0:1);
 assert.deepEqual(errors,[]);
 console.log('PASS',mode);
 }finally{await browser.close();server.close()}
})().catch(e=>{console.error(e);process.exitCode=1});
