import {test} from 'node:test';
import assert from 'node:assert/strict';
import {parseArchive,archiveSizeForFrames,validateArchiveBytes,matchesCanonicalLayout,
  BinaryCursor} from '../src/binary.js';
import {CAR_BYTES,FRAME_BYTES,HEADER_BYTES,ArchiveError} from '../src/domain.js';
import {makeFrames,encodeFixture,corruptAndReseal} from './fixtures.js';

test('binary wire layout matches native C++ v2 source contract',()=>{
  assert.equal(CAR_BYTES,97);assert.equal(FRAME_BYTES,622);
  assert.equal(HEADER_BYTES,24);assert.ok(matchesCanonicalLayout());
  assert.equal(archiveSizeForFrames(40),24908);
});
test('valid archive is exactly parsed with bigint actor identity',()=>{
  const bytes=encodeFixture(makeFrames(80));
  const archive=parseArchive(bytes);
  assert.equal(archive.frames.length,80);assert.equal(archive.sizeBytes,bytes.length);
  assert.equal(archive.frames[0].cars[5].actor,105n);
  assert.equal(archive.frames[79].sourceFrame,80n);
  assert.equal(archive.imported,true);assert.equal(archive.authoritative,false);
  assert.ok(archive.identity.includes('80'));
});
test('canonical CRC detects changed message bytes',()=>{
  const bytes=encodeFixture(makeFrames(12));
  bytes[HEADER_BYTES+80]^=0x20;
  assert.throws(()=>parseArchive(bytes),(e:unknown)=>e instanceof ArchiveError&&e.reason==='checksum');
});
test('bad magic, version and flags are diagnosed at exact header offsets',()=>{
  const bytes=encodeFixture(makeFrames(3));
  const wrong=new Uint8Array(bytes);wrong[3]=88;
  assert.throws(()=>parseArchive(wrong),(e:unknown)=>e instanceof ArchiveError&&e.offset===3);
  const version=corruptAndReseal(bytes,8,99);
  assert.throws(()=>parseArchive(version),(e:unknown)=>e instanceof ArchiveError&&e.reason==='version');
  const flags=corruptAndReseal(bytes,16,2);
  assert.throws(()=>parseArchive(flags),(e:unknown)=>e instanceof ArchiveError&&e.reason==='flags');
});
test('frame content cannot claim source authority or missing chassis',()=>{
  const bytes=encodeFixture(makeFrames(3));
  const offset=HEADER_BYTES+40+8+11*8;
  const changed=corruptAndReseal(bytes,offset,0);
  assert.throws(()=>parseArchive(changed),(e:unknown)=>e instanceof ArchiveError&&e.reason==='truncated');
});
test('reject stale clocks, changed roster and teleports even with valid CRC',()=>{
  const frames=makeFrames(4);
  const changed=[...frames];changed[2]={...frames[2],activeSeconds:frames[1].activeSeconds};
  assert.throws(()=>parseArchive(encodeFixture(changed)),(e:unknown)=>e instanceof ArchiveError&&e.reason==='clock');
  changed[2]={...frames[2],cars:[{...frames[2].cars[0],actor:990n},
    ...frames[2].cars.slice(1)] as unknown as typeof frames[number]['cars']};
  assert.throws(()=>parseArchive(encodeFixture(changed)),(e:unknown)=>e instanceof ArchiveError&&e.reason==='roster');
  changed[2]={...frames[2],cars:[{...frames[2].cars[0],position:{x:500000,y:0,z:0}},
    ...frames[2].cars.slice(1)] as unknown as typeof frames[number]['cars']};
  assert.throws(()=>parseArchive(encodeFixture(changed)),(e:unknown)=>e instanceof ArchiveError&&e.reason==='impossible-motion');
});
test('size caps and optional smaller frame cap fail closed',()=>{
  const bytes=encodeFixture(makeFrames(60));
  assert.throws(()=>parseArchive(bytes,{maxFrames:20}),ArchiveError);
  assert.throws(()=>archiveSizeForFrames(500),RangeError);
  assert.equal(validateArchiveBytes(new Uint8Array()).valid,false);
});
test('cursor never reads beyond view bounds',()=>{
  const c=new BinaryCursor(new Uint8Array([1,2,3]));
  assert.equal(c.u8(),1);assert.throws(()=>c.u32(),RangeError);
  assert.equal(c.remaining,2);assert.throws(()=>c.at(99),RangeError);
});
