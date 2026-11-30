#!/usr/bin/env node
/** Validate distributable browser files and internal dependency integrity after TypeScript build. */
import {readFile,stat,readdir,realpath} from 'node:fs/promises';
import {join,dirname,resolve,relative} from 'node:path';
import assert from 'node:assert/strict';
const root=resolve('dist');
const entry=join(root,'index.html');
const html=await readFile(entry,'utf8');
const css=await readFile(join(root,'styles.css'),'utf8');
let inspected=0,bytes=0;
const traversed=new Set();
function inside(directory,file){
  const path=relative(directory,file);
  return path&&!path.startsWith('..')&&!path.startsWith('/')&&!path.includes('\\');
}
async function scan(file){
  const actual=await realpath(file);
  assert.ok(inside(root,actual),`Outside dist: ${file}`);
  if(traversed.has(actual))return;
  traversed.add(actual);
  const stats=await stat(actual);
  assert.ok(stats.isFile(),`Not a regular browser source file: ${file}`);
  assert.ok(stats.size>0&&stats.size<2_000_000,`Unbounded browser module: ${file}`);
  inspected++;bytes+=stats.size;
  const source=await readFile(actual,'utf8');
  assert.ok(!/\bfetch\s*\(|\bXMLHttpRequest\b|\bnew\s+WebSocket/.test(source),
    `Network API appears in offline browser code: ${file}`);
  assert.ok(!/\bimport\s*\(\s*[^'"\s]/.test(source),
    `Dynamic import rejected in fully isolated source bundle: ${file}`);
  assert.ok(!/\b(?:eval|Function)\s*\(/.test(source),
    `Dynamic executable source rejected: ${file}`);
  const references=[...source.matchAll(/\b(?:import|export)\s+(?:[^;]*?\s+from\s+)?['"](\.[^'"]+)['"]/g)]
    .map(match=>match[1]);
  for(const imported of references){
    const next=resolve(dirname(actual),imported);
    assert.ok(inside(root,next),`Unexpected external browser import ${imported} in ${file}`);
    assert.ok(next.endsWith('.js'),`Non-portable browser import ${imported} in ${file}`);
    await scan(next);
  }
}
const scripts=[...html.matchAll(/<script\b([^>]*)>/g)];
assert.equal(scripts.length,1,'Exactly one local entry script expected');
const src=scripts[0][1].match(/\bsrc="([^"]+)"/);
assert.ok(src&&src[1].startsWith('./'), 'Browser entry must be relative');
assert.ok(scripts[0][1].includes('type="module"'),'Module semantics required');
await scan(resolve(root,src[1]));
assert.ok(traversed.size>=20,`Unexpectedly small compiled browser graph: ${traversed.size}`);
assert.ok(html.includes("connect-src 'none'"),'No network CSP missing');
assert.ok(html.includes("default-src 'none'"),'Fail-closed CSP missing');
assert.ok(html.includes("form-action 'none'"),'No form posting CSP missing');
assert.ok(html.includes("object-src 'none'"),'Active embed CSP missing');
assert.ok(!/@import[^;]*https?:/i.test(css),'Remote stylesheet reference');
assert.ok(!/url\([^)]*https?:/i.test(css),'Remote stylesheet resource');
assert.ok(!/<script[^>]*https?:/i.test(html),'External script reference');
assert.ok(!/<iframe\b/i.test(html),'Cross-origin iframe in generated page');
const dirs=await readdir(join(root,'src'),{withFileTypes:true});
assert.ok(dirs.filter(x=>x.isFile()&&x.name.endsWith('.js')).length>=20,
  'Unexpectedly few compiled source files');
const total=bytes+Buffer.byteLength(html)+Buffer.byteLength(css);
assert.ok(total<4_000_000,'Distributable source exceeded fixed offline budget');
console.log(`PASS offline dist: ${inspected} reachable JS modules, ${total} bytes, `+
  'CSP default-deny, no network dependencies, no dynamic code');
