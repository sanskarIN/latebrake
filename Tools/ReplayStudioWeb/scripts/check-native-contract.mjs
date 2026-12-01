#!/usr/bin/env node
/** Fail closed when portable Unreal C++ and browser wire-layout constants diverge. */
import {readFile} from 'node:fs/promises';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {ARCHIVE_MAGIC,ARCHIVE_VERSION,CAR_COUNT,CAR_BYTES,FRAME_BYTES,
  HEADER_BYTES,MAX_ARCHIVE_BYTES,MAX_FRAMES} from '../dist/src/domain.js';

const ownDir=path.dirname(fileURLToPath(import.meta.url));
const repositoryRoot=path.resolve(ownDir,'../../..');
const archivePath=path.join(repositoryRoot,'Source','Latebrake','Public','ReplayStudio',
  'ReplayStudioArchive.h');
const typesPath=path.join(repositoryRoot,'Source','Latebrake','Public','ReplayStudio',
  'ReplayStudioTypes.h');
let archive,types;
try{
  [archive,types]=await Promise.all([readFile(archivePath,'utf8'),readFile(typesPath,'utf8')]);
}catch(error){
  console.error('Native ReplayStudio v2 contract is unavailable:',error.message);
  process.exitCode=2;
}
if(archive&&types) {
  const checks=[
    ['native magic',/ArchiveMagic\s*\{[\s\S]*?'L'\s*,\s*'B'\s*,\s*'R'\s*,\s*'S'\s*,\s*'T'\s*,\s*'U'\s*,\s*'D'\s*,\s*'2'/u.test(archive)&&ARCHIVE_MAGIC==='LBRSTUD2'],
    ['archive v2',/ArchiveVersion\s*=\s*2\s*;/u.test(archive)&&ARCHIVE_VERSION===2],
    ['six actor slots',/CarCount\s*=\s*6\s*;/u.test(types)&&CAR_COUNT===6],
    ['480 sample capacity',/MaximumSamples\s*=\s*480\s*;/u.test(types)&&MAX_FRAMES===480],
    ['header structure',/ArchiveHeaderBytes\s*=\s*8\s*\+\s*4\s*\+\s*4\s*\+\s*4\s*\+\s*4/u.test(archive)&&HEADER_BYTES===24],
    ['97-byte chassis sample',/ArchiveCarBytes\s*=\s*8\s*\+\s*11\s*\*\s*8\s*\+\s*1/u.test(archive)&&CAR_BYTES===97],
    ['622-byte source frame',/ArchiveFrameBytes\s*=\s*3\s*\*\s*8\s*\+\s*2\s*\*\s*8\s*\+\s*CarCount\s*\*\s*ArchiveCarBytes/u.test(archive)&&FRAME_BYTES===622],
    ['bounded maximum archive',/MaximumArchiveBytes\s*=\s*\n?\s*ArchiveHeaderBytes\s*\+\s*MaximumSamples\s*\*\s*ArchiveFrameBytes\s*\+\s*4/u.test(archive)&&MAX_ARCHIVE_BYTES===HEADER_BYTES+MAX_FRAMES*FRAME_BYTES+4],
    ['CRC polynomial',/0xedb88320u/u.test(archive)],
    ['little-endian U64',/value\s*>>\s*\(i\s*\*\s*8\)/u.test(archive)],
    ['mandatory physical flags',/flags\s*!=\s*0x07u/u.test(archive)],
    ['no unbounded archive count',/count\s*>\s*MaximumSamples/u.test(archive)],
    ['source-only frame validation',/!frame\.sourceOnly/u.test(types)]
  ];
  const broken=checks.filter(([,passed])=>!passed);
  for(const [name,passed] of checks)
    console.log(`${passed?'PASS':'FAIL'} native/browser archive contract: ${name}`);
  console.log(`${checks.length-broken.length}/${checks.length} native browser contract checks passed`);
  if(broken.length)process.exitCode=1;
}
