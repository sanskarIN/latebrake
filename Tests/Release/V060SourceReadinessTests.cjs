'use strict';
const test=require('node:test');
const assert=require('node:assert/strict');
const fs=require('node:fs');
const path=require('node:path');
const gate=require('../../scripts/V060SourceReadiness.cjs');

const SHA='a'.repeat(40);
const notes=fs.readFileSync(path.join(
  __dirname,'../../'+gate.NOTES_PATH),'utf8');
function metrics(lines=gate.GOAL){
  return {
    schema_version:2,
    goal_metric:'game_source.nonblank_noncomment_lines',
    milestone:'v0.6.0 pre-release',
    goal_game_source_lines:gate.GOAL,
    remaining_game_source_lines:Math.max(0,gate.GOAL-lines),
    goal_reached:lines>=gate.GOAL,
    excluded_exact_duplicate_game_source_files:3,
    categories:{game_source:{nonblank_noncomment_lines:lines}},
  };
}
function checks(sha=SHA){
  return gate.REQUIRED_CHECKS.map((name,index)=>({
    id:index+1,name,head_sha:sha,status:'completed',
    conclusion:'success',app:{slug:'github-actions'},
  }));
}
function fixture(){
  const seen={branches:0,checks:0,tagReads:0,releaseReads:0,writes:0};
  const missing=()=>{const error=new Error('not found');error.status=404;throw error;};
  const github={rest:{
    repos:{
      getBranch:async()=>{seen.branches++;return {data:{protected:true,commit:{sha:SHA}}};},
      getReleaseByTag:async()=>{seen.releaseReads++;return missing();},
    },
    checks:{
      listForRef:async()=>{seen.checks++;return {data:{total_count:checks().length,check_runs:checks()}};},
    },
    git:{
      getRef:async()=>{seen.tagReads++;return missing();},
    },
  }};
  const context={
    repo:{owner:'sanskarIN',repo:'latebrake'},actor:'sanskarIN',
    eventName:'workflow_dispatch',ref:'refs/heads/main',
  };
  return {github,context,seen};
}

test('candidate notes retain source-only and unpublished boundaries',()=>{
  assert.equal(gate.validateNotes(notes),true);
});
test('canonical 200k production metric passes, 199999 fails',()=>{
  assert.equal(gate.validateMetrics(metrics()),gate.GOAL);
  assert.throws(()=>gate.validateMetrics(metrics(gate.GOAL-1)),/200,000/);
});
test('all required exact-SHA checks are mandatory',()=>{
  assert.equal(gate.validateChecks(checks(),SHA),true);
  assert.throws(()=>gate.validateChecks(checks().slice(1),SHA),
    /Missing successful exact-SHA required check/);
  const wrong=checks();wrong[0].head_sha='b'.repeat(40);
  assert.throws(()=>gate.validateChecks(wrong,SHA),
    /Missing successful exact-SHA required check/);
});
test('read-only owner audit accepts exact protected-main candidate',async()=>{
  const {github,context,seen}=fixture();
  const result=await gate.inspectReadiness({
    github,context,candidateSha:SHA,notes,metrics:metrics(),
  });
  assert.equal(result.ready,true);
  assert.equal(result.productionLines,gate.GOAL);
  assert.equal(result.sourceOnly,true);
  assert.equal(result.nativeUnrealQualified,false);
  assert.equal(result.publicationAuthorized,false);
  assert.deepEqual(seen,{branches:2,checks:1,tagReads:1,releaseReads:1,writes:0});
});
for(const [name,change,error] of [
  ['wrong actor',(f)=>{f.context.actor='other';},/owner-dispatched/],
  ['wrong event',(f)=>{f.context.eventName='pull_request';},/owner-dispatched/],
  ['wrong ref',(f)=>{f.context.ref='refs/heads/feature';},/owner-dispatched/],
  ['short SHA',()=>{},/lowercase 40-character SHA/],
]){
  test('deny '+name,async()=>{
    const f=fixture();
    change(f);
    const candidate=name==='short SHA'?'abcd':SHA;
    await assert.rejects(()=>gate.inspectReadiness({
      github:f.github,context:f.context,candidateSha:candidate,
      notes,metrics:metrics(),
    }),error);
  });
}
test('deny stale protected-main SHA',async()=>{
  const f=fixture();
  f.github.rest.repos.getBranch=async()=>({
    data:{protected:true,commit:{sha:'b'.repeat(40)}}
  });
  await assert.rejects(()=>gate.inspectReadiness({
    github:f.github,context:f.context,candidateSha:SHA,notes,metrics:metrics(),
  }),/current protected-main head/);
});
test('deny existing tag or release instead of overwriting history',async()=>{
  let f=fixture();
  f.github.rest.git.getRef=async()=>({data:{object:{sha:SHA}}});
  await assert.rejects(()=>gate.inspectReadiness({
    github:f.github,context:f.context,candidateSha:SHA,notes,metrics:metrics(),
  }),/tag already exists/);
  f=fixture();
  f.github.rest.repos.getReleaseByTag=async()=>({data:{tag_name:gate.TAG}});
  await assert.rejects(()=>gate.inspectReadiness({
    github:f.github,context:f.context,candidateSha:SHA,notes,metrics:metrics(),
  }),/release already exists/);
});
for(const [name,mutate] of [
  ['wrong schema',m=>m.schema_version=1],
  ['wrong metric',m=>m.goal_metric='test_code.nonblank_lines'],
  ['wrong milestone',m=>m.milestone='v0.5.100'],
  ['changed target',m=>m.goal_game_source_lines=199000],
  ['false goal flag',m=>m.goal_reached=false],
  ['remaining lines',m=>m.remaining_game_source_lines=1],
  ['missing duplicate accounting',m=>delete m.excluded_exact_duplicate_game_source_files],
]){
  test('metric mutation fails closed: '+name,()=>{
    const m=metrics();mutate(m);
    assert.throws(()=>gate.validateMetrics(m));
  });
}


test('deny conflicting current check regardless of result order',()=>{
  for(const conclusion of ['failure','cancelled','neutral','skipped',null]){
    const original=checks();
    const conflict={...original[0],id:101,
      status:conclusion===null?'in_progress':'completed',conclusion};
    for(const runs of [[...original,conflict],[conflict,...original]]){
      assert.throws(()=>gate.validateChecks(runs,SHA),/Missing successful/);
    }
  }
});

test('unrelated check identity cannot mask or invalidate a required check',()=>{
  const original=checks();
  assert.equal(gate.validateChecks([...original,
    {...original[0],head_sha:'b'.repeat(40),conclusion:'failure'},
    {...original[0],app:{slug:'other'},conclusion:'failure'},
  ],SHA),true);
});

test('deny coerced and newline-terminated candidate values before API access',async()=>{
  for(const candidateSha of [[SHA],SHA+'\n',SHA.toUpperCase(),null]){
    const f=fixture();
    await assert.rejects(()=>gate.inspectReadiness({
      ...f,candidateSha,notes,metrics:metrics(),
    }),/lowercase 40-character SHA/);
    assert.equal(f.seen.branches,0);
  }
});

test('check pagination finds required checks on later pages',async()=>{
  const f=fixture();
  const noise=Array.from({length:100},(_,i)=>({id:100+i,name:'unrelated'}));
  const required=checks();
  const pages=[];
  f.github.rest.checks.listForRef=async args=>{
    pages.push(args.page);
    assert.equal(args.filter,'latest');
    assert.equal(args.ref,SHA);
    return {data:{total_count:106,check_runs:args.page===1?noise:required}};
  };
  assert.equal((await gate.inspectReadiness({...f,candidateSha:SHA,
    notes,metrics:metrics()})).ready,true);
  assert.deepEqual(pages,[1,2]);
});

for(const [name,listing,error] of [
  ['missing count',()=>({check_runs:checks()}),/Invalid or oversized/],
  ['oversized',()=>({total_count:2001,check_runs:[]}),/Invalid or oversized/],
  ['incomplete',()=>({total_count:7,check_runs:checks()}),/Incomplete/],
  ['duplicate ID',()=>({total_count:7,check_runs:[...checks(),checks()[0]]}),/repeated/],
  ['too many results',()=>({total_count:5,check_runs:checks()}),/exceeds/],
  ['changing count',page=>({total_count:page===1?106:107,
    check_runs:page===1?Array.from({length:100},(_,i)=>({id:100+i})):checks()}),/changed/],
]){
  test('reject '+name+' check listing before tag lookup',async()=>{
    const f=fixture();
    f.github.rest.checks.listForRef=async({page})=>({data:listing(page)});
    await assert.rejects(()=>gate.inspectReadiness({...f,candidateSha:SHA,
      notes,metrics:metrics()}),error);
    assert.equal(f.seen.tagReads,0);
  });
}

test('deny a main movement while inspecting checks and release identity',async()=>{
  const f=fixture();
  let reads=0;
  f.github.rest.repos.getBranch=async()=>({data:{protected:true,
    commit:{sha:++reads===1?SHA:'b'.repeat(40)}}});
  await assert.rejects(()=>gate.inspectReadiness({...f,candidateSha:SHA,
    notes,metrics:metrics()}),/current protected-main head/);
  assert.equal(reads,2);
});

test('dispatch input is validated before checkout and never interpolated in shell',()=>{
  const workflow=fs.readFileSync(path.join(__dirname,
    '../../.github/workflows/audit-v060-source-readiness.yml'),'utf8');
  const validation=workflow.indexOf('Validate candidate input before checkout');
  assert.ok(validation>=0&&validation<workflow.indexOf('uses: actions/checkout'));
  assert.ok(workflow.includes('[[ "$CANDIDATE_SHA" =~ ^[0-9a-f]{40}$ ]]'));
  assert.ok(workflow.includes('test "$(git rev-parse HEAD)" = "$CANDIDATE_SHA"'));
  assert.doesNotMatch(workflow,/^\s*run:.*\$\{\{.*inputs\.candidate_sha/m);
});


test('protected main is checked before candidate code and failing metrics stay visible',()=>{
  const workflow=fs.readFileSync(path.join(__dirname,
    '../../.github/workflows/audit-v060-source-readiness.yml'),'utf8');
  const preflight=workflow.indexOf('Verify protected-main pin before running candidate code');
  const checkout=workflow.indexOf('uses: actions/checkout');
  assert.ok(preflight>=0&&preflight<checkout);
  const source=workflow.slice(preflight,checkout);
  assert.ok(source.includes("branch: 'main'"));
  assert.ok(source.includes('main?.protected !== true || main?.commit?.sha !== candidate'));
  assert.ok(source.includes('core.setFailed('));
  assert.match(workflow,/shell: bash\n        run: python3 scripts\/MeasureSourceScale\.py --json --require-milestone \| tee v060-source-metrics\.json/);
});
