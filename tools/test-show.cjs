// make <folder>: write sample clips. compare <folder> <dump>: repeat the firmware frames.
// api <program>: talk to the firmware API in r4/tools/test-show-api.c. No argument: website functions only.
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const Show=require('../web-console/show-engine.js');
const Page=require('../web-console/show.js');
const Days=require('../web-console/show-days.js'),Sound=require('../web-console/show-sound.js');
const GIF={"file":"R0lGODlhCwAHAIcAAAoUHvoAAAD6AAAA+gAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAACH/C05FVFNDQVBFMi4wAwEAAAAh+QQFDAADACwAAAAACwAHAAAIGgABCBxIcGCAgwcLAkCYsCDDAAofKpxIsWBAACH5BAkIAAMALAAAAAALAAcAhwoUHvrIAAD6yAECAwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAgeAAUMGEiwoMEBARIeRJhQYcGGEB9CdEhw4sKGAwMCADs=","w":11,"h":7,"length":200,"at":[0,120],"frames":["ChQe/woUHv8KFB7/ChQe/woUHv8KFB7/ChQe/woUHv8KFB7/ChQe/woUHv8KFB7/ChQe//oAAP/6AAD/+gAA//oAAP/6AAD/ChQe/woUHv8KFB7/ChQe/woUHv8KFB7/+gAA//oAAP/6AAD/+gAA//oAAP8KFB7/ChQe/woUHv8KFB7/ChQe/woUHv/6AAD/+gAA//oAAP/6AAD/+gAA/woUHv8KFB7/ChQe/woUHv8KFB7/ChQe//oAAP/6AAD/+gAA//oAAP/6AAD/ChQe/woUHv8KFB7/ChQe/woUHv8KFB7/ChQe/woUHv8KFB7/ChQe/woUHv8KFB7/ChQe/woUHv8KFB7/ChQe/woUHv8KFB7/ChQe/woUHv8KFB7/ChQe/woUHv8KFB7/ChQe/woUHv8=","APrI/woUHv8KFB7/ChQe/woUHv8KFB7/ChQe/woUHv8KFB7/ChQe/woUHv8KFB7/ChQe//oAAP/6AAD/+gAA//oAAP/6yAD/+sgA//rIAP8KFB7/ChQe/woUHv8KFB7/+gAA//oAAP/6AAD/+sgA//rIAP/6yAD/+sgA//rIAP8KFB7/ChQe/woUHv/6AAD/+gAA//rIAP/6yAD/+sgA//rIAP/6yAD/+sgA//rIAP8KFB7/ChQe//oAAP/6AAD/+sgA//rIAP/6yAD/+sgA//rIAP/6yAD/+sgA/woUHv8KFB7/ChQe/woUHv8KFB7/+sgA//rIAP/6yAD/+sgA//rIAP8KFB7/ChQe/woUHv8KFB7/ChQe/woUHv8KFB7/+sgA//rIAP/6yAD/ChQe/woUHv8="]};
const [,,mode,folder,dump]=process.argv;
function samples(){
  const movie=(w,h,n)=>Array.from({length:n},(_,f)=>Uint16Array.from({length:w*h},(_,i)=>{const x=i%w,y=i/w|0;
    return Math.hypot(x-w/2-Math.sin(f/3)*w/4,y-h/2)<h/3?Show.rgb(250,200-f*5,40):(x+y+f)%9<2?Show.rgb(30,60,160):x<3?0:Show.rgb(10,20,60);}));
  return [Show.encode(movie(60,34,24),60,34,100),Show.encode(movie(120,68,1),120,68,1000),null,Show.encode(movie(120,68,5),120,68,250)];
}
const clips=samples();
if(mode==='make'){
  clips.forEach((c,i)=>{if(c)fs.writeFileSync(path.join(folder,`clip${i}.bin`),Buffer.concat([Buffer.from([c.w,c.h,c.ms&255,c.ms>>8,c.frames&255,c.frames>>8,0,0]),c.data]));});
  process.exit(0);
}
if(mode==='sounds'){soundFiles();process.exit(0);}
if(mode==='hear'){hear();process.exit(0);}
if(mode==='days'){days();process.exit(0);}
if(mode==='api'){api(folder).catch(error=>{console.error(error);process.exit(1);});return;}
page();
wifi();
if(!mode){console.log('PASS: program library functions');process.exit(0);}
// The encoder keeps every frame, stops at its limit and always closes the loop.
{
  const frames=Array.from({length:10},(_,f)=>Uint16Array.from({length:2040},(_,i)=>(i*f)%7*999));
  const decode=c=>{const state=new Uint16Array(c.w*c.h),out=[];let at=0;while(at<c.data.length){const n=c.data[at]|c.data[at+1]<<8;at+=2;for(let i=0;i<n;i++,at+=5){const from=c.data[at]|c.data[at+1]<<8;state.fill(c.data[at+3]|c.data[at+4]<<8,from,from+c.data[at+2]);}out.push(state.slice());}return out;};
  const whole=Show.encode(frames,60,34,100),seen=decode(whole);
  assert.equal(whole.frames,10);assert.equal(seen.length,11);frames.concat([frames[0]]).forEach((f,i)=>assert.deepEqual(seen[i],f));
  const part=Show.encode(frames,60,34,100,whole.data.length>>1);
  assert.ok(part.frames>1&&part.frames<10&&part.data.length<=whole.data.length>>1);assert.deepEqual(decode(part).at(-1),frames[0]);
  assert.equal(Show.encode(frames.slice(1),60,34,100,50),null);
  assert.deepEqual([...Show.encode([new Uint16Array(2040)],60,34,100).data],[0,0]);
}
const lines=fs.readFileSync(dump,'utf8').split(/\r?\n/).filter(Boolean).map(l=>l.split(' ').map(v=>v==='start'?v:Number(v)));
let at=0,compared=0,heard=0;
const media=Object.assign(Array(23).fill(null),clips);media[4+6]=clips[0]; // The clip of a day.
for(let id=1;id<=Show.ID.CHOICES+6;id++)for(const [b,budget] of [4,42,341].entries())for(const pass of id<=Days.COUNT?[0,1,2]:[0,1]){
  let hash=2166136261,commands=0,sounds=0,recent=[];
  const add=line=>{recent.push(line);for(let i=0;i<line.length;i++)hash=Math.imul(hash^line.charCodeAt(i),16777619)>>>0;hash=Math.imul(hash^10,16777619)>>>0;};
  // The second pass has no memory for painted scenes. The third shows the scene of each holiday.
  const day=id-1,program=pass===2?Days.defaults().show[day]:id,words=[...Show.words];
  if(pass===2)words[0]=Days.greeting(day)||[Show.words[0],{w:220,h:24,bits:Uint8Array.from({length:28*24},(_,i)=>i%5?0x5a:0xff)},{w:0,h:0,bits:new Uint8Array()}][b];
  const host={words,plain:pass===1,scene:pass===2?Days.scene(day,program):0,send:line=>{add(line);commands++;},media,local:pass?1798157998+id:0,theme:pass===2?Days.theme(day):pass?Days.theme(Days.OWN+id%(Days.COUNT-Days.OWN)):null,tune:pass&&b?Days.TUNE+id%7:0,
    sound:b===2?null:(n,shift)=>{add(`sound ${n},${shift}`);sounds++;},track:b===2?null:(slot,repeat)=>{add(`track ${slot},${+repeat}`);sounds++;}};
  let now=5000+id*977,keysAt=now,noise=id*31+b*7+pass+1,when=[0,0,0,0];
  const s=Show.start(host,program,now,id*1000+b*10+pass);
  assert.deepEqual([id,budget,pass,'start',hash],lines[at++],`program ${id} start\n${recent.join('\n')}`);
  for(let frame=0;frame<1100;frame++){
    let keys=0;
    noise^=noise<<13;noise^=noise>>>17;noise^=noise<<5;noise>>>=0;
    if(pass&&now-keysAt>250&&noise%5===0){keys=noise>>>8&15;keysAt=now;when=when.map((_,k)=>now-(noise>>>(12+k*4))%33);}
    if(pass)s.local=1798157998+id+Math.floor((now-5000)/1000);
    hash=2166136261;commands=sounds=0;recent=[];
    s.frame(now,budget,keys,when);
    assert.deepEqual([id,budget,pass,frame,hash,commands,sounds],lines[at++],`program ${id} (runs ${s.run}) frame ${frame}\n${recent.slice(0,6).join('\n')}`);
    compared+=commands;heard+=sounds;now+=33+(noise>>>4)%9;
  }
}
assert.equal(at,lines.length);
console.log(`PASS: ${at} preview frames match the firmware (${compared} commands, ${heard} sounds), clip encoder`);

// Clip sound for r4/tools/test-show-sound.c.
function tone(){return Int16Array.from({length:30000},(_,i)=>Math.sin(i*i/90000)*(i<24000?22000:0)+((i*7919)%2001-1000));}
function soundFiles(){fs.writeFileSync(path.join(folder,'track.bin'),Sound.encode(tone()));}
function hear(){ // The firmware wrote its samples: every sound, then the clip.
  const data=fs.readFileSync(dump),want=new Int32Array(data.buffer,data.byteOffset,data.length>>2),names=require('../web-console/show-sounds.js');
  let at=0;
  const check=(what,mix)=>{for(let i=0;i<mix.length;i++)if(mix[i]!==want[at+i])assert.fail(`${what} sample ${i}: ${mix[i]}, firmware ${want[at+i]}`);at+=mix.length;return mix.reduce((m,v)=>Math.max(m,Math.abs(v)),0);};
  let loudest=0;
  names.forEach(([name,length],id)=>{ // Overlapping sounds, uneven blocks and a melody that repeats.
    const m=Sound.mixer(),mix=new Int32Array(length?length*480+48000:72000);
    m.start(id,id%5-2);m.render(mix.subarray(0,4801),100);m.start(1+id%9,3);m.render(mix.subarray(4801),100);
    const peak=check(name,mix);if(id)assert.ok(peak>1500,name+' is silent');loudest=Math.max(loudest,peak);
  });
  const bytes=fs.readFileSync(path.join(folder,'track.bin')),samples=Sound.decode(bytes),t=Sound.track(),mix=new Int32Array(samples.length*4+4000);
  t.start(samples,false);t.render(mix,60);check('clip',mix);assert.equal(at,want.length);
  // The clip sounds like the file it was made from.
  const from=tone();let noise=0,power=0;for(let i=1000;i<23000;i++){noise+=(from[i]-samples[i])**2;power+=from[i]**2;}
  assert.ok(power/noise>100,'clip sound is noisy: '+power/noise);assert.equal(mix.at(-1),0);
  console.log(`PASS: ${names.length} sounds and the clip sound match the firmware (${at} samples, loudest ${loudest})`);
}
function days(){
  const now=JSON.parse(fs.readFileSync(folder,'utf8')),p=Days.defaults();
  assert.deepEqual(p,now.defaults);assert.equal(Days.issue(p),'');
  Object.assign(p,now.own);
  now.first.forEach((row,y)=>row.forEach((v,day)=>assert.equal(Days.first(p,day,2024+y),v,`${Days.name(day)} ${2024+y}`)));
  now.today.forEach((day,i)=>assert.equal(Days.today(p,now.from+i*86400),day,new Date((now.from+i*86400)*1000).toISOString()));
  now.themes.forEach((t,i)=>assert.deepEqual(Days.theme(i),t,Days.name(i)));
  now.greetings.forEach((g,i)=>{const word=Days.greeting(i);assert.deepEqual(word&&[word.w,word.h,Buffer.from(word.bits).toString('hex')],g,Days.name(i));});
  now.music.forEach(([day,sound,audio,...m])=>{const q=structuredClone(p);q.sound[day]=sound;assert.deepEqual(Object.values(Days.music(q,day,!!audio)).map(Number),m,`${Days.name(day)} sound ${sound}`);});
  for(const [i,[text,good]] of now.checks.entries())assert.equal(Days.issue(JSON.parse(text))==='',!!good,'check '+i+' '+text);
  assert.equal(Days.next(p,Days.COUNTDOWN+3,Date.UTC(2027,1,8)/1000),Date.UTC(2027,1,6)/864e5); // The third day of the new year.
  assert.equal(Days.next(p,Days.COUNTDOWN+3,Date.UTC(2027,1,9)/1000),Date.UTC(2028,0,26)/864e5);
  console.log(`PASS: ${Days.COUNT} holidays match the firmware for ${now.first.length} years`);
}

function page(){
  const {ID}=Show,ids=Page.KN_SHOW_GROUPS.flatMap(g=>g[1].map(p=>p[0]));
  assert.deepEqual([...ids].sort((a,b)=>a-b),Array.from({length:ID.MEDIA-1},(_,i)=>i+1)); // Every program is on the page once.
  assert.deepEqual([9600,115200,921600].map(Page.knShowBudget),[4,14,113]);
  const good={keys:[0,ID.FIREWORKS,ID.SNAKE,ID.MEDIA+3],idle:ID.CLOCK,minutes:5,seconds:8,button:ID.SHUFFLE};
  assert.equal(Page.knShowConfigIssue(good),'');
  for(const bad of [null,{...good,keys:[0,0,0]},{...good,keys:[0,0,0,22]},{...good,idle:ID.SNAKE},{...good,idle:ID.DECIDE},{...good,button:-1},{...good,minutes:0},{...good,minutes:NaN},{...good,seconds:121},{...good,seconds:2.5}])assert.notEqual(Page.knShowConfigIssue(bad),'');
  // A clip takes whole blocks, and replacing one gives its blocks back first.
  const block=65536;
  assert.deepEqual([null,{bytes:1},{bytes:block-4096},{bytes:block-4095},{bytes:block,audio:block}].map(info=>Page.knShowBlocks(info,block)),[0,1,1,2,3]);
  assert.equal(Page.knShowLimit({clip_max:0xff000},null),0xff000); // Older firmware: every place has its own room.
  assert.equal(Page.knShowLimit({clip_max:0xff000,room:64*block,block},null),0xff000);
  assert.equal(Page.knShowLimit({clip_max:0xff000,room:2*block,block},null),2*block-4096);
  assert.equal(Page.knShowLimit({clip_max:0xff000,room:0,block},{bytes:block,audio:block}),3*block-4096);
  assert.ok(Page.knShowLimit({clip_max:0xff000,room:0,block},null)<=0);
  assert.equal(Page.knShowLimit({clip_max:0x3ff000,room:64*block,block},null),0x3ff000); // One clip may use everything.
  // The place of a picture: no gap where it is large enough, and never out of the screen.
  const view=(zoom,x=.5,y=.5)=>({zoom,x,y}),box=(...a)=>{const p=Page.knShowPlace(...a);return [p.x,p.y,p.w,p.h].map(Math.round);};
  assert.deepEqual(box(view(1),960,544),[0,0,480,272]);assert.equal(Page.knShowWhole(960,544),1);
  assert.deepEqual(box(view(1),1080,1920),[0,-291,480,853]);assert.deepEqual(box(view(1,.5,0),1080,1920),[0,0,480,853]);assert.deepEqual(box(view(1,.5,9),1080,1920),[0,-581,480,853]);
  const whole=Page.knShowWhole(1080,1920);assert.deepEqual(box(view(whole),1080,1920),[164,0,153,272]);assert.deepEqual(box(view(whole,9),1080,1920),[0,0,153,272]);assert.deepEqual(box(view(whole,-9),1080,1920),[327,0,153,272]);
  for(const zoom of [whole,.5,1,2.5])for(const x of [-3,.2,1])for(const y of [0,.7,4]){const p=Page.knShowPlace(view(zoom,x,y),1080,1920),again=Page.knShowPlace(p.view,1080,1920),small=Page.knShowPlace(p.view,1080,1920,60,34);
    assert.ok(Math.abs(p.x-again.x)<1e-6&&Math.abs(p.y-again.y)<1e-6);assert.ok(Math.abs(small.x*8-p.x)<1e-6&&Math.abs(small.y*8-p.y)<1e-6);} // The same place in every size.
  assert.equal(Page.knShowShape(view(1),1920,1080),'影片的比例和螢幕一樣，剛好填滿。');assert.equal(Page.knShowShape(view(1),1080,1920),'影片比螢幕瘦高，上下會裁掉 68%。');
  assert.equal(Page.knShowShape(view(whole),1080,1920),'影片比螢幕瘦高，左右會留黑邊。');assert.equal(Page.knShowShape(view(1),1920,800,'圖片'),'圖片比螢幕扁長，左右會裁掉 26%。');
  assert.equal(Page.knShowShape(view(Page.knShowWhole(1920,800)),1920,800),'影片比螢幕扁長，上下會留黑邊。');assert.match(Page.knShowShape(view(2),1080,1920),/^影片比螢幕瘦高，四周會裁掉一些（左右 50%、上下 84%）。$/);
  // Large pixels when a fine film would be too much for the screen.
  const noisy=n=>Show.encode(Array.from({length:30},(_,f)=>Uint16Array.from({length:8160},(_,i)=>i<n?(i+f)%2*65535:0)),120,68,100);
  assert.equal(Page.knShowSmooth(noisy(200),921600),true);assert.equal(Page.knShowSmooth(noisy(600),921600),false);assert.equal(Page.knShowSmooth(noisy(200),115200),false);
  // Every holiday has its own picture, and only for its built-in program.
  const scenes=Days.defaults().show.map((show,day)=>Days.scene(day,show));assert.equal(new Set(scenes.slice(Days.OWN)).size,Days.COUNT-Days.OWN);assert.ok(scenes.every(Boolean));assert.equal(Days.scene(6,Show.ID.SNAKE),0);
  assert.equal(Page.knShowLocal(new Date(2027,0,1,0,0,5)),Date.UTC(2027,0,1,0,0,5)/1000);
  // Colours: tiny changes are ignored, real ones are not.
  const flat=v=>Uint8ClampedArray.from({length:16},(_,i)=>i%4===3?255:v),one=Page.knShowColors(flat(100));
  assert.deepEqual(Page.knShowColors(flat(112),one),one);assert.notDeepEqual(Page.knShowColors(flat(160),one),one);
  let kept=one;const wait=new Uint8Array(4);for(let i=0;i<3;i++)kept=Page.knShowColors(flat(112),kept,wait);assert.deepEqual(kept,Page.knShowColors(flat(112)));
  // Two frames, a transparent second frame and a local palette. Checked against another decoder.
  const gif=Page.knShowReadGif(Buffer.from(GIF.file,'base64'));
  assert.deepEqual([gif.w,gif.h,gif.length,gif.frames.map(f=>f.at)],[GIF.w,GIF.h,GIF.length,GIF.at]);
  assert.deepEqual(gif.frames.map(f=>Buffer.from(f.data).toString('base64')),GIF.frames);
  for(const bad of [Buffer.from('hello'),Buffer.from(GIF.file,'base64').subarray(0,40)])assert.throws(()=>Page.knShowReadGif(bad),/損壞/);
}
async function api(program){
  const child=require('node:child_process').spawn(program,{stdio:['pipe','pipe','inherit']}),waiting=[];
  require('node:readline').createInterface({input:child.stdout}).on('line',line=>waiting.shift()(JSON.parse(line)));
  child.on('exit',code=>{while(waiting.length)waiting.shift()({exit:code});});
  const call=(path,body)=>new Promise(done=>{waiting.push(done);child.stdin.write(path+(body?' '+JSON.stringify(body):'')+'\n');});
  const status=async(path,body,want=200)=>assert.equal((await call('/api/show/'+path,body)).status,want,path+' '+JSON.stringify(body).slice(0,200));
  const crc=bytes=>{let v=~0;for(const b of bytes){v^=b;for(let i=0;i<8;i++)v=v>>>1^(v&1?0xedb88320:0);}return ~v>>>0;},owner='0123456789abcdef',{ID}=Show;
  let now=await call('/api/show');
  assert.equal(Page.knShowConfigIssue(now.config),'');assert.equal(now.config.profile,0);
  assert.deepEqual([now.playing,now.online,now.storage,now.programs,now.clock,now.clip_max,now.clips,now.words],[0,true,true,true,false,0x3ff000,Array(4).fill(null),Array(8).fill(null)]);
  assert.deepEqual([now.day_clips,now.room,now.block],[Array(Days.COUNT).fill(null),64*65536,65536]);
  await status('time',{local:1798157998});assert.equal((await call('/api/show')).clock,true);
  for(const bad of [{},{local:5},{local:'1798157998'},{local:1798157998,x:1}])await status('time',bad,400);

  // Upload a clip like the website, repeating a chunk as after a lost answer.
  const clip=clips[0],data=Buffer.from(clip.data),info={slot:2,w:clip.w,h:clip.h,ms:clip.ms,frames:clip.frames,bytes:data.length,crc32:crc(data),name:'生日影片'};
  await status('play',{id:ID.MEDIA+2},409);
  await status('upload/begin',{owner,...info});
  for(let at=0;at<data.length;at+=1024){
    const part=data.subarray(at,at+1024),body={owner,offset:at,data:part.toString('base64'),crc32:crc(part)};
    assert.ok(Buffer.byteLength(JSON.stringify({id:2147483647,path:'/api/show/upload/chunk',body}))+7<=1700); // One USB line.
    await status('upload/chunk',body);if(at===1024)await status('upload/chunk',body);
  }
  await status('upload/commit',{owner});await status('upload/commit',{owner});
  now=await call('/api/show');assert.deepEqual(now.clips,[null,null,{name:'生日影片',w:60,ms:100,frames:24,bytes:data.length},null]);
  for(const bad of [{...info,owner},{owner,...info,slot:23},{owner,...info,w:0},{owner,...info,name:5},{owner,...info,bytes:0x3ff001},{owner,...info,ms:70000},{owner:'x',...info},{owner,...info,extra:1}].slice(1))await status('upload/begin',bad,400);
  await status('upload/chunk',{owner,offset:0,data:'####',crc32:0},400);await status('upload/chunk',{owner,offset:0,data:'AAAA',crc32:0},409);await status('upload/what',{owner},400);

  // What the keyboard then draws is the clip, cell by cell.
  await status('play',{id:ID.MEDIA+2});assert.equal((await call('/api/show')).playing,ID.MEDIA+2);
  const screen=new Uint16Array(480*272),draw=lines=>{for(const line of lines){const n=line.slice(line.indexOf(' ')+1).split(',').map(Number);
    if(line.startsWith('cls'))screen.fill(n[0]);else if(line.startsWith('fill'))for(let y=n[1];y<n[1]+n[3];y++)screen.fill(n[4],y*480+n[0],y*480+n[0]+n[2]);else assert.fail(line);}};
  const frames=[];{const state=new Uint16Array(60*34);let at=0;for(let f=0;f<24;f++){const count=clip.data[at]|clip.data[at+1]<<8;at+=2;for(let i=0;i<count;i++,at+=5){const from=clip.data[at]|clip.data[at+1]<<8;state.fill(clip.data[at+3]|clip.data[at+4]<<8,from,from+clip.data[at+2]);}frames.push(state.slice());}}
  const found=new Set();
  for(let i=0;i<150;i++){
    draw((await call('/test/run',{ms:33})).lines);
    const cells=Uint16Array.from({length:60*34},(_,k)=>screen[(k/60|0)*8*480+k%60*8]);
    found.add(frames.findIndex(f=>f.every((v,k)=>v===cells[k])));
  }
  for(let f=0;f<24;f++)assert.ok(found.has(f),'clip frame '+f+' never reached the screen');
  await status('delete',{slot:2});now=await call('/api/show');assert.deepEqual([now.playing,now.clips[2]],[0,null]);await status('delete',{slot:23},400);

  // A picture with sound: the sound follows the picture in the same upload.
  const sound=Buffer.from(Sound.encode(tone())),film=Buffer.concat([data,sound]),both={...info,slot:0,audio:sound.length,crc32:crc(film),name:'有聲音'};
  for(const bad of [{...both,audio:100},{...both,audio:0x3ff000},{...both,audio:-256}])await status('upload/begin',{owner,...bad},400);
  await status('upload/begin',{owner,...both});await status('upload/commit',{owner},409);
  for(let at=0;at<film.length;at+=1024){const part=film.subarray(at,at+1024);await status('upload/chunk',{owner,offset:at,data:part.toString('base64'),crc32:crc(part)});}
  await status('upload/commit',{owner});assert.deepEqual((await call('/api/show')).clips[0],{name:'有聲音',w:60,ms:100,frames:24,bytes:data.length,audio:sound.length});

  // Holidays: settings, a trial, and the start by themselves at the right time.
  now=await call('/api/show');assert.deepEqual(now.days,Days.defaults());assert.ok(now.local>1798157998&&now.local<1798157998+30);assert.deepEqual([now.mic,now.day,now.day_words],[false,0,Array(4).fill(null)]);
  const days={...Days.defaults(),seconds:10,volume:40};days.month[0]=12;days.date[0]=25;days.show[0]=ID.MEDIA;days.show[Days.COUNTDOWN+1]=0;
  assert.ok(Buffer.byteLength(JSON.stringify({id:2147483647,path:'/api/show/days',body:days}))+7<=1700);
  await status('days',days);assert.deepEqual((await call('/api/show')).days,days);
  for(const bad of [{...days,to:9},{...days,x:1},{...days,show:[1]},{...days,volume:'5'}])await status('days',bad,400);
  await status('text',{index:8,w:8,h:1,bits:'qg==',label:'媽媽生日'});assert.deepEqual((await call('/api/show')).day_words,['媽媽生日',null,null,null]);await status('text',{index:8});
  await status('day',{day:0});now=await call('/api/show');assert.deepEqual([now.playing,now.day],[ID.MEDIA,1]);
  await status('day',{day:Days.COUNTDOWN+1},409);for(const bad of [{day:Days.COUNT},{day:-1},{},{day:0,x:1}])await status('day',bad,400);
  await status('play',{id:0});
  const noon=Date.UTC(2026,11,24,11,59,50)/1000;await status('time',{local:noon});
  await call('/test/run',{ms:2500});now=await call('/api/show');assert.deepEqual([now.playing,now.day],[ID.CONFETTI,Days.COUNT]); // As soon as the time is known.
  assert.equal((await call('/test/run',{ms:33,down:2})).sent,2);assert.equal((await call('/api/show')).playing,0); // A key ends it and still works.
  await call('/test/run',{ms:4000});assert.equal((await call('/api/show')).playing,0);
  await call('/test/set',{mic:1});await call('/test/run',{ms:9000});assert.deepEqual([(await call('/api/show')).playing,(await call('/api/show')).mic],[0,true]); // Noon, but somebody is in a call.
  await call('/test/set',{mic:0});await call('/test/run',{ms:1500});assert.equal((await call('/api/show')).day,Days.COUNT);await call('/test/run',{ms:10500});assert.equal((await call('/api/show')).playing,0);
  await status('delete',{slot:0});await status('days',Days.defaults());

  // Every holiday can have a clip of its own. The page chooses between it and the program.
  const day=Days.COUNT-1,mine={...Days.defaults(),seconds:5};mine.mine[day]=1;
  const send=async(slot,bytes,extra)=>{await status('upload/begin',{owner,...info,slot,...extra,crc32:crc(bytes)});for(let at=0;at<bytes.length;at+=1024){const part=bytes.subarray(at,at+1024);await status('upload/chunk',{owner,offset:at,data:part.toString('base64'),crc32:crc(part)});}await status('upload/commit',{owner});};
  assert.ok(Buffer.byteLength(JSON.stringify({id:2147483647,path:'/api/show/days',body:{...mine,mine:Array(Days.COUNT).fill(1),show:Array(Days.COUNT).fill(21),sound:Array(Days.COUNT).fill(12)}}))+7<=1700);
  await status('days',mine);await status('day',{day});assert.equal((await call('/api/show')).playing,ID.CONFETTI); // No clip yet.
  await send(4+day,data,{name:'聖誕影片'});now=await call('/api/show');
  assert.deepEqual([now.day_clips[day],now.day_clips[day-1],now.clips,now.room],[{name:'聖誕影片',w:60,ms:100,frames:24,bytes:data.length},null,Array(4).fill(null),(64-Math.ceil((4096+data.length)/65536))*65536]);
  await status('day',{day});now=await call('/api/show');assert.deepEqual([now.playing,now.day],[ID.CHOICES+day,1+day]);
  await call('/test/run',{ms:4600});assert.equal((await call('/api/show')).playing,ID.CHOICES+day);await call('/test/run',{ms:400});assert.equal((await call('/api/show')).playing,0); // Two rounds of 2.4 seconds.
  const {mine:gone,...older}=mine;await status('days',older);assert.deepEqual((await call('/api/show')).days,mine);
  for(const bad of [{...mine,mine:[1]},{...mine,mine:Array(Days.COUNT).fill(2)},{...mine,mine:1}])await status('days',bad,400);
  await status('config',{profile:0,keys:[ID.CHOICES+day,0,0,0],idle:0,minutes:5,seconds:8,button:0},400); // Settings name only the four files.
  await status('day',{day});await status('delete',{slot:4+day});now=await call('/api/show');assert.deepEqual([now.playing,now.day_clips[day],now.room],[0,null,64*65536]);
  await status('days',Days.defaults());

  // Words, settings, a game and refused operations.
  const bits=Buffer.alloc(28*24,0xa5);
  await status('text',{index:0,w:220,h:24,bits:bits.toString('base64'),label:'新婚快樂新婚快樂新婚快樂新婚快樂'});await status('text',{index:7,w:0,h:0,bits:'',label:''});
  now=await call('/api/show');assert.deepEqual(now.words,['新婚快樂新婚快樂新婚快樂新婚快樂',null,null,null,null,null,null,'']);
  await status('text',{index:0});assert.equal((await call('/api/show')).words[0],null);
  for(const bad of [{index:12},{index:0,w:8,h:1,bits:'AAAA',label:'x'},{index:0,w:221,h:1,bits:bits.toString('base64'),label:'x'},{index:0,w:8,h:1,bits:'qg=='},{index:0,w:8,h:1,bits:'qg==',label:3}])await status('text',bad,400);
  const config={profile:0,keys:[ID.FIREWORKS,0,0,ID.WHACK],idle:ID.CLOCK,minutes:1,seconds:4,button:ID.EYES};
  await status('config',config);assert.deepEqual((await call('/api/show')).config,config);await status('config',{...config,profile:1},409);await status('config',{...config,idle:ID.WHACK},400);
  assert.equal((await call('/test/run',{ms:33,down:1})).sent,1);assert.equal((await call('/api/show')).playing,ID.FIREWORKS);
  await call('/test/run',{ms:4500});assert.equal((await call('/api/show')).playing,0);
  assert.equal((await call('/test/run',{ms:33,down:8})).sent,0);assert.equal((await call('/api/show')).playing,ID.WHACK);
  await status('play',{id:0});await status('play',{id:41},400);await call('/test/set',{screen:0});await status('play',{id:1},409);
  await call('/test/set',{screen:1,recording:1});await status('play',{id:1});for(const [path,body] of [['config',config],['days',days],['text',{index:0}],['delete',{slot:1}],['upload/begin',{owner,...info}]])await status(path,body,409);
  child.stdin.end();console.log('PASS: website and firmware API: clip upload and playback, words, settings, refused operations');
}
function wifi(){
  const W=require('../web-console/wifi.js'),zone={offset:28800,changes:[]};
  assert.deepEqual(W.zone(1766620800000,()=>28800),zone);
  const summer=d=>d.getTime()/1000>=1774746000&&d.getTime()/1000<1792890000?3600:0;
  assert.deepEqual(W.zone(1766620800000,summer),{offset:0,changes:[[1774746000,3600],[1792890000,0]]});
  assert(W.current(null,zone));assert(W.current(zone,zone));assert(!W.current({offset:0,changes:[]},zone));
  assert(W.current({offset:0,changes:[[1774746000,3600],[1792890000,0]]},{offset:3600,changes:[[1792890000,0]]},1780000000000));
  for(const [ssid,password,lock] of [['home','12345678',1],['家裡','a b!~123',1],['Guest','',0],['x'.repeat(32),'f'.repeat(64),1],['home','x'.repeat(63),1]])assert.equal(W.issue(ssid,password,lock),'',ssid);
  for(const [ssid,password,lock] of [['','12345678',1],['家'.repeat(11),'12345678',1],['home','',1],['home','1234567',1],['home','密碼密碼密碼密碼',1],['home','x'.repeat(64),1],['work','12345678',2]])assert.notEqual(W.issue(ssid,password,lock),'',ssid+password);
  for(const result of ['missing','password','address','time','failed'])assert(W.trouble(result,'home').includes('「home」'));
  assert.equal(W.trouble('ok','home'),'');assert.equal(W.trouble('none','home'),'');
  assert.deepEqual([5,90,7200,200000].map(W.ago),['剛剛','1 分鐘前','2 小時前','2 天前']);
  const info={step:'idle',result:'ok',ssid:'home',synced:3,zone,scans:1,networks:[{ssid:'home',rssi:-40,lock:1}]};
  assert(W.valid(info));for(const bad of [null,{},{...info,step:'x'},{...info,networks:null},{...info,networks:[{ssid:1,lock:1}]},{...info,zone:{}}])assert(!W.valid(bad));
}
