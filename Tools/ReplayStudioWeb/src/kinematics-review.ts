import {CAR_COUNT,finite,type Frame,type Slot,type Vec3} from './domain.js';
import {ReplayTimeline} from './timeline.js';

/**
 * Differential kinematics of authenticated-by-format, but NOT gameplay-authoritative,
 * imported physical-source frames. An interval deliberately never extrapolates over
 * missing source frame IDs. World positions and velocities are centimeters and cm/s;
 * report-facing measures are SI units.
 */
export interface KinematicSettings {
  readonly maximumSourceStep:number;
  readonly maximumSampleSeconds:number;
  readonly highAccelerationMps2:number;
  readonly highJerkMps3:number;
  readonly highYawDegreesPerSecond:number;
  readonly highSlipDegrees:number;
  readonly highPositionResidualMeters:number;
  readonly highInputConflict:number;
  readonly minimumSpeedMps:number;
  readonly minimumEpisodeSeconds:number;
  readonly maximumEpisodes:number;
}
export const DEFAULT_KINEMATIC_SETTINGS:Readonly<KinematicSettings>=Object.freeze({
  maximumSourceStep:1,maximumSampleSeconds:0.1,
  highAccelerationMps2:20,highJerkMps3:250,
  highYawDegreesPerSecond:150,highSlipDegrees:45,
  highPositionResidualMeters:4,highInputConflict:0.6,
  minimumSpeedMps:0.5,minimumEpisodeSeconds:0,
  maximumEpisodes:192
});
export type KinematicFlag =
  'acceleration-spike'|'jerk-spike'|'yaw-spike'|'heading-motion-divergence'|
  'position-velocity-residual'|'opposed-pedals'|'contact-confidence';
export interface KinematicInterval {
  readonly slot:Slot;
  readonly firstIndex:number;
  readonly lastIndex:number;
  readonly firstSource:bigint;
  readonly lastSource:bigint;
  readonly startSeconds:number;
  readonly endSeconds:number;
  readonly dt:number;
  readonly sourceStep:number;
  readonly sourceContinuous:boolean;
  readonly eligibleForDerivatives:boolean;
  readonly firstSpeedMps:number;
  readonly lastSpeedMps:number;
  readonly measuredDisplacementMeters:number;
  readonly integratedVelocityDistanceMeters:number;
  readonly positionVelocityResidualMeters:number|null;
  readonly velocityAccelerationMps2:number|null;
  /** Difference of adjacent interval accelerations / midpoint dt (m/s³). */
  readonly jerkMps3:number|null;
  readonly accelerationX:number|null;
  readonly accelerationY:number|null;
  readonly accelerationZ:number|null;
  readonly longitudinalAccelerationMps2:number|null;
  readonly lateralAccelerationMps2:number|null;
  readonly headingChangeDegrees:number|null;
  readonly yawDegreesPerSecond:number|null;
  readonly lastMotionHeadingDegrees:number|null;
  readonly lastSlipDegrees:number|null;
  readonly inputConflict:number;
  readonly minimumRoadConfidence:number;
  readonly flags:readonly KinematicFlag[];
  readonly sourceOnly:true;
  readonly provesVehicleFault:false;
}
export interface KinematicEpisode {
  readonly slot:Slot;
  readonly kind:KinematicFlag;
  readonly startSeconds:number;
  readonly endSeconds:number;
  readonly firstSource:bigint;
  readonly lastSource:bigint;
  readonly observedIntervals:number;
  readonly peakMetric:number;
  readonly observedDurationSeconds:number;
  readonly containsMissingFrames:false;
  readonly advisoryOnly:true;
}
export interface KinematicCarSummary {
  readonly slot:Slot;
  readonly observedIntervals:number;
  readonly eligibleIntervals:number;
  readonly gapIntervals:number;
  readonly timeObservedSeconds:number;
  readonly timeEligibleSeconds:number;
  readonly pathDistanceMeters:number;
  readonly integratedVelocityMeters:number;
  readonly maximumSpeedMps:number;
  readonly meanSpeedMps:number;
  readonly peakAccelerationMps2:number;
  readonly peakJerkMps3:number;
  readonly peakYawDegreesPerSecond:number;
  readonly peakPositionResidualMeters:number;
  readonly peakSlipDegrees:number;
  readonly flagCounts:Readonly<Record<KinematicFlag,number>>;
  readonly sourceOnly:true;
}
export interface KinematicReport {
  readonly identity:string;
  readonly settings:KinematicSettings;
  readonly cars:readonly KinematicCarSummary[];
  readonly intervals:readonly KinematicInterval[];
  readonly episodes:readonly KinematicEpisode[];
  readonly sampledIntervals:number;
  readonly derivativeEligibleIntervals:number;
  readonly gaps:number;
  readonly sourceOnly:true;
  readonly affectsGame:false;
  readonly officialPhysicsVerdict:false;
}
const FLAG_KEYS:readonly KinematicFlag[]=[
  'acceleration-spike','jerk-spike','yaw-spike','heading-motion-divergence',
  'position-velocity-residual','opposed-pedals','contact-confidence'
];
function emptyCounts():Record<KinematicFlag,number> {
  return {
    'acceleration-spike':0,'jerk-spike':0,'yaw-spike':0,
    'heading-motion-divergence':0,'position-velocity-residual':0,
    'opposed-pedals':0,'contact-confidence':0
  };
}
export function validKinematicSettings(value:KinematicSettings):boolean {
  return Object.values(value).every(finite)&&
    Number.isInteger(value.maximumSourceStep)&&value.maximumSourceStep>=1&&
    value.maximumSourceStep<=8&&
    value.maximumSampleSeconds>0&&value.maximumSampleSeconds<=0.1&&
    value.highAccelerationMps2>=0.1&&value.highAccelerationMps2<=200&&
    value.highJerkMps3>=1&&value.highJerkMps3<=10000&&
    value.highYawDegreesPerSecond>=1&&value.highYawDegreesPerSecond<=3600&&
    value.highSlipDegrees>=1&&value.highSlipDegrees<=180&&
    value.highPositionResidualMeters>=0.1&&value.highPositionResidualMeters<=1000&&
    value.highInputConflict>0&&value.highInputConflict<=1&&
    value.minimumSpeedMps>=0&&value.minimumSpeedMps<=100&&
    value.minimumEpisodeSeconds>=0&&value.minimumEpisodeSeconds<=30&&
    Number.isInteger(value.maximumEpisodes)&&value.maximumEpisodes>=1&&
    value.maximumEpisodes<=1024;
}
function speed(v:Vec3):number {return Math.hypot(v.x,v.y,v.z)/100;}
function velocityDiff(a:Vec3,b:Vec3,dt:number):Vec3 {
  return {x:(b.x-a.x)/100/dt,y:(b.y-a.y)/100/dt,z:(b.z-a.z)/100/dt};
}
function magnitude(v:Vec3):number {return Math.hypot(v.x,v.y,v.z);}
function wrapRadians(a:number):number {
  const tau=2*Math.PI;
  const result=((a+Math.PI)%tau+tau)%tau-Math.PI;
  return result===-Math.PI&&a>0?Math.PI:result;
}
function angleDegrees(a:number):number {return a*180/Math.PI;}
function motionHeading(v:Vec3):number {
  return Math.atan2(v.y,v.x);
}
function positionDisplacement(a:Vec3,b:Vec3):number {
  return Math.hypot(b.x-a.x,b.y-a.y,b.z-a.z)/100;
}
function integratedDisplacement(a:Vec3,b:Vec3,dt:number):number {
  return Math.hypot((a.x+b.x)*dt/200,(a.y+b.y)*dt/200,(a.z+b.z)*dt/200);
}
function positionResidual(a:Frame,b:Frame,slot:Slot,dt:number):number {
  const p=a.cars[slot].position,q=b.cars[slot].position;
  const va=a.cars[slot].velocity,vb=b.cars[slot].velocity;
  return Math.hypot((q.x-p.x)-(va.x+vb.x)*dt/2,
    (q.y-p.y)-(va.y+vb.y)*dt/2,
    (q.z-p.z)-(va.z+vb.z)*dt/2)/100;
}
function inputOverlap(frame:Frame,slot:Slot):number {
  const car=frame.cars[slot];
  return Math.min(car.throttle,car.brake);
}
function buildInterval(a:Frame,b:Frame,slot:Slot,index:number,
  settings:KinematicSettings):KinematicInterval {
  const dt=b.activeSeconds-a.activeSeconds;
  const step=Number(b.sourceFrame-a.sourceFrame);
  // Source continuity is an invariant, not a configurable relaxation.
  // Never estimate derivatives across a missing source frame, even when
  // a caller supplies a permissive maximumSourceStep review setting.
  const eligible=step===1&&step<=settings.maximumSourceStep&&dt>0&&
    dt<=settings.maximumSampleSeconds+1e-8;
  const ca=a.cars[slot],cb=b.cars[slot],p=ca.position,q=cb.position;
  const dx=positionDisplacement(p,q);
  const integrated=integratedDisplacement(ca.velocity,cb.velocity,dt);
  const overlap=Math.max(inputOverlap(a,slot),inputOverlap(b,slot));
  const confidence=Math.min(ca.roadConfidence,cb.roadConfidence);
  const f:KinematicFlag[]=[];
  const vs=speed(ca.velocity),ve=speed(cb.velocity);
  let acceleration:Vec3|null=null,accelerationSize:number|null=null,
    longitudinal:number|null=null,lateral:number|null=null;
  let headingDelta:number|null=null,yaw:number|null=null,
    lastHeading:number|null=null,slip:number|null=null,residual:number|null=null;
  if(eligible) {
    acceleration=velocityDiff(ca.velocity,cb.velocity,dt);
    accelerationSize=magnitude(acceleration);
    const forward={x:Math.cos(cb.heading),y:Math.sin(cb.heading)};
    longitudinal=acceleration.x*forward.x+acceleration.y*forward.y;
    lateral=-acceleration.x*forward.y+acceleration.y*forward.x;
    headingDelta=angleDegrees(wrapRadians(cb.heading-ca.heading));
    yaw=headingDelta/dt;
    residual=positionResidual(a,b,slot,dt);
    if(ve>=settings.minimumSpeedMps) {
      lastHeading=angleDegrees(motionHeading(cb.velocity));
      slip=angleDegrees(wrapRadians(motionHeading(cb.velocity)-cb.heading));
    }
    if(accelerationSize>settings.highAccelerationMps2)
      f.push('acceleration-spike');
    if(Math.abs(yaw)>settings.highYawDegreesPerSecond)
      f.push('yaw-spike');
    if(slip!==null&&Math.abs(slip)>settings.highSlipDegrees)
      f.push('heading-motion-divergence');
    if(residual>settings.highPositionResidualMeters)
      f.push('position-velocity-residual');
  }
  if(overlap>=settings.highInputConflict)f.push('opposed-pedals');
  if(confidence<0.85)f.push('contact-confidence');
  return {slot,firstIndex:index-1,lastIndex:index,
    firstSource:a.sourceFrame,lastSource:b.sourceFrame,
    startSeconds:a.activeSeconds,endSeconds:b.activeSeconds,
    dt,sourceStep:step,sourceContinuous:step===1,eligibleForDerivatives:eligible,
    firstSpeedMps:vs,lastSpeedMps:ve,
    measuredDisplacementMeters:dx,integratedVelocityDistanceMeters:integrated,
    positionVelocityResidualMeters:residual,
    velocityAccelerationMps2:accelerationSize,jerkMps3:null,
    accelerationX:acceleration?.x??null,
    accelerationY:acceleration?.y??null,
    accelerationZ:acceleration?.z??null,
    longitudinalAccelerationMps2:longitudinal,
    lateralAccelerationMps2:lateral,headingChangeDegrees:headingDelta,
    yawDegreesPerSecond:yaw,lastMotionHeadingDegrees:lastHeading,
    lastSlipDegrees:slip,inputConflict:overlap,
    minimumRoadConfidence:confidence,flags:f,
    sourceOnly:true,provesVehicleFault:false};
}
function withJerk(intervals:readonly KinematicInterval[],
  settings:KinematicSettings):KinematicInterval[] {
  const revised:KinematicInterval[]=[];
  for(let i=0;i<intervals.length;i++) {
    const now=intervals[i];
    const before=i>0?intervals[i-1]:null;
    const canMeasure=before!==null&&before.eligibleForDerivatives&&
      now.eligibleForDerivatives&&before.lastSource===now.firstSource&&
      now.firstIndex===before.lastIndex&&
      before.accelerationX!==null&&now.accelerationX!==null;
    if(!canMeasure){revised.push(now);continue;}
    // A finite difference of successive interval accelerations is an
    // observed jerk proxy. There is no engine-integrator provenance here.
    const dt=(before!.dt+now.dt)/2;
    const jerk=Math.hypot(now.accelerationX!-before!.accelerationX!,
      now.accelerationY!-before!.accelerationY!,
      now.accelerationZ!-before!.accelerationZ!)/dt;
    revised.push({...now,jerkMps3:jerk,
      flags:jerk>settings.highJerkMps3
        ? [...now.flags,'jerk-spike'] : now.flags});
  }
  return revised;
}
/**
 * The cap applies to the earliest global events, not to the first slots
 * processed. A max-heap retains only K episodes in O(log K) per candidate.
 * Source evidence can be arbitrarily interleaved; ordering never implies
 * gameplay authority or extrapolation over a missing capture frame.
 */
function compareKinematicEpisodes(a:KinematicEpisode,b:KinematicEpisode):number {
  const clock=a.startSeconds-b.startSeconds;
  if(clock!==0)return clock;
  if(a.slot!==b.slot)return a.slot-b.slot;
  const kind=a.kind.localeCompare(b.kind);
  if(kind!==0)return kind;
  if(a.firstSource!==b.firstSource)
    return a.firstSource<b.firstSource?-1:1;
  if(a.lastSource!==b.lastSource)
    return a.lastSource<b.lastSource?-1:1;
  return a.endSeconds-b.endSeconds;
}
function retainEarliestEpisode(heap:KinematicEpisode[],
  candidate:KinematicEpisode,capacity:number):void {
  if(heap.length<capacity) {
    heap.push(candidate);
    let child=heap.length-1;
    while(child>0) {
      const parent=(child-1)>>1;
      if(compareKinematicEpisodes(heap[parent],heap[child])>=0)break;
      [heap[parent],heap[child]]=[heap[child],heap[parent]];
      child=parent;
    }
    return;
  }
  if(compareKinematicEpisodes(candidate,heap[0])>=0)return;
  heap[0]=candidate;
  let index=0;
  while(true) {
    const left=index*2+1,right=left+1;
    let latest=index;
    if(left<heap.length&&
      compareKinematicEpisodes(heap[left],heap[latest])>0)latest=left;
    if(right<heap.length&&
      compareKinematicEpisodes(heap[right],heap[latest])>0)latest=right;
    if(latest===index)return;
    [heap[index],heap[latest]]=[heap[latest],heap[index]];
    index=latest;
  }
}
/** Only neighboring source intervals of the same car form an episode. */
export function groupKinematicEpisodes(intervals:readonly KinematicInterval[],
  settings:KinematicSettings=DEFAULT_KINEMATIC_SETTINGS):readonly KinematicEpisode[] {
  if(!validKinematicSettings(settings))throw new RangeError('Invalid kinematic settings');
  const result:KinematicEpisode[]=[];
  for(let s=0;s<CAR_COUNT;s++)for(const kind of FLAG_KEYS) {
    let run:KinematicInterval[]=[];
    const flush=()=>{
      if(!run.length)return;
      const first=run[0],last=run[run.length-1];
      const duration=last.endSeconds-first.startSeconds;
      if(duration>=settings.minimumEpisodeSeconds) {
        const metric=(i:KinematicInterval):number=>{
          switch(kind) {
            case 'acceleration-spike':return i.velocityAccelerationMps2??0;
            case 'jerk-spike':return i.jerkMps3??0;
            case 'yaw-spike':return Math.abs(i.yawDegreesPerSecond??0);
            case 'heading-motion-divergence':return Math.abs(i.lastSlipDegrees??0);
            case 'position-velocity-residual':return i.positionVelocityResidualMeters??0;
            case 'opposed-pedals':return i.inputConflict;
            case 'contact-confidence':return 1-i.minimumRoadConfidence;
          }
        };
        retainEarliestEpisode(result,{
          slot:s as Slot,kind,startSeconds:first.startSeconds,
          endSeconds:last.endSeconds,firstSource:first.firstSource,
          lastSource:last.lastSource,observedIntervals:run.length,
          peakMetric:Math.max(...run.map(metric)),observedDurationSeconds:duration,
          containsMissingFrames:false,advisoryOnly:true
        },settings.maximumEpisodes);
      }
      run=[];
    };
    for(const i of intervals) {
      if(i.slot!==s)continue;
      const valid=i.flags.includes(kind)&&i.sourceContinuous&&i.eligibleForDerivatives;
      const contiguous=run.length>0&&run[run.length-1].lastSource===i.firstSource;
      if(!valid){flush();continue;}
      if(!contiguous)flush();
      run.push(i);
    }
    flush();
  }
  return result.sort(compareKinematicEpisodes);
}
export function analyzeKinematics(timeline:ReplayTimeline,
  settings:KinematicSettings=DEFAULT_KINEMATIC_SETTINGS):KinematicReport {
  if(!validKinematicSettings(settings))throw new RangeError('Invalid kinematic settings');
  const raw:KinematicInterval[]=[];
  for(let index=1;index<timeline.frames.length;index++) {
    const a=timeline.frames[index-1],b=timeline.frames[index];
    for(let slot=0;slot<CAR_COUNT;slot++)
      raw.push(buildInterval(a,b,slot as Slot,index,settings));
  }
  // Processing is slot-major for consecutive-acceleration comparison;
  // the result is returned time-major for review navigation.
  const bySlot:KinematicInterval[]=[];
  for(let slot=0;slot<CAR_COUNT;slot++)
    bySlot.push(...withJerk(raw.filter(i=>i.slot===slot),settings));
  const intervals=bySlot.sort((a,b)=>a.lastIndex-b.lastIndex||a.slot-b.slot);
  const summaries:KinematicCarSummary[]=[];
  for(let slot=0;slot<CAR_COUNT;slot++) {
    const own=intervals.filter(i=>i.slot===slot);
    const qualified=own.filter(i=>i.eligibleForDerivatives);
    const count=emptyCounts();
    for(const i of own)for(const flag of i.flags)count[flag]++;
    const peak=(read:(i:KinematicInterval)=>number)=>
      qualified.reduce((best,i)=>Math.max(best,read(i)),0);
    const speedMean=timeline.frames.reduce((sum,f)=>sum+
      speed(f.cars[slot].velocity),0)/timeline.frames.length;
    const peaks=timeline.frames.reduce((best,f)=>
      Math.max(best,speed(f.cars[slot].velocity)),0);
    const maxJerk=peak(i=>i.jerkMps3??0);
    summaries.push({slot:slot as Slot,
      observedIntervals:own.length,eligibleIntervals:qualified.length,
      gapIntervals:own.filter(i=>!i.sourceContinuous).length,
      timeObservedSeconds:own.reduce((sum,i)=>sum+i.dt,0),
      timeEligibleSeconds:qualified.reduce((sum,i)=>sum+i.dt,0),
      pathDistanceMeters:own.reduce((sum,i)=>sum+i.measuredDisplacementMeters,0),
      integratedVelocityMeters:qualified.reduce((sum,i)=>sum+i.integratedVelocityDistanceMeters,0),
      maximumSpeedMps:peaks,meanSpeedMps:speedMean,
      peakAccelerationMps2:peak(i=>i.velocityAccelerationMps2??0),
      peakJerkMps3:maxJerk,
      peakYawDegreesPerSecond:peak(i=>Math.abs(i.yawDegreesPerSecond??0)),
      peakPositionResidualMeters:peak(i=>i.positionVelocityResidualMeters??0),
      peakSlipDegrees:peak(i=>Math.abs(i.lastSlipDegrees??0)),
      flagCounts:count,sourceOnly:true});
  }
  // Review preferences must not be mutable through a caller-owned object.
  return {identity:timeline.identity,settings:Object.freeze({...settings}),
    cars:summaries,intervals,
    episodes:groupKinematicEpisodes(intervals,settings),
    sampledIntervals:timeline.size-1,
    derivativeEligibleIntervals:intervals.filter(i=>i.eligibleForDerivatives).length/CAR_COUNT,
    gaps:timeline.sourceGaps,sourceOnly:true,affectsGame:false,
    officialPhysicsVerdict:false};
}
/** Index windows are bounded; they never synthesize missing interval evidence. */
export function kinematicWindow(report:KinematicReport,slot:Slot,
  start:number,end:number):readonly KinematicInterval[] {
  if(!Number.isInteger(slot)||slot<0||slot>=CAR_COUNT||
    !finite(start)||!finite(end)||start>end)
    throw new RangeError('Invalid kinematic window');
  return report.intervals.filter(i=>i.slot===slot&&
    i.startSeconds>=start&&i.endSeconds<=end);
}
export function kinematicSummaryLines(report:KinematicReport):readonly string[] {
  const lines=[
    String(report.sampledIntervals)+' observed source intervals; '+
      String(report.derivativeEligibleIntervals)+' continuous intervals suitable for finite differences.',
    String(report.gaps)+' capture source gaps. Source-only analysis; no Unreal gameplay certification.'
  ];
  for(const car of report.cars)lines.push('Car '+String(car.slot+1)+': '+
    car.maximumSpeedMps.toFixed(2)+' m/s peak, '+
    car.peakAccelerationMps2.toFixed(2)+' m/s² observed acceleration peak, '+
    car.peakPositionResidualMeters.toFixed(2)+' m displacement residual peak.');
  return lines;
}
export function kinematicIssueCount(report:KinematicReport):number {
  return report.cars.reduce((total,car)=>total+
    Object.values(car.flagCounts).reduce((sum,n)=>sum+n,0),0);
}
