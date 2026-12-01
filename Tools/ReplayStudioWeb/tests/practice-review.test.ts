import {test} from 'node:test';
import assert from 'node:assert/strict';
import {makeFrames,fixtureArchive,encodeFixture} from './fixtures.js';
import {parseArchive} from '../src/binary.js';
import {ReplayTimeline} from '../src/timeline.js';
import {makePracticePlan,PracticeNotebook,PRACTICE_DEFAULTS,validPracticeSettings}
  from '../src/practice-review.js';
function timeline(count=100){return new ReplayTimeline(fixtureArchive(count));}
test('plans are advisory and cannot change game or rewards',()=>{
  const plan=makePracticePlan(timeline(),0);
  assert.equal(plan.gameplayScoreAffected,false);
  assert.equal(plan.sourceOnly,true);
  assert.ok(plan.suggestions.length>=1);
  for(const suggestion of plan.suggestions) {
    assert.equal(suggestion.sourceOnly,true);
    assert.equal(suggestion.officialGoal,false);
    assert.equal(suggestion.affectsGame,false);
  }
});
test('a short recording produces source-coverage review warning',()=>{
  const plan=makePracticePlan(timeline(10),1);
  assert.ok(plan.suggestions.some(s=>s.category==='review'));
  assert.ok(plan.suggestions.some(s=>s.priority==='first'));
});
test('high brake evidence is reported without claiming stopping power',()=>{
  const frames=makeFrames(80);
  for(let i=0;i<80;i++)if(i>=10&&i<=60){
    const cars=[...frames[i].cars];cars[1]={...cars[1],brake:0.9};
    frames[i]={...frames[i],cars:cars as never};
  }
  const source=new ReplayTimeline(parseArchive(encodeFixture(frames)));
  const plan=makePracticePlan(source,1);
  const brake=plan.suggestions.find(x=>x.category==='braking');
  assert.ok(brake);assert.ok(brake!.evidenceFrames>=50);
  assert.ok(brake!.sourceStart>=source.firstSeconds);
  assert.ok(brake!.sourceEnd<=source.lastSeconds);
});
test('lower road confidence creates a source caution, not penalty',()=>{
  const frames=makeFrames(60);
  for(let i=20;i<28;i++){
    const cars=[...frames[i].cars];cars[0]={...cars[0],roadConfidence:0.83};
    frames[i]={...frames[i],cars:cars as never};
  }
  const plan=makePracticePlan(new ReplayTimeline(parseArchive(encodeFixture(frames))),0);
  assert.ok(plan.suggestions.some(s=>s.category==='contact'));
  assert.equal(plan.gameplayScoreAffected,false);
});
test('time gaps prioritize coverage, not fabricated event timing',()=>{
  const frames=makeFrames(70);frames.splice(30,1);
  frames[30]={...frames[30],deltaSeconds:0.1};
  const plan=makePracticePlan(new ReplayTimeline(parseArchive(encodeFixture(frames))),0);
  assert.ok(plan.suggestions.some(s=>s.category==='timing'));
});
test('single suggestion per category avoids repeated prompts',()=>{
  const plan=makePracticePlan(timeline(),0);
  assert.equal(new Set(plan.suggestions.map(x=>x.category)).size,plan.suggestions.length);
});
test('max suggestions and invalid settings are enforced',()=>{
  assert.equal(validPracticeSettings(PRACTICE_DEFAULTS),true);
  const source=timeline();
  const plan=makePracticePlan(source,0,{...PRACTICE_DEFAULTS,maximumSuggestions:2});
  assert.ok(plan.suggestions.length<=2);
  for(const change of [{brakeHigh:1.2},{lowRoad:0.5},{minimumSamples:481},
    {maximumSuggestions:0},{nearbyMeters:-1}])
    assert.throws(()=>makePracticePlan(source,0,{...PRACTICE_DEFAULTS,...change}),RangeError);
});
test('practice notebook records explicit review without changing source',()=>{
  const source=timeline(),plan=makePracticePlan(source,0),notes=new PracticeNotebook(plan);
  const id=plan.suggestions[0].id;
  assert.equal(notes.mark(id,true,'Reviewed independently in the browser',12345),true);
  assert.equal(notes.list()[0].changedOfficialResult,false);
  assert.ok(!notes.unreviewed().some(s=>s.id===id));
  assert.match(notes.summary(),/Not an achievement/);
  assert.equal(source.size,100);
});
test('practice notebook rejects empty observations and invalid ID',()=>{
  const plan=makePracticePlan(timeline(),0),notes=new PracticeNotebook(plan);
  assert.equal(notes.mark('foreign',true,'Independent note',1234),false);
  assert.equal(notes.mark(plan.suggestions[0].id,true,'short',1234),false);
  assert.equal(notes.mark(plan.suggestions[0].id,true,'Length is enough',NaN),false);
  assert.equal(notes.list().length,0);
});
test('mark reset clears only local human state',()=>{
  const plan=makePracticePlan(timeline(),0),notebook=new PracticeNotebook(plan);
  notebook.mark(plan.suggestions[0].id,true,'Human reviewed source signals',1234);
  notebook.clear();assert.equal(notebook.list().length,0);
  assert.equal(notebook.unreviewed().length,plan.suggestions.length);
});
