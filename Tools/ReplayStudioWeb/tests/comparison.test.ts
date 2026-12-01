import {test} from 'node:test';
import assert from 'node:assert/strict';
import {ReplayTimeline} from '../src/timeline.js';
import {parseArchive} from '../src/binary.js';
import {alignTime,sampleComparison,compareSessions,summarizeComparisons,
  comparisonAtWindow} from '../src/comparison.js';
import {fixtureArchive,makeFrames,encodeFixture} from './fixtures.js';
const make=(start=1,speed=100)=>{
  const frames=makeFrames(80,start).map(f=>({...f,cars:f.cars.map(c=>({...c,
    velocity:{...c.velocity,x:speed}})) as unknown as typeof f.cars}));
  return new ReplayTimeline(parseArchive(encodeFixture(frames)));
};
test('identical recordings compare as equal but not an official tie',()=>{
  const t=new ReplayTimeline(fixtureArchive(80));
  const comparison=compareSessions(t,t);
  assert.equal(comparison.compatible,true);
  assert.equal(comparison.cars.length,6);
  assert.equal(comparison.winnerKnown,false);
  assert.equal(comparison.officialClassification,false);
  assert.ok(comparison.cars.every(c=>Math.abs(c.meanSpeedDeltaKmh)<1e-8));
});
test('slower second source changes sampled velocity not official classification',()=>{
  const first=make(1,100),second=make(1,80);
  const diff=compareSessions(first,second);
  assert.ok(diff.cars.every(c=>c.meanSpeedDeltaKmh<-0.6));
  assert.equal(diff.scoringChanged,false);
  const overview=summarizeComparisons(diff);
  assert.equal(overview.slowerMean,0); // 0.72 km/h difference is not 1 km/h
  assert.equal(overview.nearEqual,6);
});
test('elapsed alignment preserves overlapping source time only',()=>{
  const a=make(1),b=make(10);
  const at=alignTime(a,b,a.firstSeconds,'elapsed');
  assert.equal(at,b.firstSeconds);
  assert.equal(alignTime(a,b,a.lastSeconds,'elapsed'),b.lastSeconds);
  assert.equal(alignTime(a,b,-100,'elapsed'),null);
});
test('progress alignment matches normalized recording fractions',()=>{
  const a=make(1),b=make(15);
  assert.ok(Math.abs((alignTime(a,b,a.firstSeconds+a.duration/2,'progress')??0)-
    (b.firstSeconds+b.duration/2))<1e-8);
  assert.equal(alignTime(a,b,a.lastSeconds,'progress'),b.lastSeconds);
});
test('source-frame alignment fails rather than fabricating unmatched frames',()=>{
  const a=make(1),b=make(10);
  assert.equal(alignTime(a,b,a.firstSeconds,'source-frame'),null);
  assert.equal(alignTime(a,b,a.frames[9].activeSeconds,'source-frame'),
    b.firstSeconds);
});
test('comparison points never claim a spatial race gap for independent attempts',()=>{
  const a=make(1),b=make(1);
  const samples=sampleComparison(a,b,0,30,'progress');
  assert.equal(samples.length,30);
  assert.equal(samples[0].spatialGapMeters,0);
  const cFrames=makeFrames(80).map(f=>({...f,attempt:99n}));
  const c=new ReplayTimeline(parseArchive(encodeFixture(cFrames)));
  assert.ok(sampleComparison(a,c,0,30).every(point=>point.spatialGapMeters===null));
});
test('comparison sampling limits and source bounds are enforced',()=>{
  const t=make();
  assert.throws(()=>sampleComparison(t,t,0,1),RangeError);
  assert.throws(()=>sampleComparison(t,t,0,3000),RangeError);
  assert.throws(()=>comparisonAtWindow(t,t,{start:-1,end:2}),RangeError);
  assert.equal(comparisonAtWindow(t,t,{start:0.5,end:1.5}).cars.length,6);
});
