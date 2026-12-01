#!/usr/bin/env node
/** Offline-only Node adapter. Production parser and analyses live in src/cli-core.ts. */
import {readFile,open,lstat} from 'node:fs/promises';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {runCli,isSafeOutputFilename,cliStatusLine} from '../dist/src/cli-core.js';

const base=path.dirname(fileURLToPath(import.meta.url));
void base;
const provider={
  async read(filename,maxBytes){
    if(!isSafeOutputFilename(filename))throw new Error('Invalid local archive path');
    const info=await lstat(filename);
    if(!info.isFile()||info.isSymbolicLink())throw new Error('Archive must be a regular local file');
    if(info.size<28||info.size>maxBytes)throw new Error('Archive size exceeds source protocol limits');
    const bytes=await readFile(filename);
    if(bytes.length!==info.size)throw new Error('Archive changed during reading');
    return bytes;
  }
};
const result=await runCli(process.argv.slice(2),provider);
if(result.exitCode!==0) {
  console.error(cliStatusLine(result));process.exitCode=result.exitCode;
} else if(result.output!==null) {
  try{
    if(!isSafeOutputFilename(result.output))throw new Error('Unsafe output path');
    // wx is exclusive; a competing writer can never overwrite a pre-existing file.
    const out=await open(result.output,'wx',0o600);
    try{await out.writeFile(result.content,{encoding:'utf8'});}finally{await out.close();}
    console.log(`Saved source-only ${result.kind} review locally: ${path.basename(result.output)}`);
  }catch(error){console.error(error instanceof Error?error.message:'Write failed');process.exitCode=5;}
} else process.stdout.write(result.content);
