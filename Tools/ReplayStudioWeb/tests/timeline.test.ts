import {test} from 'node:test';
import assert from 'node:assert/strict';
import {ReplayTimeline,absoluteTime,relativeTime,normalizeRange,chronologicalFrames,
  interpolateCar} from '../src/timeline.js';
import {parseArchive} from '../src/binary.js';
import {ArchiveError,validFrame,validTransition,wrapAngle,interpolateHeading,
  speedKmh,secondsLabel,validSlot,distance3,type Frame} from '../src/domain.js';
import {fixtureArchive,makeFrames,makeFrame,encodeFixture} from './fixtures.js';
const timeline=(count=40)=>new ReplayTimeline(fixtureArchive(count));
test('timeline exposes monotonic bounds and no authoritative references',()=>{
  const t=timeline(60);
  assert.equal(t.size,60);assert.equal(t.firstSeconds,0.05);
  assert.ok(Math.abs(t.lastSeconds-3)<1e-10);
  assert.equal(t.duration,t.lastSeconds-t.firstSeconds);
  assert.equal(t.sourceGaps,0);
  assert.equal(t.at(-1),null);assert.equal(t.at(60),null);
  assert.equal(t.at(0)?.sourceFrame,1n);
  assert.ok(t.identity.includes('-60-'));
});
test('source lookup remains lossless beyond Number.MAX_SAFE_INTEGER',()=>{
  const frames=makeFrames(4).map((f,i)=>({...f,sourceFrame:9007199254740993n+BigInt(i)}));
  const t=new ReplayTimeline(parseArchive(encodeFixture(frames)));
  assert.equal(t.sourceFrameIndex(9007199254740994n),1);
  assert.equal(t.sourceFrameIndex(9007199254740997n),-1);
  assert.equal(t.sourceFrameIndex(0n),-1);
  assert.equal(t.frames[2].sourceFrame,9007199254740995n);
});
test('lowerBound and upperBound preserve strict inequalities and endpoints',()=>{
  const t=timeline(20);
  assert.equal(t.lowerBound(0),0);
  assert.equal(t.lowerBound(0.05),0);
  assert.equal(t.upperBound(0.05),1);
  assert.equal(t.lowerBound(0.075),1);
  assert.equal(t.lowerBound(1.0),19);
  assert.equal(t.upperBound(1.0),20);
  assert.equal(t.lowerBound(100),20);
  assert.equal(t.upperBound(-10),0);
  assert.equal(t.lowerBound(NaN),20);
});
test('exact source observations never borrow prior confidence or actor flags',()=>{
  const frames=makeFrames(6);
  const modified=frames.map((f,i)=>i===3?{...f,cars:f.cars.map(
    (c,s)=>s===0?{...c,roadConfidence:0.85}:c) as unknown as Frame['cars']}:f);
  const t=new ReplayTimeline(parseArchive(encodeFixture(modified)));
  const observed=t.observe(0.2);
  assert.ok(observed);if(!observed)throw new Error("missing observation");assert.equal(observed.sourceA,4n);
  assert.equal(observed.sourceB,4n);assert.equal(observed.fraction,0);
  assert.equal(observed.cars[0].roadConfidence,0.85);
  assert.equal(observed.authenticated,false);
  assert.equal(observed.collisionEvaluated,false);
});
test('interpolation is bounded and never confers simulation authority',()=>{
  const t=timeline(20),obs=t.observe(0.075);
  assert.ok(obs);if(!obs)throw new Error("missing interpolated observation");
  assert.equal(obs.sourceA,1n);assert.equal(obs.sourceB,2n);
  assert.ok(Math.abs(obs.fraction-0.5)<1e-9);
  assert.ok(Math.abs(obs.cars[0].position.x-7.5)<1e-9);
  assert.equal(obs.authenticated,false);
  assert.equal(t.observe(-0.5),null);
  assert.equal(t.observe(2),null);
  assert.equal(t.observe(NaN),null);
  assert.equal(t.observe(Infinity),null);
});
test('heading interpolation uses shortest wrapped arc around 180 degrees',()=>{
  const a=makeFrame(1),b=makeFrame(2);
  const x={...a.cars[0],heading:Math.PI-0.1};
  const y={...b.cars[0],heading:-Math.PI+0.1};
  const half=interpolateCar(x,y,0.5);
  assert.ok(Math.abs(Math.abs(half.heading)-Math.PI)<1e-7);
  assert.ok(Math.abs(wrapAngle(4*Math.PI))<1e-10);
  assert.ok(Math.abs(interpolateHeading(0,Math.PI/2,0.5)-Math.PI/4)<1e-10);
});
test('invalid actor identity is not interpolatable',()=>{
  const a=makeFrame(1).cars[0],b=makeFrame(2).cars[0];
  assert.throws(()=>interpolateCar(a,{...b,actor:900n},0.5));
});
test('step is clamped at endpoints and follows recorded samples',()=>{
  const t=timeline(8);
  assert.equal(t.step(0.05,-1),0.05);
  assert.equal(t.step(0.05,1),0.1);
  assert.equal(t.step(0.125,-1),0.1);
  assert.ok(Math.abs(t.step(0.125,1)-0.15)<1e-8);
  assert.equal(t.step(0.4,1),0.4);
  assert.equal(t.nearestFrame(0.075)?.sourceFrame,1n);
  assert.equal(t.nearestFrame(0.08)?.sourceFrame,2n);
});
test('time window and selection include exact boundaries',()=>{
  const t=timeline(20);
  assert.deepEqual(t.window(0.1,0.3),{from:1,to:6});
  assert.equal(t.window(3,4),null);
  assert.equal(t.window(1,0),null);
  assert.equal(chronologicalFrames(t,{start:0.1,end:0.3}).length,5);
  assert.equal(normalizeRange(t,{start:-2,end:0.3})?.start,0.05);
  assert.equal(normalizeRange(t,{start:0.4,end:0.1}),null);
  assert.ok(Math.abs(relativeTime(t,0.35)-0.3)<1e-8);
  assert.ok(Math.abs(absoluteTime(t,0.2)-0.25)<1e-8);
});
test('sample paths preserve time, frame identity and six independent lanes',()=>{
  const t=timeline(6);
  const p=t.samplePath(3,{from:2,to:5});
  assert.equal(p.length,3);assert.equal(p[0].frame,3n);
  assert.equal(p[0].y,1200);assert.equal(p[2].x,25);
  assert.equal(t.samplePath(3,{from:6,to:7}).length,0);
  assert.equal(t.samplePath(9 as never).length,0);
});
test('frame validators refuse impossible values even before archive parsing',()=>{
  const good=makeFrame(1);
  assert.equal(validFrame(good),null);
  assert.equal(validFrame({...good,attempt:0n}),'invalid-frame');
  assert.equal(validFrame({...good,sourceFrame:0n}),'invalid-frame');
  assert.equal(validFrame({...good,deltaSeconds:NaN}),'invalid-frame');
  const duplicate=good.cars.map((c,i)=>i===1?{...c,actor:good.cars[0].actor}:c);
  assert.equal(validFrame({...good,cars:duplicate as unknown as Frame['cars']}),'duplicate-actor');
  assert.equal(validTransition(good,makeFrame(2)),null);
  assert.equal(validTransition(good,{...makeFrame(2),attempt:19n}),'attempt');
  assert.equal(validTransition(good,{...makeFrame(2),revision:19n}),'revision');
  assert.equal(validTransition(good,{...makeFrame(2),sourceFrame:1n}),'source-rollback');
  assert.equal(validTransition(good,{...makeFrame(2),sourceFrame:25n}),'source-gap');
});
test('speed label, slots and distances preserve bounded source semantics',()=>{
  const f=makeFrame(1);
  assert.ok(Math.abs(speedKmh(f.cars[0])-3.6)<1e-8);
  assert.equal(secondsLabel(61.25),'01:01.25');
  assert.equal(secondsLabel(-1),'—');
  assert.ok(validSlot(0));assert.ok(validSlot(5));assert.equal(validSlot(6),false);
  assert.equal(distance3(f.cars[0].position,f.cars[1].position),400);
});

test('external archive mutations cannot rewrite verified replay chronology',()=>{
  const input=fixtureArchive(8);
  const t=new ReplayTimeline(input);
  const expected=t.frames[0].cars[0].position.x;
  const originalChecksum=t.archive.checksum;
  const source=input.frames[0].cars[0].position as {x:number};
  source.x=123456;
  assert.equal(t.frames[0].cars[0].position.x,expected);
  assert.equal(t.archive.frames[0].cars[0].position.x,expected);
  assert.equal(t.archive.checksum,originalChecksum);
  assert.notEqual(t.archive,input);
  assert.notEqual(t.frames,input.frames);
  assert.equal(Object.isFrozen(t.archive),true);
  assert.equal(Object.isFrozen(t.archive.header),true);
  assert.equal(Object.isFrozen(t.frames),true);
  assert.equal(Object.isFrozen(t.frames[0]),true);
  assert.equal(Object.isFrozen(t.frames[0].cars),true);
  assert.equal(Object.isFrozen(t.frames[0].cars[0].position),true);
  assert.equal(Object.isFrozen(t.frames[0].cars[0].velocity),true);
});
test('exact source observations cannot mutate the sealed timeline',()=>{
  const t=timeline(8);
  const exact=t.observe(t.firstSeconds);
  assert.ok(exact);
  if(!exact)throw new Error('missing source observation');
  const original=exact.cars[0].position.x;
  assert.throws(()=>{
    (exact.cars[0].position as {x:number}).x=99999;
  },TypeError);
  assert.equal(t.frames[0].cars[0].position.x,original);
  assert.equal(t.at(0)?.cars[0].position.x,original);
  const between=t.observe(t.firstSeconds+0.025);
  assert.ok(between);
  if(!between)throw new Error('missing interpolated sample');
  (between.cars[0].position as {x:number}).x=99888;
  assert.equal(t.frames[0].cars[0].position.x,original);
});

test('direct ReplayTimeline construction rejects forged archive metadata',()=>{
  const base=fixtureArchive(8);
  const tampered=[
    {...base,imported:false},
    {...base,authoritative:true},
    {...base,identity:'not-the-source'},
    {...base,checksum:-1},
    {...base,sizeBytes:base.sizeBytes+1},
    {...base,header:{...base.header,declaredFrames:9}},
    {...base,header:{...base.header,flags:0}},
    {...base,frames:base.frames.slice(0,7)}
  ];
  for(const changed of tampered)
    assert.throws(()=>new ReplayTimeline(changed as never),ArchiveError);
});
test('direct timeline rejects fabricated invalid frames and broken motion continuity',()=>{
  const base=fixtureArchive(5);
  const tampered=[
    {...base,frames:base.frames.map((f,i)=>i===2?{...f,sourceFrame:2n}:f)},
    {...base,frames:base.frames.map((f,i)=>i===2?{...f,attempt:0n}:f)},
    {...base,frames:base.frames.map((f,i)=>i===2?{...f,activeSeconds:0.1}:f)},
    {...base,frames:base.frames.map((f,i)=>i===2?{...f,
      cars:f.cars.map((car,s)=>s===1?{...car,actor:20n}:car) as unknown as Frame['cars']}:f)}
  ];
  for(const changed of tampered)
    assert.throws(()=>new ReplayTimeline(changed as never),ArchiveError);
});
test('direct canonical archive remains a valid immutable independent timeline',()=>{
  const base=fixtureArchive(20),t=new ReplayTimeline(base);
  assert.equal(t.size,20);
  assert.equal(t.identity,base.identity);
  assert.equal(Object.isFrozen(t.archive),true);
  assert.equal(Object.isFrozen(t.frames[0].cars),true);
});
