import {test} from 'node:test';
import assert from 'node:assert/strict';
import {parseArchive} from '../src/binary.js';
import {ReplayTimeline} from '../src/timeline.js';
import {makeFrame,encodeFixture} from './fixtures.js';
import {TRIAGE_DEFAULTS,triageReplay,triageAtTime,summarizeTriage,
  type TriageFinding} from '../src/review-triage.js';
const view=(frames:ReturnType<typeof makeFrame>[])=>
  new ReplayTimeline(parseArchive(encodeFixture(frames)));
function activeSequence(length:number,alter:(frame:ReturnType<typeof makeFrame>,i:number)=>
  ReturnType<typeof makeFrame>){
  return view(Array.from({length},(_,i)=>alter(makeFrame(i+1),i)));
}
function altered(frame:ReturnType<typeof makeFrame>,slot:number,update:{
  brake?:number;steering?:number;roadConfidence?:number;speed?:number}){
  const cars=frame.cars.map((c,index)=>index!==slot?c:{...c,
    brake:update.brake??c.brake,steering:update.steering??c.steering,
    roadConfidence:update.roadConfidence??c.roadConfidence,
    velocity:update.speed===undefined?c.velocity:{x:update.speed,y:0,z:0}});
  return {...frame,cars:cars as any};
}
function matching(findings:readonly TriageFinding[],name:TriageFinding['signal']){
  return findings.filter(f=>f.signal===name);
}
test('isolated source gap is observable even when other events require two frames',()=>{
  const t=view([makeFrame(1),makeFrame(2),makeFrame(4,{time:0.15}),makeFrame(5,{time:0.2})]);
  const report=triageReplay(t,TRIAGE_DEFAULTS,3);
  assert.equal(report.slotsReviewed,1);
  const gaps=matching(report.findings,'source-gap');
  assert.equal(gaps.length,1);
  assert.equal(gaps[0].firstFrame,4n);
  assert.equal(gaps[0].lastFrame,4n);
  assert.equal(gaps[0].level,'context');
  assert.equal(gaps[0].peakSignal,1);
  assert.equal(gaps[0].collisionVerified,false);
});
test('source gap category does not produce redundant identity or timestamp speculation',()=>{
  const t=view([makeFrame(1),makeFrame(5,{time:0.1}),makeFrame(6,{time:0.15})]);
  const report=triageReplay(t,TRIAGE_DEFAULTS,5);
  const gaps=matching(report.findings,'source-gap');
  assert.equal(gaps.length,1);
  assert.equal(gaps[0].peakSignal,3);
  assert.equal(gaps[0].startSeconds,0.1);
  assert.equal(gaps[0].evidence,'Missing source-frame sequence, not reconstructed');
});
test('small transient brake readings are not misreported as high-speed braking',()=>{
  const t=activeSequence(30,(f,i)=>i>=10&&i<20?
    altered(f,0,{brake:0.4,speed:2000}):f);
  const report=triageReplay(t,TRIAGE_DEFAULTS,0);
  assert.equal(matching(report.findings,'braking-at-speed').length,0);
});
test('large brake input at very low speed does not imply aggressive stopping',()=>{
  const t=activeSequence(30,(f,i)=>i>=10&&i<20?
    altered(f,0,{brake:0.95,speed:10}):f);
  assert.equal(matching(triageReplay(t,TRIAGE_DEFAULTS,0).findings,
    'braking-at-speed').length,0);
});
test('correlated brake and steering is distinct from a collision verdict',()=>{
  const t=activeSequence(30,(f,i)=>i>=3&&i<25?
    altered(f,0,{brake:0.9,steering:0.9,speed:1500}):f);
  const report=triageReplay(t,TRIAGE_DEFAULTS,0);
  assert.ok(matching(report.findings,'brake-and-steer').length>0);
  assert.equal(report.officialPenalty,false);
  assert.equal(report.physicsChanged,false);
  assert.equal(report.countByLevel.review>=1,true);
});
test('confidence threshold exactly equal to policy does not flag a false warning',()=>{
  const equal=activeSequence(30,f=>altered(f,4,{roadConfidence:0.9}));
  assert.equal(matching(triageReplay(equal,TRIAGE_DEFAULTS,4).findings,
    'low-road-confidence').length,0);
  const below=activeSequence(30,f=>altered(f,4,{roadConfidence:0.89}));
  assert.equal(matching(triageReplay(below,TRIAGE_DEFAULTS,4).findings,
    'low-road-confidence').length,1);
});
test('custom thresholds can make lower steering amplitudes reviewable',()=>{
  const t=activeSequence(40,(f,i)=>i>10&&i<28?
    altered(f,2,{steering:0.55,speed:1500}):f);
  assert.equal(matching(triageReplay(t,TRIAGE_DEFAULTS,2).findings,
    'steering-at-speed').length,0);
  const review=triageReplay(t,{...TRIAGE_DEFAULTS,strongSteering:0.5},2);
  assert.equal(matching(review.findings,'steering-at-speed').length,1);
});
test('triage time selection does not bleed from one car into another',()=>{
  const t=activeSequence(50,(f,i)=>i>10&&i<30?
    altered(f,3,{brake:0.9,speed:1500}):f);
  const report=triageReplay(t);
  const target=matching(report.findings,'braking-at-speed').find(x=>x.slot===3);
  assert.ok(target);
  if(!target)return;
  assert.ok(triageAtTime(report,target.startSeconds,3).includes(target));
  assert.ok(!triageAtTime(report,target.startSeconds,4).includes(target));
});
test('gaps prevent unsupported continuity across otherwise sustained episodes',()=>{
  const frames=[makeFrame(1),makeFrame(2),makeFrame(3),makeFrame(5,{time:0.2}),
    makeFrame(6,{time:0.25}),makeFrame(7,{time:0.3})]
    .map(f=>altered(f,3,{brake:1,speed:1500}));
  const report=triageReplay(view(frames),TRIAGE_DEFAULTS,3);
  const brakes=matching(report.findings,'braking-at-speed');
  assert.equal(brakes.length,2);
  assert.equal(brakes[0].lastFrame,3n);
  assert.equal(brakes[1].firstFrame,5n);
});
test('bounded findings retain a visible notice when capped',()=>{
  const t=activeSequence(90,(f,i)=>i%4<3?
    altered(f,5,{brake:0.9,steering:0.95,speed:1800}):f);
  const limited=triageReplay(t,{...TRIAGE_DEFAULTS,maximumFindings:3,
    minimumEventFrames:1});
  assert.equal(limited.findings.length,3);
  assert.equal(limited.truncated,true);
  assert.match(summarizeTriage(limited)[2],/cap reached/);
});
