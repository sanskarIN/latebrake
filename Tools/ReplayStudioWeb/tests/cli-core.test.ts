import {test} from 'node:test';
import assert from 'node:assert/strict';
import {encodeFixture,makeFrames} from './fixtures.js';
import {parseCliArguments,runCli,cliProgressRatio,isSafeOutputFilename,
  readableSpeed,cliStatusLine,usage,type CliFileProvider} from '../src/cli-core.js';
function provider(count=100):CliFileProvider {
  const bytes=encodeFixture(makeFrames(count));
  return {async read(path){if(path==='sample.lbrs'||path==='second.lbrs')return bytes;
    throw new Error('file absent');}};
}
test('help can run without supplying an archive',async()=>{
  const result=await runCli([],provider());
  assert.equal(result.exitCode,0);assert.equal(result.kind,'usage');
  assert.match(result.content,/OFFLINE/);assert.match(usage(),/source-only/);
});
test('unknown operation and missing archive fail argument validation',()=>{
  assert.equal(parseCliArguments(['unknown','sample.lbrs']).valid,false);
  assert.equal(parseCliArguments(['inspect']).valid,false);
  assert.equal(parseCliArguments(['inspect','sample.lbrs','--slot','6']).valid,false);
});
test('duplicate flags and unknown options are refused',()=>{
  for(const args of [['--slot','1','--slot','2'],['--strange','2'],['--secondary'],
    ['--out','x'],['--private']]) {
    const result=parseCliArguments(['inspect','sample.lbrs',...args]);
    assert.equal(result.valid,false);
  }
});
test('all read-only commands return non-authoritative source results',async()=>{
  for(const command of ['inspect','quality','traffic','route','practice','audit','pace','capture','triage'] as const){
    const result=await runCli([command,'sample.lbrs','--slot','1'],provider());
    assert.equal(result.exitCode,0,command);
    assert.equal(result.kind,'json');assert.equal(result.networkAccess,false);
    const data=JSON.parse(result.content);
    assert.equal(typeof data.format,'string');
    assert.ok(!result.content.includes('gameplayMutated":true'));
  }
});
test('inspection omits exact actor IDs and private world coordinates',async()=>{
  const result=await runCli(['inspect','sample.lbrs'],provider());
  const data=JSON.parse(result.content);
  assert.equal(data.frames,100);assert.equal(data.focusCar,0);
  assert.equal(data.nativeAuthenticated,false);assert.equal(data.gameplayChanged,false);
  assert.ok(!('rawActors' in data));assert.ok(!('sourceCoordinates' in data));
});
test('private telemetry requires explicit consent',async()=>{
  assert.equal((await runCli(['telemetry','sample.lbrs'],provider())).exitCode,2);
  assert.equal(parseCliArguments(['inspect','sample.lbrs','--private']).valid,false);
  const result=await runCli(['telemetry','sample.lbrs','--consent','--private'],provider(20));
  const data=JSON.parse(result.content);
  assert.equal(data.includesActorIds,true);assert.equal(data.includesCoordinates,true);
});
test('default telemetry export excludes precise actor and spatial data',async()=>{
  const result=await runCli(['telemetry','sample.lbrs','--consent'],provider(20));
  assert.equal(result.exitCode,0);
  const data=JSON.parse(result.content);
  assert.equal(data.includesActorIds,false);
  assert.equal(data.includesCoordinates,false);
  assert.equal(data.includesSourceTimes,false);
});
test('HTML export requires explicit local destination',async()=>{
  assert.equal(parseCliArguments(['html','sample.lbrs','--consent']).valid,false);
  const result=await runCli(['html','sample.lbrs','--consent','--out','report.html'],provider());
  assert.equal(result.exitCode,0);assert.equal(result.output,'report.html');
  assert.match(result.content,/<!doctype html>/i);
  assert.ok(!result.content.includes('<script'));
});
test('comparison refuses incomplete second source and supports two local sources',async()=>{
  assert.equal(parseCliArguments(['compare','sample.lbrs']).valid,false);
  const result=await runCli(['compare','sample.lbrs','--secondary','second.lbrs'],provider());
  assert.equal(result.exitCode,0);
  const data=JSON.parse(result.content);
  assert.equal(data.cars.length,6);assert.equal(data.officialClassification,false);
  assert.equal((await runCli(['compare','sample.lbrs','--secondary','missing'],provider())).exitCode,4);
});
test('missing source and structurally corrupt bytes have distinct exit codes',async()=>{
  const missing=await runCli(['inspect','missing'],provider());
  assert.equal(missing.exitCode,3);
  const invalid=await runCli(['inspect','sample.lbrs'],{async read(){return new Uint8Array(50);}});
  assert.equal(invalid.exitCode,4);
  assert.match(cliStatusLine(invalid),/refused/);
});
test('file path guard refuses traversal, empty and NUL byte paths',()=>{
  for(const path of ['', '../data', 'a/../b','abc\0x','  '])
    assert.equal(isSafeOutputFilename(path),false);
  assert.equal(isSafeOutputFilename('local-review.html'),true);
});
test('CLI progress ratios and measured pace text are bounded',()=>{
  assert.equal(cliProgressRatio(20,100),0.2);
  assert.equal(cliProgressRatio(200,100),1);
  assert.equal(cliProgressRatio(-1,100),0);
  assert.equal(cliProgressRatio(1,0),0);
  assert.match(readableSpeed(120),/not an official speed record/);
});

test('CLI pace reports distance bins without official sector authority',async()=>{
  const result=await runCli(['pace','sample.lbrs','--slot','4'],provider());
  assert.equal(result.exitCode,0);
  const body=JSON.parse(result.content);
  assert.equal(body.slot,4);assert.equal(body.officialSectorTiming,false);
  assert.equal(body.nativeGameplayCertified,false);
  assert.ok(body.bins.length>=2);
});
test('CLI capture reports normalized source timing and no engine certification',async()=>{
  const result=await runCli(['capture','sample.lbrs','--slot','2'],provider());
  assert.equal(result.exitCode,0);
  const body=JSON.parse(result.content);
  assert.equal(body.engineFrameRateCertified,false);
  assert.equal(body.counts.intervals,99);
  assert.equal(body.focusCar.slot,2);
  assert.equal(body.histogram.length,12);
});

test('CLI triage never turns correlations into official penalties',async()=>{
  const result=await runCli(['triage','sample.lbrs','--slot','1'],provider());
  assert.equal(result.exitCode,0);
  const body=JSON.parse(result.content);
  assert.equal(body.officialPenalty,false);
  assert.equal(body.collisionCertified,false);
  assert.equal(body.physicsChanged,false);
  assert.ok(body.findings.every((f:{advisoryOnly:boolean})=>f.advisoryOnly));
});
