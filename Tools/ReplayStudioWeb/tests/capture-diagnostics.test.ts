import {test} from 'node:test';
import assert from 'node:assert/strict';
import {fixtureArchive,makeFrames,encodeFixture} from './fixtures.js';
import {parseArchive} from '../src/binary.js';
import {ReplayTimeline} from '../src/timeline.js';
import {diagnoseCapture,captureIssues,captureSummary,captureCarReadout,
  validCaptureSettings,percentile,CAPTURE_DEFAULTS} from '../src/capture-diagnostics.js';
const setup=(n=100)=>new ReplayTimeline(fixtureArchive(n));
test('uniform sampling exhibits 50ms source intervals without Unreal FPS claims',()=>{
  const diagnostics=diagnoseCapture(setup());
  assert.equal(diagnostics.observedIntervals,99);
  assert.ok(Math.abs(diagnostics.medianMilliseconds-50)<1e-7);
  assert.equal(diagnostics.missingSourceFrames,0);
  assert.equal(diagnostics.engineFrameRateCertified,false);
  assert.equal(diagnostics.nativePerformanceCertified,false);
  assert.match(captureSummary(diagnostics),/Not a rendered or certified Unreal frame rate/);
});
test('histogram counts every interval exactly once',()=>{
  const report=diagnoseCapture(setup(),{...CAPTURE_DEFAULTS,histogramBuckets:20});
  assert.equal(report.histogram.reduce((sum,row)=>sum+row.count,0),99);
  assert.ok(Math.abs(report.histogram.reduce((sum,row)=>sum+row.percentage,0)-100)<1e-6);
});
test('measured source gaps are not classified as a simulated frame',()=>{
  const frames=makeFrames(100);frames.splice(30,1);frames[30]={...frames[30],deltaSeconds:0.1};
  const timeline=new ReplayTimeline(parseArchive(encodeFixture(frames)));
  const report=diagnoseCapture(timeline);
  assert.equal(report.sourceGapCount,1);
  assert.equal(report.missingSourceFrames,1);
  assert.equal(report.largestGap,1);
  assert.ok(report.intervals.some(i=>i.classification==='gap'));
  assert.ok(captureIssues(timeline,report).some(i=>i.code==='large-source-gap'));
});
test('percentiles are bounded and linearly interpolate sorted values',()=>{
  assert.equal(percentile([1,2,3,4],0),1);
  assert.equal(percentile([1,2,3,4],1),4);
  assert.equal(percentile([1,2,3,4],0.5),2.5);
  assert.equal(percentile([],0.5),0);
  assert.equal(percentile([1,2],NaN),0);
});
test('capture car readout remains source contact evidence only',()=>{
  const timeline=setup(80),readout=captureCarReadout(timeline,5);
  assert.equal(readout.bodyConfirmedFrames,80);
  assert.equal(readout.clockConfirmedFrames,80);
  assert.equal(readout.lowConfidenceFrames,0);
  assert.equal(readout.officialGripKnown,false);
  assert.throws(()=>captureCarReadout(timeline,6 as never),RangeError);
});
test('thresholds and issue capacities reject unsupported values',()=>{
  assert.ok(validCaptureSettings(CAPTURE_DEFAULTS));
  for(const change of [{histogramBuckets:1},{jitterThreshold:-1},
    {maximumAllowedGap:9},{nominalSampleSeconds:0}])
    assert.equal(validCaptureSettings({...CAPTURE_DEFAULTS,...change}),false);
  assert.throws(()=>diagnoseCapture(setup(),{...CAPTURE_DEFAULTS,histogramBuckets:101}));
  assert.throws(()=>captureIssues(setup(),diagnoseCapture(setup()),0),RangeError);
});
test('capture source records retain exact sample-frame references',()=>{
  const timeline=setup(80),intervals=diagnoseCapture(timeline).intervals;
  assert.equal(intervals[0].sourceA,1n);assert.equal(intervals[0].sourceB,2n);
  assert.equal(intervals.at(-1)?.sourceB,80n);
  assert.ok(intervals.every(i=>i.sourceOnly));
});
