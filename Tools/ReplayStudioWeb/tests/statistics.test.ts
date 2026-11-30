import {test} from 'node:test';
import assert from 'node:assert/strict';
import {ReplayTimeline} from '../src/timeline.js';
import {RunningStats,computeDrivingStats,computeProximity,analyzeSession,
  measuredMovingSeconds,estimateDistanceAlongVelocity} from '../src/statistics.js';
import {parseArchive} from '../src/binary.js';
import {makeFrames,makeFrame,encodeFixture,fixtureArchive} from './fixtures.js';
const t=()=>new ReplayTimeline(fixtureArchive(100));
test('Welford running statistics remain stable under large common offsets',()=>{
  const stats=new RunningStats();
  for(let i=0;i<1000;i++)stats.add(1e9+i%10);
  const result=stats.snapshot();
  assert.equal(result.count,1000);
  assert.ok(Math.abs(result.mean-1_000_000_004.5)<0.001);
  assert.ok(Math.abs(result.deviation-2.873)<0.02);
  assert.equal(result.minimum,1e9);assert.equal(result.maximum,1e9+9);
});
test('nonfinite input is excluded rather than poisoning statistics',()=>{
  const stats=new RunningStats();
  stats.add(NaN);stats.add(Infinity);stats.add(-Infinity);
  assert.equal(stats.snapshot().count,0);
  stats.add(4);stats.add(6);
  assert.equal(stats.snapshot().mean,5);
  assert.ok(Math.abs(stats.snapshot().deviation-Math.sqrt(2))<1e-8);
});
test('six cars each receive independent measured time and path distance',()=>{
  const source=t(),stats=analyzeSession(source);
  assert.equal(stats.cars.length,6);assert.equal(stats.pairs.length,15);
  assert.equal(stats.frames,100);assert.equal(stats.sourceGaps,0);
  for(const car of stats.cars) {
    assert.equal(car.samples,100);
    assert.ok(car.pathMeters>4.9&&car.pathMeters<5);
    assert.ok(Math.abs(car.speedKmh.mean-3.6)<1e-8);
    assert.ok(Math.abs(car.speedKmh.maximum-3.6)<1e-8);
    assert.equal(car.sourceOnly,true);
  }
  assert.equal(stats.officialRankingKnown,false);
});
test('braking and steering durations reflect observed normalized inputs',()=>{
  const frames=makeFrames(30).map((f,i)=>{
    const c=f.cars.map((car,s)=>s===2?{...car,brake:i<20?0.5:0,
      throttle:i>=20?0.7:0,steering:i%2?0.8:0}:car);
    return {...f,cars:c as unknown as typeof f.cars};
  });
  const source=new ReplayTimeline(parseArchive(encodeFixture(frames)));
  const stats=computeDrivingStats(source,2);
  assert.ok(stats.brakingSeconds>0.95);
  assert.ok(stats.throttleSeconds>0.45);
  assert.ok(stats.steeringSeconds>0.70);
  assert.equal(stats.peakAbsSteering,0.8);
});
test('source position displacement is not inferred as an official distance',()=>{
  const source=t(),stats=computeDrivingStats(source,4);
  assert.ok(stats.pathMeters>=0);
  assert.ok(stats.distanceVsDisplacement>=1);
  assert.equal(stats.sourceOnly,true);
});
test('exact time-range stats bound the observed window',()=>{
  const source=t();
  const whole=computeDrivingStats(source,0);
  const short=computeDrivingStats(source,0,{start:1,end:2});
  assert.ok(short.samples<whole.samples);
  assert.ok(short.seconds<whole.seconds);
  assert.ok(short.pathMeters<whole.pathMeters);
  assert.throws(()=>computeDrivingStats(source,0,{start:10,end:20}),RangeError);
});
test('proximity analyzes each pair without inferring collisions',()=>{
  const source=t();
  const pair=computeProximity(source,0,1,5);
  assert.equal(pair.a,0);assert.equal(pair.b,1);
  assert.ok(Math.abs(pair.minimumMeters-4)<1e-8);
  assert.ok(pair.nearSeconds>4);
  assert.equal(pair.collisionVerdict,false);
  assert.equal(pair.counts,100);
  const far=computeProximity(source,0,5,5);
  assert.equal(far.nearSeconds,0);
  assert.equal(far.minimumMeters,20);
});
test('invalid proximity requests fail instead of silently changing slots',()=>{
  const source=t();
  assert.throws(()=>computeProximity(source,0,0));
  assert.throws(()=>computeProximity(source,0,6 as never));
  assert.throws(()=>computeProximity(source,0,1,NaN));
  assert.throws(()=>computeProximity(source,0,1,-1));
});
test('movement and short-term extrapolation are explicitly bounded',()=>{
  const source=t(),moving=measuredMovingSeconds(source,0,3);
  assert.ok(moving>4.9);
  assert.equal(measuredMovingSeconds(source,0,5),0);
  assert.equal(measuredMovingSeconds(source,6 as never),0);
  const car=makeFrame(1).cars[0];
  const projected=estimateDistanceAlongVelocity(car,1000);
  assert.equal(projected.x,car.position.x+10);
  assert.equal(projected.y,car.position.y);
  assert.equal(estimateDistanceAlongVelocity(car,NaN).x,car.position.x);
});
