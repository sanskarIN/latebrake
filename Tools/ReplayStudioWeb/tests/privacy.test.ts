import {test} from 'node:test';
import assert from 'node:assert/strict';
import {DEFAULT_CONSENT,validConsent,makeSummary,makeDetailedExport,
  csvEscape,notesCsv,clipsCsv,safeExportName,provenance} from '../src/privacy.js';
import {ReplayTimeline} from '../src/timeline.js';
import {buildDebrief} from '../src/insights.js';
import {ReviewNotebook} from '../src/annotations.js';
import {ClipLibrary} from '../src/clips.js';
import {fixtureArchive} from './fixtures.js';
const source=()=>new ReplayTimeline(fixtureArchive(20));
const consent={...DEFAULT_CONSENT,explicitlyConfirmed:true};
test('local export refuses every unconfirmed request',()=>{
  const t=source();
  assert.equal(validConsent(DEFAULT_CONSENT),false);
  assert.equal(makeSummary(t,buildDebrief(t),DEFAULT_CONSENT),null);
  assert.equal(makeDetailedExport(t,DEFAULT_CONSENT,[0]),null);
  assert.equal(validConsent({...consent,publishToNetwork:true as never}),false);
  assert.equal(validConsent({...consent,permitGameplayImport:true as never}),false);
});
test('default exported summary excludes actors, positions and precise source times',()=>{
  const t=source(),summary=makeSummary(t,buildDebrief(t),consent);
  assert.ok(summary);if(!summary)throw new Error('no summary');
  assert.equal(summary.provenance.official,false);
  assert.equal(summary.provenance.imported,true);
  assert.equal(summary.includesRawActors,false);
  assert.equal(summary.includesPrivateCoordinates,false);
  assert.equal(summary.officialTiming,false);
  assert.equal(summary.awards,false);
  assert.equal(summary.gameplayImportAllowed,false);
  assert.ok(!JSON.stringify(summary).includes('actorId'));
  assert.ok(summary.events.every(e=>!('seconds' in e)));
});
test('explicit telemetry options only add selected private fields',()=>{
  const t=source();
  const plain=makeDetailedExport(t,consent,[0]);
  assert.ok(plain);if(!plain)throw new Error('plain missing');
  assert.equal(plain.rows.length,20);
  assert.ok(!('actorId' in plain.rows[0]));
  assert.ok(!('worldXcm' in plain.rows[0]));
  const privateData=makeDetailedExport(t,{...consent,includeRawActorIds:true,
    includeWorldCoordinates:true,includeSourceTimes:true},[0]);
  assert.ok(privateData);if(!privateData)throw new Error('private missing');
  assert.equal(privateData.rows[0].actorId,'100');
  assert.equal(privateData.rows[0].worldXcm,5);
  assert.equal(privateData.rows[0].activeSeconds,0.05);
  assert.equal(privateData.networkTransfer,false);
});
test('selected slots are unique and within the six-car source roster',()=>{
  const t=source();
  assert.equal(makeDetailedExport(t,consent,[]),null);
  assert.equal(makeDetailedExport(t,consent,[0,0]),null);
  assert.equal(makeDetailedExport(t,consent,[6 as never]),null);
  assert.equal(makeDetailedExport(t,consent,[0,2])?.rows.length,40);
});
test('CSV text injection is rendered as data rather than a spreadsheet formula',()=>{
  for(const value of ['=SUM(A1:A3)','+12','-4','@CALL()', '\t=2', '  =2']){
    assert.ok(csvEscape(value).startsWith('"\''));
  }
  assert.equal(csvEscape('safe'), '"safe"');
  assert.equal(csvEscape('Hello "racer"'), '"Hello ""racer"""');
  assert.equal(csvEscape('one\ntwo'),'"one two"');
});
test('annotations and clips require explicit export consent',()=>{
  const t=source(),notes=new ReviewNotebook(t),clips=new ClipLibrary(t);
  notes.add({kind:'observation',severity:'info',time:0.5,slot:1,text:'=unsafe_formula'});
  clips.add({label:'Testing',start:0.3,end:0.6,focus:0});
  assert.equal(notesCsv(notes.list(),DEFAULT_CONSENT),null);
  assert.equal(clipsCsv(clips.list(),DEFAULT_CONSENT),null);
  const noteOutput=notesCsv(notes.list(),consent)??'';
  assert.ok(noteOutput.includes("'=unsafe_formula"));
  assert.ok(!noteOutput.includes('active_seconds'));
  assert.ok((clipsCsv(clips.list(),{...consent,includeSourceTimes:true})??'').includes('start_seconds'));
});
test('export file names discard path controls and unsafe characters',()=>{
  assert.equal(safeExportName('../../etc/passwd','json'),'latebrake-______etc_passwd.json');
  assert.ok(safeExportName('a'.repeat(500),'csv').length<90);
  assert.equal(provenance(source().archive).sourceOnly,true);
});
