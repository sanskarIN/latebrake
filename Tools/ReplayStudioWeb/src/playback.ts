import {clamp,finite,type Observation} from './domain.js';
import {ReplayTimeline} from './timeline.js';

export type PlaybackMode='pause'|'play'|'scrub';
export interface PlayerState {
  readonly mode:PlaybackMode;readonly cursorSeconds:number;readonly speed:number;
  readonly loop:boolean;readonly jumped:boolean;readonly ended:boolean;
  readonly frameId:string;readonly sourceOnly:true;
}
export interface PlaybackChange {readonly state:PlayerState;readonly reason:string;}
export type PlayerListener=(change:PlaybackChange)=>void;
/** Time-based playback with no ownership of the source recording. */
export class ReplayPlayer {
  private timeline:ReplayTimeline|null=null;
  private cursor=0;
  private mode:PlaybackMode='pause';
  private rate=1;
  private shouldLoop=false;
  private ended=false;
  private jumped=false;
  private lastTick:number|null=null;
  private readonly listeners=new Set<PlayerListener>();
  get activeTimeline():ReplayTimeline|null {return this.timeline;}
  get state():PlayerState {
    const frame=this.timeline?.nearestFrame(this.cursor);
    return {mode:this.mode,cursorSeconds:this.cursor,speed:this.rate,loop:this.shouldLoop,
      jumped:this.jumped,ended:this.ended,frameId:frame?.sourceFrame.toString()??'—',sourceOnly:true};
  }
  subscribe(callback:PlayerListener):()=>void {
    this.listeners.add(callback);
    return ()=>this.listeners.delete(callback);
  }
  private notify(reason:string):void {
    const state=this.state;
    for(const listener of this.listeners)listener({state,reason});
  }
  load(timeline:ReplayTimeline):void {
    this.timeline=timeline;
    this.cursor=timeline.firstSeconds;
    this.mode='pause';this.lastTick=null;this.ended=false;this.jumped=true;
    this.notify('load');
  }
  unload():void {
    this.timeline=null;this.mode='pause';this.cursor=0;this.lastTick=null;
    this.ended=false;this.jumped=false;this.notify('unload');
  }
  play():boolean {
    if(!this.timeline)return false;
    if(this.ended){this.cursor=this.timeline.firstSeconds;this.ended=false;}
    this.mode='play';this.lastTick=null;this.jumped=false;this.notify('play');
    return true;
  }
  pause(reason='pause'):boolean {
    if(!this.timeline)return false;
    this.mode='pause';this.lastTick=null;this.notify(reason);
    return true;
  }
  toggle():boolean {return this.mode==='play'?this.pause():this.play();}
  seek(seconds:number,reason='seek'):boolean {
    if(!this.timeline||!finite(seconds))return false;
    this.cursor=this.timeline.clampTime(seconds);
    this.ended=this.cursor>=this.timeline.lastSeconds;
    this.jumped=true;this.lastTick=null;
    this.notify(reason);return true;
  }
  seekFraction(fraction:number):boolean {
    if(!this.timeline||!finite(fraction))return false;
    return this.seek(this.timeline.firstSeconds+
      this.timeline.duration*clamp(fraction,0,1),'scrub');
  }
  step(direction:-1|1):boolean {
    if(!this.timeline)return false;
    this.pause('step');return this.seek(this.timeline.step(this.cursor,direction),'step');
  }
  skip(seconds:number):boolean {
    if(!this.timeline||!finite(seconds))return false;
    return this.seek(this.cursor+seconds,'skip');
  }
  setRate(speed:number):boolean {
    if(!finite(speed)||speed<0.1||speed>8)return false;
    this.rate=speed;this.lastTick=null;this.notify('speed');return true;
  }
  setLoop(enabled:boolean):void {this.shouldLoop=enabled;this.notify('loop');}
  /** `timestampMs` comes from a monotonic clock. Large hitches are bounded. */
  tick(timestampMs:number):void {
    if(this.mode!=='play'||!this.timeline||!finite(timestampMs))return;
    if(this.lastTick===null){this.lastTick=timestampMs;return;}
    const delta=timestampMs-this.lastTick;
    this.lastTick=timestampMs;
    if(delta<0||!finite(delta))return;
    const seconds=Math.min(delta/1000,0.25)*this.rate;
    if(seconds<=0)return;
    const next=this.cursor+seconds;
    if(next>=this.timeline.lastSeconds) {
      if(this.shouldLoop) {
        const duration=this.timeline.duration;
        const relative=(next-this.timeline.firstSeconds)%duration;
        this.cursor=this.timeline.firstSeconds+relative;
        this.jumped=true;
      } else {
        this.cursor=this.timeline.lastSeconds;this.mode='pause';this.ended=true;
      }
    } else {this.cursor=next;this.jumped=false;}
    this.notify(this.ended?'end':'tick');
  }
  observe():Observation|null{return this.timeline?.observe(this.cursor)??null;}
  focusLost():void {if(this.mode==='play')this.pause('focus-loss');}
  documentHidden():void {if(this.mode==='play')this.pause('document-hidden');}
  reset():void {if(this.timeline)this.seek(this.timeline.firstSeconds,'reset');}
}
