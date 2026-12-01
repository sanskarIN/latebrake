import {test} from 'node:test';
import assert from 'node:assert/strict';
import {CAR_COUNT,FRAME_BYTES,HEADER_BYTES,MAX_ARCHIVE_BYTES} from '../src/domain.js';
import {fixtureArchive} from './fixtures.js';
import {ReplayTimeline} from '../src/timeline.js';
import {analyzeTraffic} from '../src/traffic-review.js';
import {makePracticePlan} from '../src/practice-review.js';
import {calculateReviewCoverage} from '../src/review-coverage.js';
import {ReviewNotebook} from '../src/annotations.js';
import {ClipLibrary} from '../src/clips.js';
import {HumanChecklist} from '../src/qa-checklist.js';
import {ClipSequencer} from '../src/montage.js';
import {createReviewProject,importReviewProject} from '../src/review-project.js';
import {DEFAULT_CONSENT} from '../src/privacy.js';
import {extractRoute} from '../src/route-review.js';

test('native wire-size constants satisfy bounded 480-source-frame contract',()=>{
  assert.equal(HEADER_BYTES,24);assert.equal(FRAME_BYTES,622);
  assert.equal(MAX_ARCHIVE_BYTES,24+480*622+4);
  assert.equal(CAR_COUNT,6);
});
test('all new analyses remain observational for a single imported source',()=>{
  const timeline=new ReplayTimeline(fixtureArchive(120));
  const traffic=analyzeTraffic(timeline),route=extractRoute(timeline,0);
  const practice=makePracticePlan(timeline,0),notes=new ReviewNotebook(timeline),
    clips=new ClipLibrary(timeline),qa=new HumanChecklist(timeline);
  const coverage=calculateReviewCoverage(timeline,notes,clips);
  assert.equal(traffic.raceMutated,false);
  assert.equal(route.officialTrackGeometry,false);
  assert.equal(practice.gameplayScoreAffected,false);
  assert.equal(qa.summary().releaseApproved,false);
  assert.equal(coverage.officialValidated,false);
});
test('replay review bundle and montage can use the same source identity',()=>{
  const timeline=new ReplayTimeline(fixtureArchive(100)),notes=new ReviewNotebook(timeline),
    clips=new ClipLibrary(timeline),qa=new HumanChecklist(timeline);
  notes.add({kind:'observation',severity:'watch',slot:0,time:0.5,
    text:'Check source steering in this clip'});
  const clip=clips.add({label:'Inspect turn',start:0.2,end:0.8,focus:0}).clip!;
  const path:number[]=[];const sequencer=new ClipSequencer(timeline,clips,t=>path.push(t));
  assert.equal(sequencer.start([clip.id]).accepted,true);sequencer.tick(0);sequencer.tick(100);
  const exported=createReviewProject(timeline,notes,clips,qa,
    {...DEFAULT_CONSENT,explicitlyConfirmed:true});
  const imported=importReviewProject(timeline,exported.serialized);
  assert.equal(imported.acceptedClips,1);
  assert.equal(imported.acceptedNotes,1);
  assert.equal(imported.gameplayChanged,false);
  assert.ok(path.every(p=>p>=0.2&&p<=0.8));
});
test('all human-review features reject foreign archive state',()=>{
  const primary=new ReplayTimeline(fixtureArchive(50));
  const other=new ReplayTimeline(fixtureArchive(40));
  const notes=new ReviewNotebook(other),clips=new ClipLibrary(other),
    qa=new HumanChecklist(other);
  assert.throws(()=>calculateReviewCoverage(primary,notes,clips));
  assert.throws(()=>new ClipSequencer(primary,clips,()=>{}));
  const exportResult=createReviewProject(primary,notes,clips,qa,
    {...DEFAULT_CONSENT,explicitlyConfirmed:true});
  assert.equal(exportResult.reason,'foreign-archive');
});
test('review coverage and source quality do not interpret human notes as official facts',()=>{
  const timeline=new ReplayTimeline(fixtureArchive(80)),notes=new ReviewNotebook(timeline),
    clips=new ClipLibrary(timeline),qa=new HumanChecklist(timeline);
  notes.add({kind:'observation',severity:'important',slot:3,time:1,
    text:'This is just a note about a driving observation'});
  notes.toggleReviewed('review-1');
  qa.mark('ue-build','observed','External reference from human reviewer',12345);
  const snapshot=calculateReviewCoverage(timeline,notes,clips);
  assert.ok(snapshot.reviewedSeconds>0);
  assert.equal(snapshot.realEngineCertified,false);
  assert.equal(qa.summary().releaseApproved,false);
});
