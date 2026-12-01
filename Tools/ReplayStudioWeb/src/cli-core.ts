import {MAX_ARCHIVE_BYTES,finite,numberLabel,type Slot} from './domain.js';
import {parseArchive} from './binary.js';
import {ReplayTimeline} from './timeline.js';
import {assessQuality} from './quality.js';
import {buildDebrief} from './insights.js';
import {analyzeTraffic,trafficSummaryLines} from './traffic-review.js';
import {extractRoute} from './route-review.js';
import {calculatePace,paceInterpretation} from './pace-review.js';
import {diagnoseCapture,captureIssues,captureCarReadout} from './capture-diagnostics.js';
import {triageReplay,summarizeTriage} from './review-triage.js';
import {makePracticePlan} from './practice-review.js';
import {auditReplay} from './audit.js';
import {compareSessions} from './comparison.js';
import {DEFAULT_CONSENT,makeDetailedExport} from './privacy.js';
import {buildHtmlReport} from './report.js';

export type CliOperation='inspect'|'quality'|'traffic'|'route'|'practice'|
  'audit'|'compare'|'pace'|'capture'|'triage'|'telemetry'|'html'|'help';
export interface CliArguments {
  readonly operation:CliOperation;readonly source:string|null;
  readonly secondary:string|null;readonly slot:Slot;
  readonly consent:boolean;readonly includePrivate:boolean;
  readonly output:string|null;readonly valid:boolean;readonly error:string|null;
}
export interface CliResult {
  readonly exitCode:0|2|3|4|5;readonly kind:'json'|'html'|'usage'|'error';
  readonly content:string;readonly output:string|null;
  readonly sourceOnly:true;readonly networkAccess:false;
}
export interface CliFileProvider {
  read(path:string,maxBytes:number):Promise<Uint8Array>;
}
const OPS=new Set<CliOperation>([
  'inspect','quality','traffic','route','practice','audit','compare','pace','capture','triage','telemetry','html','help'
]);
const HELP=`LateBrake Replay Studio — OFFLINE source-only inspector
Usage: node scripts/replay-cli.mjs <inspect|quality|traffic|route|practice|audit|compare|pace|capture|triage|telemetry|html> <archive.lbrs> [options]
Options:
  --slot 0..5          Focus observed car slot (default: 0)
  --secondary FILE     Second local v2 replay (compare only)
  --out FILE           Save HTML or JSON to a new local file (never overwrite)
  --consent            Explicit local download/export consent
  --private            Include raw actors, positions and source times (requires --consent)
  --help               Print help
No uploads, no network calls, no official race ranking or gameplay mutations.
`;
export function parseCliArguments(tokens:readonly string[]):CliArguments {
  const fail=(error:string):CliArguments=>({operation:'help',source:null,
    secondary:null,slot:0,consent:false,includePrivate:false,
    output:null,valid:false,error});
  if(tokens.length===0||tokens[0]==='--help'||tokens[0]==='help')return {
    operation:'help',source:null,secondary:null,slot:0,consent:false,
    includePrivate:false,output:null,valid:true,error:null};
  const operation=tokens[0];
  if(!OPS.has(operation as CliOperation)||operation==='help')
    return fail('Unknown operation');
  const source=tokens[1];
  if(!source||source.startsWith('--'))return fail('Missing source archive path');
  let slot:Slot=0,secondary:string|null=null,output:string|null=null,
    consent=false,includePrivate=false;
  const seen=new Set<string>();
  for(let i=2;i<tokens.length;i++) {
    const flag=tokens[i];
    if(seen.has(flag))return fail(`Duplicate argument: ${flag}`);
    seen.add(flag);
    if(flag==='--consent')consent=true;
    else if(flag==='--private')includePrivate=true;
    else {
      if(!['--slot','--secondary','--out'].includes(flag))return fail(`Unknown argument: ${flag}`);
      const next=tokens[++i];if(!next)return fail(`Missing value for ${flag}`);
      if(flag==='--slot') {
        if(!/^[0-5]$/.test(next))return fail('Slot must be an integer 0..5');
        slot=Number(next) as Slot;
      }
      if(flag==='--secondary')secondary=next;
      if(flag==='--out')output=next;
    }
  }
  if(includePrivate&&!consent)return fail('Private fields require explicit consent');
  if(operation==='compare'&&!secondary)return fail('Compare requires --secondary');
  if(operation!=='compare'&&secondary)return fail('Secondary archive only applies to compare');
  if(operation!=='html'&&operation!=='telemetry'&&output)
    return fail('Output file only applies to HTML or telemetry');
  if((operation==='html'||operation==='telemetry')&&!consent)
    return fail('Local export requires --consent');
  if(operation==='html'&&!output)return fail('HTML export requires --out');
  return {operation:operation as CliOperation,source,secondary,slot,consent,
    includePrivate,output,valid:true,error:null};
}
function err(code:CliResult['exitCode'],message:string):CliResult {
  return {exitCode:code,kind:'error',content:message,output:null,
    sourceOnly:true,networkAccess:false};
}
function ok(kind:CliResult['kind'],content:string,output:string|null=null):CliResult {
  return {exitCode:0,kind,content,output,sourceOnly:true,networkAccess:false};
}
function safeJson(data:unknown):string {
  return JSON.stringify(data,(_,value:unknown)=>typeof value==='bigint'?value.toString():value,2)+'\n';
}
function inspect(timeline:ReplayTimeline,slot:Slot):Record<string,unknown> {
  const quality=assessQuality(timeline),debrief=buildDebrief(timeline),
    stats=debrief.stats.cars[slot],archive=timeline.archive;
  return {format:'latebrake-offline-inspection',version:1,sourceOnly:true,
    imported:true,nativeAuthenticated:false,officialClassification:false,
    archiveChecksum:archive.checksum.toString(16).padStart(8,'0'),
    frames:timeline.size,sourceFrameGaps:timeline.sourceGaps,
    sampledDurationSeconds:timeline.duration,quality:quality.grade,score:quality.score,
    focusCar:slot,observed:{meanSpeedKmh:stats.speedKmh.mean,
      peakSpeedKmh:stats.speedKmh.maximum,brakingSeconds:stats.brakingSeconds,
      pathMeters:stats.pathMeters},advisoryEvents:debrief.events.length,
    gameplayChanged:false};
}
/** Pure CLI core: external file access is injected, no URL or network APIs. */
export async function runCli(tokens:readonly string[],provider:CliFileProvider):Promise<CliResult> {
  const args=parseCliArguments(tokens);
  if(!args.valid)return err(2,args.error??'Invalid parameters');
  if(args.operation==='help')return ok('usage',HELP);
  let bytes:Uint8Array;
  try{bytes=await provider.read(args.source!,MAX_ARCHIVE_BYTES);}catch(error){
    return err(3,error instanceof Error?error.message:'Unable to read archive');
  }
  let timeline:ReplayTimeline;
  try{timeline=new ReplayTimeline(parseArchive(bytes));}catch(error){
    return err(4,error instanceof Error?error.message:'Invalid replay archive');
  }
  const slot=args.slot;
  try{
    switch(args.operation){
      case 'inspect':return ok('json',safeJson(inspect(timeline,slot)));
      case 'quality':{
        const quality=assessQuality(timeline);
        return ok('json',safeJson({format:'latebrake-source-quality',
          quality:{...quality,issues:quality.issues.map(x=>({...x,
            firstSourceFrame:x.firstSourceFrame.toString()}))},
          nativeAuthenticated:false,official:false}));
      }
      case 'traffic':{
        const review=analyzeTraffic(timeline);
        return ok('json',safeJson({format:'latebrake-traffic-review',
          sourceOnly:true,officialRanking:false,pairCount:review.pairCount,
          summary:trafficSummaryLines(review),focusCar:slot,
          pairs:review.pairs.filter(x=>x.first===slot||x.second===slot).map(p=>({
            first:p.first,second:p.second,minimumMeters:p.minimumDistanceMeters,
            proximitySeconds:p.proximitySeconds,closureMps:p.peakClosureMps,
            episodes:p.episodes.length})),collisionVerdict:false}));
      }
      case 'route':{
        const route=extractRoute(timeline,slot);
        return ok('json',safeJson({format:'latebrake-xy-route-review',
          slot,totalLengthMeters:route.totalLengthMeters,
          turningDegrees:route.turningDegrees,sourceGaps:route.sourceGaps,
          segments:route.segments.map(s=>({kind:s.kind,direction:s.direction,
            startFrame:s.firstFrame.toString(),endFrame:s.lastFrame.toString(),
            lengthMeters:s.lengthMeters,meanSpeedKmh:s.meanSpeedKmh})),
          trackLimitsProven:false,officialRaceTime:false}));
      }
      case 'practice':{
        const plan=makePracticePlan(timeline,slot);
        return ok('json',safeJson({format:'latebrake-practice-review',
          quality:plan.quality,observedSeconds:plan.observedSeconds,
          suggestions:plan.suggestions,sourceOnly:true,achievementsAffected:false}));
      }
      case 'audit':{
        const result=auditReplay(timeline);
        return ok('json',safeJson({format:'latebrake-source-audit',
          sourceOnly:true,realEngineCertified:false,source:result.archiveIdentity,
          findings:result.selectedFindings,warningCount:result.warnings,
          blockingCount:result.blocking,truncated:result.truncated}));
      }
      case 'compare':{
        let secondary:ReplayTimeline;
        try{
          const second=await provider.read(args.secondary!,MAX_ARCHIVE_BYTES);
          secondary=new ReplayTimeline(parseArchive(second));
        }catch(error){return err(4,error instanceof Error?error.message:'Comparison archive invalid');}
        const comparison=compareSessions(timeline,secondary);
        return ok('json',safeJson({format:'latebrake-source-comparison',
          compatible:comparison.compatible,qualityFirst:comparison.qualityFirst,
          qualitySecond:comparison.qualitySecond,
          alignment:comparison.alignment,
          cars:comparison.cars.map(c=>({slot:c.slot,
            meanSpeedDeltaKmh:c.meanSpeedDeltaKmh,
            pathDeltaMeters:c.pathDeltaMeters,
            brakeSecondsDelta:c.brakeSecondsDelta})),
          officialClassification:false,awards:false}));
      }
      case 'pace':{
        const profile=calculatePace(timeline,slot);
        return ok('json',safeJson({format:'latebrake-source-pace-profile',
          sourceOnly:true,slot,observedPathMeters:profile.totalPathMeters,
          bins:profile.bins,usableBins:profile.bins.length-profile.samplingLoss,
          notes:paceInterpretation(profile),officialSectorTiming:false,
          nativeGameplayCertified:false}));
      }
      case 'capture':{
        const capture=diagnoseCapture(timeline);
        return ok('json',safeJson({format:'latebrake-source-capture-diagnostics',
          sourceOnly:true,counts:{intervals:capture.observedIntervals,
            missingSourceFrames:capture.missingSourceFrames,
            sourceGaps:capture.sourceGapCount,irregular:capture.irregularCount},
          latency:{medianMs:capture.medianMilliseconds,
            p95Ms:capture.p95Milliseconds,p99Ms:capture.p99Milliseconds,
            peakMs:capture.peakMilliseconds},
          histogram:capture.histogram,
          focusCar:captureCarReadout(timeline,slot),
          issues:captureIssues(timeline,capture).map(issue=>({
            ...issue,sourceFrame:issue.sourceFrame.toString()})),
          engineFrameRateCertified:false,officialPerformance:false}));
      }
      case 'triage':{
        const report=triageReplay(timeline,undefined,slot);
        return ok('json',safeJson({format:'latebrake-source-review-triage',
          sourceOnly:true,notes:summarizeTriage(report),
          counts:report.countByLevel,truncated:report.truncated,
          findings:report.findings.map(f=>({...f,firstFrame:f.firstFrame.toString(),
            lastFrame:f.lastFrame.toString()})),
          officialPenalty:false,collisionCertified:false,physicsChanged:false}));
      }
      case 'telemetry':{
        const consent={...DEFAULT_CONSENT,explicitlyConfirmed:args.consent,
          includeSourceTimes:args.includePrivate,
          includeWorldCoordinates:args.includePrivate,
          includeRawActorIds:args.includePrivate};
        const data=makeDetailedExport(timeline,consent,[slot]);
        if(!data)return err(5,'Local export consent refused');
        return ok('json',safeJson(data),args.output);
      }
      case 'html':{
        const consent={...DEFAULT_CONSENT,explicitlyConfirmed:args.consent,
          includeSourceTimes:args.includePrivate};
        const html=buildHtmlReport(timeline,consent);
        if(!html.valid)return err(5,html.reason??'HTML report unavailable');
        return ok('html',html.html,args.output);
      }
    }
  }catch(error){return err(5,error instanceof Error?error.message:'Analysis unavailable');}
}
export function isSafeOutputFilename(path:string):boolean {
  return typeof path==='string'&&path.length>0&&path.length<2048&&
    !path.includes('\0')&&path.split(/[\\/]/u).every(part=>part!=='..')&&
    !/^\s*$/.test(path);
}
export function usage():string{return HELP;}
export function cliStatusLine(result:CliResult):string {
  if(result.exitCode===0)return `Offline ${result.kind} generated; no network transfer.`;
  return `Offline command refused (${result.exitCode}): ${result.content}`;
}
export function cliProgressRatio(completed:number,total:number):number {
  return finite(completed)&&finite(total)&&total>0?clamp01(completed/total):0;
}
function clamp01(x:number){return Math.max(0,Math.min(1,x));}
export function readableSpeed(value:number):string {
  return `${numberLabel(value,2)} km/h observed, not an official speed record`;
}
