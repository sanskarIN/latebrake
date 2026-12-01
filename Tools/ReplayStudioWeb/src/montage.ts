import {clamp,finite,type Slot} from './domain.js';
import {ClipLibrary,type ReviewClip} from './clips.js';
import {ReplayTimeline} from './timeline.js';

export type MontageMode='idle'|'playing'|'paused'|'ended';
export interface MontageSegment {
  readonly id:string;readonly index:number;readonly label:string;
  readonly from:number;readonly to:number;readonly focus:Slot;
  readonly montageStart:number;readonly montageEnd:number;
  readonly sourceOnly:true;
}
export interface MontagePosition {
  readonly segment:MontageSegment;readonly index:number;
  readonly elapsed:number;readonly sourceSeconds:number;readonly fraction:number;
  readonly crossedBoundary:boolean;readonly sourceOnly:true;
}
export interface MontageStatus {
  readonly mode:MontageMode;readonly segmentCount:number;readonly currentIndex:number;
  readonly cursor:number;readonly duration:number;readonly rate:number;readonly looping:boolean;
  readonly archiveIdentity:string;readonly sourceOnly:true;readonly videoEncoded:false;
}
export interface MontageStartResult {
  readonly accepted:boolean;readonly reason:'ok'|'invalid'|'stale'|'empty';
  readonly duration:number;readonly segments:number;
}
export const MAX_MONTAGE_SEGMENTS=64;
const EPSILON=1e-8;
/** Each segment is a user-created review range. This does not transcode video. */
export function planMontage(clips:readonly ReviewClip[],timeline:ReplayTimeline):
  readonly MontageSegment[]|null {
  if(clips.length<1||clips.length>MAX_MONTAGE_SEGMENTS||
     new Set(clips.map(c=>c.id)).size!==clips.length)return null;
  const segments:MontageSegment[]=[];let cursor=0;
  for(let index=0;index<clips.length;index++) {
    const clip=clips[index];
    if(!finite(clip.start)||!finite(clip.end)||clip.start<timeline.firstSeconds||
      clip.end>timeline.lastSeconds||clip.end-clip.start<0.05||
      !Number.isInteger(clip.focus)||clip.focus<0||clip.focus>5)return null;
    const duration=clip.end-clip.start;
    segments.push({id:clip.id,index,label:clip.label,from:clip.start,to:clip.end,
      focus:clip.focus,montageStart:cursor,montageEnd:cursor+duration,sourceOnly:true});
    cursor+=duration;
  }
  return segments;
}
export function positionAt(segments:readonly MontageSegment[],elapsed:number,
  useNextOnBoundary=true):MontagePosition|null {
  if(!segments.length||!finite(elapsed)||elapsed<0||
    elapsed>segments[segments.length-1].montageEnd+EPSILON)return null;
  const bounded=clamp(elapsed,0,segments[segments.length-1].montageEnd);
  let low=0,high=segments.length;
  while(low<high) {
    const mid=low+Math.floor((high-low)/2);
    if(segments[mid].montageEnd<bounded||
      (useNextOnBoundary&&segments[mid].montageEnd<=bounded&&mid<segments.length-1))
      low=mid+1;
    else high=mid;
  }
  const index=Math.min(low,segments.length-1),segment=segments[index];
  const within=clamp(bounded-segment.montageStart,0,segment.to-segment.from);
  return {segment,index,elapsed:bounded,sourceSeconds:segment.from+within,
    fraction:within/(segment.to-segment.from),
    crossedBoundary:Math.abs(bounded-segment.montageStart)<EPSILON&&index>0,
    sourceOnly:true};
}
export class ClipSequencer {
  private plan:readonly MontageSegment[]=[];
  private clock:number|null=null;
  private elapsed=0;
  private speed=1;
  private mode:MontageMode='idle';
  private looping=false;
  private lastPosition:MontagePosition|null=null;
  private version=0;
  private readonly observers=new Set<(position:MontagePosition,status:MontageStatus)=>void>();
  constructor(readonly timeline:ReplayTimeline,
    readonly library:ClipLibrary,readonly moveTo:(seconds:number,focus:Slot)=>void) {
    if(timeline.identity!==library.timeline.identity)
      throw new Error('Clip library is from a different archive');
  }
  get active():boolean{return this.mode==='playing'||this.mode==='paused';}
  get playing():boolean{return this.mode==='playing';}
  get status():MontageStatus {
    return {mode:this.mode,segmentCount:this.plan.length,
      currentIndex:this.lastPosition?.index??-1,cursor:this.elapsed,
      duration:this.plan.at(-1)?.montageEnd??0,rate:this.speed,
      looping:this.looping,archiveIdentity:this.timeline.identity,
      sourceOnly:true,videoEncoded:false};
  }
  subscribe(listener:(position:MontagePosition,status:MontageStatus)=>void):()=>void {
    this.observers.add(listener);return ()=>this.observers.delete(listener);
  }
  private emit(position:MontagePosition):void {
    this.lastPosition=position;
    this.moveTo(position.sourceSeconds,position.segment.focus);
    for(const listener of this.observers)listener(position,this.status);
  }
  start(ids:readonly string[]):MontageStartResult {
    if(ids.length===0)return {accepted:false,reason:'empty',duration:0,segments:0};
    if(ids.length>MAX_MONTAGE_SEGMENTS||new Set(ids).size!==ids.length)
      return {accepted:false,reason:'invalid',duration:0,segments:0};
    const clips=ids.map(id=>this.library.get(id));
    if(clips.some(c=>c===null))return {accepted:false,reason:'stale',duration:0,segments:0};
    const plan=planMontage(clips as ReviewClip[],this.timeline);
    if(!plan)return {accepted:false,reason:'invalid',duration:0,segments:0};
    this.plan=plan;this.version=this.library.version;this.elapsed=0;
    this.mode='playing';this.clock=null;
    this.emit(positionAt(plan,0)!);
    return {accepted:true,reason:'ok',duration:this.status.duration,segments:plan.length};
  }
  stop():void {
    this.mode='idle';this.plan=[];this.elapsed=0;this.clock=null;
    this.lastPosition=null;
  }
  pause():boolean {
    if(this.mode!=='playing')return false;
    this.mode='paused';this.clock=null;return true;
  }
  resume():boolean {
    if(this.mode!=='paused')return false;
    if(this.library.version!==this.version){this.stop();return false;}
    this.mode='playing';this.clock=null;return true;
  }
  toggle():boolean {
    return this.mode==='playing'?this.pause():this.resume();
  }
  setRate(rate:number):boolean {
    if(!finite(rate)||rate<0.25||rate>8)return false;
    this.speed=rate;this.clock=null;return true;
  }
  setLoop(enabled:boolean):void {this.looping=enabled;}
  seek(elapsed:number):boolean {
    if(this.mode==='idle'||!finite(elapsed)||elapsed<0||elapsed>this.status.duration)return false;
    this.elapsed=elapsed;this.clock=null;
    const position=positionAt(this.plan,elapsed);
    if(!position)return false;
    this.emit(position);return true;
  }
  skip(seconds:number):boolean {
    if(!finite(seconds))return false;
    return this.seek(clamp(this.elapsed+seconds,0,this.status.duration));
  }
  tick(monotonicMilliseconds:number):void {
    if(this.mode!=='playing'||!finite(monotonicMilliseconds))return;
    if(this.library.version!==this.version){this.stop();return;}
    if(this.clock===null){this.clock=monotonicMilliseconds;return;}
    const delta=monotonicMilliseconds-this.clock;this.clock=monotonicMilliseconds;
    if(!finite(delta)||delta<0)return;
    const increment=Math.min(delta/1000,0.25)*this.speed;
    if(increment<=0)return;
    const duration=this.status.duration,next=this.elapsed+increment;
    if(next>=duration) {
      if(this.looping)this.elapsed=next%duration;
      else {this.elapsed=duration;this.mode='ended';}
    } else this.elapsed=next;
    const position=positionAt(this.plan,this.elapsed);
    if(position)this.emit(position);
  }
  /** Last cursor is held after reaching the montage end; never continues through unselected source. */
  ended():boolean{return this.mode==='ended';}
  current():MontagePosition|null{return this.lastPosition;}
  resetIfInvalid():boolean {
    if(this.mode==='idle')return false;
    if(this.version!==this.library.version){this.stop();return true;}
    return false;
  }
}
