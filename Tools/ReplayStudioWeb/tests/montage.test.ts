import {test} from 'node:test';
import assert from 'node:assert/strict';
import {fixtureArchive} from './fixtures.js';
import {ReplayTimeline} from '../src/timeline.js';
import {ClipLibrary} from '../src/clips.js';
import {ClipSequencer,planMontage,positionAt} from '../src/montage.js';
function setup(){
  const timeline=new ReplayTimeline(fixtureArchive(100)),clips=new ClipLibrary(timeline);
  const a=clips.add({label:'Turn 1',start:0.1,end:0.5,focus:0}).clip!;
  const b=clips.add({label:'Turn 2',start:1.0,end:1.5,focus:2}).clip!;
  const movements:Array<{time:number;slot:number}>=[];
  const sequencer=new ClipSequencer(timeline,clips,(time,slot)=>movements.push({time,slot}));
  return {timeline,clips,a,b,sequencer,movements};
}
test('montage plan preserves selected order and exact elapsed range',()=>{
  const {timeline,a,b}=setup(),plan=planMontage([b,a],timeline)!;
  assert.equal(plan.length,2);assert.equal(plan[0].from,1);
  assert.ok(Math.abs(plan[1].montageStart-0.5)<1e-9);
  assert.ok(Math.abs(plan[1].montageEnd-0.9)<1e-9);
  assert.equal(plan[0].focus,2);
});
test('empty, duplicate and stale clips refuse safely',()=>{
  const {sequencer,a}=setup();
  assert.equal(sequencer.start([]).reason,'empty');
  assert.equal(sequencer.start([a.id,a.id]).reason,'invalid');
  assert.equal(sequencer.start(['missing']).reason,'stale');
  assert.equal(sequencer.status.mode,'idle');
});
test('single-clip playback stops at its selected end',()=>{
  const {sequencer,a,movements}=setup();
  assert.equal(sequencer.start([a.id]).accepted,true);
  sequencer.tick(0);sequencer.tick(100);sequencer.tick(200);
  assert.ok(sequencer.current()!.sourceSeconds>0.1);
  sequencer.tick(300);sequencer.tick(400);sequencer.tick(500);
  assert.ok(sequencer.ended());
  assert.equal(sequencer.current()?.sourceSeconds,0.5);
  assert.ok(movements.every(m=>m.time>=0.1&&m.time<=0.5));
});
test('montage crosses gap by seeking next source clip, never drives unsampled gap',()=>{
  const {sequencer,a,b,movements}=setup();
  sequencer.start([a.id,b.id]);sequencer.tick(0);
  for(let i=1;i<=6;i++)sequencer.tick(i*100);
  assert.equal(sequencer.current()?.segment.id,b.id);
  assert.ok(movements.every(m=>m.time<=0.5||m.time>=1));
  assert.equal(sequencer.current()?.segment.focus,2);
});
test('continuous tick is bounded against long background stalls',()=>{
  const {sequencer,a}=setup();sequencer.start([a.id]);
  sequencer.tick(0);sequencer.tick(1000000);
  assert.ok(sequencer.status.cursor<=0.25+1e-8);
});
test('pause prevents advancement, resume resets monotonic baseline',()=>{
  const {sequencer,a}=setup();sequencer.start([a.id]);
  sequencer.tick(0);sequencer.tick(100);
  assert.equal(sequencer.pause(),true);const cursor=sequencer.status.cursor;
  sequencer.tick(50000);assert.equal(sequencer.status.cursor,cursor);
  assert.equal(sequencer.resume(),true);sequencer.tick(51000);
  assert.equal(sequencer.status.cursor,cursor);
  sequencer.tick(51100);assert.ok(sequencer.status.cursor>cursor);
});
test('editing a clip invalidates the active plan and stops playback',()=>{
  const {sequencer,clips,a}=setup();sequencer.start([a.id]);
  clips.edit(a.id,{end:0.4});sequencer.tick(100);
  assert.equal(sequencer.status.mode,'idle');
});
test('loop playback returns to beginning at the montage boundary',()=>{
  const {sequencer,a}=setup();sequencer.setLoop(true);sequencer.start([a.id]);
  sequencer.tick(0);sequencer.tick(200);sequencer.tick(400);sequencer.tick(600);
  assert.equal(sequencer.status.mode,'playing');
  assert.ok(sequencer.status.cursor<0.4);
});
test('invalid speeds, negative ticks and NaN do not advance',()=>{
  const {sequencer,a}=setup();
  for(const speed of [0,0.1,9,NaN,Infinity])assert.equal(sequencer.setRate(speed),false);
  sequencer.start([a.id]);sequencer.tick(300);sequencer.tick(200);
  assert.equal(sequencer.status.cursor,0);
  sequencer.tick(NaN);assert.equal(sequencer.status.cursor,0);
});
test('seek finds correct segment and rejects out-of-bounds times',()=>{
  const {sequencer,a,b}=setup();sequencer.start([a.id,b.id]);
  assert.equal(sequencer.seek(-1),false);assert.equal(sequencer.seek(5),false);
  assert.equal(sequencer.seek(0.6),true);
  assert.ok(Math.abs(sequencer.current()!.sourceSeconds-1.2)<1e-9);
  assert.equal(sequencer.current()?.segment.focus,2);
});
test('positionAt resolves boundary to next selected clip by default',()=>{
  const {a,b,timeline}=setup(),plan=planMontage([a,b],timeline)!;
  assert.equal(positionAt(plan,0.4)!.segment.id,b.id);
  assert.equal(positionAt(plan,0.4,false)!.segment.id,a.id);
  assert.equal(positionAt(plan,-1),null);
  assert.equal(positionAt(plan,10),null);
});
test('observer notifications expose non-authoritative montage state',()=>{
  const {sequencer,a}=setup();const seen:string[]=[];
  const unlisten=sequencer.subscribe((position,status)=>{
    assert.equal(position.sourceOnly,true);assert.equal(status.videoEncoded,false);
    seen.push(status.mode);
  });
  sequencer.start([a.id]);sequencer.tick(0);sequencer.tick(100);
  unlisten();sequencer.tick(200);assert.equal(seen.length,2);
});
test('incompatible clip and timeline archives cannot be combined',()=>{
  const {timeline}=setup(),other=new ReplayTimeline(fixtureArchive(90)),clips=new ClipLibrary(other);
  assert.throws(()=>new ClipSequencer(timeline,clips,()=>{}));
});
