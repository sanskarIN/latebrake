import {test} from 'node:test';
import assert from 'node:assert/strict';
import {fixtureArchive} from './fixtures.js';
import {ReplayTimeline} from '../src/timeline.js';
import {ReviewNotebook} from '../src/annotations.js';
import {ClipLibrary} from '../src/clips.js';
import {HumanChecklist} from '../src/qa-checklist.js';
import {DEFAULT_CONSENT} from '../src/privacy.js';
import {createReviewProject,importReviewProject,projectSummary,MAX_PROJECT_BYTES}
  from '../src/review-project.js';
function setup(){
  const timeline=new ReplayTimeline(fixtureArchive(70)),notes=new ReviewNotebook(timeline),
    clips=new ClipLibrary(timeline),checks=new HumanChecklist(timeline);
  const consent={...DEFAULT_CONSENT,explicitlyConfirmed:true};
  return {timeline,notes,clips,checks,consent};
}
test('project export requires explicit local consent',()=>{
  const x=setup();
  assert.equal(createReviewProject(x.timeline,x.notes,x.clips,x.checks,DEFAULT_CONSENT).reason,'consent');
});
test('round-trip notes, clips and human QA without source frames',()=>{
  const x=setup();
  x.notes.add({kind:'question',severity:'watch',slot:2,time:0.5,
    text:'Check human input evidence',tags:['manual']});
  x.notes.toggleReviewed('review-1');
  x.clips.add({label:'Technical corner',start:0.2,end:0.7,focus:1,pinned:true});
  x.checks.mark('review-inputs','observed','Compared brake samples against captured source',12345,3n,1);
  const exported=createReviewProject(x.timeline,x.notes,x.clips,x.checks,x.consent);
  assert.equal(exported.accepted,true);assert.equal(exported.containsSourceFrames,false);
  assert.equal(exported.cloudTransfer,false);
  assert.ok(!exported.serialized.includes('"velocity"'));
  const restored=importReviewProject(x.timeline,exported.serialized);
  assert.equal(restored.valid,true);assert.equal(restored.acceptedNotes,1);
  assert.equal(restored.acceptedClips,1);assert.equal(restored.acceptedChecks,1);
  assert.equal(restored.notes?.list()[0].reviewed,true);
  assert.equal(restored.clips?.list()[0].pinned,true);
  assert.equal(restored.checklist?.read('review-inputs')?.sourceFrame,3n);
  assert.equal(restored.gameplayChanged,false);
  assert.match(projectSummary(restored),/Restored 1 notes/);
});
test('foreign replay cannot import human review bundle',()=>{
  const x=setup(),raw=createReviewProject(x.timeline,x.notes,x.clips,x.checks,x.consent);
  const foreign=new ReplayTimeline(fixtureArchive(90));
  assert.equal(importReviewProject(foreign,raw.serialized).reason,'foreign-archive');
});
test('altering the envelope payload fails corruption check',()=>{
  const x=setup(),raw=createReviewProject(x.timeline,x.notes,x.clips,x.checks,x.consent).serialized;
  assert.equal(importReviewProject(x.timeline,raw.replace('sourceOnly','sourceClaim')).reason,'corrupt');
});
test('malformed JSON and malicious oversized strings are rejected',()=>{
  const x=setup();
  assert.equal(importReviewProject(x.timeline,'{').reason,'invalid-json');
  assert.equal(importReviewProject(x.timeline,'x'.repeat(MAX_PROJECT_BYTES+1)).reason,'too-large');
  assert.equal(importReviewProject(x.timeline,'null').reason,'invalid-envelope');
});
test('CRC-32 is explicitly not represented as authenticity or release signature',()=>{
  const x=setup();const envelope=JSON.parse(createReviewProject(x.timeline,x.notes,
    x.clips,x.checks,x.consent).serialized);
  assert.match(envelope.algorithm,/accidental-corruption only/);
  assert.equal(JSON.parse(envelope.content).official,false);
  assert.equal(JSON.parse(envelope.content).cloudTransfer,false);
});
test('invalid request does not mutate preexisting reviewer state',()=>{
  const x=setup();x.notes.add({kind:'review',severity:'info',time:0.5,slot:0,text:'Existing note'});
  const packageResult=createReviewProject(x.timeline,x.notes,x.clips,x.checks,x.consent);
  assert.equal(importReviewProject(x.timeline,packageResult.serialized).valid,true);
  const changed=packageResult.serialized.replace('"version": 1','"version": 2');
  assert.equal(importReviewProject(x.timeline,changed).valid,false);
  assert.equal(x.notes.size,1);
});
test('round-trip accepts empty review without requiring empty recording',()=>{
  const x=setup(),raw=createReviewProject(x.timeline,x.notes,x.clips,x.checks,x.consent);
  const result=importReviewProject(x.timeline,raw.serialized);
  assert.equal(result.valid,true);assert.equal(result.acceptedNotes,0);
  assert.equal(result.acceptedChecks,0);
});
test('a human release-review claim remains untrusted after reload',()=>{
  const x=setup();x.checks.mark('release-artifacts','observed',
    'Externally noted artifacts but not checked here',123456);
  const raw=createReviewProject(x.timeline,x.notes,x.clips,x.checks,x.consent);
  const result=importReviewProject(x.timeline,raw.serialized);
  assert.equal(result.checklist?.read('release-artifacts')?.realEngineCertified,false);
  assert.equal(result.checklist?.summary().releaseApproved,false);
});
test('source data is never included even when export consent allows actors',()=>{
  const x=setup();const raw=createReviewProject(x.timeline,x.notes,x.clips,x.checks,
    {...x.consent,includeRawActorIds:true,includeWorldCoordinates:true,includeSourceTimes:true});
  assert.ok(raw.accepted);
  const data=JSON.parse(JSON.parse(raw.serialized).content);
  assert.equal(data.sourceFrames,70);
  assert.ok(!('cars' in data));assert.ok(!('actors' in data));
  assert.ok(!('rawFrames' in data));
});
