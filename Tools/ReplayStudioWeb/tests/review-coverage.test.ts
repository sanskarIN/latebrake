import {test} from 'node:test';
import assert from 'node:assert/strict';
import {fixtureArchive} from './fixtures.js';
import {ReplayTimeline} from '../src/timeline.js';
import {ReviewNotebook} from '../src/annotations.js';
import {ClipLibrary} from '../src/clips.js';
import {calculateReviewCoverage,mergeReviewWindows,complementWindows,
  reviewWorklist,coverageReadout,intervalCoverage,reviewerFocusCounts,
  validCoveragePolicy,COVERAGE_DEFAULTS} from '../src/review-coverage.js';
function setup(){const timeline=new ReplayTimeline(fixtureArchive(100));
  return {timeline,notes:new ReviewNotebook(timeline),clips:new ClipLibrary(timeline)};}
test('empty human review never becomes a qualification pass',()=>{
  const x=setup(),snapshot=calculateReviewCoverage(x.timeline,x.notes,x.clips);
  assert.equal(snapshot.reviewedFraction,0);assert.equal(snapshot.completeness,'partial');
  assert.equal(snapshot.officialValidated,false);assert.equal(snapshot.realEngineCertified,false);
  assert.equal(snapshot.gaps.length,1);
  assert.match(coverageReadout(snapshot),/not an official QA pass/);
});
test('unreviewed notes do not count as reviewed time',()=>{
  const x=setup();x.notes.add({kind:'question',severity:'watch',slot:0,
    time:1.5,text:'Needs independent review'});
  const snapshot=calculateReviewCoverage(x.timeline,x.notes,x.clips);
  assert.equal(snapshot.notes,1);assert.equal(snapshot.reviewedNotes,0);
  assert.equal(snapshot.reviewedSeconds,0);
});
test('reviewed note covers only an adjustable local time radius',()=>{
  const x=setup();x.notes.add({kind:'review',severity:'info',slot:2,
    time:1.5,text:'Evidence examined here'});x.notes.toggleReviewed('review-1');
  const snapshot=calculateReviewCoverage(x.timeline,x.notes,x.clips);
  assert.ok(Math.abs(snapshot.reviewedSeconds-0.5)<1e-8);
  assert.ok(snapshot.reviewedFraction>0);
  assert.equal(intervalCoverage(snapshot,{start:1.25,end:1.75}),1);
});
test('clip ranges and reviewed note windows merge without double counting',()=>{
  const x=setup();x.clips.add({label:'Clip one',start:0.5,end:1.5,focus:0});
  x.clips.add({label:'Clip two',start:1.1,end:2.0,focus:3});
  x.notes.add({kind:'action',severity:'important',slot:0,time:1.5,text:'Check evidence'});
  x.notes.toggleReviewed('review-1');
  const snapshot=calculateReviewCoverage(x.timeline,x.notes,x.clips);
  assert.equal(snapshot.intervals.length,1);
  assert.ok(Math.abs(snapshot.reviewedSeconds-1.5)<1e-8);
});
test('coverage merge and complement preserve sorted boundaries',()=>{
  const merged=mergeReviewWindows([{start:2,end:3,kinds:['note']},
    {start:1,end:2.5,kinds:['clip']}],{start:0,end:4});
  assert.equal(merged.length,1);assert.equal(merged[0].start,1);
  assert.equal(merged[0].end,3);
  assert.deepEqual(complementWindows({start:0,end:4},merged),[
    {start:0,end:1},{start:3,end:4}]);
});
test('reviewed times clamp to the actual source interval',()=>{
  const result=mergeReviewWindows([{start:-3,end:2},{start:5,end:100}],{start:0,end:10});
  assert.equal(result[0].start,0);assert.equal(result[1].end,10);
});
test('human coverage worklist does not mutate notes or clips',()=>{
  const x=setup(),snapshot=calculateReviewCoverage(x.timeline,x.notes,x.clips);
  assert.equal(reviewWorklist(snapshot,1).length,1);
  assert.throws(()=>reviewWorklist(snapshot,0),RangeError);
  assert.equal(x.notes.size,0);assert.equal(x.clips.size,0);
});
test('reviewer focus counts distinguish pending from reviewed annotations',()=>{
  const x=setup();x.notes.add({kind:'question',severity:'watch',slot:1,time:1,
    text:'Question to review'});x.notes.add({kind:'action',severity:'important',slot:1,
    time:1.2,text:'Action reviewed'});x.notes.toggleReviewed('review-2');
  x.clips.add({label:'Range',start:1,end:2,focus:1});
  const counts=reviewerFocusCounts(x.notes.list(),x.clips.list());
  assert.equal(counts[1].unreviewedNotes,1);
  assert.equal(counts[1].reviewedNotes,1);
  assert.equal(counts[1].clips,1);
});
test('invalid policy and foreign source notebook refuse mixed evidence',()=>{
  const x=setup();assert.equal(validCoveragePolicy(COVERAGE_DEFAULTS),true);
  assert.equal(validCoveragePolicy({...COVERAGE_DEFAULTS,maxGaps:0}),false);
  assert.throws(()=>calculateReviewCoverage(x.timeline,x.notes,x.clips,undefined,undefined,
    {...COVERAGE_DEFAULTS,maxGaps:0}));
  const foreign=new ReviewNotebook(new ReplayTimeline(fixtureArchive(99)));
  assert.throws(()=>calculateReviewCoverage(x.timeline,foreign,x.clips));
});
test('full review coverage remains a human mark, not engine QA',()=>{
  const x=setup();x.clips.add({label:'Full source review',start:x.timeline.firstSeconds,
    end:x.timeline.lastSeconds,focus:0});
  const snapshot=calculateReviewCoverage(x.timeline,x.notes,x.clips);
  assert.equal(snapshot.completeness,'marked-all');
  assert.equal(snapshot.reviewedFraction,1);
  assert.equal(snapshot.officialValidated,false);
});
