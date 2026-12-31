#!/usr/bin/env node
/** Static source contract that ensures offline UI wiring and CSP stay coherent. */
import {readFile,readdir} from 'node:fs/promises';
import {join} from 'node:path';
import assert from 'node:assert/strict';
const html=await readFile('public/index.html','utf8');
const css=await readFile('public/styles.css','utf8');
const main=await readFile('src/main.ts','utf8');
const dom=await readFile('src/dom.ts','utf8');
let checks=0;
function check(condition,message){assert.ok(condition,message);checks++;}
const ids=[...html.matchAll(/\bid="([A-Za-z][A-Za-z0-9_-]*)"/g)].map(m=>m[1]);
const unique=new Set(ids);
check(unique.size===ids.length,'Duplicate UI ids prevent deterministic event wiring');
const required=[...main.matchAll(/\bel(?:<[^>]*>)?\(['"]([^'"\s]+)['"]\)/g)].map(m=>m[1]);
for(const id of new Set(required))check(unique.has(id),`Missing HTML control: ${id}`);
check(html.includes('Content-Security-Policy'),'Explicit CSP is required');
check(/default-src\s+[^;]*'none'/.test(html),'CSP must refuse unlisted resources');
check(!/<script[^>]+src="https?:/i.test(html),'External scripts are forbidden');
check(!/<link[^>]+href="https?:/i.test(html),'External stylesheets are forbidden');
check(!/<form[^>]+action="https?:/i.test(html),'External form submissions are forbidden');
check(!/<iframe\b/i.test(html),'No embedded cross-origin frames');
check(!/@import\s+url\(\s*['"]?https?:/i.test(css),'No remote CSS imports');
check(!/url\(\s*['"]?https?:/i.test(css),'No remote CSS resources');
check(/aria-live\s*=/.test(html),'Announced update region required');
check(/role="status"/.test(html),'Readable status region required');
check(/\.textContent\s*=/.test(dom),'Use textContent for untrusted text');
const controls=[...html.matchAll(/<(button|input|select|textarea)\b([^>]*)>/gi)];
for(const match of controls){
  const type=match[1],attrs=match[2],tag=match[0];
  const role=/aria-label=|aria-labelledby=|\bid=|\btitle=/.test(attrs);
  const next=html.slice((match.index??0)+tag.length);
  const namedButton=type.toLowerCase()==='button'&&/^[^<]{1,100}<\/button>/i.test(next);
  const parentIsLabel=type.toLowerCase()==='input'&&/<label>[^<>]*$/.test(html.slice(0,match.index));
  check(role||namedButton||parentIsLabel,`${type} control needs a stable accessible label or id`);
}
const tsFiles=(await readdir('src')).filter(name=>name.endsWith('.ts'));
for(const file of tsFiles){
  const text=await readFile(join('src',file),'utf8');
  check(!/\bfetch\s*\(|\bXMLHttpRequest\b|\bWebSocket\s*\(/.test(text),
    `Offline reviewer must not request remote resources: ${file}`);
  check(!/\binnerHTML\s*=/.test(text),
    `Source-driven HTML assignment forbidden: ${file}`);
}
// Exercise the actual UI method without a browser build or installed dependencies.
const importSource=main.match(
  /  private async importPrimary\(file:File\|null\):Promise<void> (\{[\s\S]*?)\n  private activate\(/);
assert.ok(importSource,'Primary import feedback method is missing');
class TestAbortController {
  signal={aborted:false};
  abort(){this.signal.aborted=true;}
}
const oldReplay={filename:'current.lbrs',timeline:{identity:'current',size:20}};
const newReplay={filename:'chosen.lbrs',timeline:{identity:'chosen',size:30}};
function importFixture({notes=0,shelfFull=false,load=async()=>newReplay,accept=false}={}){
  let status=oldReplay.filename;
  const notices=[],confirmations=[];
  const run=Function('AbortController','text','filenameLabel','loadLocalReplay','window',
    'return async function(file) '+importSource[1])(
    TestAbortController,(_id,value)=>{status=value;},name=>name,load,
    {confirm(message){confirmations.push(message);return accept;}});
  const state={
    primary:oldReplay,notebook:{size:notes},clips:{size:0},loadController:null,
    shelf:{add(){return {status:shelfFull?'eviction-required':'accepted'};}},
    activate(replay){this.primary=replay;status=replay.filename;},
    renderShelf(){},
    announce(...args){notices.push(args);}
  };
  return {state,notices,confirmations,start:(name)=>run.call(state,{name}),status:()=>status};
}
for(const options of [{notes:1},{shelfFull:true}]){
  const f=importFixture(options);
  await f.start('chosen.lbrs');
  check(f.confirmations.length===1&&f.state.primary===oldReplay&&f.state.loadController===null&&
    f.status()==='current.lbrs'&&f.notices[0]?.[0]==='Replay import cancelled. Current replay kept.',
    'Declining either import confirmation must restore the active replay status');
}
const accepted=importFixture({notes:1,accept:true});
await accepted.start('chosen.lbrs');
check(accepted.state.primary===newReplay&&accepted.status()==='chosen.lbrs',
  'Accepting the replay switch must activate the imported replay');
const failed=importFixture({load:async()=>{throw new Error('Invalid replay');}});
await failed.start('chosen.lbrs');
check(failed.state.primary===oldReplay&&failed.status()==='current.lbrs'&&failed.notices[0]?.[1]===true,
  'Import failure must restore the active replay and announce the error');
const pending=[];
const overlap=importFixture({notes:1,load:()=>new Promise(resolve=>pending.push(resolve))});
const older=overlap.start('older.lbrs');
const newer=overlap.start('newer.lbrs');
pending[0](newReplay);await older;
check(overlap.status()==='Loading newer.lbrs…'&&overlap.confirmations.length===0,
  'A superseded request must not overwrite the active request status or ask for confirmation');
pending[1](newReplay);await newer;
check(overlap.status()==='current.lbrs'&&overlap.confirmations.length===1,
  'The active request must restore current replay status when declined');
console.log(`PASS ${checks} UI source-contract checks across ${tsFiles.length} modules`);
