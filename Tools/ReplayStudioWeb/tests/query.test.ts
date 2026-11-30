import {test} from 'node:test';
import assert from 'node:assert/strict';
import {runEvidenceQuery,validateQuery,queryOperator,queryEpisodes,
  previousPage,pageQuery,queryPageLabel,queryFields,DEFAULT_QUERY,
  type EvidenceQuery} from '../src/query.js';
import {ReplayTimeline} from '../src/timeline.js';
import {parseArchive} from '../src/binary.js';
import {makeFrames,encodeFixture,fixtureArchive} from './fixtures.js';
const source=()=>new ReplayTimeline(fixtureArchive(60));
test('default query scans only selected source-car slots',()=>{
  const t=source(),result=runEvidenceQuery(t,{...DEFAULT_QUERY,
    clauses:[{field:'speed-kmh',operator:'gte',value:3}]});
  assert.equal(result.valid,true);assert.equal(result.matched,60);
  assert.equal(result.shown,60);assert.equal(result.totalPossible,60);
  assert.equal(result.hasMore,false);
  assert.ok(result.rows.every(row=>row.slot===0&&row.sourceOnly));
});
test('exact finite comparison operators follow declared semantics',()=>{
  assert.equal(queryOperator(3,{field:'speed-kmh',operator:'gt',value:3}),false);
  assert.equal(queryOperator(3,{field:'speed-kmh',operator:'gte',value:3}),true);
  assert.equal(queryOperator(3,{field:'speed-kmh',operator:'lt',value:4}),true);
  assert.equal(queryOperator(3,{field:'speed-kmh',operator:'lte',value:3}),true);
  assert.equal(queryOperator(3,{field:'speed-kmh',operator:'eq',value:3+1e-10}),true);
  assert.equal(queryOperator(3,{field:'speed-kmh',operator:'between',value:2,maximum:4}),true);
  assert.equal(queryOperator(NaN,{field:'speed-kmh',operator:'gte',value:0}),false);
});
test('query clauses combine as AND or OR, retaining deterministic source ordering',()=>{
  const t=source(),base:EvidenceQuery={slots:[0,1],match:'all',offset:0,limit:60,
    clauses:[{field:'speed-kmh',operator:'gte',value:3},
      {field:'brake',operator:'gt',value:0}]};
  assert.equal(runEvidenceQuery(t,base).matched,0);
  const or=runEvidenceQuery(t,{...base,match:'any'});
  assert.equal(or.matched,120);
  assert.equal(or.shown,60);assert.equal(or.nextOffset,60);
  assert.equal(or.rows[0].sourceFrame,1n);
  assert.equal(or.rows[0].slot,0);
  assert.equal(or.rows[1].slot,1);
  assert.ok(or.rows.every(row=>row.officialClassification===false));
});
test('pagination never duplicates or skips source results',()=>{
  const t=source(),query:EvidenceQuery={...DEFAULT_QUERY,slots:[0,1,2,3,4,5],
    clauses:[{field:'brake',operator:'gte',value:0}],limit:37};
  const observed:string[]=[];
  let current=query;
  for(let i=0;i<20;i++) {
    const page=runEvidenceQuery(t,current);
    assert.ok(page.valid);
    observed.push(...page.rows.map(row=>`${row.sourceFrame}-${row.slot}`));
    const next=pageQuery(current,page);
    if(!next)break;
    assert.equal(next.offset,current.offset+page.shown);
    current=next;
  }
  assert.equal(observed.length,360);
  assert.equal(new Set(observed).size,360);
  assert.equal(previousPage({...query,offset:37}).offset,0);
  assert.equal(previousPage(query).offset,0);
});
test('pair distance is source-only and rejects self pairings',()=>{
  const t=source();
  const query:EvidenceQuery={slots:[0],pairWith:1,
    clauses:[{field:'pair-distance-m',operator:'lte',value:5}],
    match:'all',offset:0,limit:60};
  assert.equal(runEvidenceQuery(t,query).matched,60);
  assert.equal(validateQuery({...query,pairWith:0}),
    'Pair distance requires two different car slots');
  assert.equal(runEvidenceQuery(t,{...query,pairWith:5}).matched,0);
  assert.equal(queryFields(t.frames[0],null,0,0,t.firstSeconds)['pair-distance-m'],NaN);
});
test('invalid query capabilities are strictly bounded',()=>{
  const t=source();
  assert.ok(validateQuery({...DEFAULT_QUERY,limit:100000}));
  assert.ok(validateQuery({...DEFAULT_QUERY,slots:[]}));
  assert.ok(validateQuery({...DEFAULT_QUERY,slots:[0,0]}));
  assert.ok(validateQuery({...DEFAULT_QUERY,clauses:[]}));
  assert.ok(validateQuery({...DEFAULT_QUERY,offset:-1}));
  assert.ok(validateQuery({...DEFAULT_QUERY,match:'xor' as never}));
  assert.equal(runEvidenceQuery(t,{...DEFAULT_QUERY,limit:500}).valid,false);
});
test('time window yields only source samples within explicit bounds',()=>{
  const t=source(),query:EvidenceQuery={...DEFAULT_QUERY,slots:[0,2],
    clauses:[{field:'brake',operator:'gte',value:0}],
    time:{start:0.5,end:1},limit:120};
  const page=runEvidenceQuery(t,query);
  assert.equal(page.matched,22);
  assert.ok(page.rows.every(row=>row.activeSeconds>=0.5&&row.activeSeconds<=1));
  assert.ok(queryPageLabel(page).includes('of 22'));
});
test('episodes never bridge absent source frames or unqualified intervals',()=>{
  const frames=makeFrames(30);
  const changed=frames.map((f,i)=>({...f,sourceFrame:f.sourceFrame+BigInt(i>=15?3:0)}));
  const t=new ReplayTimeline(parseArchive(encodeFixture(changed)));
  const query:EvidenceQuery={slots:[0],
    clauses:[{field:'speed-kmh',operator:'gte',value:3}],
    match:'all',offset:0,limit:100};
  const episodes=queryEpisodes(t,query,'speed-kmh');
  assert.equal(episodes.length,2);
  assert.equal(episodes[0].samples,15);
  assert.equal(episodes[1].samples,15);
  assert.equal(episodes[0].sourceOnly,true);
  assert.equal(episodes[0].fromFrame,1n);
  assert.equal(episodes[1].fromFrame,19n);
});
test('sample control queries identify only threshold-qualified frames',()=>{
  const frames=makeFrames(30).map((f,i)=>({...f,cars:f.cars.map((car,s)=>s===2?
    {...car,brake:i>=5&&i<14?0.8:0}:car) as unknown as typeof f.cars}));
  const t=new ReplayTimeline(parseArchive(encodeFixture(frames)));
  const query:EvidenceQuery={slots:[2],
    clauses:[{field:'brake',operator:'gte',value:0.7}],match:'all',offset:0,limit:100};
  const page=runEvidenceQuery(t,query);
  assert.equal(page.matched,9);assert.equal(page.rows[0].sourceFrame,6n);
  const episodes=queryEpisodes(t,query,'brake');
  assert.equal(episodes.length,1);assert.equal(episodes[0].samples,9);
});
