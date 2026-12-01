import {test} from 'node:test';
import assert from 'node:assert/strict';
import {ClipLibrary,MAX_CLIPS} from '../src/clips.js';
import {ReplayTimeline} from '../src/timeline.js';
import {fixtureArchive} from './fixtures.js';
const setup=()=>new ClipLibrary(new ReplayTimeline(fixtureArchive(100)));
const valid={label:'Opening review',start:0.5,end:1.5,focus:0 as const};
test('local clip is only a source time interval, never an edited game result',()=>{
  const clips=setup(),receipt=clips.add(valid);
  assert.ok(receipt.accepted);assert.equal(receipt.status,'added');
  assert.equal(receipt.clip?.sourceOnly,true);
  assert.equal(receipt.clip?.modifiesRace,false);
  assert.equal(clips.size,1);
  assert.equal(clips.totalDuration(),1);
});
test('invalid clip boundaries and text are rejected before mutation',()=>{
  const clips=setup();
  for(const request of [
    {...valid,start:1.7,end:1.5},
    {...valid,start:-5},
    {...valid,end:100},
    {...valid,focus:7 as never},
    {...valid,label:''},
    {...valid,label:'a'.repeat(200)},
    {...valid,notes:'x'.repeat(800)}
  ])assert.equal(clips.add(request).accepted,false);
  assert.equal(clips.size,0);
});
test('clip modification keeps its immutable identity and revalidates interval',()=>{
  const clips=setup(),added=clips.add(valid);
  assert.ok(added.clip);if(!added.clip)throw new Error('missing clip');
  const failed=clips.edit(added.clip.id,{end:100});
  assert.equal(failed.accepted,false);
  assert.equal(clips.get(added.clip.id)?.end,1.5);
  const edited=clips.edit(added.clip.id,{label:'Verified moment',pinned:true});
  assert.ok(edited.accepted);
  assert.equal(edited.clip?.id,added.clip.id);
  assert.equal(clips.favorites().length,1);
});
test('time lookup and chronological navigation preserve recording clock',()=>{
  const clips=setup();
  clips.add({...valid,start:0.5,end:1});
  clips.add({...valid,label:'Later',start:1.5,end:2});
  assert.equal(clips.at(0.7).length,1);
  assert.equal(clips.at(1.2).length,0);
  assert.equal(clips.nextAfter(1)?.start,1.5);
  assert.equal(clips.previousBefore(1.5)?.start,0.5);
});
test('montage positions are mapped deterministically without media rendering',()=>{
  const clips=setup();
  const a=clips.add({...valid,start:0.5,end:1.0}).clip!;
  const b=clips.add({...valid,start:2,end:3.0}).clip!;
  const plan=clips.montage([a.id,b.id]);
  assert.ok(plan.valid);assert.equal(plan.duration,1.5);
  assert.equal(clips.montagePosition([a.id,b.id],0),0.5);
  assert.equal(clips.montagePosition([a.id,b.id],0.5),1);
  assert.equal(clips.montagePosition([a.id,b.id],0.7),2.2);
  assert.equal(clips.montagePosition([a.id,b.id],1.5),3);
  assert.equal(clips.montagePosition([a.id,b.id],1.6),null);
  assert.equal(clips.montage([a.id,a.id]).valid,false);
  assert.equal(clips.montage([a.id,'unknown']).valid,false);
});
test('clip capacity and removals cannot silently evict review work',()=>{
  const clips=setup();
  for(let i=0;i<MAX_CLIPS;i++)assert.ok(clips.add({...valid,label:`Segment ${i}`}).accepted);
  assert.equal(clips.add(valid).status,'full');
  const first=clips.list()[0];
  assert.equal(clips.remove(first.id).accepted,true);
  assert.equal(clips.remove(first.id).status,'not-found');
  assert.equal(clips.size,MAX_CLIPS-1);
  clips.clear();assert.equal(clips.size,0);
});
test('clip JSON is explicitly local and source-bound',()=>{
  const clips=setup();clips.add(valid);
  const data=JSON.parse(clips.exportJson());
  assert.equal(data.sourceOnly,true);assert.equal(data.clips.length,1);
  assert.equal(data.source,clips.timeline.identity);
});
