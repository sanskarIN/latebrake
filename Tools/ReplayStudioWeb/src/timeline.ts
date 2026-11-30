import {MAX_DELTA,EPS,MAX_FRAMES,HEADER_BYTES,FRAME_BYTES,ArchiveError,clamp01,
  interpolateHeading,interpolateNumber,interpolatePoint,finite,validCar,validFrame,
  validTransition,validRange,checksumLabel,
  type Archive,type AnalysisRange,type CarRoster,type Frame,type Observation,
  type CarSample,type Slot,type TimeWindow,validSlot} from './domain.js';

/**
 * Seal a private value copy of each imported frame. TypeScript readonly alone
 * is erased at runtime and must not be relied on for evidence integrity.
 */
function sealedFrame(frame:Frame):Frame {
  const cars=Object.freeze(frame.cars.map(car=>Object.freeze({...car,
    position:Object.freeze({...car.position}),
    velocity:Object.freeze({...car.velocity})}))) as unknown as CarRoster;
  return Object.freeze({...frame,cars});
}

/** A read-only chronology; no mutating reference to official gameplay exists. */
export class ReplayTimeline {
  readonly archive:Archive;
  readonly frames:readonly Frame[];
  readonly firstSeconds:number;
  readonly lastSeconds:number;
  readonly duration:number;
  readonly sourceGaps:number;
  readonly attempt:bigint;
  readonly revision:bigint;
  readonly identity:string;
  constructor(archive:Archive) {
    if(archive.frames.length<2||archive.frames.length>MAX_FRAMES)
      throw new ArchiveError('header','frame-count',12);
    // This class is exported and can be constructed without parseArchive().
    // Reject a forged caller-supplied Archive before it enters any reviewer,
    // even though the canonical binary parser already performs these checks.
    if(archive.imported!==true||archive.authoritative!==false||
      archive.header.version!==2||archive.header.flags!==1||
      archive.header.reserved!==0||archive.header.declaredFrames!==archive.frames.length)
      throw new ArchiveError('header','flags',16);
    if(archive.sizeBytes!==HEADER_BYTES+archive.frames.length*FRAME_BYTES+4||
      !Number.isInteger(archive.checksum)||archive.checksum<0||
      archive.checksum>0xffffffff)
      throw new ArchiveError('header','length',12);
    for(let index=0;index<archive.frames.length;index++) {
      const current=archive.frames[index],reason=validFrame(current);
      if(reason)throw new ArchiveError('frame',reason,
        HEADER_BYTES+index*FRAME_BYTES,index);
      if(index>0) {
        const previous=archive.frames[index-1];
        const transition=validTransition(previous,current);
        if(transition)throw new ArchiveError('transition',transition,
          HEADER_BYTES+index*FRAME_BYTES,index);
      }
    }
    const first=archive.frames[0],last=archive.frames[archive.frames.length-1];
    const identity=checksumLabel(archive.checksum)+'-'+archive.frames.length+
      '-'+first.sourceFrame.toString()+'-'+last.sourceFrame.toString();
    if(archive.identity!==identity)
      throw new ArchiveError('header','length',12);
    // Keep source evidence independent from the caller's mutable archive,
    // including all nested six-car position and velocity vectors.
    const frames=Object.freeze(archive.frames.map(sealedFrame));
    this.archive=Object.freeze({...archive,
      header:Object.freeze({...archive.header}),frames});
    this.frames=frames;
    this.firstSeconds=frames[0].activeSeconds;
    this.lastSeconds=frames[frames.length-1].activeSeconds;
    this.duration=this.lastSeconds-this.firstSeconds;
    this.attempt=frames[0].attempt;this.revision=frames[0].revision;
    this.identity=archive.identity;
    let gaps=0;
    for(let i=1;i<frames.length;i++)if(frames[i].sourceFrame-frames[i-1].sourceFrame>1n)gaps++;
    this.sourceGaps=gaps;
  }
  get size():number {return this.frames.length;}
  get range():TimeWindow {return {start:this.firstSeconds,end:this.lastSeconds};}
  at(index:number):Frame|null {return Number.isInteger(index)?this.frames[index]??null:null;}
  clampTime(seconds:number):number {
    return finite(seconds)?Math.max(this.firstSeconds,Math.min(seconds,this.lastSeconds)):this.firstSeconds;
  }
  /** Returns earliest frame at or after t. No fabricated values beyond evidence window. */
  lowerBound(seconds:number):number {
    if(!finite(seconds))return this.frames.length;
    let low=0,high=this.frames.length;
    while(low<high) {
      const mid=low+Math.floor((high-low)/2);
      if(this.frames[mid].activeSeconds<seconds-EPS)low=mid+1;else high=mid;
    }
    return low;
  }
  upperBound(seconds:number):number {
    if(!finite(seconds))return this.frames.length;
    let low=0,high=this.frames.length;
    while(low<high) {
      const mid=low+Math.floor((high-low)/2);
      if(this.frames[mid].activeSeconds<=seconds+EPS)low=mid+1;else high=mid;
    }
    return low;
  }
  sourceFrameIndex(id:bigint):number {
    if(id<=0n)return -1;
    let low=0,high=this.frames.length;
    while(low<high) {
      const mid=low+Math.floor((high-low)/2);
      if(this.frames[mid].sourceFrame<id)low=mid+1;else high=mid;
    }
    return low<this.frames.length&&this.frames[low].sourceFrame===id?low:-1;
  }
  window(start:number,end:number):AnalysisRange|null {
    if(!finite(start)||!finite(end)||start>end)return null;
    const from=this.lowerBound(start),to=this.upperBound(end);
    return to>from?{from,to}:null;
  }
  /** Snapshot is always observational. Exact samples never borrow previous car flags. */
  observe(seconds:number):Observation|null {
    if(!finite(seconds)||seconds<this.firstSeconds||seconds>this.lastSeconds)return null;
    const hi=this.lowerBound(seconds);
    if(hi>=this.frames.length)return null;
    const b=this.frames[hi];
    if(Math.abs(b.activeSeconds-seconds)<=EPS||hi===0)return exactObservation(b);
    const a=this.frames[hi-1];
    const dt=b.activeSeconds-a.activeSeconds;
    if(!finite(dt)||dt<=EPS||dt>MAX_DELTA+EPS)return null;
    const f=(seconds-a.activeSeconds)/dt;
    if(!finite(f)||f<0||f>1)return null;
    const cars=a.cars.map((before,i)=>interpolateCar(before,b.cars[i],f));
    if(cars.some(car=>!validCar(car)))return null;
    return {seconds,sourceA:a.sourceFrame,sourceB:b.sourceFrame,fraction:f,
      cars:cars as unknown as CarRoster,authenticated:false,collisionEvaluated:false};
  }
  nearestFrame(seconds:number):Frame|null {
    if(!finite(seconds))return null;
    const hi=this.lowerBound(seconds);
    if(hi===0)return this.frames[0];
    if(hi>=this.frames.length)return this.frames[this.frames.length-1];
    const a=this.frames[hi-1],b=this.frames[hi];
    return seconds-a.activeSeconds<=b.activeSeconds-seconds?a:b;
  }
  frameAtFraction(fraction:number):Frame|null {
    if(!finite(fraction)||fraction<0||fraction>1)return null;
    return this.nearestFrame(this.firstSeconds+this.duration*fraction);
  }
  step(current:number,direction:-1|1):number {
    const clamped=this.clampTime(current),idx=this.lowerBound(clamped);
    if(direction<0)return this.frames[Math.max(0,(idx>0&&this.frames[idx]?.activeSeconds===clamped?idx-1:idx-1))].activeSeconds;
    return this.frames[Math.min(this.frames.length-1,idx+(this.frames[idx]?.activeSeconds===clamped?1:0))].activeSeconds;
  }
  samplePath(slot:Slot,range?:AnalysisRange):readonly {time:number;x:number;y:number;frame:bigint}[] {
    if(!validSlot(slot))return [];
    const bounds=range??{from:0,to:this.frames.length};
    if(!validRange(bounds,this.frames.length))return [];
    const result:Array<{time:number;x:number;y:number;frame:bigint}>=[];
    for(let i=bounds.from;i<bounds.to;i++) {
      const f=this.frames[i],p=f.cars[slot].position;
      result.push({time:f.activeSeconds,x:p.x,y:p.y,frame:f.sourceFrame});
    }
    return result;
  }
}
export function interpolateCar(a:CarSample,b:CarSample,t:number):CarSample {
  if(a.actor!==b.actor)throw new Error('Cannot interpolate different physical actors');
  const f=clamp01(t);
  return {actor:a.actor,position:interpolatePoint(a.position,b.position,f),
    velocity:interpolatePoint(a.velocity,b.velocity,f),
    heading:interpolateHeading(a.heading,b.heading,f),
    steering:interpolateNumber(a.steering,b.steering,f),
    throttle:interpolateNumber(a.throttle,b.throttle,f),
    brake:interpolateNumber(a.brake,b.brake,f),
    roadConfidence:Math.min(a.roadConfidence,b.roadConfidence),
    physicalBodyObserved:true,roadContactObserved:true,engineClockRunning:true};
}
function exactObservation(f:Frame):Observation {
  return {seconds:f.activeSeconds,sourceA:f.sourceFrame,sourceB:f.sourceFrame,
    fraction:0,cars:f.cars,authenticated:false,collisionEvaluated:false};
}
export function relativeTime(timeline:ReplayTimeline,seconds:number):number {
  return timeline.clampTime(seconds)-timeline.firstSeconds;
}
export function absoluteTime(timeline:ReplayTimeline,elapsed:number):number {
  return timeline.clampTime(timeline.firstSeconds+(finite(elapsed)?elapsed:0));
}
export function normalizeRange(timeline:ReplayTimeline,range:TimeWindow):TimeWindow|null {
  const start=timeline.clampTime(range.start),end=timeline.clampTime(range.end);
  return finite(range.start)&&finite(range.end)&&end>start?{start,end}:null;
}
export function chronologicalFrames(timeline:ReplayTimeline,range:TimeWindow):readonly Frame[] {
  const valid=normalizeRange(timeline,range);
  if(!valid)return [];
  const indices=timeline.window(valid.start,valid.end);
  return indices?timeline.frames.slice(indices.from,indices.to):[];
}
