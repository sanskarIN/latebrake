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
console.log(`PASS ${checks} UI source-contract checks across ${tsFiles.length} modules`);
