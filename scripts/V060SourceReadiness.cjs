'use strict';

// Read-only v0.6.0 source milestone gate. This module has no GitHub write
// methods and cannot publish, tag, merge, or claim native Unreal qualification.
const SHA40=/^[0-9a-f]{40}$/;
const TAG='v0.6.0';
const GOAL=200000;
const NOTES_PATH='docs/releases/v0.6.0.candidate.md';
const REQUIRED_CHECKS=Object.freeze([
  'Portable C++20 tests / ubuntu-latest',
  'Portable C++20 tests / windows-latest',
  'Portable C++20 tests / macos-latest',
  'Release PowerShell syntax',
  'Unreal editor-only Python syntax (not Unreal runtime)',
  'Offline source-release publication guards (NO GitHub writes)',
]);
const REQUIRED_WARNINGS=Object.freeze([
  'SOURCE-ONLY',
  'NOT a playable game build',
  'No compiled Win64 EXE',
  'Android APK/AAB',
  'not installers',
  'zero executable binaries',
  '200,000',
  'Unreal Engine 5.8',
]);

function requireState(value,message){
  if(!value)throw new Error(message);
}
function validateMetrics(metrics){
  requireState(metrics&&metrics.schema_version===2,
    'v0.6.0 requires source-scale schema 2.');
  requireState(metrics.goal_metric==='game_source.nonblank_noncomment_lines',
    'v0.6.0 must use the canonical production C++ metric.');
  requireState(metrics.milestone==='v0.6.0 pre-release',
    'Source metrics are not scoped to the v0.6.0 milestone.');
  requireState(metrics.goal_game_source_lines===GOAL,
    'v0.6.0 source goal must remain exactly 200,000 lines.');
  const production=metrics.categories?.game_source?.nonblank_noncomment_lines;
  requireState(Number.isSafeInteger(production)&&production>=GOAL,
    'v0.6.0 requires at least 200,000 qualifying production C++ lines.');
  requireState(metrics.goal_reached===true&&metrics.remaining_game_source_lines===0,
    'Source-scale report has not reached the v0.6.0 quantity gate.');
  requireState(Number.isSafeInteger(
    metrics.excluded_exact_duplicate_game_source_files)&&
    metrics.excluded_exact_duplicate_game_source_files>=0,
    'Duplicate-source exclusion accounting is missing.');
  return production;
}
function validateNotes(notes){
  requireState(typeof notes==='string'&&notes.includes('LateBrake v0.6.0'),
    'v0.6.0 candidate notes are missing.');
  for(const warning of REQUIRED_WARNINGS)
    requireState(notes.includes(warning),
      'v0.6.0 candidate notes missing required boundary: '+warning);
  requireState(notes.includes('CANDIDATE REFERENCE ONLY')&&
    notes.includes('NOT PUBLISHED'),
    'Readiness notes must not impersonate a published release.');
  const normalized=notes.toLowerCase();
  requireState(!normalized.includes('is a verified playable game')&&
    !normalized.includes('is a stable release'),
    'Candidate notes contain an unsupported positive playability/stability claim.');
  return true;
}
function validateChecks(checkRuns,candidateSha){
  requireState(Array.isArray(checkRuns),
    'Exact-SHA check runs are required.');
  for(const name of REQUIRED_CHECKS){
    const matches=checkRuns.filter(run=>run?.name===name&&
      run?.head_sha===candidateSha&&run?.status==='completed'&&
      run?.conclusion==='success'&&run?.app?.slug==='github-actions');
    requireState(matches.length>0,
      'Missing successful exact-SHA required check: '+name);
  }
  return true;
}
async function absent(read,label){
  try{
    await read();
  }catch(error){
    if(error&&error.status===404)return true;
    throw error;
  }
  throw new Error(label+' already exists; readiness audit will not overwrite it.');
}
async function inspectReadiness({github,context,candidateSha,notes,metrics}){
  requireState(context?.repo?.owner==='sanskarIN'&&
    context?.repo?.repo==='latebrake'&&context?.actor==='sanskarIN'&&
    context?.eventName==='workflow_dispatch'&&context?.ref==='refs/heads/main',
    'v0.6.0 audit must be owner-dispatched from protected main.');
  requireState(SHA40.test(candidateSha),
    'Candidate must be one exact lowercase 40-character SHA.');
  validateNotes(notes);
  const production=validateMetrics(metrics);
  const {owner,repo}=context.repo;
  const main=(await github.rest.repos.getBranch({
    owner,repo,branch:'main'
  })).data;
  requireState(main?.protected===true&&main?.commit?.sha===candidateSha,
    'Candidate must equal the current protected-main head.');
  const checks=(await github.rest.checks.listForRef({
    owner,repo,ref:candidateSha,per_page:100
  })).data?.check_runs||[];
  validateChecks(checks,candidateSha);
  await absent(()=>github.rest.git.getRef({
    owner,repo,ref:'tags/'+TAG
  }),'v0.6.0 tag');
  await absent(()=>github.rest.repos.getReleaseByTag({
    owner,repo,tag:TAG
  }),'v0.6.0 release');
  return {
    ready:true,
    tag:TAG,
    candidateSha,
    productionLines:production,
    sourceOnly:true,
    nativeUnrealQualified:false,
    publicationAuthorized:false,
  };
}

module.exports={
  TAG,GOAL,NOTES_PATH,REQUIRED_CHECKS,REQUIRED_WARNINGS,
  validateMetrics,validateNotes,validateChecks,inspectReadiness,
};
