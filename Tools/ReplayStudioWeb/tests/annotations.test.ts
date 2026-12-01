import {test} from 'node:test';
import assert from 'node:assert/strict';
import {ReviewNotebook,MAX_NOTES,formatNoteSummary,noteTimeFraction} from '../src/annotations.js';
import {ReplayTimeline} from '../src/timeline.js';
import {fixtureArchive} from './fixtures.js';
const setup=()=>new ReviewNotebook(new ReplayTimeline(fixtureArchive(100)));
const request={kind:'question' as const,severity:'watch' as const,time:1,
  slot:2 as const,text:'Verify wheel angle in a real Unreal playtest',tags:['qa','Win64']};
test('local note is bound to a specific imported recording and source frame',()=>{
  const notebook=setup(),result=notebook.add(request);
  assert.ok(result.ok);if(!result.ok)throw new Error(result.reason);
  assert.equal(result.note.official,false);
  assert.equal(result.note.localOnly,true);
  assert.equal(result.note.slot,2);
  assert.equal(result.note.time,1);
  assert.equal(result.note.frame,'20');
  assert.deepEqual(result.note.tags,['qa','win64']);
  assert.equal(notebook.size,1);
});
test('notes update atomically and preserve identity',()=>{
  const n=setup(),added=n.add(request);
  if(!added.ok)throw new Error('Cannot add');
  const failed=n.update(added.note.id,{time:10000});
  assert.equal(failed.ok,false);assert.equal(n.get(added.note.id)?.time,1);
  const updated=n.update(added.note.id,{text:'Review this input',reviewed:true});
  assert.ok(updated.ok);if(!updated.ok)throw new Error('Cannot update');
  assert.equal(updated.note.id,added.note.id);
  assert.equal(updated.note.reviewed,true);
  assert.equal(n.version,2);
});
test('review lifecycle, filters and summary are deterministic',()=>{
  const n=setup();
  n.add(request);
  n.add({...request,kind:'action',severity:'important',time:1.5,slot:null,text:'Retest'});
  assert.equal(n.byKind('question').length,1);
  assert.equal(n.bySlot(null).length,1);
  assert.equal(n.byTime(1.1,1.8).length,1);
  assert.equal(n.byTag('QA').length,2);
  assert.equal(n.summary().pending,2);
  assert.equal(n.summary().important,1);
  const item=n.list()[0];assert.ok(n.toggleReviewed(item.id));
  assert.equal(n.summary().reviewed,1);
  assert.ok(formatNoteSummary(n.summary()).includes('2 local notes'));
  assert.equal(n.remove(item.id),true);assert.equal(n.size,1);
  n.clear();assert.equal(n.size,0);
});
test('malformed text, tags, time and capacity do not mutate review',()=>{
  const n=setup();
  assert.equal(n.add({...request,text:''}).ok,false);
  assert.equal(n.add({...request,text:'x'.repeat(321)}).ok,false);
  assert.equal(n.add({...request,time:NaN}).ok,false);
  assert.equal(n.add({...request,slot:9 as never}).ok,false);
  assert.equal(n.add({...request,tags:['=HYPERLINK()']}).ok,false);
  assert.equal(n.add({...request,tags:Array(10).fill('safe')}).ok,false);
  assert.equal(n.size,0);
  for(let i=0;i<MAX_NOTES;i++)assert.ok(n.add({...request,text:`Test ${i}`}).ok);
  assert.equal(n.size,MAX_NOTES);
  assert.equal(n.add(request).ok,false);
});
test('explicit export and import are bounded and source-matched',()=>{
  const a=setup();a.add(request);a.add({...request,text:'Another observation'});
  const serialized=a.exportText();
  assert.ok(serialized.includes('local-review-notes'));
  assert.ok(serialized.includes('official'));
  const b=setup(),receipt=b.importText(serialized);
  assert.equal(receipt.accepted,2);assert.equal(b.size,2);
  assert.equal(b.list()[0].text,a.list()[0].text);
  assert.equal(b.importText('{').accepted,0);
  const forged=serialized.replace('"official": false','"official": true');
  assert.equal(b.importText(forged).accepted,0);
  const foreign=serialized.replace(a.timeline.identity,'foreign-archive');
  assert.equal(b.importText(foreign).reason,'foreign-archive');
});
test('invalid import does not partially replace existing notes',()=>{
  const a=setup();a.add(request);
  const raw=JSON.parse(a.exportText());
  raw.notes.push({...raw.notes[0],time:10000000});
  const before=a.size;
  const status=a.importText(JSON.stringify(raw),true);
  assert.equal(status.accepted,0);
  assert.equal(a.size,before);
});
test('annotation markers expose a clamped source timeline fraction',()=>{
  const n=setup(),added=n.add(request);
  if(!added.ok)throw new Error('Cannot add');
  const fraction=noteTimeFraction(n.timeline,added.note);
  assert.ok(fraction>=0&&fraction<=1);
});
