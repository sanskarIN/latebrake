import {CAR_COUNT,finite,speedKmh,distance3,type Slot,type Frame} from './domain.js';
import {ReplayTimeline} from './timeline.js';

/** Correlates different observed warning signals without asserting collision or rules. */
export type TriageSignal='braking-at-speed'|'steering-at-speed'|'proximity'|
  'low-road-confidence'|'source-gap'|'brake-and-steer'|'close-and-turn';
export type TriageLevel='review'|'inspect'|'context';
export interface TriageFinding {
  readonly slot:Slot;readonly signal:TriageSignal;readonly level:TriageLevel;
  readonly firstFrame:bigint;readonly lastFrame:bigint;
  readonly startSeconds:number;readonly endSeconds:number;
  readonly observedFrames:number;readonly peakSignal:number;
  readonly evidence:string;readonly advisoryOnly:true;
  readonly officialViolation:false;readonly collisionVerified:false;
}
export interface TriageSettings {
  readonly minimumSpeedKmh:number;readonly strongBrake:number;
  readonly strongSteering:number;readonly nearOpponentMeters:number;
  readonly roadConfidenceWarning:number;readonly minimumEventFrames:number;
  readonly maxGapSeconds:number;readonly maximumFindings:number;
}
export const TRIAGE_DEFAULTS:TriageSettings={minimumSpeedKmh:35,strongBrake:0.6,
  strongSteering:0.7,nearOpponentMeters:10,roadConfidenceWarning:0.9,
  minimumEventFrames:2,maxGapSeconds:0.11,maximumFindings:150};
export function validTriageSettings(settings:TriageSettings):boolean {
  return Object.values(settings).every(finite)&&
    settings.minimumSpeedKmh>=0&&settings.minimumSpeedKmh<=540&&
    settings.strongBrake>=0&&settings.strongBrake<=1&&
    settings.strongSteering>=0&&settings.strongSteering<=1&&
    settings.nearOpponentMeters>0&&settings.nearOpponentMeters<=1000&&
    settings.roadConfidenceWarning>=0.8&&settings.roadConfidenceWarning<=1&&
    Number.isInteger(settings.minimumEventFrames)&&
    settings.minimumEventFrames>=1&&settings.minimumEventFrames<=30&&
    settings.maxGapSeconds>=0&&settings.maxGapSeconds<=1&&
    Number.isInteger(settings.maximumFindings)&&
    settings.maximumFindings>=1&&settings.maximumFindings<=2048;
}
function nearestOpponent(frame:Frame,slot:Slot):number {
  let distance=Infinity;
  for(let other=0;other<CAR_COUNT;other++) {
    if(other===slot)continue;
    distance=Math.min(distance,distance3(frame.cars[slot].position,
      frame.cars[other].position)/100);
  }
  return distance;
}
function measure(frame:Frame,prior:Frame|null,slot:Slot,
  signal:TriageSignal,settings:TriageSettings):number {
  const car=frame.cars[slot],kmh=speedKmh(car),
    brake=car.brake>=settings.strongBrake,
    steer=Math.abs(car.steering)>=settings.strongSteering;
  switch(signal){
    case 'braking-at-speed':return brake&&kmh>=settings.minimumSpeedKmh?car.brake:0;
    case 'steering-at-speed':return steer&&kmh>=settings.minimumSpeedKmh?
      Math.abs(car.steering):0;
    case 'brake-and-steer':return brake&&steer?Math.min(car.brake,Math.abs(car.steering)):0;
    case 'low-road-confidence':return car.roadConfidence<settings.roadConfidenceWarning?
      1-car.roadConfidence:0;
    case 'proximity':{
      const meters=nearestOpponent(frame,slot);
      return meters<=settings.nearOpponentMeters?
        1-meters/settings.nearOpponentMeters+Number.EPSILON:0;
    }
    case 'close-and-turn':{
      const meters=nearestOpponent(frame,slot);
      return steer&&meters<=settings.nearOpponentMeters?
        Math.abs(car.steering):0;
    }
    case 'source-gap':return prior&&frame.sourceFrame-prior.sourceFrame>1n?
      Number(frame.sourceFrame-prior.sourceFrame-1n):0;
  }
}
interface OpenWindow {
  readonly first:number;last:number;peak:number;count:number;
}
function classify(signal:TriageSignal):TriageLevel {
  if(signal==='source-gap')return 'context';
  if(signal==='brake-and-steer'||signal==='close-and-turn')return 'review';
  return 'inspect';
}
export const TRIAGE_SIGNALS:readonly TriageSignal[]=[
  'braking-at-speed','steering-at-speed','proximity','low-road-confidence',
  'source-gap','brake-and-steer','close-and-turn'];
function describe(signal:TriageSignal):string {
  switch(signal){
    case 'braking-at-speed':return 'Strong sampled brake input at observed speed';
    case 'steering-at-speed':return 'Large sampled steering input at observed speed';
    case 'proximity':return 'Two observed chassis positions sampled nearby';
    case 'low-road-confidence':return 'Road-contact confidence below review threshold';
    case 'source-gap':return 'Missing source-frame sequence, not reconstructed';
    case 'brake-and-steer':return 'Strong brake and steering inputs observed together';
    case 'close-and-turn':return 'Large steering input during nearby chassis observation';
  }
}
export interface TriageReport {
  readonly findings:readonly TriageFinding[];readonly reviewedFrames:number;
  readonly slotsReviewed:number;readonly signalCount:number;
  readonly countByLevel:Readonly<Record<TriageLevel,number>>;
  readonly truncated:boolean;readonly sourceOnly:true;
  readonly officialPenalty:false;readonly physicsChanged:false;
}
/** Full scan with bounded output; an active signal is split at evidence gaps. */
export function triageReplay(timeline:ReplayTimeline,
  settings:TriageSettings=TRIAGE_DEFAULTS,focus:Slot|null=null):TriageReport {
  if(!validTriageSettings(settings))throw new RangeError('Invalid triage policy');
  if(focus!==null&&(!Number.isInteger(focus)||focus<0||focus>=CAR_COUNT))
    throw new RangeError('Invalid focus slot');
  const results:TriageFinding[]=[];
  const slots=focus===null?[0,1,2,3,4,5]:[focus];
  let truncated=false;
  for(const rawSlot of slots){
    const slot=rawSlot as Slot;
    for(const signal of TRIAGE_SIGNALS) {
      let open:OpenWindow|null=null;
      const flush=()=>{
        if(!open)return;
        const existing=open;open=null;
        if(signal!=='source-gap'&&existing.count<settings.minimumEventFrames)return;
        if(results.length>=settings.maximumFindings){truncated=true;return;}
        const first=timeline.frames[existing.first],last=timeline.frames[existing.last];
        results.push({slot,signal,level:classify(signal),
          firstFrame:first.sourceFrame,lastFrame:last.sourceFrame,
          startSeconds:first.activeSeconds,endSeconds:last.activeSeconds,
          observedFrames:existing.count,peakSignal:existing.peak,
          evidence:describe(signal),advisoryOnly:true,
          officialViolation:false,collisionVerified:false});
      };
      for(let i=0;i<timeline.size;i++){
        const current=timeline.frames[i],previous=i>0?timeline.frames[i-1]:null;
        const value=measure(current,previous,slot,signal,settings);
        const separated=previous!==null&&(
          current.activeSeconds-previous.activeSeconds>settings.maxGapSeconds||
          current.sourceFrame-previous.sourceFrame>1n);
        if(separated)flush();
        if(value<=0){flush();continue;}
        if(open===null)open={first:i,last:i,peak:value,count:1};
        else {open.last=i;open.count++;open.peak=Math.max(open.peak,value);}
      }
      flush();
    }
  }
  const counts:{review:number;inspect:number;context:number}={review:0,inspect:0,context:0};
  for(const finding of results)counts[finding.level]++;
  results.sort((a,b)=>a.startSeconds-b.startSeconds||
    (a.level===b.level?0:a.level==='review'?-1:b.level==='review'?1:0)||
    a.slot-b.slot);
  return {findings:results,reviewedFrames:timeline.size,slotsReviewed:slots.length,
    signalCount:TRIAGE_SIGNALS.length,countByLevel:counts,truncated,
    sourceOnly:true,officialPenalty:false,physicsChanged:false};
}
export function triageAtTime(report:TriageReport,seconds:number,slot:Slot|null=null):
  readonly TriageFinding[] {
  if(!finite(seconds))return [];
  return report.findings.filter(x=>slot===null||slot===x.slot).filter(x=>
    x.startSeconds<=seconds&&seconds<=x.endSeconds);
}
export function summarizeTriage(report:TriageReport):readonly string[] {
  return [`${report.findings.length} bounded source review findings from ${report.reviewedFrames} frames`,
    `${report.countByLevel.review} correlated review candidates; `+
    `${report.countByLevel.inspect} individual observations; `+
    `${report.countByLevel.context} source context gaps`,
    report.truncated?'Review finding cap reached; not all observations are listed.':
      'No findings truncated by this scan.',
    'Source-only: no official violations, collision decisions, score or saved progress changes.'];
}
