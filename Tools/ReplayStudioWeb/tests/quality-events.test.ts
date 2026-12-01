import {test} from 'node:test';
import assert from 'node:assert/strict';
import {ReplayTimeline} from '../src/timeline.js';
import {parseArchive} from '../src/binary.js';
import {assessQuality,qualitySummary} from '../src/quality.js';
import {detectReplayEvents,validThresholds,filterEvents,eventsInWindow,
  countByKind,nearestEvent} from '../src/events.js';
import {buildDebrief,filterInsights} from '../src/insights.js';
import {makeFrames,encodeFixture,fixtureArchive} from './fixtures.js';
const source=()=>new ReplayTimeline(fixtureArchive(100));
test('quality report never claims engine authentication',()=>{
  const report=assessQuality(source());
  assert.equal(report.sourceOnly,true);
  assert.equal(report.authenticEngineEvidence,false);
  assert.ok(report.score>=0&&report.score<=100);
  assert.equal(report.observedFrames,100);
  assert.equal(report.sourceFrameGaps,0);
  assert.ok(qualitySummary(report).includes('Never official'));
});
test('short recordings are distinctly qualified',()=>{
  const report=assessQuality(new ReplayTimeline(fixtureArchive(4)));
  assert.ok(report.score<90);
  assert.ok(report.issues.some(issue=>issue.code==='short-recording'));
  assert.ok(report.issues.some(issue=>issue.code==='sparse-sampling'));
});
test('source frame gap preserves sequence but raises a quality caution',()=>{
  const frames=makeFrames(30);
  const changed=frames.map((f,i)=>({...f,sourceFrame:f.sourceFrame+BigInt(i>=10?2:0)}));
  const t=new ReplayTimeline(parseArchive(encodeFixture(changed)));
  const quality=assessQuality(t);
  assert.equal(quality.sourceFrameGaps,1);
  assert.equal(quality.missingSourceFrames,2);
  assert.equal(quality.largestGap,2);
  assert.ok(quality.issues.some(i=>i.code==='frame-gap'));
});
test('detectors emit advisory brake, steering and road markers',()=>{
  const frames=makeFrames(75).map((f,i)=>({...f,cars:f.cars.map((c,slot)=>slot===0?
    {...c,brake:i>=10&&i<30?0.6:0,
      steering:i>=32&&i<45?0.9:0,
      roadConfidence:i>=50&&i<60?0.85:1}:c) as unknown as typeof f.cars}));
  const t=new ReplayTimeline(parseArchive(encodeFixture(frames)));
  const events=detectReplayEvents(t);
  const kinds=new Set(events.map(e=>e.kind));
  assert.ok(kinds.has('brake-start'));
  assert.ok(kinds.has('brake-end'));
  assert.ok(kinds.has('sharp-steer'));
  assert.ok(kinds.has('low-road-evidence'));
  for(const e of events){assert.equal(e.advisoryOnly,true);
    assert.equal(e.officialViolation,false);assert.equal(e.affectsGame,false);}
});
test('event filters preserve slot, text and time constraints',()=>{
  const t=source(),events=detectReplayEvents(t);
  const after=filterEvents(events,{after:2,slots:[0]});
  assert.ok(after.every(e=>e.time>=2&&e.slot===0));
  assert.ok(filterEvents(events,{query:'no-match-string'}).length===0);
  assert.ok(eventsInWindow(events,{start:0.5,end:1.2})
    .every(e=>e.time>=0.5&&e.time<=1.2));
  const count=countByKind(events);
  assert.equal([...count.values()].reduce((s,n)=>s+n,0),events.length);
});
test('next/previous marker seeking is directional',()=>{
  const events=detectReplayEvents(source());
  if(events.length<2)return;
  const first=events[0],next=nearestEvent(events,first.time,1);
  assert.ok(next===null||next.time>first.time);
  assert.equal(nearestEvent(events,-100,-1),null);
  assert.equal(nearestEvent(events,1e7,1),null);
});
test('invalid thresholds and unbounded capacities are refused',()=>{
  const t=source();
  assert.equal(validThresholds({...{
    brakeOn:0.4,brakeOff:0.1,sharpSteer:0.7,lowRoad:0.9,
    nearTrafficMeters:10,stoppedKmh:2,accelerationKmhDelta:6,minGapSeconds:0.2
  },brakeOn:0}),false);
  assert.throws(()=>detectReplayEvents(t,undefined,0),RangeError);
  assert.throws(()=>detectReplayEvents(t,undefined,20000),RangeError);
});
test('debrief includes all 15 pairs and avoids official ranking claims',()=>{
  const report=buildDebrief(source());
  assert.equal(report.stats.pairs.length,15);
  assert.equal(report.officialResult,false);
  assert.ok(report.cautions.length>=2);
  assert.ok(report.insights.every(i=>i.sourceOnly&&!i.gameplayEffect));
  assert.ok(filterInsights(report.insights,{minimumPriority:2}).every(i=>i.priority<=2));
});
