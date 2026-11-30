import {CAR_COUNT,finite,type Slot} from './domain.js';
import {ReplayTimeline} from './timeline.js';

export interface ReviewClip {
  readonly id:string;readonly label:string;readonly start:number;readonly end:number;
  readonly focus:Slot;readonly tags:readonly string[];
  readonly notes:string;readonly pinned:boolean;
  readonly sourceOnly:true;readonly modifiesRace:false;
}
export type ClipStatus='added'|'updated'|'removed'|'full'|'invalid'|'not-found'|'overlap';
export interface ClipReceipt {readonly accepted:boolean;readonly status:ClipStatus;
  readonly clip:ReviewClip|null;readonly count:number;}
export interface ClipInput {readonly label:string;readonly start:number;readonly end:number;
  readonly focus:Slot;readonly notes?:string;readonly pinned?:boolean;
  readonly tags?:readonly string[];}
export const MAX_CLIPS=64;
export class ClipLibrary {
  private entries:Array<ReviewClip>=[];
  private nextId=1;
  private revision=0;
  constructor(readonly timeline:ReplayTimeline){}
  get size():number{return this.entries.length;}
  get version():number{return this.revision;}
  list():readonly ReviewClip[] {return [...this.entries].sort((a,b)=>a.start-b.start||a.id.localeCompare(b.id));}
  get(id:string):ReviewClip|null{return this.entries.find(e=>e.id===id)??null;}
  private valid(input:ClipInput):boolean {
    return finite(input.start)&&finite(input.end)&&
      input.start>=this.timeline.firstSeconds&&input.end<=this.timeline.lastSeconds&&
      input.end-input.start>=0.05&&Number.isInteger(input.focus)&&
      input.focus>=0&&input.focus<CAR_COUNT&&
      input.label.trim().length>0&&input.label.length<=80&&
      (input.notes??'').length<=500&&(input.tags??[]).length<=8&&
      (input.tags??[]).every(tag=>tag.length>0&&tag.length<=32);
  }
  add(input:ClipInput):ClipReceipt {
    if(this.entries.length>=MAX_CLIPS)return {accepted:false,status:'full',clip:null,count:this.size};
    if(!this.valid(input))return {accepted:false,status:'invalid',clip:null,count:this.size};
    const clip:ReviewClip={id:`clip-${this.nextId++}`,label:input.label.trim(),
      start:input.start,end:input.end,focus:input.focus,notes:input.notes??'',
      pinned:input.pinned??false,tags:[...(input.tags??[])],sourceOnly:true,modifiesRace:false};
    this.entries.push(clip);this.revision++;
    return {accepted:true,status:'added',clip,count:this.size};
  }
  edit(id:string,changes:Partial<ClipInput>):ClipReceipt {
    const idx=this.entries.findIndex(c=>c.id===id);
    if(idx<0)return {accepted:false,status:'not-found',clip:null,count:this.size};
    const old=this.entries[idx];
    const values={label:changes.label??old.label,start:changes.start??old.start,
      end:changes.end??old.end,focus:changes.focus??old.focus,
      notes:changes.notes??old.notes,pinned:changes.pinned??old.pinned,
      tags:changes.tags??old.tags};
    if(!this.valid(values))return {accepted:false,status:'invalid',clip:null,count:this.size};
    const clip:ReviewClip={...old,...values,label:values.label.trim(),tags:[...values.tags]};
    this.entries[idx]=clip;this.revision++;
    return {accepted:true,status:'updated',clip,count:this.size};
  }
  remove(id:string):ClipReceipt {
    const idx=this.entries.findIndex(c=>c.id===id);
    if(idx<0)return {accepted:false,status:'not-found',clip:null,count:this.size};
    const [clip]=this.entries.splice(idx,1);this.revision++;
    return {accepted:true,status:'removed',clip,count:this.size};
  }
  clear():void {if(this.entries.length){this.entries=[];this.revision++;}}
  at(seconds:number):readonly ReviewClip[] {
    return finite(seconds)?this.list().filter(c=>c.start<=seconds&&seconds<=c.end):[];
  }
  nextAfter(seconds:number):ReviewClip|null {return this.list().find(c=>c.start>seconds)??null;}
  previousBefore(seconds:number):ReviewClip|null {
    return this.list().filter(c=>c.start<seconds).at(-1)??null;
  }
  favorites():readonly ReviewClip[] {return this.list().filter(c=>c.pinned);}
  totalDuration():number {return this.entries.reduce((sum,c)=>sum+c.end-c.start,0);}
  /** Ordered, gapless montage plan without constructing or playing media files. */
  montage(ids:readonly string[]):{clips:readonly ReviewClip[];duration:number;valid:boolean} {
    if(ids.length>MAX_CLIPS||new Set(ids).size!==ids.length)return {clips:[],duration:0,valid:false};
    const entries:ReviewClip[]=[];let duration=0;
    for(const id of ids) {
      const clip=this.get(id);if(!clip)return {clips:[],duration:0,valid:false};
      entries.push(clip);duration+=clip.end-clip.start;
    }
    return {clips:entries,duration,valid:entries.length>0};
  }
  /** Returns timeline seconds at a montage-relative position, never extrapolating. */
  montagePosition(ids:readonly string[],seconds:number):number|null {
    const plan=this.montage(ids);
    if(!plan.valid||!finite(seconds)||seconds<0||seconds>plan.duration)return null;
    let elapsed=seconds;
    for(let i=0;i<plan.clips.length;i++) {
      const c=plan.clips[i],length=c.end-c.start;
      if(elapsed<=length||i===plan.clips.length-1)return c.start+Math.min(elapsed,length);
      elapsed-=length;
    }
    return null;
  }
  exportJson():string {
    return JSON.stringify({format:'latebrake-web-review-clips',version:1,
      source:this.timeline.identity,sourceOnly:true,clips:this.list()},null,2);
  }
}
