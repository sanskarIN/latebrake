import {CAR_COUNT,MAX_SPEED,POSITION_MARGIN,clamp,distance3,finite,length3,
  speedKmh,type Frame,type Slot} from './domain.js';
import {ReplayTimeline} from './timeline.js';
import {assessQuality} from './quality.js';

export type AuditSeverity='notice'|'warning'|'blocking';
export type AuditCode='clock-jitter'|'source-gap'|'stationary-grid'|'low-contact'|
  'possible-teleport'|'heading-mismatch'|'high-acceleration'|'missing-traffic'|
  'high-frame-delta'|'suspicious-speed'|'near-world-bounds'|
  'unstable-actor-speed'|'high-jerk'|'sample-density'|'source-window'|'physical-identity';
export interface AuditFinding {
  readonly code:AuditCode;readonly severity:AuditSeverity;
  readonly message:string;readonly sourceFrame:bigint;readonly slot:Slot|null;
  readonly activeSeconds:number;readonly sampleValue:number;
  readonly authority:'advisory-only';readonly claimOfficial:false;
}
export interface AuditThresholds {
  readonly highAccelerationMps2:number;
  readonly highJerkMps3:number;
  readonly nearTelemetrySpeedKmh:number;
  readonly lowRoadConfidence:number;
  readonly headingMismatchRadians:number;
  readonly highFrameDeltaSeconds:number;
  readonly stationaryKmh:number;
  readonly nearWorldBoundCm:number;
  readonly minReviewFrames:number;
  readonly maxFindings:number;
}
export const AUDIT_DEFAULTS:AuditThresholds={
  highAccelerationMps2:38,highJerkMps3:400,
  nearTelemetrySpeedKmh:490,lowRoadConfidence:0.85,
  headingMismatchRadians:Math.PI*0.65,highFrameDeltaSeconds:0.095,
  stationaryKmh:2,nearWorldBoundCm:900000,
  minReviewFrames:30,maxFindings:512
};
export interface AuditSummary {
  readonly sourceOnly:true;readonly official:false;
  readonly validFormat:true;readonly archiveIdentity:string;
  readonly inspectedFrames:number;readonly inspectedCars:number;
  readonly firstTime:number;readonly lastTime:number;
  readonly physicalSlots:6;readonly uniqueActors:number;
  readonly frameGaps:number;readonly missingSourceFrames:number;
  readonly warnings:number;readonly blocking:number;readonly notices:number;
  readonly selectedFindings:readonly AuditFinding[];
  readonly truncated:boolean;readonly confidence:number;
  readonly noClaimsOfRealEngineAuthentication:true;
  readonly noGameDataMutation:true;
}
export function validAuditThresholds(t:AuditThresholds):boolean {
  return Object.values(t).every(finite)&&t.highAccelerationMps2>0&&
    t.highAccelerationMps2<=1000&&t.highJerkMps3>0&&t.highJerkMps3<=100000&&
    t.nearTelemetrySpeedKmh>=0&&t.nearTelemetrySpeedKmh<=MAX_SPEED*0.036&&
    t.lowRoadConfidence>=0.8&&t.lowRoadConfidence<=1&&
    t.headingMismatchRadians>0&&t.headingMismatchRadians<=Math.PI&&
    t.highFrameDeltaSeconds>=0.01&&t.highFrameDeltaSeconds<=0.1&&
    t.stationaryKmh>=0&&t.stationaryKmh<=50&&
    t.nearWorldBoundCm>=1000&&t.nearWorldBoundCm<=1_000_000&&
    Number.isInteger(t.minReviewFrames)&&t.minReviewFrames>=2&&
    Number.isInteger(t.maxFindings)&&t.maxFindings>=1&&t.maxFindings<=4096;
}
function radiansBetween(a:number,b:number):number {
  const difference=Math.atan2(Math.sin(a-b),Math.cos(a-b));
  return Math.abs(difference);
}
function groundHeading(car:Frame['cars'][number]):number {
  return Math.atan2(car.velocity.y,car.velocity.x);
}
export function auditReplay(timeline:ReplayTimeline,
  thresholds:AuditThresholds=AUDIT_DEFAULTS):AuditSummary {
  if(!validAuditThresholds(thresholds))throw new RangeError('Invalid audit thresholds');
  const findings:Array<AuditFinding>=[];
  let warnings=0,blocking=0,notices=0,truncated=false,missing=0,gaps=0;
  const report=(code:AuditCode,severity:AuditSeverity,message:string,
    frame:Frame,slot:Slot|null,value:number)=>{
    if(severity==='warning')warnings++;
    else if(severity==='blocking')blocking++;
    else notices++;
    if(findings.length>=thresholds.maxFindings){truncated=true;return;}
    findings.push({code,severity,message,sourceFrame:frame.sourceFrame,
      slot,activeSeconds:frame.activeSeconds,sampleValue:value,
      authority:'advisory-only',claimOfficial:false});
  };
  const first=timeline.frames[0],last=timeline.frames[timeline.size-1];
  if(timeline.size<thresholds.minReviewFrames)
    report('sample-density','warning','Recording has too few frames for detailed review.',
      first,null,timeline.size);
  if(timeline.duration<1)
    report('source-window','warning','Recorded source window is shorter than one second.',
      first,null,timeline.duration);
  const actors=new Set<bigint>(first.cars.map(c=>c.actor));
  const lastAcceleration:Array<number|null>=Array(CAR_COUNT).fill(null);
  for(let i=0;i<timeline.size;i++) {
    const frame=timeline.frames[i],prev=i?timeline.frames[i-1]:null;
    const dt=prev?frame.activeSeconds-prev.activeSeconds:frame.deltaSeconds;
    if(prev&&frame.sourceFrame-prev.sourceFrame>1n){
      const missingCount=Number(frame.sourceFrame-prev.sourceFrame-1n);
      gaps++;missing+=missingCount;
      report('source-gap','warning','Skipped source frames; interpolation across the gap may conceal motion.',
        frame,null,missingCount);
    }
    if(dt>=thresholds.highFrameDeltaSeconds)
      report('high-frame-delta','notice','Long source interval relative to expected short-frame observations.',
        frame,null,dt);
    for(let s=0;s<CAR_COUNT;s++) {
      const slot=s as Slot,car=frame.cars[s],speed=speedKmh(car);
      if(car.roadConfidence<=thresholds.lowRoadConfidence)
        report('low-contact','notice','Physical contact confidence is reduced.',frame,slot,car.roadConfidence);
      if(speed>=thresholds.nearTelemetrySpeedKmh)
        report('suspicious-speed','warning','Sampled speed approaches the analysis safety threshold.',
          frame,slot,speed);
      if(Math.max(Math.abs(car.position.x),Math.abs(car.position.y),
        Math.abs(car.position.z))>=thresholds.nearWorldBoundCm)
        report('near-world-bounds','warning','Observed world coordinates approach maximum supported bounds.',
          frame,slot,Math.max(Math.abs(car.position.x),Math.abs(car.position.y)));
      if(speed>10&&radiansBetween(car.heading,groundHeading(car))>
        thresholds.headingMismatchRadians)
        report('heading-mismatch','notice','Chassis movement differs from facing direction; may be drift or reverse.',
          frame,slot,radiansBetween(car.heading,groundHeading(car)));
      if(prev) {
        const old=prev.cars[s],motion=distance3(old.position,car.position);
        const permitted=dt*Math.max(length3(old.velocity),length3(car.velocity))+POSITION_MARGIN;
        if(motion>permitted*0.85)
          report('possible-teleport','warning','Observed displacement nears source plausibility margin.',
            frame,slot,permitted>0?motion/permitted:0);
        const acceleration=length3({x:car.velocity.x-old.velocity.x,
          y:car.velocity.y-old.velocity.y,z:car.velocity.z-old.velocity.z})/dt/100;
        if(lastAcceleration[s]!==null) {
          const jerk=Math.abs(acceleration-lastAcceleration[s]!)/dt;
          if(jerk>thresholds.highJerkMps3)
            report('high-jerk','notice','Rapid change in measured acceleration; review sampling continuity.',
              frame,slot,jerk);
        }
        lastAcceleration[s]=acceleration;
        if(acceleration>=thresholds.highAccelerationMps2)
          report('high-acceleration','notice','Large measured acceleration; may be a sampling artifact.',
            frame,slot,acceleration);
        // Source data owns no tire friction, impacts, or traffic verdicts.
        if(Math.abs(speed-speedKmh(old))>20)
          report('unstable-actor-speed','notice','Large inter-sample speed delta observed.',
            frame,slot,speed-speedKmh(old));
      }
    }
  }
  const quality=assessQuality(timeline);
  const confidence=clamp(quality.score-(warnings>10?10:0),0,100);
  return {sourceOnly:true,official:false,validFormat:true,
    archiveIdentity:timeline.identity,inspectedFrames:timeline.size,
    inspectedCars:timeline.size*CAR_COUNT,firstTime:first.activeSeconds,
    lastTime:last.activeSeconds,physicalSlots:6,uniqueActors:actors.size,
    frameGaps:gaps,missingSourceFrames:missing,warnings,blocking,notices,
    selectedFindings:findings,truncated,confidence,
    noClaimsOfRealEngineAuthentication:true,noGameDataMutation:true};
}
export interface AuditGroup {readonly code:AuditCode;readonly count:number;
  readonly firstFrame:bigint;readonly severity:AuditSeverity;}
export function groupAuditFindings(summary:AuditSummary):readonly AuditGroup[] {
  const groups=new Map<AuditCode,AuditGroup>();
  for(const item of summary.selectedFindings) {
    const prev=groups.get(item.code);
    groups.set(item.code,prev?{...prev,count:prev.count+1}:
      {code:item.code,count:1,firstFrame:item.sourceFrame,severity:item.severity});
  }
  return [...groups.values()].sort((a,b)=>b.count-a.count||a.code.localeCompare(b.code));
}
export function auditStatusText(summary:AuditSummary):string {
  return `Validated-format source replay: ${summary.inspectedFrames} frames, `+
    `${summary.uniqueActors} actor IDs, ${summary.warnings} warnings, `+
    `${summary.notices} notices. Not authenticated as native engine evidence.`;
}
export function makeAuditManifest(summary:AuditSummary):Record<string,unknown> {
  return {format:'latebrake-browser-audit',version:1,sourceOnly:true,
    official:false,archiveIdentity:summary.archiveIdentity,
    inspectedFrames:summary.inspectedFrames,inspectedCars:summary.inspectedCars,
    frameGaps:summary.frameGaps,missingSourceFrames:summary.missingSourceFrames,
    warningCount:summary.warnings,noticeCount:summary.notices,confidence:summary.confidence,
    findings:summary.selectedFindings.map(f=>({code:f.code,severity:f.severity,
      sourceFrame:f.sourceFrame.toString(),slot:f.slot,message:f.message})),
    networkTransfer:false,changesGameplay:false};
}
