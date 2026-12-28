// Pass a dump from r4/tools/test-screen.py to compare the preview with the firmware.
const assert=require('node:assert/strict');
const fs=require('node:fs');
const {knScreenDefaults:defaults,knScreenIssue:issue,knScreenCommands:commands,knScreenColor:color,knScreenView:view}=require('../web-console/screen.js');
for(const profile of [0,1,2]){assert.equal(issue(defaults(profile)),'');assert.equal(defaults(profile).layout,profile);}
const base=defaults(0);
for(const bad of [null,{},{...base,layout:7},{...base,theme:-1},{...base,dim:9},{...base,dim:55.5},{...base,show:8},{...base,names:['','','']},
  {...base,names:['123456789','','','']},{...base,names:['複製','','','']},{...base,note:'a"b'},{...base,note:'a\\b'},{...base,note:'x'.repeat(17)}])assert.notEqual(issue(bad),'');
assert.match(issue({...base,names:['','複製','','']}),/第 2 顆鍵.*英數/);
assert.equal(color(0),'#000000');assert.equal(color(65535),'#ffffff');assert.equal(color(2180),'#081021');
const mix=[[6,100,12,0,0],[1,80,12,0,0],[5,0,12,0,0],[3,33,12,0,0]].flat();
const state={config:{volume:10,brightness:64,sound:2,mix,keycodes:[16,104,0,4],modifiers:[3,0,0,0]},usb_connected:true,recording:{state:0,sd_ready:false},macros:{enabled:2},keys:1,
  usb_audio:{mic:{active:true,muted:false,db:0}}};
let v=view(defaults(2),state,2);
assert.deepEqual([v.source,v.level,v.mic,v.keys],[[2,1,5,3],[100,80,0,33],1,1]);
assert.equal(view(base,{...state,usb_audio:{mic:{active:true,muted:true,db:0}}},0).mic,2);
assert.equal(view(base,{...state,usb_audio:{mic:{active:true,muted:false,db:-128}}},0).mic,2);
assert.equal(view(base,{...state,usb_audio:undefined},0).mic,0);
const words=commands(view(base,state,0)).join('\n');
for(const label of ['"COMBO"','"MACRO"','"OFF"','"A"','RGB 25%','USB ON   SD --'])assert.ok(words.includes(label),label);
assert.ok(commands(view(base,null,0)).some(line=>line.includes('"F13"')));
const {knUsageCommands:usage,knUsageSample:sample,knUsagePreview:preview,knUsagePrompt}=require('../web-console/usage-screen.js');
for(const [data,page] of [[sample(),0],[sample(),1],[sample(),2],[null,0]])for(const line of usage({data,page,age:0,dim:100,theme:0})){ // Everything stays on the screen.
  if(!line.startsWith('fill'))continue;
  const [x,y,w,h]=line.slice(5).split(',').map(Number);assert.ok(x>=0&&y>=0&&w>0&&h>0&&x+w<=480&&y+h<=272,line);
}
const feeder=fs.readFileSync(require('node:path').join(__dirname,'../r4/tools/usage-feed.py'),'utf8');
const prompt=knUsagePrompt('https://example.com/usage-feed.pyz');assert.ok(prompt.includes('https://example.com/usage-feed.pyz'));
for(const option of prompt.match(/--[a-z]+/g))assert.ok(feeder.includes(`"${option}"`),option); // The setup text only names what exists.
assert.ok(['auth.json','--install'].every(text=>prompt.includes(text)));
assert.match(preview({layout:5,dim:100,theme:1})[1],/^cls \d+$/);
let compared=0, pages=0;
if(process.argv[2])for(const line of fs.readFileSync(process.argv[2],'utf8').split(/\r?\n/).filter(Boolean)){
  const item=JSON.parse(line);
  if(item.usage){assert.deepEqual(usage(item.usage),item.commands);pages++;continue;}
  assert.equal(issue(item.view.style),'');
  assert.deepEqual(commands(item.view),item.commands);compared++;
}
if(process.argv[2])assert.deepEqual([compared,pages],[720,200]);
console.log('PASS: screen settings, live state mapping and colours'+(compared?`; ${compared} previews and ${pages} usage pages match the firmware`:''));
