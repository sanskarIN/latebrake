import {test} from 'node:test';
import assert from 'node:assert/strict';
import {ReplayTimeline} from '../src/timeline.js';
import {auditReplay,auditStatusText,validAuditThresholds,groupAuditFindings,
  makeAuditManifest,AUDIT_DEFAULTS} from '../src/audit.js';
import {escapeHtml,buildHtmlReport,reportOptionsValid,DEFAULT_REPORT} from '../src/report.js';
import {DEFAULT_CONSENT} from '../src/privacy.js';
import {ReviewNotebook} from '../src/annotations.js';
import {ClipLibrary} from '../src/clips.js';
import {fixtureArchive,makeFrames,encodeFixture} from './fixtures.js';
import {parseArchive} from '../src/binary.js';
const source=()=>new ReplayTimeline(fixtureArchive(80));
const consent={...DEFAULT_CONSENT,explicitlyConfirmed:true};
test('source audit clearly disclaims engine provenance and gameplay mutation',()=>{
  const report=auditReplay(source());
  assert.equal(report.validFormat,true);
  assert.equal(report.noClaimsOfRealEngineAuthentication,true);
  assert.equal(report.noGameDataMutation,true);
  assert.equal(report.sourceOnly,true);
  assert.equal(report.official,false);
  assert.equal(report.inspectedCars,480);
  assert.ok(auditStatusText(report).includes('Not authenticated'));
});
test('source-frame skips produce bounded diagnostic findings',()=>{
  const frames=makeFrames(40).map((frame,i)=>({...frame,
    sourceFrame:frame.sourceFrame+BigInt(i>=10?2:0)}));
  const report=auditReplay(new ReplayTimeline(parseArchive(encodeFixture(frames))));
  assert.equal(report.frameGaps,1);
  assert.equal(report.missingSourceFrames,2);
  assert.ok(report.selectedFindings.some(f=>f.code==='source-gap'));
  assert.ok(report.selectedFindings.every(f=>f.claimOfficial===false));
  assert.ok(groupAuditFindings(report).length>0);
});
test('threshold bounds reject nonfinite, excessive or missing settings',()=>{
  assert.equal(validAuditThresholds(AUDIT_DEFAULTS),true);
  assert.equal(validAuditThresholds({...AUDIT_DEFAULTS,maxFindings:50000}),false);
  assert.equal(validAuditThresholds({...AUDIT_DEFAULTS,highJerkMps3:NaN}),false);
  assert.throws(()=>auditReplay(source(),{...AUDIT_DEFAULTS,minReviewFrames:0}),RangeError);
});
test('audit manifest is data-only and strips raw actor identities',()=>{
  const manifest=makeAuditManifest(auditReplay(source()));
  assert.equal(manifest.sourceOnly,true);
  assert.equal(manifest.networkTransfer,false);
  assert.equal(manifest.changesGameplay,false);
  assert.ok(!JSON.stringify(manifest).includes('actorId'));
});
test('HTML escaping neutralizes untrusted review markup',()=>{
  assert.equal(escapeHtml('<script>alert("x")</script>'),
    '&lt;script&gt;alert(&quot;x&quot;)&lt;/script&gt;');
  assert.equal(escapeHtml('a&b'), 'a&amp;b');
  assert.equal(escapeHtml("'"),'&#39;');
});
test('offline report refuses unconfirmed exports and malformed options',()=>{
  const t=source();
  assert.equal(buildHtmlReport(t,DEFAULT_CONSENT).valid,false);
  assert.equal(reportOptionsValid(DEFAULT_REPORT),true);
  assert.equal(reportOptionsValid({...DEFAULT_REPORT,selectedSlots:[0,0]}),false);
  assert.equal(reportOptionsValid({...DEFAULT_REPORT,eventCap:10000}),false);
  assert.equal(buildHtmlReport(t,consent,{...DEFAULT_REPORT,selectedSlots:[]}).valid,false);
});
test('full offline HTML report includes charts, notes, clips and no executable script',()=>{
  const t=source(),notes=new ReviewNotebook(t),clips=new ClipLibrary(t);
  notes.add({kind:'review',severity:'important',time:0.5,slot:0,
    text:'<script>alert("danger")</script> & verify'});
  clips.add({label:'Opening',start:0.5,end:1.2,focus:1});
  const artifact=buildHtmlReport(t,consent,DEFAULT_REPORT,notes.list(),clips.list());
  assert.ok(artifact.valid);
  assert.ok(artifact.html.startsWith('<!doctype html>'));
  assert.ok(artifact.html.includes('<svg'));
  assert.ok(artifact.html.includes('LateBrake Replay Studio'));
  assert.ok(artifact.html.includes('&lt;script&gt;alert'));
  assert.ok(!artifact.html.includes('<script>'));
  assert.ok(artifact.html.includes('script-src &#39;none&#39;'));
  assert.ok(!artifact.html.includes('src="http'));
  assert.ok(!artifact.html.includes('href="http'));
  assert.equal(artifact.networkTransfer,false);
  assert.equal(artifact.containsRawActorIds,false);
  assert.equal(artifact.official,false);
});
test('customized report choices control disclosed content and selection',()=>{
  const t=source(),artifact=buildHtmlReport(t,consent,{
    ...DEFAULT_REPORT,includeCharts:false,includeEvents:false,
    includeNotes:false,includeClips:false,selectedSlots:[2]});
  assert.ok(artifact.valid);
  assert.ok(!artifact.html.includes('<svg'));
  assert.ok(!artifact.html.includes('<section id="events">'));
  assert.ok(artifact.html.includes('Car 3'));
});
