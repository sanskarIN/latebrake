import {test} from 'node:test';
import assert from 'node:assert/strict';
import {ReplayTimeline} from '../src/timeline.js';
import {trackBounds,fitTransform,worldToScreen,screenToWorld,zoomTransform,
  panTransform,samplePolyline,simplifyPolyline,pointSegmentDistanceSquared,
  nearestTrackFrame,headingArrow} from '../src/geometry.js';
import {CHANNELS,channelValue,telemetrySeries,downsampleExtrema,axisBounds,
  nearestTelemetryPoint,buildOverlay} from '../src/telemetry.js';
import {fixtureArchive} from './fixtures.js';
const source=()=>new ReplayTimeline(fixtureArchive(100));
test('bounds include all six occupied lanes with bounded padding',()=>{
  const bounds=trackBounds(source());
  assert.ok(bounds.minX<5&&bounds.maxX>500);
  assert.ok(bounds.minY<0&&bounds.maxY>2000);
});
test('world/screen transforms are reversible under panning and zooming',()=>{
  const t=fitTransform(trackBounds(source()),{x:0,y:0,width:800,height:500});
  const world={x:280,y:900};
  const screen=worldToScreen(world,t);
  const restored=screenToWorld(screen,t);
  assert.ok(Math.abs(restored.x-world.x)<1e-7);
  assert.ok(Math.abs(restored.y-world.y)<1e-7);
  const zoom=zoomTransform(t,{x:300,y:200},2);
  const anchor=screenToWorld({x:300,y:200},zoom);
  const original=screenToWorld({x:300,y:200},t);
  assert.ok(Math.abs(anchor.x-original.x)<1e-7);
  assert.ok(Math.abs(anchor.y-original.y)<1e-7);
  const panned=panTransform(zoom,15,-25);
  assert.ok(Math.abs(worldToScreen(world,panned).x-worldToScreen(world,zoom).x-15)<1e-7);
});
test('trajectory simplification preserves distinct endpoints and bounded count',()=>{
  const points=Array.from({length:1000},(_,i)=>({x:i,y:Math.sin(i/10)*50}));
  const result=simplifyPolyline(points,50);
  assert.ok(result.length<=50);
  assert.deepEqual(result[0],points[0]);
  assert.deepEqual(result.at(-1),points.at(-1));
  assert.throws(()=>simplifyPolyline(points,1),RangeError);
  assert.ok(samplePolyline(source(),0,20).points.length<=20);
});
test('segment distance and nearest tracked sample are bounded',()=>{
  assert.equal(pointSegmentDistanceSquared({x:1,y:2},{x:0,y:0},{x:2,y:0}),4);
  const result=nearestTrackFrame(source(),{x:100,y:0},[0]);
  assert.ok(result);if(!result)throw new Error("no nearest frame");assert.equal(result.slot,0);
  assert.ok(result.meters<1);
  const triangle=headingArrow(0,0,0,5);
  assert.equal(triangle.length,3);assert.equal(triangle[0].x,5);
});
test('ten telemetry channels remain finite for canonical source samples',()=>{
  const car=source().frames[0].cars[0];
  for(const channel of Object.keys(CHANNELS) as (keyof typeof CHANNELS)[])
    assert.ok(Number.isFinite(channelValue(car,channel)));
  assert.ok(Math.abs(channelValue(car,'speed')-3.6)<1e-7);
  assert.equal(channelValue(car,'brake'),0);
  assert.equal(channelValue(car,'road'),100);
});
test('extrema decimation preserves peak, low and chronology',()=>{
  const t=source(),series=telemetrySeries(t,0,'speed');
  const reduced=downsampleExtrema(series.points,12);
  assert.ok(reduced.length<=12);
  assert.equal(reduced[0].sourceFrame,1n);
  assert.equal(reduced.at(-1)?.sourceFrame,100n);
  assert.ok(reduced.every((point,index)=>index===0||point.time>=reduced[index-1].time));
  assert.throws(()=>downsampleExtrema(series.points,2),RangeError);
});
test('chart axis bounds are finite, labeled and support signed steering',()=>{
  const t=source(),steering=telemetrySeries(t,0,'steering');
  const bounds=axisBounds([steering],'steering');
  assert.equal(bounds.min,-100);assert.equal(bounds.max,100);
  assert.equal(bounds.ticks.length,6);
  const speed=axisBounds([telemetrySeries(t,0,'speed')],'speed');
  assert.ok(speed.max>speed.min);
});
test('nearest telemetry samples and overlay retain original imported times',()=>{
  const t=source(),series=telemetrySeries(t,2,'throttle');
  assert.equal(nearestTelemetryPoint(series,0.05)?.sourceFrame,1n);
  assert.equal(nearestTelemetryPoint(series,5)?.sourceFrame,100n);
  assert.equal(nearestTelemetryPoint(series,NaN),null);
  const overlay=buildOverlay(t,[0,2,5],'speed');
  assert.equal(overlay.series.length,3);
  assert.equal(overlay.absoluteTime,true);
  assert.equal(overlay.xMin,t.firstSeconds);
});
