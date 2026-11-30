import {test} from 'node:test';
import assert from 'node:assert/strict';
import {fixtureArchive,encodeFixture,makeFrames} from './fixtures.js';
import {parseArchive} from '../src/binary.js';
import {ReplayTimeline} from '../src/timeline.js';
import {CHECK_DEFINITIONS,HumanChecklist,validCheckDefinitions,autoCheckStatus}
  from '../src/qa-checklist.js';

function make(){return new ReplayTimeline(fixtureArchive(80));}
test('checklist has unique explicit source and manual QA definitions',()=>{
  assert.equal(validCheckDefinitions(),true);
  assert.equal(CHECK_DEFINITIONS.length,28);
  assert.equal(CHECK_DEFINITIONS.filter(x=>x.sourceCanValidate).length,5);
  assert.ok(CHECK_DEFINITIONS.every(x=>x.canCertifyRelease===false));
});
test('source checks are automatic and cannot be overridden',()=>{
  const checklist=new HumanChecklist(make());
  assert.equal(checklist.size,28);
  for(const row of checklist.list('source')) {
    assert.equal(row.automatic,true);
    assert.equal(row.realEngineCertified,false);
    const before=checklist.revision;
    assert.equal(checklist.mark(row.definition.id,'observed','I tested this',Date.now()).reason,'immutable');
    assert.equal(checklist.revision,before);
  }
});
test('human claim requires a meaningful reason and cannot claim certification',()=>{
  const checklist=new HumanChecklist(make());
  assert.equal(checklist.mark('ue-build','observed','',Date.now()).reason,'invalid');
  const result=checklist.mark('ue-build','observed',
    'Build log checked separately on a real workstation',Date.now());
  assert.equal(result.accepted,true);
  assert.equal(result.entry?.realEngineCertified,false);
  assert.equal(result.entry?.definition.requiresHandsOn,true);
  const summary=checklist.summary();
  assert.equal(summary.humanObserved,1);
  assert.equal(summary.releaseApproved,false);
  assert.equal(summary.requiresRealUnrealQA,true);
});
test('checklist rejects frame references outside the recording',()=>{
  const checklist=new HumanChecklist(make());
  const note='Reviewed nearest source pair separately';
  assert.equal(checklist.mark('review-traffic','observed',note,1234,1000n).reason,'invalid');
  assert.equal(checklist.mark('review-traffic','observed',note,1234,6n,0).accepted,true);
  assert.equal(checklist.read('review-traffic')?.sourceFrame,6n);
  assert.equal(checklist.mark('review-traffic','observed',note,1234,6n,6 as never).reason,'invalid');
});
test('manual statuses do not survive explicit reset',()=>{
  const checklist=new HumanChecklist(make());
  checklist.mark('review-inputs','needs-attention','Brake region uncertain',123456);
  checklist.mark('review-gates','observed','Separately reviewed all gate receipts',123456);
  const before=checklist.revision;checklist.clearHuman();
  assert.equal(checklist.revision,before+1);
  assert.equal(checklist.read('review-inputs')?.status,'pending');
  assert.equal(checklist.read('review-gates')?.status,'pending');
  assert.equal(checklist.read('archive-format')?.status,'observed');
});
test('a pending mark clears prior note, time and focus',()=>{
  const checklist=new HumanChecklist(make());
  checklist.mark('review-traffic','observed','Observed traffic input',1234,10n,2);
  checklist.mark('review-traffic','pending','',1235);
  const row=checklist.read('review-traffic');
  assert.equal(row?.reviewerNote,'');assert.equal(row?.reviewedAt,null);
  assert.equal(row?.focus,null);assert.equal(row?.sourceFrame,null);
});
test('source discontinuity needs attention without changing identity',()=>{
  const frames=makeFrames(80);frames.splice(15,1);
  frames[15]={...frames[15],deltaSeconds:0.1};
  const timeline=new ReplayTimeline(parseArchive(encodeFixture(frames)));
  const checklist=new HumanChecklist(timeline);
  assert.equal(checklist.read('source-continuity')?.status,'needs-attention');
  assert.equal(checklist.summary().identity,timeline.identity);
  assert.equal(autoCheckStatus('source-continuity',checklist.audit,timeline),'needs-attention');
});
test('no installed and release item automatically becomes observed',()=>{
  const checklist=new HumanChecklist(make());
  for(const row of checklist.list())if(['installed','release','engine'].includes(row.definition.kind)) {
    assert.equal(row.status,'pending');assert.equal(row.automatic,false);
  }
});
test('local checklist export requires consent',()=>{
  const checklist=new HumanChecklist(make());
  assert.equal(checklist.exportLocal(false),null);
  checklist.mark('review-annotations','observed','This is a local reviewer note',1245);
  const exported=checklist.exportLocal(true);
  assert.ok(exported);
  const parsed=JSON.parse(exported!);
  assert.equal(parsed.sourceOnly,true);
  assert.equal(parsed.releaseApproved,false);
  assert.equal(parsed.checks.length,28);
  assert.equal(parsed.checks.find((e:{id:string})=>e.id==='review-annotations').reviewerNote,
    'This is a local reviewer note');
  assert.ok(parsed.checks.every((e:{realEngineCertified:boolean})=>e.realEngineCertified===false));
});
test('invalid timestamps and oversized review notes are rejected without mutation',()=>{
  const checklist=new HumanChecklist(make()),initial=checklist.revision;
  for(const time of [NaN,-1,Infinity,1e20]) {
    assert.equal(checklist.mark('review-annotations','observed','Sufficient review note',time).reason,'invalid');
  }
  assert.equal(checklist.mark('review-inputs','observed','x'.repeat(361),12).reason,'invalid');
  assert.equal(checklist.mark('review-inputs','not-applicable','',12).reason,'invalid');
  assert.equal(checklist.revision,initial);
});
test('evidence-only reviewer notes use source identity and no cloud endpoint',()=>{
  const checklist=new HumanChecklist(make());
  const value=checklist.mark('review-traffic','observed','Paired sample inspected',12345,2n,0);
  assert.equal(value.entry?.archiveIdentity,checklist.timeline.identity);
  assert.equal(value.entry?.evidenceOnly,true);
  assert.equal(checklist.summary().altersRelease,false);
});
