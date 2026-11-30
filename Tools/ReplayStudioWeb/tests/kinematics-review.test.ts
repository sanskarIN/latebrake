import {test} from 'node:test';
import assert from 'node:assert/strict';
import {fixtureArchive,makeFrames,encodeFixture} from './fixtures.js';
import {parseArchive} from '../src/binary.js';
import {ReplayTimeline} from '../src/timeline.js';
import {type Frame} from '../src/domain.js';
import {analyzeKinematics,validKinematicSettings,DEFAULT_KINEMATIC_SETTINGS,
  groupKinematicEpisodes,kinematicWindow,kinematicSummaryLines,kinematicIssueCount,
  type KinematicInterval} from '../src/kinematics-review.js';

const timeline=(count=12)=>new ReplayTimeline(fixtureArchive(count));
function modify(frames:Frame[],index:number,slot:number,
  fn:(car:Frame['cars'][number])=>Frame['cars'][number]):Frame[] {
  return frames.map((f,i)=>i!==index?f:{
    ...f,cars:f.cars.map((car,s)=>s===slot?fn(car):car) as unknown as Frame['cars']
  });
}
test('kinematic report is observational, bounded and has six independent cars',()=>{
  const t=timeline(12),r=analyzeKinematics(t);
  assert.equal(r.sourceOnly,true);
  assert.equal(r.affectsGame,false);
  assert.equal(r.officialPhysicsVerdict,false);
  assert.equal(r.cars.length,6);
  assert.equal(r.sampledIntervals,11);
  assert.equal(r.derivativeEligibleIntervals,11);
  assert.equal(r.intervals.length,66);
  assert.equal(r.gaps,0);
  assert.equal(r.identity,t.identity);
  assert.equal(r.cars[0].observedIntervals,11);
  assert.equal(r.cars[0].eligibleIntervals,11);
  assert.ok(r.cars.every(car=>car.maximumSpeedMps>0));
});
test('constant-velocity fixture has zero acceleration and jerk',()=>{
  const r=analyzeKinematics(timeline(30));
  for(const car of r.cars) {
    assert.ok(car.peakAccelerationMps2<1e-9);
    assert.ok(car.peakJerkMps3<1e-8);
    assert.equal(car.flagCounts['acceleration-spike'],0);
    assert.equal(car.flagCounts['jerk-spike'],0);
  }
});
test('position integration uses centimetre units and bounded per-source dt',()=>{
  const r=analyzeKinematics(timeline(3));
  const i=r.intervals[0];
  assert.equal(i.slot,0);
  assert.equal(i.firstSource,1n);
  assert.equal(i.lastSource,2n);
  assert.ok(i.dt>0);
  assert.ok(i.measuredDisplacementMeters>0);
  assert.ok(i.integratedVelocityDistanceMeters>0);
  assert.ok(i.positionVelocityResidualMeters!==null);
  assert.equal(i.sourceContinuous,true);
  assert.equal(i.eligibleForDerivatives,true);
});
test('source gaps invalidate intervals without inventing missing kinematics',()=>{
  const original=makeFrames(7);
  const shifted=original.map((f,i)=>({...f,sourceFrame:f.sourceFrame+BigInt(i>=3?1:0)}));
  const r=analyzeKinematics(new ReplayTimeline(parseArchive(encodeFixture(shifted))));
  assert.equal(r.gaps,1);
  assert.equal(r.derivativeEligibleIntervals,5);
  const gap=r.intervals.filter(i=>i.lastIndex===3);
  assert.equal(gap.length,6);
  for(const i of gap) {
    assert.equal(i.sourceContinuous,false);
    assert.equal(i.eligibleForDerivatives,false);
    assert.equal(i.velocityAccelerationMps2,null);
    assert.equal(i.yawDegreesPerSecond,null);
    assert.equal(i.lastSlipDegrees,null);
    assert.equal(i.positionVelocityResidualMeters,null);
  }
  assert.equal(r.cars[0].gapIntervals,1);
});
test('valid setting boundaries and invalid NaN options fail closed',()=>{
  assert.equal(validKinematicSettings(DEFAULT_KINEMATIC_SETTINGS),true);
  for(const bad of [
    {maximumSourceStep:0},{maximumSourceStep:9},{maximumSampleSeconds:0},
    {highAccelerationMps2:-1},{highJerkMps3:Infinity},
    {highYawDegreesPerSecond:0},{highSlipDegrees:181},
    {highPositionResidualMeters:NaN},{highInputConflict:1.1},
    {minimumSpeedMps:-1},{minimumEpisodeSeconds:31},
    {maximumEpisodes:0},{maximumEpisodes:1025}
  ]) {
    const value={...DEFAULT_KINEMATIC_SETTINGS,...bad};
    assert.equal(validKinematicSettings(value),false);
    assert.throws(()=>analyzeKinematics(timeline(3),value),RangeError);
  }
});
test('sustained opposing pedals remain advisory only',()=>{
  let frames=makeFrames(8);
  for(let i=1;i<5;i++)frames=modify(frames,i,2,car=>({
    ...car,throttle:0.8,brake:0.75
  }));
  const r=analyzeKinematics(new ReplayTimeline(parseArchive(encodeFixture(frames))));
  assert.ok(r.cars[2].flagCounts['opposed-pedals']>=3);
  assert.equal(r.cars[0].flagCounts['opposed-pedals'],0);
  assert.ok(r.episodes.every(e=>e.advisoryOnly&&!e.containsMissingFrames));
});
test('low road confidence is counted independently per vehicle',()=>{
  const frames=modify(makeFrames(5),2,4,car=>({...car,roadConfidence:0.81}));
  const r=analyzeKinematics(new ReplayTimeline(parseArchive(encodeFixture(frames))));
  assert.ok(r.cars[4].flagCounts['contact-confidence']>=1);
  assert.equal(r.cars[3].flagCounts['contact-confidence'],0);
});
test('finite difference reports a high acceleration under controlled velocity change',()=>{
  const frames=modify(makeFrames(4),2,1,car=>({
    ...car,velocity:{...car.velocity,x:car.velocity.x+400}
  }));
  const r=analyzeKinematics(new ReplayTimeline(parseArchive(encodeFixture(frames))));
  assert.ok(r.cars[1].peakAccelerationMps2>20);
  assert.ok(r.cars[1].flagCounts['acceleration-spike']>=1);
  assert.equal(r.cars[0].flagCounts['acceleration-spike'],0);
});
test('yaw seam uses shortest arc rather than a full revolution',()=>{
  let frames=makeFrames(3);
  frames=modify(frames,0,0,car=>({...car,heading:Math.PI-0.01}));
  frames=modify(frames,1,0,car=>({...car,heading:-Math.PI+0.01}));
  const r=analyzeKinematics(new ReplayTimeline(parseArchive(encodeFixture(frames))));
  const first=r.intervals.find(i=>i.slot===0&&i.firstIndex===0);
  assert.ok(first);
  if(!first)throw new Error('Missing expected interval');
  assert.ok(Math.abs(first.headingChangeDegrees!-0.02*180/Math.PI)<1e-6);
});
test('per-car window rejects invalid selections and does not extrapolate',()=>{
  const r=analyzeKinematics(timeline(10));
  const own=kinematicWindow(r,3,0.05,0.2);
  assert.equal(own.length,3);
  assert.ok(own.every(i=>i.slot===3&&i.startSeconds>=0.05&&i.endSeconds<=0.2));
  assert.equal(kinematicWindow(r,3,100,200).length,0);
  assert.throws(()=>kinematicWindow(r,6 as never,0,1),RangeError);
  assert.throws(()=>kinematicWindow(r,0,1,0),RangeError);
  assert.throws(()=>kinematicWindow(r,0,NaN,1),RangeError);
});
test('episodes cannot bridge missing source frames',()=>{
  const r=analyzeKinematics(timeline(10));
  const base=r.intervals.find(i=>i.slot===0);
  assert.ok(base);
  const flag='opposed-pedals' as const;
  const a={...base,flags:[flag],firstSource:10n,lastSource:11n,
    firstIndex:0,lastIndex:1,startSeconds:0.1,endSeconds:0.15};
  const b={...base,flags:[flag],firstSource:12n,lastSource:13n,
    firstIndex:2,lastIndex:3,startSeconds:0.2,endSeconds:0.25};
  const episodes=groupKinematicEpisodes([a,b] as KinematicInterval[]);
  assert.equal(episodes.length,2);
  assert.equal(episodes[0].observedIntervals,1);
  assert.equal(episodes[1].observedIntervals,1);
});
test('episode sorting stable and cannot bypass maximum allocation cap',()=>{
  const r=analyzeKinematics(timeline(20));
  const episodes=groupKinematicEpisodes(r.intervals,{
    ...DEFAULT_KINEMATIC_SETTINGS,maximumEpisodes:1,highAccelerationMps2:0.1
  });
  assert.ok(episodes.length<=1);
  assert.ok(r.episodes.length<=DEFAULT_KINEMATIC_SETTINGS.maximumEpisodes);
});
test('human-readable summary remains explicitly non-authoritative',()=>{
  const r=analyzeKinematics(timeline(6));
  const lines=kinematicSummaryLines(r);
  assert.equal(lines.length,8);
  assert.match(lines[1],/no Unreal gameplay certification/);
  assert.match(lines[2],/Car 1/);
  assert.ok(Number.isInteger(kinematicIssueCount(r)));
  assert.ok(kinematicIssueCount(r)>=0);
});
test('no consumer analysis mutates frozen canonical replay frames',()=>{
  const t=timeline(20);
  const baseline=JSON.stringify(t.frames.map(f=>f.cars[0].position));
  analyzeKinematics(t);
  assert.equal(JSON.stringify(t.frames.map(f=>f.cars[0].position)),baseline);
  assert.ok(Object.isFrozen(t.frames[0].cars[0].position));
});

test('permissive settings never allow derivatives across a missing source frame',()=>{
  const original=makeFrames(7);
  const changed=original.map((f,i)=>({
    ...f,sourceFrame:f.sourceFrame+BigInt(i>=3?1:0)
  }));
  const timeline=new ReplayTimeline(parseArchive(encodeFixture(changed)));
  const report=analyzeKinematics(timeline,{
    ...DEFAULT_KINEMATIC_SETTINGS,maximumSourceStep:8
  });
  assert.equal(report.gaps,1);
  assert.equal(report.derivativeEligibleIntervals,5);
  for(const item of report.intervals.filter(i=>i.lastIndex===3)) {
    assert.equal(item.eligibleForDerivatives,false);
    assert.equal(item.velocityAccelerationMps2,null);
    assert.equal(item.positionVelocityResidualMeters,null);
  }
});
