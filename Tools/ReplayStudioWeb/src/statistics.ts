import {CAR_COUNT,EPS,clamp,finite,distance3,dot3,length3,speedKmh,validSlot,
  type CarSample,type Point2,type Slot,type TimeWindow} from './domain.js';
import {ReplayTimeline,normalizeRange} from './timeline.js';

export interface ScalarStats {
  readonly count:number;
  readonly minimum:number;
  readonly maximum:number;
  readonly mean:number;
  readonly deviation:number;
}
/** Stable online statistics, avoiding large intermediate arrays and overflow-prone E[X²]. */
export class RunningStats {
  private n=0;private meanValue=0;private squared=0;
  private min=Infinity;private max=-Infinity;
  add(value:number):void {
    if(!finite(value))return;
    this.n++;
    const delta=value-this.meanValue;
    this.meanValue+=delta/this.n;
    this.squared+=delta*(value-this.meanValue);
    this.min=Math.min(this.min,value);this.max=Math.max(this.max,value);
  }
  snapshot():ScalarStats {
    return {count:this.n,minimum:this.n?this.min:0,maximum:this.n?this.max:0,
      mean:this.n?this.meanValue:0,deviation:this.n>1?Math.sqrt(Math.max(0,this.squared/(this.n-1))):0};
  }
}
export interface DrivingStats {
  readonly slot:Slot;
  readonly samples:number;
  readonly seconds:number;
  readonly pathMeters:number;
  readonly speedKmh:ScalarStats;
  readonly throttle:ScalarStats;
  readonly brake:ScalarStats;
  readonly steering:ScalarStats;
  readonly roadConfidence:ScalarStats;
  readonly peakAbsSteering:number;
  readonly brakingSeconds:number;
  readonly throttleSeconds:number;
  readonly steeringSeconds:number;
  readonly stoppedSeconds:number;
  readonly acceleration:ScalarStats;
  readonly accelerationPeaks:{forward:number;braking:number;lateral:number};
  readonly speedChangeKmh:number;
  readonly distanceVsDisplacement:number;
  readonly sourceOnly:true;
}
export interface ProximityStats {
  readonly a:Slot;readonly b:Slot;
  readonly minimumMeters:number;readonly meanMeters:number;
  readonly nearSeconds:number;readonly closingSeconds:number;
  readonly nearestSourceFrame:bigint;
  readonly counts:number;readonly nearThresholdMeters:number;
  readonly collisionVerdict:false;
}
export interface SessionStats {
  readonly valid:true;
  readonly sourceOnly:true;
  readonly frames:number;
  readonly durationSeconds:number;
  readonly sourceGaps:number;
  readonly cars:readonly DrivingStats[];
  readonly pairs:readonly ProximityStats[];
  readonly nearPairCount:number;
  readonly officialRankingKnown:false;
}
export function computeDrivingStats(timeline:ReplayTimeline,slot:Slot,range?:TimeWindow):DrivingStats {
  if(!validSlot(slot))throw new RangeError('Invalid car slot');
  const normalized=range?normalizeRange(timeline,range):timeline.range;
  const indexRange=normalized?timeline.window(normalized.start,normalized.end):null;
  if(!indexRange)throw new RangeError('No recorded frames in requested window');
  const frames=timeline.frames.slice(indexRange.from,indexRange.to);
  const speeds=new RunningStats(),throttles=new RunningStats(),brakes=new RunningStats(),
    steerings=new RunningStats(),roads=new RunningStats(),accelerations=new RunningStats();
  let distance=0,brakingSeconds=0,throttleSeconds=0,steeringSeconds=0,
    stoppedSeconds=0,peakSteering=0,positivePeak=0,brakePeak=0,lateralPeak=0;
  for(let i=0;i<frames.length;i++) {
    const frame=frames[i],car=frame.cars[slot],previous=i?frames[i-1].cars[slot]:null;
    const dt=i?frame.activeSeconds-frames[i-1].activeSeconds:frame.deltaSeconds;
    const speed=speedKmh(car);
    speeds.add(speed);throttles.add(car.throttle);brakes.add(car.brake);
    steerings.add(car.steering);roads.add(car.roadConfidence);
    peakSteering=Math.max(peakSteering,Math.abs(car.steering));
    if(car.brake>=0.20)brakingSeconds+=dt;
    if(car.throttle>=0.20)throttleSeconds+=dt;
    if(Math.abs(car.steering)>=0.20)steeringSeconds+=dt;
    if(speed<=5)stoppedSeconds+=dt;
    if(previous) {
      const moved=distance3(previous.position,car.position);
      distance+=moved/100;
      // A sample-to-sample acceleration estimate, not tire grip or real G-force.
      const velocityDelta={x:car.velocity.x-previous.velocity.x,
        y:car.velocity.y-previous.velocity.y,z:car.velocity.z-previous.velocity.z};
      const acceleration=length3(velocityDelta)/dt/100;
      accelerations.add(acceleration);
      const front={x:Math.cos(previous.heading),y:Math.sin(previous.heading),z:0};
      const forward=dot3(velocityDelta,front)/dt/100;
      const sideways=(-velocityDelta.x*front.y+velocityDelta.y*front.x)/dt/100;
      if(finite(forward)) {
        positivePeak=Math.max(positivePeak,forward);
        brakePeak=Math.min(brakePeak,forward);
      }
      if(finite(sideways))lateralPeak=Math.max(lateralPeak,Math.abs(sideways));
    }
  }
  const first=frames[0].cars[slot],last=frames[frames.length-1].cars[slot];
  const displacement=distance3(first.position,last.position)/100;
  return {slot,samples:frames.length,seconds:frames.length>1?
    frames[frames.length-1].activeSeconds-frames[0].activeSeconds:0,
    pathMeters:distance,speedKmh:speeds.snapshot(),throttle:throttles.snapshot(),
    brake:brakes.snapshot(),steering:steerings.snapshot(),roadConfidence:roads.snapshot(),
    peakAbsSteering:peakSteering,brakingSeconds,throttleSeconds,steeringSeconds,
    stoppedSeconds,acceleration:accelerations.snapshot(),
    accelerationPeaks:{forward:positivePeak,braking:brakePeak,lateral:lateralPeak},
    speedChangeKmh:speedKmh(last)-speedKmh(first),
    distanceVsDisplacement:displacement>EPS?Math.max(1,distance/displacement):1,sourceOnly:true};
}
export function computeProximity(timeline:ReplayTimeline,a:Slot,b:Slot,nearMeters=15,
  range?:TimeWindow):ProximityStats {
  if(!validSlot(a)||!validSlot(b)||a===b||!finite(nearMeters)||nearMeters<=0)
    throw new RangeError('Invalid proximity request');
  const normalized=range?normalizeRange(timeline,range):timeline.range;
  const indices=normalized?timeline.window(normalized.start,normalized.end):null;
  if(!indices)throw new RangeError('No source samples in time range');
  let min=Infinity,nearest=0n,count=0,sum=0,nearSeconds=0,closingSeconds=0;
  let lastGap=Infinity;
  for(let i=indices.from;i<indices.to;i++) {
    const frame=timeline.frames[i];
    const gap=distance3(frame.cars[a].position,frame.cars[b].position)/100;
    const dt=i>indices.from?frame.activeSeconds-timeline.frames[i-1].activeSeconds:
      frame.deltaSeconds;
    count++;sum+=gap;
    if(gap<min) {min=gap;nearest=frame.sourceFrame;}
    if(gap<=nearMeters)nearSeconds+=dt;
    if(lastGap<Infinity&&gap<lastGap)closingSeconds+=dt;
    lastGap=gap;
  }
  return {a,b,minimumMeters:min,meanMeters:count?sum/count:0,nearSeconds,
    closingSeconds,nearestSourceFrame:nearest,counts:count,nearThresholdMeters:nearMeters,
    collisionVerdict:false};
}
export function analyzeSession(timeline:ReplayTimeline,range?:TimeWindow):SessionStats {
  const cars:Array<DrivingStats>=[];
  const pairs:Array<ProximityStats>=[];
  for(let slot=0;slot<CAR_COUNT;slot++)cars.push(computeDrivingStats(timeline,slot as Slot,range));
  for(let a=0;a<CAR_COUNT;a++)for(let b=a+1;b<CAR_COUNT;b++)
    pairs.push(computeProximity(timeline,a as Slot,b as Slot,15,range));
  return {valid:true,sourceOnly:true,frames:timeline.size,
    durationSeconds:range?Math.max(0,range.end-range.start):timeline.duration,
    sourceGaps:timeline.sourceGaps,cars,pairs,
    nearPairCount:pairs.filter(p=>p.nearSeconds>0).length,officialRankingKnown:false};
}
/** Moving time is estimated from observed chassis speeds only, not an authoritative timer. */
export function measuredMovingSeconds(timeline:ReplayTimeline,slot:Slot,minKmh=5):number {
  if(!validSlot(slot)||!finite(minKmh)||minKmh<0)return 0;
  let seconds=0;
  for(let i=1;i<timeline.size;i++)
    if(speedKmh(timeline.frames[i].cars[slot])>=minKmh)
      seconds+=timeline.frames[i].activeSeconds-timeline.frames[i-1].activeSeconds;
  return seconds;
}
export function estimateDistanceAlongVelocity(car:CarSample,seconds:number):Point2 {
  const dt=clamp(finite(seconds)?seconds:0,0,0.1);
  return {x:car.position.x+car.velocity.x*dt,y:car.position.y+car.velocity.y*dt};
}
