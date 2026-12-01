import {test} from 'node:test';
import assert from 'node:assert/strict';
import {makeFrame,encodeFixture,fixtureArchive} from './fixtures.js';
import {parseArchive} from '../src/binary.js';
import {ReplayTimeline} from '../src/timeline.js';
import {triageReplay,triageAtTime,summarizeTriage,validTriageSettings,
  TRIAGE_DEFAULTS,type TriageSignal} from '../src/review-triage.js';
function timeline(frames=100){return new ReplayTimeline(fixtureArchive(frames));}
test('triage default source has no unearned official classification',()=>{
  const report=triageReplay(timeline());
  assert.equal(report.officialPenalty,false);
  assert.equal(report.physicsChanged,false);
  assert.equal(report.sourceOnly,true);
  assert.equal(report.slotsReviewed,6);
  assert.equal(report.reviewedFrames,100);
  assert.ok(report.findings.every(f=>f.advisoryOnly&&!f.officialViolation));
});
test('triage rejects unsafe unbounded or invalid settings',()=>{
  for(const setting of [
    {...TRIAGE_DEFAULTS,minimumEventFrames:0},
    {...TRIAGE_DEFAULTS,maxGapSeconds:-1},
    {...TRIAGE_DEFAULTS,nearOpponentMeters:Infinity},
    {...TRIAGE_DEFAULTS,maximumFindings:0},
    {...TRIAGE_DEFAULTS,strongSteering:1.1},
    {...TRIAGE_DEFAULTS,roadConfidenceWarning:0.79},
    {...TRIAGE_DEFAULTS,minimumSpeedKmh:NaN}]) {
    assert.equal(validTriageSettings(setting),false);
    assert.throws(()=>triageReplay(timeline(20),setting));
  }
});
test('triage focus requires a physical six-car slot',()=>{
  for(const slot of [-1,6,1.5,NaN,Infinity])
    assert.throws(()=>triageReplay(timeline(20),TRIAGE_DEFAULTS,slot as 0));
  assert.equal(triageReplay(timeline(20),TRIAGE_DEFAULTS,3).slotsReviewed,1);
});
test('source-only high brake with sampled speed creates a bounded episode',()=>{
  const frames=Array.from({length:50},(_,i)=>makeFrame(i+1));
  for(let i=12;i<=20;i++) {
    frames[i]={...frames[i],cars:frames[i].cars.map((car,slot)=>slot===1?
      {...car,brake:0.8,velocity:{x:2000,y:0,z:0}}:car) as any};
  }
  const report=triageReplay(new ReplayTimeline(parseArchive(encodeFixture(frames))),
    TRIAGE_DEFAULTS,1);
  const brake=report.findings.find(x=>x.signal==='braking-at-speed');
  assert.ok(brake);
  if(!brake)throw new Error('Missing source-backed braking episode');
  assert.equal(brake.firstFrame,13n);assert.equal(brake.lastFrame,21n);
  assert.equal(brake.observedFrames,9);
  assert.equal(brake.peakSignal,0.8);
  assert.equal(brake.level,'inspect');
  assert.equal(brake.officialViolation,false);
});
test('combined steering and braking creates a correlated observation',()=>{
  const frames=Array.from({length:25},(_,i)=>makeFrame(i+1));
  for(let i=7;i<13;i++) {
    frames[i]={...frames[i],cars:frames[i].cars.map((c,slot)=>slot===0?
      {...c,brake:0.76,steering:-0.85,velocity:{x:1800,y:0,z:0}}:c) as any};
  }
  const report=triageReplay(new ReplayTimeline(parseArchive(encodeFixture(frames))),
    TRIAGE_DEFAULTS,0);
  assert.ok(report.findings.some(x=>x.signal==='brake-and-steer'&&x.level==='review'));
  assert.ok(report.findings.some(x=>x.signal==='steering-at-speed'));
  assert.equal(report.countByLevel.review>0,true);
});
test('sampled proximity remains non-authoritative even at short distance',()=>{
  const frames=Array.from({length:15},(_,i)=>makeFrame(i+1));
  for(let i=0;i<frames.length;i++) {
    const cars=[...frames[i].cars];
    cars[2]={...cars[2],position:{x:cars[1].position.x,y:cars[1].position.y+80,z:0}};
    frames[i]={...frames[i],cars:cars as any};
  }
  const report=triageReplay(new ReplayTimeline(parseArchive(encodeFixture(frames))));
  const proximity=report.findings.filter(x=>x.signal==='proximity');
  assert.ok(proximity.length>=2);
  assert.ok(proximity.every(x=>x.collisionVerified===false));
});
test('source-frame gaps split an ongoing episode rather than making up frames',()=>{
  const frames=[makeFrame(1),makeFrame(2),makeFrame(3),makeFrame(5,{time:0.2}),
    makeFrame(6,{time:0.25}),makeFrame(7,{time:0.3})];
  for(let i=0;i<frames.length;i++)
    frames[i]={...frames[i],cars:frames[i].cars.map(c=>({...c,brake:0.9,
      velocity:{x:1500,y:0,z:0}})) as any};
  const report=triageReplay(new ReplayTimeline(parseArchive(encodeFixture(frames))),
    {...TRIAGE_DEFAULTS,minimumEventFrames:2},0);
  const brakes=report.findings.filter(x=>x.signal==='braking-at-speed');
  assert.equal(brakes.length,2);
  assert.equal(brakes[0].lastFrame,3n);
  assert.equal(brakes[1].firstFrame,5n);
});
test('minimum evidence frames suppress isolated noise',()=>{
  const frames=Array.from({length:20},(_,i)=>makeFrame(i+1));
  frames[8]={...frames[8],cars:frames[8].cars.map((c,s)=>s===4?
    {...c,brake:1,velocity:{x:1800,y:0,z:0}}:c) as any};
  const t=new ReplayTimeline(parseArchive(encodeFixture(frames)));
  assert.equal(triageReplay(t,TRIAGE_DEFAULTS,4).findings.some(x=>
    x.signal==='braking-at-speed'),false);
  assert.equal(triageReplay(t,{...TRIAGE_DEFAULTS,minimumEventFrames:1},4)
    .findings.some(x=>x.signal==='braking-at-speed'),true);
});
test('findings are capped, date ordered and flagged as truncated',()=>{
  const frames=Array.from({length:40},(_,i)=>makeFrame(i+1));
  for(let i=0;i<frames.length;i++)if(i%3!==0)
    frames[i]={...frames[i],cars:frames[i].cars.map(c=>({...c,brake:1,
      steering:0.9,velocity:{x:1700,y:0,z:0}})) as any};
  const report=triageReplay(new ReplayTimeline(parseArchive(encodeFixture(frames))),
    {...TRIAGE_DEFAULTS,minimumEventFrames:1,maximumFindings:2});
  assert.equal(report.findings.length,2);
  assert.equal(report.truncated,true);
  assert.ok(report.findings[0].startSeconds<=report.findings[1].startSeconds);
});
test('time selection filters by current slot and ignores malformed times',()=>{
  const report=triageReplay(timeline());
  assert.deepEqual(triageAtTime(report,NaN),[]);
  assert.deepEqual(triageAtTime(report,Infinity),[]);
  for(const f of report.findings) {
    assert.ok(triageAtTime(report,f.startSeconds,f.slot).includes(f));
    assert.ok(triageAtTime(report,f.endSeconds,f.slot).includes(f));
  }
});
test('triage summary explicitly refuses source-to-official promotion',()=>{
  const lines=summarizeTriage(triageReplay(timeline(50),TRIAGE_DEFAULTS,0));
  assert.equal(lines.length,4);
  assert.match(lines.at(-1)??'',/no official violations/i);
});
test('no collision verdict or scoring mutation occurs for any generated signal',()=>{
  const report=triageReplay(timeline());
  const allowed=new Set<TriageSignal>(['braking-at-speed','steering-at-speed',
    'proximity','low-road-confidence','source-gap','brake-and-steer','close-and-turn']);
  assert.ok(report.findings.every(f=>allowed.has(f.signal)));
  assert.equal(report.officialPenalty,false);
  assert.equal(report.physicsChanged,false);
});
