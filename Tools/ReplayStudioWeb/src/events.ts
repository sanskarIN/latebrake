import {CAR_COUNT,speedKmh,distance3,finite,
  type Frame,type Slot,type TimeWindow} from './domain.js';
import {ReplayTimeline} from './timeline.js';

/** All markers are advisory. No marker can indicate an actual penalty or collision. */
export type EventKind='brake-start'|'brake-end'|'sharp-steer'|'low-road-evidence'|
  'acceleration'|'nearby-traffic'|'source-gap'|'stopped'|'resume';
export interface ReplayEvent {
  readonly id:string;readonly kind:EventKind;readonly time:number;
  readonly sourceFrame:bigint;readonly slot:Slot;readonly other:Slot|null;
  readonly value:number;readonly summary:string;readonly advisoryOnly:true;
  readonly affectsGame:false;readonly officialViolation:false;
}
export interface DetectorThresholds {
  readonly brakeOn:number;readonly brakeOff:number;
  readonly sharpSteer:number;readonly lowRoad:number;
  readonly nearTrafficMeters:number;readonly stoppedKmh:number;
  readonly accelerationKmhDelta:number;readonly minGapSeconds:number;
}
export const DEFAULT_THRESHOLDS:DetectorThresholds={
  brakeOn:0.35,brakeOff:0.1,sharpSteer:0.75,lowRoad:0.9,
  nearTrafficMeters:12,stoppedKmh:3,accelerationKmhDelta:6,minGapSeconds:0.25
};
const EVENT_NAMES:Readonly<Record<EventKind,string>>={
  'brake-start':'Brake applied','brake-end':'Brake released','sharp-steer':'Sharp steering',
  'low-road-evidence':'Lower road confidence','acceleration':'Rapid speed increase',
  'nearby-traffic':'Close observed cars','source-gap':'Source-frame gap',
  'stopped':'Very low speed','resume':'Movement resumed'
};
export function eventName(kind:EventKind):string {return EVENT_NAMES[kind];}
export function validThresholds(t:DetectorThresholds):boolean {
  return Object.values(t).every(finite) &&t.brakeOn>t.brakeOff &&t.brakeOn<=1 &&
    t.brakeOff>=0&&t.sharpSteer>0&&t.sharpSteer<=1&&t.lowRoad>=0.8&&
    t.lowRoad<=1&&t.nearTrafficMeters>0&&t.nearTrafficMeters<=200&&
    t.stoppedKmh>=0&&t.stoppedKmh<=30&&t.accelerationKmhDelta>0&&
    t.accelerationKmhDelta<=300&&t.minGapSeconds>=0&&t.minGapSeconds<=10;
}
interface DetectorState {
  braking:boolean;
  sharp:boolean;
  road:boolean;
  stopped:boolean;
  lastSpeed:number;
  lastKindTime:Map<EventKind,number>;
}
export interface EventFilter {
  readonly slots?:readonly Slot[];
  readonly kinds?:readonly EventKind[];
  readonly after?:number;
  readonly before?:number;
  readonly query?:string;
}
export function detectReplayEvents(timeline:ReplayTimeline,
  thresholds:DetectorThresholds=DEFAULT_THRESHOLDS,maximum=4096):readonly ReplayEvent[] {
  if(!validThresholds(thresholds))throw new RangeError('Invalid event thresholds');
  if(!Number.isInteger(maximum)||maximum<1||maximum>10000)
    throw new RangeError('Invalid event capacity');
  const events:ReplayEvent[]=[];
  const states:Array<DetectorState>=Array.from({length:CAR_COUNT},()=>({
    braking:false,sharp:false,road:false,stopped:false,lastSpeed:0,lastKindTime:new Map()
  }));
  const push=(frame:Frame,kind:EventKind,slot:Slot,value:number,other:Slot|null=null)=>{
    if(events.length>=maximum)return;
    const state=states[slot],last=state.lastKindTime.get(kind);
    if(last!==undefined &&frame.activeSeconds-last<thresholds.minGapSeconds)return;
    state.lastKindTime.set(kind,frame.activeSeconds);
    const id=`${frame.sourceFrame}-${slot}-${kind}-${other??'n'}`;
    events.push({id,kind,time:frame.activeSeconds,sourceFrame:frame.sourceFrame,slot,
      other,value,summary:EVENT_NAMES[kind],advisoryOnly:true,affectsGame:false,
      officialViolation:false});
  };
  for(let i=0;i<timeline.size;i++) {
    const frame=timeline.frames[i],previous=i?timeline.frames[i-1]:null;
    for(let slot=0;slot<CAR_COUNT;slot++) {
      const s=slot as Slot,car=frame.cars[slot],state=states[s],speed=speedKmh(car);
      if(previous &&frame.sourceFrame-previous.sourceFrame>1n)
        push(frame,'source-gap',s,Number(frame.sourceFrame-previous.sourceFrame-1n));
      if(!state.braking &&car.brake>=thresholds.brakeOn) {
        state.braking=true;push(frame,'brake-start',s,car.brake);
      } else if(state.braking &&car.brake<=thresholds.brakeOff) {
        state.braking=false;push(frame,'brake-end',s,car.brake);
      }
      const sharp=Math.abs(car.steering)>=thresholds.sharpSteer;
      if(sharp&&!state.sharp)push(frame,'sharp-steer',s,car.steering);
      state.sharp=sharp;
      const weak=car.roadConfidence<thresholds.lowRoad;
      if(weak&&!state.road)push(frame,'low-road-evidence',s,car.roadConfidence);
      state.road=weak;
      const stopped=speed<=thresholds.stoppedKmh;
      if(stopped&&!state.stopped)push(frame,'stopped',s,speed);
      if(!stopped&&state.stopped)push(frame,'resume',s,speed);
      state.stopped=stopped;
      if(previous &&speed-state.lastSpeed>=thresholds.accelerationKmhDelta)
        push(frame,'acceleration',s,speed-state.lastSpeed);
      state.lastSpeed=speed;
    }
    // Pair evidence is processed once per pair, never a double-counted ranking.
    for(let a=0;a<CAR_COUNT;a++)for(let b=a+1;b<CAR_COUNT;b++) {
      const distance=distance3(frame.cars[a].position,frame.cars[b].position)/100;
      const close=distance<=thresholds.nearTrafficMeters;
      const earlier=previous?distance3(previous.cars[a].position,previous.cars[b].position)/100:Infinity;
      if(close &&earlier>thresholds.nearTrafficMeters)
        push(frame,'nearby-traffic',a as Slot,distance,b as Slot);
    }
    if(events.length>=maximum)break;
  }
  return events;
}
export function filterEvents(events:readonly ReplayEvent[],filter:EventFilter):readonly ReplayEvent[] {
  const text=filter.query?.trim().toLocaleLowerCase()??'';
  return events.filter(e=>
    (!filter.slots||filter.slots.includes(e.slot))&&
    (!filter.kinds||filter.kinds.includes(e.kind))&&
    (filter.after===undefined||e.time>=filter.after)&&
    (filter.before===undefined||e.time<=filter.before)&&
    (!text||`${e.summary} ${e.kind} ${e.slot+1}`.toLowerCase().includes(text)));
}
export function eventsInWindow(events:readonly ReplayEvent[],range:TimeWindow):readonly ReplayEvent[] {
  return events.filter(e=>e.time>=range.start&&e.time<=range.end);
}
export function countByKind(events:readonly ReplayEvent[]):ReadonlyMap<EventKind,number> {
  const count=new Map<EventKind,number>();
  for(const event of events)count.set(event.kind,(count.get(event.kind)??0)+1);
  return count;
}
export function nearestEvent(events:readonly ReplayEvent[],seconds:number,
  direction:-1|1):ReplayEvent|null {
  if(!finite(seconds))return null;
  let best:ReplayEvent|null=null;
  for(const event of events) {
    if(direction>0&&event.time<=seconds||direction<0&&event.time>=seconds)continue;
    if(!best || (direction>0?event.time<best.time:event.time>best.time))best=event;
  }
  return best;
}
