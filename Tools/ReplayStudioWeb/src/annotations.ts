import {CAR_COUNT,finite,clamp,type Slot} from './domain.js';
import {ReplayTimeline} from './timeline.js';

export type NoteKind='observation'|'question'|'action'|'clip'|'review'|'quality';
export type NoteSeverity='info'|'watch'|'important';
export interface ReviewNote {
  readonly id:string;
  readonly sourceIdentity:string;
  readonly kind:NoteKind;
  readonly severity:NoteSeverity;
  readonly time:number;
  readonly frame:string;
  readonly slot:Slot|null;
  readonly text:string;
  readonly tags:readonly string[];
  readonly reviewed:boolean;
  readonly localOnly:true;
  readonly official:false;
}
export type NoteFailure='invalid-source'|'invalid-slot'|'invalid-time'|
  'invalid-text'|'capacity'|'duplicate'|'not-found'|'invalid-tag'|
  'invalid-kind'|'invalid-schema'|'foreign-archive';
export type NoteResult={ok:true;note:ReviewNote}|{ok:false;reason:NoteFailure};
export const MAX_NOTES=256,MAX_NOTE_LENGTH=320,MAX_TAGS=8,MAX_TAG_LENGTH=32;
const KINDS:readonly NoteKind[]=['observation','question','action','clip','review','quality'];
const SEVERITIES:readonly NoteSeverity[]=['info','watch','important'];
const EMPTY_TAGS:readonly string[]=[];
export interface NoteRequest {
  readonly kind:NoteKind;readonly severity:NoteSeverity;readonly time:number;
  readonly slot:Slot|null;readonly text:string;readonly tags?:readonly string[];
}
function textSafe(value:unknown,max:number):value is string {
  return typeof value==='string' &&value.trim().length>0&&value.length<=max &&
    !/[\u0000-\u0008\u000b\u000c\u000e-\u001f]/.test(value);
}
function isTag(value:unknown):value is string {
  return textSafe(value,MAX_TAG_LENGTH) &&/^[\p{L}\p{N}._-]+$/u.test(value);
}
export class ReviewNotebook {
  private sequence=1;
  private readonly notes=new Map<string,ReviewNote>();
  private revision=0;
  constructor(readonly timeline:ReplayTimeline){}
  get size():number{return this.notes.size;}
  get version():number{return this.revision;}
  list():readonly ReviewNote[] {return [...this.notes.values()].sort((a,b)=>a.time-b.time||a.id.localeCompare(b.id));}
  get(id:string):ReviewNote|null{return this.notes.get(id)??null;}
  add(request:NoteRequest):NoteResult {
    if(this.notes.size>=MAX_NOTES)return {ok:false,reason:'capacity'};
    if(!KINDS.includes(request.kind))return {ok:false,reason:'invalid-kind'};
    if(!SEVERITIES.includes(request.severity))return {ok:false,reason:'invalid-schema'};
    if(request.slot!==null&&(!Number.isInteger(request.slot)||request.slot<0||request.slot>=CAR_COUNT))
      return {ok:false,reason:'invalid-slot'};
    if(!finite(request.time)||request.time<this.timeline.firstSeconds||
      request.time>this.timeline.lastSeconds)return {ok:false,reason:'invalid-time'};
    if(!textSafe(request.text,MAX_NOTE_LENGTH))return {ok:false,reason:'invalid-text'};
    const rawTags=request.tags??EMPTY_TAGS;
    if(rawTags.length>MAX_TAGS||rawTags.some(t=>!isTag(t)))return {ok:false,reason:'invalid-tag'};
    const tags=[...new Set(rawTags.map(t=>t.trim().toLowerCase()))];
    const frame=this.timeline.nearestFrame(request.time);
    if(!frame)return {ok:false,reason:'invalid-source'};
    const id=`review-${this.sequence++}`;
    const note:ReviewNote={id,sourceIdentity:this.timeline.identity,kind:request.kind,
      severity:request.severity,time:request.time,frame:frame.sourceFrame.toString(),
      slot:request.slot,text:request.text.trim(),tags,reviewed:false,localOnly:true,
      official:false};
    this.notes.set(id,note);this.revision++;
    return {ok:true,note};
  }
  update(id:string,request:Partial<NoteRequest>&{reviewed?:boolean}):NoteResult {
    const existing=this.notes.get(id);
    if(!existing)return {ok:false,reason:'not-found'};
    const attempt={kind:request.kind??existing.kind,
      severity:request.severity??existing.severity,time:request.time??existing.time,
      slot:request.slot===undefined?existing.slot:request.slot,
      text:request.text??existing.text,tags:request.tags??existing.tags};
    if(!KINDS.includes(attempt.kind))return {ok:false,reason:'invalid-kind'};
    if(!SEVERITIES.includes(attempt.severity))return {ok:false,reason:'invalid-schema'};
    if(attempt.slot!==null&&(!Number.isInteger(attempt.slot)||attempt.slot<0||attempt.slot>=CAR_COUNT))
      return {ok:false,reason:'invalid-slot'};
    if(!finite(attempt.time)||attempt.time<this.timeline.firstSeconds||
      attempt.time>this.timeline.lastSeconds)return {ok:false,reason:'invalid-time'};
    if(!textSafe(attempt.text,MAX_NOTE_LENGTH))return {ok:false,reason:'invalid-text'};
    if(attempt.tags.length>MAX_TAGS||attempt.tags.some(t=>!isTag(t)))
      return {ok:false,reason:'invalid-tag'};
    const frame=this.timeline.nearestFrame(attempt.time);
    if(!frame)return {ok:false,reason:'invalid-source'};
    const updated:ReviewNote={...existing,...attempt,
      text:attempt.text.trim(),frame:frame.sourceFrame.toString(),
      tags:[...new Set(attempt.tags.map(t=>t.trim().toLowerCase()))],
      reviewed:request.reviewed??existing.reviewed};
    this.notes.set(id,updated);this.revision++;
    return {ok:true,note:updated};
  }
  toggleReviewed(id:string):boolean {
    const existing=this.notes.get(id);
    if(!existing)return false;
    this.notes.set(id,{...existing,reviewed:!existing.reviewed});this.revision++;
    return true;
  }
  remove(id:string):boolean {
    const removed=this.notes.delete(id);
    if(removed)this.revision++;
    return removed;
  }
  clear():void {if(this.notes.size){this.notes.clear();this.revision++;}}
  bySlot(slot:Slot|null):readonly ReviewNote[] {return this.list().filter(n=>n.slot===slot);}
  byKind(kind:NoteKind):readonly ReviewNote[] {return this.list().filter(n=>n.kind===kind);}
  byTime(start:number,end:number):readonly ReviewNote[] {
    return finite(start)&&finite(end)&&end>=start?
      this.list().filter(n=>n.time>=start&&n.time<=end):[];
  }
  byTag(tag:string):readonly ReviewNote[] {
    return this.list().filter(n=>n.tags.includes(tag.toLowerCase()));
  }
  summary():NoteSummary {
    const notes=this.list();
    const counts:Record<NoteKind,number>={observation:0,question:0,action:0,
      clip:0,review:0,quality:0};
    let reviewed=0,important=0;
    for(const note of notes){counts[note.kind]++;if(note.reviewed)reviewed++;
      if(note.severity==='important')important++;}
    return {total:notes.length,reviewed,pending:notes.length-reviewed,
      important,byKind:counts,sourceOnly:true};
  }
  exportText():string {
    // Export is explicit; no autosave or persistence is performed.
    return JSON.stringify({format:'latebrake-local-review-notes',version:1,
      sourceIdentity:this.timeline.identity,imported:true,official:false,
      notes:this.list()},null,2);
  }
  importText(raw:string,replace=false):{accepted:number;rejected:number;reason:string} {
    if(raw.length>256000)return {accepted:0,rejected:1,reason:'too-large'};
    let value:unknown;
    try{value=JSON.parse(raw);}catch{return {accepted:0,rejected:1,reason:'invalid-json'};}
    if(typeof value!=='object'||value===null)return {accepted:0,rejected:1,reason:'invalid-schema'};
    const document=value as Record<string,unknown>;
    if(document.format!=='latebrake-local-review-notes'||document.version!==1||
      document.official!==false||document.imported!==true||!Array.isArray(document.notes))
      return {accepted:0,rejected:1,reason:'invalid-schema'};
    if(document.sourceIdentity!==this.timeline.identity)
      return {accepted:0,rejected:1,reason:'foreign-archive'};
    if(document.notes.length>MAX_NOTES)return {accepted:0,rejected:1,reason:'capacity'};
    // Validate all entries first. Malformed external notes never partially mutate state.
    const requests:Array<NoteRequest&{reviewed:boolean}>=[];
    for(const item of document.notes) {
      if(typeof item!=='object'||item===null)return {accepted:0,rejected:1,reason:'invalid-note'};
      const obj=item as Record<string,unknown>;
      if(!KINDS.includes(obj.kind as NoteKind)||
        !SEVERITIES.includes(obj.severity as NoteSeverity)||
        typeof obj.time!=='number'||!finite(obj.time)||
        obj.time<this.timeline.firstSeconds||obj.time>this.timeline.lastSeconds||
        !textSafe(obj.text,MAX_NOTE_LENGTH)||
        !(obj.slot===null||Number.isInteger(obj.slot)&&Number(obj.slot)>=0&&Number(obj.slot)<CAR_COUNT)||
        !Array.isArray(obj.tags)||obj.tags.length>MAX_TAGS||!obj.tags.every(isTag)||
        typeof obj.reviewed!=='boolean')return {accepted:0,rejected:1,reason:'invalid-note'};
      requests.push({kind:obj.kind as NoteKind,severity:obj.severity as NoteSeverity,
        time:obj.time,slot:obj.slot as Slot|null,text:obj.text,tags:obj.tags,
        reviewed:obj.reviewed});
    }
    if(!replace&&requests.length+this.notes.size>MAX_NOTES)
      return {accepted:0,rejected:1,reason:'capacity'};
    if(replace)this.clear();
    let accepted=0;
    for(const item of requests) {
      const result=this.add(item);
      if(result.ok) {accepted++;if(item.reviewed)this.toggleReviewed(result.note.id);}
    }
    return {accepted,rejected:0,reason:'none'};
  }
}
export interface NoteSummary {
  readonly total:number;readonly reviewed:number;readonly pending:number;
  readonly important:number;readonly byKind:Readonly<Record<NoteKind,number>>;
  readonly sourceOnly:true;
}
export function formatNoteSummary(summary:NoteSummary):string {
  return `${summary.total} local notes; ${summary.reviewed} reviewed, ${summary.pending} pending.`;
}
export function noteTimeFraction(timeline:ReplayTimeline,note:ReviewNote):number {
  return clamp((note.time-timeline.firstSeconds)/timeline.duration,0,1);
}
