#!/usr/bin/env node
/** End-to-end, offline CLI contract across fixture generation, parsing, reporting and refusal. */
import {mkdtemp,readFile,writeFile,rm,stat} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join,resolve} from 'node:path';
import {spawnSync} from 'node:child_process';
import assert from 'node:assert/strict';
import {fileURLToPath} from 'node:url';
const root=resolve(fileURLToPath(new URL('..',import.meta.url)));
const script=join(root,'scripts/replay-cli.mjs');
const fixture=join(root,'scripts/create-ci-fixture.mjs');
const dir=await mkdtemp(join(tmpdir(),'latebrake-cli-'));
const primary=join(dir,'primary.lbrs');
const second=join(dir,'secondary.lbrs');
const html=join(dir,'report.html');
const json=join(dir,'telemetry.json');
let checks=0;
function run(executable,args){
  const task=spawnSync(executable,args,{cwd:root,encoding:'utf8',
    maxBuffer:4*1024*1024,timeout:30000,env:{...process.env,NODE_OPTIONS:''}});
  if(task.error)throw task.error;
  return {code:task.status,stdout:task.stdout,stderr:task.stderr};
}
function command(...args){return run(process.execPath,[script,...args]);}
function success(result,description){
  assert.equal(result.code,0,`${description}: ${result.stderr}`);checks++;
}
function refused(result,description,code){
  assert.equal(result.code,code,`${description}: ${result.stdout} ${result.stderr}`);checks++;
}
function parse(result,description){
  success(result,description);
  assert.ok(result.stdout.trimStart().startsWith('{'),description);
  return JSON.parse(result.stdout);
}
try{
  success(run(process.execPath,[fixture,primary]),'write real-protocol fixture');
  success(run(process.execPath,[fixture,second]),'write second real-protocol fixture');
  const inspect=parse(command('inspect',primary),'inspect');
  assert.equal(inspect.sourceOnly,true);
  assert.equal(inspect.nativeAuthenticated,false);
  assert.equal(inspect.officialClassification,false);
  assert.equal(inspect.gameplayChanged,false);
  assert.ok(inspect.frames>=2);
  for(let slot=0;slot<6;slot++){
    const quality=parse(command('quality',primary,'--slot',String(slot)),`quality ${slot}`);
    assert.equal(quality.nativeAuthenticated,false);
    const traffic=parse(command('traffic',primary,'--slot',String(slot)),`traffic ${slot}`);
    assert.equal(traffic.pairCount,15);
    assert.equal(traffic.pairs.length,5);
    const route=parse(command('route',primary,'--slot',String(slot)),`route ${slot}`);
    assert.equal(route.officialRaceTime,false);
    const practice=parse(command('practice',primary,'--slot',String(slot)),`practice ${slot}`);
    assert.equal(practice.achievementsAffected,false);
    const pace=parse(command('pace',primary,'--slot',String(slot)),`pace ${slot}`);
    assert.equal(pace.officialSectorTiming,false);
    const capture=parse(command('capture',primary,'--slot',String(slot)),`capture ${slot}`);
    assert.equal(capture.engineFrameRateCertified,false);
    const triage=parse(command('triage',primary,'--slot',String(slot)),`triage ${slot}`);
    assert.equal(triage.officialPenalty,false);
    assert.equal(triage.collisionCertified,false);
  }
  const audit=parse(command('audit',primary),'audit');
  assert.equal(audit.realEngineCertified,false);
  const compare=parse(command('compare',primary,'--secondary',second),'compare');
  assert.equal(compare.cars.length,6);
  assert.equal(compare.officialClassification,false);
  refused(command('compare',primary),'comparison needs a second source',2);
  refused(command('inspect',primary,'--slot','6'),'invalid focus index',2);
  refused(command('inspect',primary,'--slot','1','--slot','2'),'duplicate arguments',2);
  refused(command('inspect',primary,'--private'),'private export missing consent',2);
  refused(command('inspect',join(dir,'not-found.lbrs')),'missing archive',3);
  refused(command('telemetry',primary),'no implicit telemetry export',2);
  refused(command('html',primary,'--consent'),'missing HTML destination',2);
  const csv=parse(command('telemetry',primary,'--consent'),'consent-bound telemetry');
  assert.equal(csv.includesActorIds,false);
  assert.equal(csv.includesCoordinates,false);
  assert.equal(csv.includesSourceTimes,false);
  const privileged=parse(command('telemetry',primary,'--consent','--private'),
    'explicit private local telemetry');
  assert.equal(privileged.includesCoordinates,true);
  assert.equal(privileged.includesActorIds,true);
  success(command('html',primary,'--consent','--out',html),'write offline HTML');
  const markup=await readFile(html,'utf8');
  assert.ok(markup.toLowerCase().includes('<!doctype html>'));
  assert.ok(!/<script\b/i.test(markup));
  assert.ok(!/<(script|iframe|link)[^>]+(src|href)=['"]https?:/i.test(markup));
  const size=(await stat(html)).size;assert.ok(size>500);
  refused(command('html',primary,'--consent','--out',html),'never overwrite HTML',5);
  success(command('telemetry',primary,'--consent','--out',json),'write telemetry');
  assert.ok((await stat(json)).size>300);
  refused(command('telemetry',primary,'--consent','--out',json),'never overwrite telemetry',5);
  const damaged=new Uint8Array(await readFile(primary));
  damaged[40]^=1;
  const bad=join(dir,'bad.lbrs');await writeFile(bad,damaged);
  refused(command('inspect',bad),'checksum corruption cannot be accepted',4);
  const truncated=join(dir,'truncated.lbrs');await writeFile(truncated,damaged.subarray(0,60));
  refused(command('inspect',truncated),'truncated source cannot be accepted',4);
  const noPermission=command('html',primary,'--out',join(dir,'unauthorized.html'));
  refused(noPermission,'offline report needs user consent',2);
  assert.equal((await stat(dir)).isDirectory(),true);
  console.log(`PASS ${checks} CLI integration checks (six cars, corruption, privacy, no-overwrite)`);
} finally {
  await rm(dir,{recursive:true,force:true});
}
