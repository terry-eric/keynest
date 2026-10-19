"use strict";
const assert=require("node:assert/strict"), fs=require("node:fs"), crypto=require("node:crypto"), path=require("node:path");
const core=require("../web-console/firmware-core.js");
const root=path.resolve(__dirname,".."), bytes=new Uint8Array(fs.readFileSync(path.join(root,"firmware/artifacts/keyboard/firmware.bin")));
const partition=new Uint8Array(fs.readFileSync(path.join(root,"firmware/artifacts/keyboard/partitions.bin")));
const hash=(kind,data)=>crypto.createHash(kind).update(data).digest("hex"), identity=core.imageIdentity(bytes);
const release={schema:1,board:core.BOARD,project:core.PROJECT,target:"esp32s3",version:identity.version,flash_size:"4MB",
  image:{path:"firmware.bin",offset:0x10000,bytes:bytes.length,sha256:hash("sha256",bytes),md5:hash("md5",bytes)},partition:{bytes:3072,sha256:hash("sha256",partition)}};
let passed=0;
async function test(name,fn){await fn();passed++;console.log("PASS: "+name);}
function mock(options={}){
  const calls=[], instance={closed:0}, port={getInfo:()=>({usbVendorId:0x303a,usbProductId:0x1001})};
  class Transport{constructor(){instance.transport=this;}async disconnect(){instance.closed++;}}
  class ESPLoader{
    constructor(){this.chip={CHIP_NAME:options.chip||"ESP32-S3"};instance.loader=this;this.preservationCalls=0;}
    async main(mode){assert.equal(mode,"no_reset");if(options.syncFail)throw new Error("sync failed");}
    async detectFlashSize(){return options.size||"4MB";}
    async readFlash(offset,length){calls.push(["read",offset,length]);return offset===0x8000?(options.partition||partition):(options.identity||bytes.slice(0,256));}
    async writeFlash(value){calls.push(["write",value]);if(options.writeFail)throw new Error("write failed");value.reportProgress(0,10,10);}
    async flashMd5sum(offset,length){calls.push(["md5",offset,length]);if(offset===0x10000)return options.badImage?"0".repeat(32):release.image.md5;this.preservationCalls++;return options.badPreserved&&this.preservationCalls>2?"b".repeat(32):"a".repeat(32);}
    async writeReg(address,value,mask){calls.push(["register",address,value,mask]);}
    async after(...args){calls.push(["reset",...args]);}
  }
  return {session:new core.FlashSession({library:{Transport,ESPLoader}}),port,calls,instance};
}
(async()=>{
  await test("published binary has the exact named KeyNest release",async()=>{assert.match(identity.version,/^keynest-v\d+$/);assert.equal(identity.project,"pcb2_keypad");await core.validateImage(bytes,release);});
  await test("latest, older, newer, legacy and offline states are distinct",()=>{
    const latest=Number(release.version.slice(9));assert.equal(core.updateStatus({version:release.version},release),"current");
    assert.equal(core.updateStatus({version:`keynest-v${latest-1}`},release),"available");assert.equal(core.updateStatus({version:`keynest-v${latest+1}`},release),"newer");
    assert.equal(core.updateStatus({version:null},release),"unknown");assert.equal(core.updateStatus(null,release),"offline");
  });
  await test("USB VID alone does not establish KeyNest identity",()=>{
    assert.equal(core.runtimeIdentity({device:"ESP32-S3"}),null);
    const state={device:"PCB2 Keypad",config:{},recording:{}};assert.equal(core.runtimeIdentity(state).version,null);
    assert.equal(core.runtimeIdentity({...state,firmware:{board:core.BOARD,project:core.PROJECT,target:"esp32s3",version:release.version}}).version,release.version);
    assert.equal(core.runtimeIdentity({...state,firmware:{board:"other-board"}}),null);
  });
  await test("unsafe manifest paths, offsets, sizes and other boards are rejected",()=>{
    for(const changed of [{board:"other"},{target:"esp32c3"},{version:"latest"},{image:{...release.image,path:"../private.bin"}},{image:{...release.image,offset:0}},{image:{...release.image,bytes:0x200004}},{partition:{...release.partition,bytes:4096}}])assert.throws(()=>core.validateRelease({...release,...changed}));
  });
  await test("corrupt and mislabeled firmware is refused before writes",async()=>{
    const corrupted=bytes.slice();corrupted[300]^=1;await assert.rejects(core.validateImage(corrupted,release),/校驗失敗/);
    await assert.rejects(core.validateImage(bytes,{...release,version:"keynest-v999"}),/版本/);
    const foreign=bytes.slice(0,256);foreign[80]=0;assert.throws(()=>core.imageIdentity(foreign),/不是 KeyNest/);
  });
  await test("inspect reads project and partition, without erase, flash or reboot",async()=>{
    const m=mock();await m.session.inspect(m.port,release);assert.deepEqual(m.calls.map(c=>c[0]),["read","read"]);await m.session.close();assert.equal(m.instance.closed,1);
  });
  await test("only app region is written, then independent checksum and preservation checks run",async()=>{
    const m=mock();await m.session.inspect(m.port,release);const result=await m.session.flash(bytes);
    const writes=m.calls.filter(c=>c[0]==="write");assert.equal(writes.length,1);const args=writes[0][1];
    assert.equal(args.eraseAll,false);assert.equal(args.fileArray.length,1);assert.equal(args.fileArray[0].address,0x10000);assert.equal(args.flashMode,"keep");
    assert.deepEqual(m.calls.filter(c=>c[0]==="md5").map(c=>c.slice(1)),[[0,0x10000],[0x210000,0x180000],[0x10000,bytes.length],[0,0x10000],[0x210000,0x180000]]);
    assert.equal(result.preserved,true);assert.equal(result.verified,true);assert.equal(m.instance.closed,1);assert.equal(m.session.transport,null);
  });
  for(const [name,options] of [["wrong chip",{chip:"ESP32-C3"}],["wrong capacity",{size:"8MB"}],["different partition table",{partition:new Uint8Array(3072)}],["foreign app project",{identity:new Uint8Array(256)}],["sync failure",{syncFail:true}]]){
    await test(name+" releases USB without flash",async()=>{const m=mock(options);await assert.rejects(m.session.inspect(m.port,release));assert.equal(m.instance.closed,1);assert.ok(!m.calls.some(c=>c[0]==="write"));});
  }
  for(const [name,options] of [["write error",{writeFail:true}],["firmware verify error",{badImage:true}],["preserved-data verify error",{badPreserved:true}]]){
    await test(name+" always releases USB",async()=>{const m=mock(options);await m.session.inspect(m.port,release);await assert.rejects(m.session.flash(bytes));assert.equal(m.instance.closed,1);assert.equal(m.session.loader,null);assert.ok(!m.calls.some(c=>c[0]==="reset"));});
  }
  await test("corrupt download is rejected and USB closes before any flash",async()=>{const m=mock();await m.session.inspect(m.port,release);await assert.rejects(m.session.flash(bytes.slice(0,100)));assert.equal(m.instance.closed,1);assert.ok(!m.calls.some(c=>c[0]==="write"));});
  await test("cancel clears only the known S3 download flag before reset and releases USB",async()=>{const m=mock();await m.session.inspect(m.port,release);await m.session.close({restart:true});assert.deepEqual(m.calls.at(-2),["register",0x6000812c,0,1]);assert.deepEqual(m.calls.at(-1),["reset","custom_reset",false,"D0|R1|W200|R0"]);assert.equal(m.instance.closed,1);await m.session.close();assert.equal(m.instance.closed,1);});
  await test("failed USB close remains available for a cleanup retry",async()=>{
    const m=mock();await m.session.inspect(m.port,release);let attempts=0;
    m.instance.transport.disconnect=async()=>{if(++attempts===1)throw new Error("reader has not unlocked");};
    await assert.rejects(m.session.close(),/reader/);assert.ok(m.session.transport);await m.session.close();assert.equal(m.session.transport,null);assert.equal(attempts,2);
  });
  console.log(`${passed} firmware update checks passed`);
})().catch(error=>{console.error(error);process.exitCode=1;});
