import {test} from 'node:test';
import assert from 'node:assert/strict';
import {makeFrames,fixtureArchive,encodeFixture} from './fixtures.js';
import {parseArchive} from '../src/binary.js';
import {ReplayTimeline} from '../src/timeline.js';
import {extractRoute,nearestOnRoute,compareRoutes,routeSummaryText,
  validRouteSettings,ROUTE_DEFAULTS} from '../src/route-review.js';
function straight(count=40){return new ReplayTimeline(fixtureArchive(count));}
test('straight path is measured in physical XY distance, not frame count',()=>{
  const source=straight(),route=extractRoute(source,0);
  assert.equal(route.slot,0);assert.equal(route.points.length,40);
  assert.ok(Math.abs(route.totalLengthMeters-1.95)<1e-8);
  assert.ok(route.turningDegrees<1e-8);
  assert.equal(route.sourceOnly,true);assert.equal(route.officialTrackGeometry,false);
  assert.match(routeSummaryText(route),/no official track limits/);
});
test('all six source slots have corresponding bounded sampled routes',()=>{
  const timeline=straight(480);
  for(let slot=0;slot<6;slot++){
    const route=extractRoute(timeline,slot as 0);
    assert.equal(route.points.length,480);
    assert.equal(route.sourceGaps,0);assert.ok(route.totalLengthMeters>0);
  }
});
test('closest route projection returns observed progress without track-limit verdict',()=>{
  const route=extractRoute(straight(40),0);
  const point=nearestOnRoute(route,{x:60,y:300});
  assert.ok(point);assert.ok(Math.abs(point!.distanceMeters-3)<1e-9);
  assert.ok(point!.progressMeters>=0&&point!.progressMeters<=route.totalLengthMeters);
  assert.equal(point!.officialSurface,false);
});
test('off-path query clamps projection to segment endpoint',()=>{
  const route=extractRoute(straight(),0);
  const before=nearestOnRoute(route,{x:-1000,y:0});
  const after=nearestOnRoute(route,{x:2000,y:0});
  assert.equal(before?.progressMeters,0);
  assert.ok(Math.abs(after!.progressMeters-route.totalLengthMeters)<1e-9);
});
test('nonfinite coordinates refuse route projections',()=>{
  const route=extractRoute(straight(),0);
  assert.equal(nearestOnRoute(route,{x:NaN,y:0}),null);
  assert.equal(nearestOnRoute(route,{x:0,y:Infinity}),null);
});
test('comparing identical sampled paths yields zero separation',()=>{
  const route=extractRoute(straight(),1),comparison=compareRoutes(route,route,99);
  assert.equal(comparison.valid,true);
  assert.equal(comparison.samples,99);
  assert.ok(comparison.peakSeparationMeters<1e-8);
  assert.equal(comparison.sameOfficialTrackProven,false);
});
test('parallel six-car lanes compare to nominal four-meter source separation',()=>{
  const timeline=straight(),a=extractRoute(timeline,0),b=extractRoute(timeline,1);
  const compared=compareRoutes(a,b,30);
  assert.ok(Math.abs(compared.meanSeparationMeters-4)<1e-7);
  assert.ok(Math.abs(compared.medianSeparationMeters-4)<1e-7);
  assert.ok(compared.lengthDeltaMeters<1e-7);
});
test('route comparison validates sample count independently from sources',()=>{
  const route=extractRoute(straight(),0);
  for(const n of [0,1,1001,1.1,NaN,Infinity])
    assert.throws(()=>compareRoutes(route,route,n),RangeError);
});
test('route settings are bounded and coherent',()=>{
  assert.ok(validRouteSettings(ROUTE_DEFAULTS));
  for(const change of [{minimumDisplacementCm:1001},{turnThresholdRadians:0},
    {minimumSegmentFrames:1},{maxPoints:481},{minimumSegmentMeters:-1}]){
    assert.equal(validRouteSettings({...ROUTE_DEFAULTS,...change}),false);
    assert.throws(()=>extractRoute(straight(),0,{...ROUTE_DEFAULTS,...change}),RangeError);
  }
});
test('large displacement filter still preserves first and final source points',()=>{
  const route=extractRoute(straight(),0,{...ROUTE_DEFAULTS,minimumDisplacementCm:50});
  assert.ok(route.points.length>=2);assert.equal(route.points[0].sourceFrame,1n);
  assert.equal(route.points.at(-1)?.sourceFrame,40n);
  assert.ok(route.skippedDuplicates>0);
});
test('a source-gap route reports evidence missing rather than inventing path samples',()=>{
  const frames=makeFrames(40);frames.splice(15,1);
  frames[15]={...frames[15],deltaSeconds:0.1};
  const timeline=new ReplayTimeline(parseArchive(encodeFixture(frames)));
  const route=extractRoute(timeline,0);
  assert.equal(route.sourceGaps,1);
  assert.equal(route.points.length,39);
  assert.equal(route.officialTrackGeometry,false);
});
test('invalid slot cannot read unauthorized car index',()=>{
  for(const slot of [-1,6,1.5,NaN])
    assert.throws(()=>extractRoute(straight(),slot as 0),RangeError);
});
test('right and left direction of XY course turns is observable without adjudication',()=>{
  const frames=makeFrames(30);
  for(let i=0;i<frames.length;i++) {
    const car=frames[i].cars[0],x=i<10?i*5:i<20?50:50-(i-20)*5,
      y=i<10?0:i<20?(i-10)*5:50;
    const cars=[...frames[i].cars];cars[0]={...car,position:{x,y,z:0}};
    frames[i]={...frames[i],cars:cars as never};
  }
  const timeline=new ReplayTimeline(parseArchive(encodeFixture(frames)));
  const summary=extractRoute(timeline,0,{...ROUTE_DEFAULTS,minimumSegmentMeters:0,
    minimumSegmentFrames:2,turnThresholdRadians:0.2});
  assert.ok(summary.turningDegrees>30);
  assert.ok(summary.segments.some(s=>s.kind==='corner'));
  assert.ok(summary.segments.every(s=>s.advisoryOnly));
});
