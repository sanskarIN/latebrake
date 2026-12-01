import {test} from 'node:test';
import assert from 'node:assert/strict';
import {ReplayPlayer} from '../src/playback.js';
import {ReplayTimeline} from '../src/timeline.js';
import {fixtureArchive} from './fixtures.js';
const timeline=()=>new ReplayTimeline(fixtureArchive(80));
test('player cannot play, seek or step before source is loaded',()=>{
  const p=new ReplayPlayer();
  assert.equal(p.play(),false);
  assert.equal(p.seek(0.5),false);
  assert.equal(p.step(1),false);
  assert.equal(p.observe(),null);
});
test('first tick establishes a monotonic baseline and not an artificial jump',()=>{
  const p=new ReplayPlayer();p.load(timeline());
  const start=p.state.cursorSeconds;
  assert.equal(p.play(),true);
  p.tick(100);assert.equal(p.state.cursorSeconds,start);
  p.tick(200);
  assert.ok(Math.abs(p.state.cursorSeconds-(start+0.1))<1e-8);
  assert.equal(p.state.mode,'play');
});
test('hitches are bounded and never fast-forward arbitrary seconds',()=>{
  const p=new ReplayPlayer();p.load(timeline());p.play();
  p.tick(100);p.tick(100000);
  assert.ok(p.state.cursorSeconds<0.31);
  p.tick(99000);assert.ok(p.state.cursorSeconds<0.31);
});
test('focus loss and hidden page pause source playback',()=>{
  const p=new ReplayPlayer();p.load(timeline());p.play();
  p.focusLost();assert.equal(p.state.mode,'pause');
  p.play();p.documentHidden();assert.equal(p.state.mode,'pause');
  assert.equal(p.state.sourceOnly,true);
});
test('seek, step and skip clamp to valid evidence boundaries',()=>{
  const p=new ReplayPlayer(),t=timeline();p.load(t);
  assert.ok(p.seek(1000));assert.equal(p.state.cursorSeconds,t.lastSeconds);
  p.seek(-10);assert.equal(p.state.cursorSeconds,t.firstSeconds);
  p.step(1);assert.equal(p.state.cursorSeconds,t.frames[1].activeSeconds);
  p.skip(10);assert.equal(p.state.cursorSeconds,t.lastSeconds);
  assert.equal(p.seek(Infinity),false);
});
test('playback speed is limited and does not alter recorded observations',()=>{
  const p=new ReplayPlayer();p.load(timeline());
  assert.equal(p.setRate(0),false);assert.equal(p.setRate(9),false);
  assert.equal(p.setRate(NaN),false);assert.equal(p.setRate(2),true);
  p.play();p.tick(100);p.tick(200);
  assert.ok(Math.abs(p.state.cursorSeconds-0.25)<1e-8);
  assert.equal(p.observe()?.authenticated,false);
});
test('loop mode wraps within a bounded observation window',()=>{
  const p=new ReplayPlayer(),t=timeline();p.load(t);
  p.setLoop(true);p.seek(t.lastSeconds-0.1);p.play();p.tick(100);p.tick(350);
  assert.equal(p.state.mode,'play');
  assert.ok(p.state.cursorSeconds<t.lastSeconds);
  assert.equal(p.state.ended,false);
});
test('nonlooping playback stops at end and restarts from first sample',()=>{
  const p=new ReplayPlayer(),t=timeline();p.load(t);
  p.seek(t.lastSeconds-0.1);p.play();p.tick(0);p.tick(500);
  assert.equal(p.state.ended,true);assert.equal(p.state.mode,'pause');
  p.play();assert.equal(p.state.cursorSeconds,t.firstSeconds);
});
test('listeners receive explicit source state changes and can unsubscribe',()=>{
  const p=new ReplayPlayer();let notifications=0;
  const remove=p.subscribe(()=>notifications++);
  p.load(timeline());p.seek(1);p.play();p.pause();
  assert.ok(notifications>=4);
  const snapshot=notifications;remove();p.unload();
  assert.equal(notifications,snapshot);
});
