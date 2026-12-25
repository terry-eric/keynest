// Run after tools/build-web-console.py. No hardware or browser permission required.
const {Session,download}=require("../web-console/r4-core.js");
const assert=require("node:assert/strict");
const fs=require("node:fs");
const crypto=require("node:crypto");
const dir=__dirname+"/../dist-web/keynest/";
const md5=bytes=>crypto.createHash("md5").update(bytes).digest("hex");
const empty=md5(Buffer.alloc(8388608,255));
const port={getInfo:()=>({usbVendorId:0x303a,usbProductId:0x1001})};
function fixture(options={}){
  const state={checks:0,writes:[],read:[],closed:0,resets:0,mode:null};
  const memory=Buffer.alloc(8388608,255);
  const stored=name=>fs.readFileSync(dir+"r4-"+(options.previous||"v14")+"-"+name+".bin");
  if(options.kind==="keynest" || options.kind==="wrongApp"){
    stored("partitions").copy(memory,0x8000);
    if(options.kind==="keynest") stored("firmware").copy(memory,0x10000);
  }
  if(options.kind) {memory[0x9000]=1;memory[0x210000]=2;memory[0x250000]=3}
  state.memory=memory;state.erases=0;
  const lib={
    Transport:class{async disconnect(){state.closed++}},
    ESPLoader:class{
      async main(mode){state.mode=mode;this.chip={CHIP_NAME:options.chip||"ESP32-S3"};this.IS_STUB=true}
      async getSecurityInfo(){return {chipId:9,flashCryptCnt:options.encrypted?1:0,parsedFlags:{SECURE_BOOT_EN:!!options.secure,SECURE_DOWNLOAD_ENABLE:false}}}
      async detectFlashSize(){return options.capacity||"8MB"}
      async flashMd5sum(a,n){
        if(a===0 && n===8388608){
          state.checks++;
          if(options.notBlank===state.checks) return "a".repeat(32);
        }
        return md5(memory.subarray(a,a+n));
      }
      async eraseFlash(){
        state.erases++;
        if(!options.eraseFailure) memory.fill(255);
      }
      async writeFlash(args){
        assert.equal(args.eraseAll,false);assert.equal(args.flashSize,"keep");
        assert.equal(args.fileArray.length,1);
        const file=args.fileArray[0];
        state.writes.push(file.address);
        this.file=file;
        memory.set(file.data,file.address);
        if(options.corruptData)memory[0x9000]=7;
        args.reportProgress(0,1,1);
        if(options.unplug)throw Error("unplug");
      }
      async readFlash(a,n){
        if(!this.file)return new Uint8Array(memory.subarray(a,a+n));
        assert.equal(this.file.address,a);assert.equal(this.file.data.length,n);
        state.read.push(a);
        return options.badRead?new Uint8Array(n):new Uint8Array(memory.subarray(a,a+n));
      }
      async writeReg(...args){assert.deepEqual(args,[0x6000812c,0,1])}
      async after(){state.resets++;if(options.noReset)throw Error("reset")}
    }
  };
  return {s:new Session(lib),state};
}
(async()=>{
 const files=await download(async name=>new Response(fs.readFileSync(dir+name)));
 for(const previous of ["v13-rc1","v14","v15","v16","v17","v18","v19","v20","v21","v24"]){
   const {s,state}=fixture({kind:"keynest",previous});
   await s.inspect(port);await s.install(files,true,"keep");
   assert.equal(state.erases,0);
   assert.deepEqual([0x9000,0x210000,0x250000].map(i=>state.memory[i]),[1,2,3]);
   assert.equal(state.memory.subarray(0x10000+48,0x10000+59).toString(),"keynest-v24");
 }
 await assert.rejects(download(async()=>new Response(new Uint8Array(256))),/校驗/);
 for (const opt of [{capacity:"4MB"},{chip:"ESP32-C3"},{secure:true},{encrypted:true}]) {
   const {s,state}=fixture(opt);
   await assert.rejects(s.inspect(port));
   assert.equal(state.closed,1);assert.equal(state.writes.length,0);assert.equal(state.resets,0);
 }
 const {s,state}=fixture();
 await assert.rejects(s.inspect({getInfo:()=>({usbVendorId:0x303a,usbProductId:0x4005})}));
 await s.inspect(port);await assert.rejects(s.install(files,false));await s.close();
 assert.equal(state.writes.length,0);assert.equal(state.resets,0);assert.equal(state.closed,1);
 for(const opt of [{notBlank:2},{badRead:true},{unplug:true},{corrupt:true},{noReset:true},{}]){
   const {s,state}=fixture(opt);
   await s.inspect(port);
   const payload=files.map(f=>f.slice());
   if(opt.corrupt)payload[2][200]^=1;
   if(opt.badRead||opt.notBlank||opt.unplug||opt.corrupt){
     await assert.rejects(s.install(payload,true));
     assert.equal(state.writes.length,opt.badRead||opt.unplug?1:0);assert.equal(state.resets,0);
   }else{
     assert.equal(await s.install(payload,true),!opt.noReset);
     assert.deepEqual(state.writes,[0x10000,0x8000,0]);assert.deepEqual(state.read,state.writes);
     assert.equal(state.checks,2);assert.equal(state.resets,1);assert.equal(state.mode,"no_reset");
   }
   assert.equal(state.closed,1);
   await assert.rejects(s.install(payload,true));
 }
 for(const kind of ["other","wrongApp","keynest"]){
   const {s,state}=fixture({kind});
   assert.equal(await s.inspect(port),kind==="keynest"?"keynest":"other");
   await assert.rejects(s.install(files,true));
   await assert.rejects(s.install(files,false,"erase",true));
   await assert.rejects(s.install(files,true,"erase",false));
   if(kind!=="keynest") await assert.rejects(s.install(files,true,"keep"));
   assert.equal(state.erases,0);assert.deepEqual(state.writes,[]);
   assert.equal(await s.install(files,true,"erase",true),true);
   assert.equal(state.erases,1);
   assert.deepEqual(state.writes,[65536,32768,0]);
   assert.equal(md5(state.memory.subarray(0x9000,0x10000)),md5(Buffer.alloc(0x7000,255)));
   assert.equal(state.memory[0x210000],255);assert.equal(state.memory[0x250000],255);
   assert.equal(state.closed,1);
 }
 for(const opt of [{},{corruptData:true},{eraseFailure:true},{notBlank:2},{brokenImage:true}]){
   const {s,state}=fixture({kind:"keynest",...opt});
   assert.equal(await s.inspect(port),"keynest");
   const data=files.map(f=>f.slice());
   if(opt.brokenImage)data[0][400]^=1;
   if(opt.eraseFailure||opt.notBlank||opt.brokenImage){
     await assert.rejects(s.install(data,true,"erase",true));
     assert.equal(state.erases,opt.eraseFailure?1:0);
     assert.deepEqual(state.writes,[]);assert.equal(state.resets,0);
   }else if(opt.corruptData){
     await assert.rejects(s.install(data,true,"keep"),/音檔區/);
     assert.equal(state.resets,0);
   }else{
     await s.install(data,true,"keep");
     assert.equal(state.erases,0);assert.equal(state.resets,1);
     assert.deepEqual([0x9000,0x210000,0x250000].map(i=>state.memory[i]),[1,2,3]);
   }
   assert.equal(state.closed,1);
 }
 console.log("PASS: blank install, preserve data, explicit erase x1, incompatible app, 4MB, protected device, changed flash, invalid image, erase failure, corrupt data, readback, unplug and no replay");
})().catch(e=>{console.error(e);process.exitCode=1});
