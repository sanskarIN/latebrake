import {test} from 'node:test';
import assert from 'node:assert/strict';
import {fixtureArchive,makeFrames,encodeFixture} from './fixtures.js';
import {parseArchive} from '../src/binary.js';
import {ReplayTimeline} from '../src/timeline.js';
import {calculatePace,validPaceSettings,PACE_DEFAULTS,
  paceWindow,paceInterpretation,comparePaceProfiles} from '../src/pace-review.js';
function setup(count=100){return new ReplayTimeline(fixtureArchive(count));}
test('equal-distance path bins are never labeled official sectors',()=>{
  const profile=calculatePace(setup(),0);
  assert.equal(profile.bins.length,12);
  assert.equal(profile.sourceOnly,true);assert.equal(profile.officialSectorTiming,false);
  assert.ok(profile.bins.every(b=>b.originalSector===false));
  assert.match(paceInterpretation(profile).at(-1)??'',/not checkpoint timing/);
});
test('constant movement produces finite path length and usable bins',()=>{
  const profile=calculatePace(setup(120),1);
  assert.ok(profile.totalPathMeters>5);
  assert.ok(profile.bins.some(b=>b.valid));
  assert.ok(profile.bins.every(b=>Number.isFinite(b.meanSpeedKmh)));
});
test('two identical profiles compare without inventing a sector winner',()=>{
  const profile=calculatePace(setup(),0),comparison=comparePaceProfiles(profile,profile);
  assert.equal(comparison.officialRaceResult,false);
  assert.equal(comparison.mapCorrespondenceProven,false);
  for(const bin of comparison.bins)if(bin.primaryValid)
    assert.ok(Math.abs(bin.meanSpeedDeltaKmh??0)<1e-7);
});
test('parallel lanes have equivalent sampled-speed profiles',()=>{
  const timeline=setup(),a=calculatePace(timeline,0),b=calculatePace(timeline,1);
  assert.equal(a.bins.length,b.bins.length);
  assert.ok(comparePaceProfiles(a,b).bins.every(p=>!p.primaryValid||
    Math.abs(p.meanSpeedDeltaKmh??0)<1e-8));
});
test('bin count mismatch is rejected instead of incorrect alignment',()=>{
  const timeline=setup(),a=calculatePace(timeline,0),
    b=calculatePace(timeline,0,{...PACE_DEFAULTS,binCount:6});
  assert.throws(()=>comparePaceProfiles(a,b),RangeError);
});
test('invalid source slots and parameters refuse analysis',()=>{
  const timeline=setup();
  for(const slot of [-1,6,0.5,NaN])assert.throws(()=>calculatePace(timeline,slot as 0),RangeError);
  for(const change of [{binCount:1},{maxSourceGap:10},
    {minimumBinSamples:500},{minimumDistanceMeters:-1}]){
    const options={...PACE_DEFAULTS,...change};
    assert.equal(validPaceSettings(options),false);
    assert.throws(()=>calculatePace(timeline,0,options),RangeError);
  }
});
test('a source-gap recording yields explicit sample confidence limits',()=>{
  const frames=makeFrames(100);frames.splice(30,1);frames[30]={...frames[30],deltaSeconds:0.1};
  const source=new ReplayTimeline(parseArchive(encodeFixture(frames)));
  const profile=calculatePace(source,0,{...PACE_DEFAULTS,maxSourceGap:0});
  assert.ok(profile.bins.some(bin=>!bin.valid&&bin.sourceGaps>0));
  assert.equal(profile.officialSectorTiming,false);
});
test('too short or stationary recordings never report official sectors',()=>{
  const profile=calculatePace(setup(5),0,{...PACE_DEFAULTS,minimumBinSamples:3});
  assert.ok(profile.samplingLoss>0);
  assert.equal(profile.officialSectorTiming,false);
});
test('progress-window search is bounded to the chosen normalized fraction',()=>{
  const profile=calculatePace(setup(),0);
  const result=paceWindow(profile,0.25,0.5);
  assert.ok(result.every(b=>b.toProgress>=0.25&&b.fromProgress<=0.5));
  assert.equal(paceWindow(profile,0.8,0.2).length,0);
  assert.equal(paceWindow(profile,NaN,0.5).length,0);
});
test('changing throttle, brake and steering affects sampled bin summaries only',()=>{
  const frames=makeFrames(100);
  for(let i=20;i<50;i++){
    const cars=[...frames[i].cars];cars[0]={...cars[0],brake:0.6,throttle:0.2,
      steering:0.5};frames[i]={...frames[i],cars:cars as never};
  }
  const profile=calculatePace(new ReplayTimeline(parseArchive(encodeFixture(frames))),0);
  assert.ok(profile.bins.some(b=>b.meanBrake>0));
  assert.ok(profile.bins.some(b=>b.meanAbsoluteSteering>0));
});
