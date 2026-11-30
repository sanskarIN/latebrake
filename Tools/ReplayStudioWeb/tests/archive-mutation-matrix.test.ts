import {test} from 'node:test';
import assert from 'node:assert/strict';
import {parseArchive,archiveSizeForFrames,validateArchiveBytes} from '../src/binary.js';
import {ArchiveError,FRAME_BYTES,HEADER_BYTES,CAR_BYTES} from '../src/domain.js';
import {crc32} from '../src/crc32.js';
import {makeFrames,encodeFixture} from './fixtures.js';
/** Deterministic mutation suite: never depends on nondeterministic fuzz failure reports. */
function rng(seed:number){let state=seed>>>0;return ()=>{
  state^=state<<13;state^=state>>>17;state^=state<<5;return state>>>0;
};}
function reseal(bytes:Uint8Array){
  const result=new Uint8Array(bytes),value=crc32(result,0,result.length-4);
  new DataView(result.buffer).setUint32(result.length-4,value,true);
  return result;
}
function changed(bytes:Uint8Array,offset:number,value:number){
  const copy=new Uint8Array(bytes);copy[offset]=value;return copy;
}
function changeU64(bytes:Uint8Array,offset:number,value:bigint){
  const copy=new Uint8Array(bytes);
  new DataView(copy.buffer).setBigUint64(offset,value,true);
  return reseal(copy);
}
function changeF64(bytes:Uint8Array,offset:number,value:number){
  const copy=new Uint8Array(bytes);
  new DataView(copy.buffer).setFloat64(offset,value,true);
  return reseal(copy);
}
function reason(bytes:Uint8Array){
  const result=validateArchiveBytes(bytes);
  if(result.valid)throw new Error('A mutated invalid archive was accepted');
  return result.issue.reason;
}
const frameOffset=(index:number)=>HEADER_BYTES+index*FRAME_BYTES;
const carOffset=(index:number,slot:number)=>frameOffset(index)+40+CAR_BYTES*slot;
test('canonical stream sizes agree with six-car frame capacity',()=>{
  for(const count of [2,3,6,12,32,80,160,240,480]){
    const frames=makeFrames(count),bytes=encodeFixture(frames);
    assert.equal(bytes.length,archiveSizeForFrames(count));
    const result=parseArchive(bytes);
    assert.equal(result.frames.length,count);
    assert.equal(result.imported,true);
    assert.equal(result.authoritative,false);
  }
});
test('every single-bit flip of magic is rejected before parsing content',()=>{
  const baseline=encodeFixture(makeFrames(6));
  for(let index=0;index<8;index++)for(let bit=0;bit<8;bit++) {
    const mutated=changed(baseline,index,baseline[index]^(1<<bit));
    assert.equal(reason(mutated),'bad-magic');
  }
});
test('header versions, flags and reserved bytes require canonical values',()=>{
  const baseline=encodeFixture(makeFrames(8));
  for(const [offset,expected] of [[8,'version'],[16,'flags'],[20,'reserved']] as const){
    for(let bit=0;bit<32;bit++) {
      const changedBytes=new Uint8Array(baseline);
      changedBytes[offset+Math.floor(bit/8)]^=1<<(bit%8);
      assert.equal(reason(changedBytes),expected);
    }
  }
});
test('length declarations cannot request more or fewer frames than provided',()=>{
  const baseline=encodeFixture(makeFrames(8));
  for(const count of [0,1,2,7,9,479,480,481,0xffffffff]) {
    const copy=new Uint8Array(baseline);
    new DataView(copy.buffer).setUint32(12,count,true);
    assert.ok(['frame-count','length'].includes(reason(copy)));
  }
});
test('payload bit mutations are always rejected by checksum without resealing',()=>{
  const sample=encodeFixture(makeFrames(22)),next=rng(0x1a05fade);
  for(let run=0;run<400;run++){
    const index=HEADER_BYTES+(next()%(sample.length-HEADER_BYTES-4));
    const value=sample[index]^(1<<(next()%8));
    assert.equal(reason(changed(sample,index,value)),'checksum');
  }
});
test('checksum trailer changes invalidate an otherwise canonical stream',()=>{
  const sample=encodeFixture(makeFrames(11));
  for(let index=sample.length-4;index<sample.length;index++){
    for(let bit=0;bit<8;bit++)
      assert.equal(reason(changed(sample,index,sample[index]^(1<<bit))),'checksum');
  }
});
test('invalid physical flags are rejected after CRC recomputation',()=>{
  const sample=encodeFixture(makeFrames(10));
  for(const index of [0,1,9])for(const slot of [0,2,5]){
    const offset=carOffset(index,slot)+CAR_BYTES-1;
    for(const bad of [0,1,3,6,8,255]){
      const bytes=new Uint8Array(sample);bytes[offset]=bad;
      assert.equal(reason(reseal(bytes)),'truncated');
    }
  }
});
test('zero actor identity and repeated actor slots are rejected',()=>{
  const sample=encodeFixture(makeFrames(9));
  assert.equal(reason(changeU64(sample,carOffset(2,0),0n)),'invalid-chassis');
  assert.equal(reason(changeU64(sample,carOffset(2,3),100n)),'duplicate-actor');
  assert.equal(reason(changeU64(sample,carOffset(2,0),987654321n)),'roster');
});
test('foreign attempt and revision cannot be blended with another recording',()=>{
  const sample=encodeFixture(makeFrames(12));
  assert.equal(reason(changeU64(sample,frameOffset(3),99n)),'attempt');
  assert.equal(reason(changeU64(sample,frameOffset(3)+8,99n)),'revision');
});
test('chronology rollback and source gap beyond eight frames are rejected',()=>{
  const sample=encodeFixture(makeFrames(12));
  assert.equal(reason(changeU64(sample,frameOffset(3)+16,1n)),'source-rollback');
  assert.equal(reason(changeU64(sample,frameOffset(3)+16,1000n)),'source-gap');
});
test('nonfinite chassis inputs are rejected even with a valid checksum',()=>{
  const sample=encodeFixture(makeFrames(10));
  const slot=carOffset(4,2),time=frameOffset(5)+24;
  for(const bad of [NaN,Infinity,-Infinity]){
    assert.equal(reason(changeF64(sample,slot+8,bad)),'invalid-chassis');
    assert.equal(reason(changeF64(sample,time,bad)),'invalid-frame');
  }
});
test('out-of-range steering, brake and road confidence refuse masquerading samples',()=>{
  const sample=encodeFixture(makeFrames(8)),offset=carOffset(3,0);
  // actor 8, position 24, velocity 24, heading 8, steering 8, throttle 8, brake 8, road 8
  for(const [byte,value] of [[64,2],[72,-0.1],[80,1.2],[88,0.79]] as const)
    assert.equal(reason(changeF64(sample,offset+byte,value)),'invalid-chassis');
});
test('time-domain corruption cannot be mistaken for a real source sample',()=>{
  const sample=encodeFixture(makeFrames(15));
  const second=frameOffset(5)+24,delta=frameOffset(5)+32;
  for(const time of [0,-2,86401])
    assert.equal(reason(changeF64(sample,second,time)),'invalid-frame');
  for(const frameDelta of [-0.01,0,0.11])
    assert.equal(reason(changeF64(sample,delta,frameDelta)),'invalid-frame');
});
test('source transition motion must match bounded physical speed evidence',()=>{
  const sample=encodeFixture(makeFrames(18));
  const position=carOffset(7,1)+8;
  assert.equal(reason(changeF64(sample,position,500000)),'impossible-motion');
});
test('trailing bytes and partial archives cannot be accepted',()=>{
  const sample=encodeFixture(makeFrames(5));
  for(const cut of [0,1,4,8,20,27,sample.length-1]){
    const bytes=sample.subarray(0,cut);
    assert.throws(()=>parseArchive(bytes),ArchiveError);
  }
  const trailing=new Uint8Array(sample.length+1);trailing.set(sample);
  assert.equal(reason(trailing),'length');
});
test('parse abort is observed and does not emit a partial recording',()=>{
  const controller=new AbortController();controller.abort();
  const sample=encodeFixture(makeFrames(100));
  assert.throws(()=>parseArchive(sample,{abort:controller.signal}),
    {name:'AbortError'});
});
test('caller frame caps cannot increase canonical limits or bypass validation',()=>{
  const sample=encodeFixture(makeFrames(20));
  assert.equal(reason(sample.subarray(0,20)),'too-small');
  for(const maxFrames of [0,1,2,9,10,19,NaN,Infinity])
    assert.throws(()=>parseArchive(sample,{maxFrames}));
  assert.equal(parseArchive(sample,{maxFrames:20}).frames.length,20);
  assert.equal(parseArchive(sample,{maxFrames:10000}).frames.length,20);
});
test('untrusted frame mutations cannot change source archive identity silently',()=>{
  const base=encodeFixture(makeFrames(50));
  const original=parseArchive(base);
  const changedPosition=changeF64(base,carOffset(10,0)+8,80);
  const modified=parseArchive(changedPosition);
  assert.notEqual(original.identity,modified.identity);
  assert.equal(modified.frames.length,original.frames.length);
  assert.equal(modified.authoritative,false);
});

test('progress callbacks cannot mutate checksum-verified unread source frames',()=>{
  const source=encodeFixture(makeFrames(72));
  const expected=parseArchive(source);
  const callbackFrames:number[]=[];
  const actual=parseArchive(source,{onProgress(completed,total){
    callbackFrames.push(completed);
    assert.equal(total,72);
    if(completed===32)source.fill(0);
  }});
  assert.deepEqual(callbackFrames,[32,64,72]);
  assert.deepEqual(actual.frames,expected.frames);
  assert.equal(actual.checksum,expected.checksum);
  assert.equal(actual.identity,expected.identity);
  assert.equal(source[0],0,'mutation affected only caller-owned bytes');
});
test('subarray offsets and ArrayBuffer inputs also decode from private snapshots',()=>{
  const original=encodeFixture(makeFrames(65));
  const expected=parseArchive(original);
  const prefix=11;
  const backing=new Uint8Array(original.length+prefix+19);
  backing.fill(0x7f);
  backing.set(original,prefix);
  const selected=backing.subarray(prefix,prefix+original.length);
  const subarray=parseArchive(selected,{onProgress(done){
    if(done===32)backing.fill(0);
  }});
  assert.deepEqual(subarray.frames,expected.frames);
  assert.equal(subarray.checksum,expected.checksum);
  const raw=new Uint8Array(original);
  const fromArrayBuffer=parseArchive(raw.buffer,{onProgress(done){
    if(done===32)new Uint8Array(raw.buffer).fill(0);
  }});
  assert.deepEqual(fromArrayBuffer.frames,expected.frames);
  assert.equal(fromArrayBuffer.identity,expected.identity);
});
