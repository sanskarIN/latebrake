/** Compile the application's ES modules into a self-contained test-only CJS loader.
 * This is solely for a DOM smoke test in sandboxed Chromium environments where
 * all navigation is blocked; the published web build keeps CSP and ES modules.
 */
import {createRequire} from 'node:module';
import {dirname,resolve} from 'node:path';
const require=createRequire(import.meta.url);
let ts;
try{ts=require('typescript');}
catch{ts=require(resolve(dirname(process.execPath),'../lib/node_modules/typescript/lib/typescript.js'));}
import {readFile,readdir,writeFile} from 'node:fs/promises';
import {join} from 'node:path';
const root='src';
const sources=(await readdir(root)).filter(name=>name.endsWith('.ts'));
const factories=[];
for(const file of sources){
  const source=await readFile(join(root,file),'utf8');
  const transpiled=ts.transpileModule(source,{compilerOptions:{
    target:ts.ScriptTarget.ES2022,module:ts.ModuleKind.CommonJS}}).outputText;
  factories.push(`${JSON.stringify(file.replace(/\.ts$/,'.js'))}:(require,exports,module)=>{\n${transpiled}\n}`);
}
const bundle=`(()=>{\nconst factories={${factories.join(',\n')}};\n`+
`const cache=new Map();\nfunction require(name){const key=name.replace(/^\\.\\//,'');`+
`if(cache.has(key))return cache.get(key).exports;`+
`if(!factories[key])throw new Error('Unknown smoke module '+key);`+
`const module={exports:{}};cache.set(key,module);factories[key](require,module.exports,module);return module.exports;}\n`+
`require('main.js');\n})();\n`;
await writeFile('dist/smoke-app.js',bundle);
console.log(`Smoke-only bundle: ${sources.length} source modules, ${bundle.length} bytes`);
