import {test} from 'node:test';
import assert from 'node:assert/strict';
import {fixtureArchive,makeFrame,encodeFixture} from './fixtures.js';
import {parseArchive} from '../src/binary.js';
import {ReplayTimeline} from '../src/timeline.js';
import {analyzePair,analyzeTraffic,pairSample,searchTraffic,
  sampleTrafficPair,sampleTrafficFrame,trafficSummaryLines,validTrafficSettings,
  DEFAULT_TRAFFIC_SETTINGS,pairLabel} from '../src/traffic-review.js';

function sampleTimeline(count=90):ReplayTimeline {
  return new ReplayTimeline(fixtureArchive(count));
}
test('fifteen pairings retain source-only non-authoritative classification',()=>{
  const timeline=sampleTimeline();const report=analyzeTraffic(timeline);
  assert.equal(report.pairCount,15);assert.equal(report.pairs.length,15);
  assert.equal(report.sourceOnly,true);assert.equal(report.raceMutated,false);
  assert.deepEqual(report.pairs.map(x=>`${x.first}/${x.second}`),[
    '0/1','0/2','0/3','0/4','0/5','1/2','1/3','1/4','1/5','2/3','2/4',
    '2/5','3/4','3/5','4/5']);
  for(const pair of report.pairs){assert.equal(pair.collisionJudgement,false);
    assert.equal(pair.officialClassification,false);assert.equal(pair.samples,90);}
  assert.equal(report.nearest?.distanceMeters,4);
  assert.match(trafficSummaryLines(report).at(-1)??'',/No official positions/);
});
test('constant separation generates zero closing and no invented collision',()=>{
  const timeline=sampleTimeline(20),first=timeline.frames[0],pairs=sampleTrafficFrame(first,0);
  assert.equal(pairs.length,15);
  assert.equal(pairs[0].distanceMeters,4);assert.equal(pairs[0].closing,false);
  assert.equal(pairs[0].timeToContactSeconds,null);
  assert.equal(pairs[0].collisionProven,false);
  const report=analyzePair(timeline,0,1);
  assert.equal(report.proximitySeconds>0,true);
  assert.equal(report.closingSeconds,0);
  assert.equal(report.nearestTtcSeconds,null);
  assert.equal(pairLabel(0,5),'Car 1 / Car 6');
});
test('radial closing gives distance-derived TTC and never certifies impact',()=>{
  const timeline=sampleTimeline(15),frame=timeline.frames[0];
  const first=frame.cars[0];const second={...frame.cars[1],position:{x:1000,y:0,z:0},
    velocity:{x:-900,y:0,z:0}};
  const sample=pairSample(first,second,0,1,0,frame);
  assert.ok(sample.horizontalClosureMps>9.9);
  assert.ok(sample.timeToContactSeconds!==null);
  assert.ok(Math.abs(sample.timeToContactSeconds!-1)<0.1);
  assert.equal(sample.collisionProven,false);
  assert.equal(sample.officialPositionKnown,false);
});
test('perpendicular motion contributes relative speed but no closure',()=>{
  const frame=makeFrame(1),second={...frame.cars[1],position:{x:100,y:0,z:0},
    velocity:{x:100,y:900,z:0}};
  const sample=pairSample(frame.cars[0],second,0,1,0,frame);
  assert.equal(sample.relativeSpeedMps,9);assert.equal(sample.horizontalClosureMps,0);
  assert.equal(sample.closing,false);assert.equal(sample.timeToContactSeconds,null);
});
test('co-located XY bodies do not divide by zero',()=>{
  const frame=makeFrame(1),b={...frame.cars[1],position:{...frame.cars[0].position}};
  const row=pairSample(frame.cars[0],b,0,1,0,frame);
  assert.equal(row.coLocated,true);assert.equal(row.horizontalClosureMps,0);
  assert.equal(row.timeToContactSeconds,null);
});
test('sequential source pairs expose monotonic indexed IDs',()=>{
  const timeline=sampleTimeline(30),samples=sampleTrafficPair(timeline,2,5);
  assert.equal(samples.length,30);
  for(let i=0;i<samples.length;i++){
    assert.equal(samples[i].frameIndex,i);
    assert.equal(samples[i].sourceFrame,BigInt(i+1));
    assert.equal(samples[i].first,2);assert.equal(samples[i].second,5);
  }
});
test('pair sampling refuses invalid and equal roster slots',()=>{
  const timeline=sampleTimeline();
  for(const [a,b] of [[-1,0],[0,6],[0,0],[1.4,3],[NaN,4]])
    assert.throws(()=>sampleTrafficPair(timeline,a,b),RangeError);
});
test('traffic settings validate physical and capacity bounds',()=>{
  assert.equal(validTrafficSettings(DEFAULT_TRAFFIC_SETTINGS),true);
  for(const changes of [{nearMeters:-1},{farMeters:1},{rapidClosureMps:301},
    {maxEpisodesPerPair:0},{maxEpisodeGapSeconds:5},{ttcWarningSeconds:0},
    {minEpisodeSeconds:NaN}]){
    const settings={...DEFAULT_TRAFFIC_SETTINGS,...changes};
    assert.equal(validTrafficSettings(settings),false);
    assert.throws(()=>analyzeTraffic(sampleTimeline(),settings),RangeError);
  }
});
test('traffic search bounds output, selects focus pair, and excludes unrelated rows',()=>{
  const timeline=sampleTimeline(70);
  const matches=searchTraffic(timeline,{focus:2,thresholdMeters:30,
    minimumClosureMps:0,maximumTtcSeconds:0,from:1,to:2,limit:4});
  assert.equal(matches.length,4);
  for(const match of matches) {
    assert.ok(match.pair.first===2||match.pair.second===2);
    assert.ok(match.pair.seconds>=1&&match.pair.seconds<=2);
    assert.equal(match.pair.collisionProven,false);
  }
});
test('traffic search validates NaN, invalid ranges and excessive limit',()=>{
  const timeline=sampleTimeline();
  const base={focus:1,thresholdMeters:30,minimumClosureMps:0,
    maximumTtcSeconds:4,from:0,to:5,limit:100};
  for(const change of [{focus:6},{thresholdMeters:-1},{maximumTtcSeconds:NaN},
    {from:8,to:2},{limit:5001},{limit:0}])
    assert.throws(()=>searchTraffic(timeline,{...base,...change}),RangeError);
});
test('analyzed proximity windows respect cadence, minimum duration and cap',()=>{
  const timeline=sampleTimeline(100);
  const report=analyzePair(timeline,0,1,{...DEFAULT_TRAFFIC_SETTINGS,minEpisodeSeconds:0.15});
  assert.equal(report.episodes.length,1);
  assert.equal(report.episodes[0].category,'persistent-proximity');
  assert.equal(report.episodes[0].firstFrame,1n);
  assert.equal(report.episodes[0].lastFrame,100n);
  assert.ok(report.episodes[0].minimumDistanceMeters<=4);
  assert.equal(report.episodes[0].advisoryOnly,true);
});
test('non-proximate pairs are recorded but have no close episodes',()=>{
  const timeline=sampleTimeline(40);
  const far=analyzePair(timeline,0,5);
  assert.equal(far.minimumDistanceMeters,20);
  assert.equal(far.episodes.length,0);
  assert.equal(far.proximitySeconds,0);
});
test('near varying source recordings remain valid after binary decode',()=>{
  const frames=Array.from({length:40},(_,i)=>makeFrame(i+1,{road:i%2?0.9:1}));
  const timeline=new ReplayTimeline(parseArchive(encodeFixture(frames)));
  const report=analyzeTraffic(timeline);
  assert.equal(report.pairs.length,15);
  assert.ok(report.pairs.every(p=>p.meanDistanceMeters>=0));
});
