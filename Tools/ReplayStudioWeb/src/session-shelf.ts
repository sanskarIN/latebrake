import {MAX_ARCHIVE_BYTES,finite} from './domain.js';
import type {LocalLoadResult} from './fileio.js';

/** Bounded, in-memory recent archive selector. This is not persistent storage. */
export interface ShelfEntry {
  readonly key:number;readonly identity:string;readonly filename:string;
  readonly sizeBytes:number;readonly attempt:string;readonly revision:string;
  readonly frames:number;readonly seconds:number;readonly sourceOnly:true;
  readonly nativeAuthenticated:false;
}
export type ShelfFailure='ok'|'duplicate'|'full'|'invalid'|'missing'|
  'eviction-required'|'no-selection'|'overflow';
export interface ShelfReceipt {
  readonly accepted:boolean;readonly status:ShelfFailure;
  readonly key:number|null;readonly size:number;readonly didEvict:boolean;
  readonly sourceOnly:true;readonly gameplayAffected:false;
}
export const SHELF_CAPACITY=8;
function label(filename:string):string {
  return filename.replace(/[\u0000-\u001f\u007f]/gu,'').slice(0,90);
}
export class SessionShelf {
  private readonly sessions:Array<{entry:ShelfEntry;source:LocalLoadResult}>=[];
  private nextKey=1;
  private selected:number|null=null;
  private revision=0;
  constructor(readonly maxSessions=SHELF_CAPACITY) {
    if(!Number.isInteger(maxSessions)||maxSessions<1||maxSessions>SHELF_CAPACITY)
      throw new RangeError('Archive shelf capacity must be 1..8');
  }
  get size():number{return this.sessions.length;}
  get version():number{return this.revision;}
  get selectedKey():number|null{return this.selected;}
  get retainedSourceBytes():number {
    return this.sessions.reduce((sum,entry)=>sum+entry.entry.sizeBytes,0);
  }
  get maximumRetainedBytes():number{return this.maxSessions*MAX_ARCHIVE_BYTES;}
  list():readonly ShelfEntry[]{return this.sessions.map(s=>s.entry);}
  at(index:number):ShelfEntry|null {
    return Number.isInteger(index)?this.sessions[index]?.entry??null:null;
  }
  read(key:number):LocalLoadResult|null {
    return this.sessions.find(s=>s.entry.key===key)?.source??null;
  }
  selectedSource():LocalLoadResult|null {
    return this.selected===null?null:this.read(this.selected);
  }
  select(key:number):ShelfReceipt {
    const result=this.sessions.find(s=>s.entry.key===key);
    if(!result)return this.refuse('missing');
    this.selected=key;this.revision++;
    return {accepted:true,status:'ok',key,size:this.size,didEvict:false,
      sourceOnly:true,gameplayAffected:false};
  }
  private refuse(status:ShelfFailure):ShelfReceipt {
    return {accepted:false,status,key:null,size:this.size,didEvict:false,
      sourceOnly:true,gameplayAffected:false};
  }
  add(source:LocalLoadResult,allowEviction=false):ShelfReceipt {
    const timeline=source?.timeline;
    if(!timeline||source.localOnly!==true||source.archive.authoritative!==false||
      source.archive.imported!==true||typeof source.filename!=='string'||
      !Number.isInteger(source.sizeBytes)||source.sizeBytes<28||
      source.sizeBytes>MAX_ARCHIVE_BYTES||
      source.archive.identity!==timeline.identity||
      !finite(timeline.duration)||timeline.size<2)return this.refuse('invalid');
    const existing=this.sessions.find(s=>s.entry.identity===timeline.identity);
    if(existing) {
      this.selected=existing.entry.key;this.revision++;
      return {accepted:false,status:'duplicate',key:existing.entry.key,
        size:this.size,didEvict:false,sourceOnly:true,gameplayAffected:false};
    }
    if(this.sessions.length===this.maxSessions&&!allowEviction)
      return this.refuse('eviction-required');
    if(this.nextKey===Number.MAX_SAFE_INTEGER)return this.refuse('overflow');
    let didEvict=false;
    if(this.sessions.length===this.maxSessions){
      this.sessions.shift();didEvict=true;
    }
    const key=this.nextKey++;
    const entry:ShelfEntry={key,identity:timeline.identity,
      filename:label(source.filename),sizeBytes:source.sizeBytes,
      attempt:timeline.attempt.toString(),revision:timeline.revision.toString(),
      frames:timeline.size,seconds:timeline.duration,
      sourceOnly:true,nativeAuthenticated:false};
    this.sessions.push({entry,source});
    this.selected=key;this.revision++;
    return {accepted:true,status:'ok',key,size:this.size,didEvict,
      sourceOnly:true,gameplayAffected:false};
  }
  remove(key:number):ShelfReceipt {
    const index=this.sessions.findIndex(s=>s.entry.key===key);
    if(index<0)return this.refuse('missing');
    this.sessions.splice(index,1);
    if(this.selected===key)this.selected=this.sessions.at(-1)?.entry.key??null;
    this.revision++;
    return {accepted:true,status:'ok',key,size:this.size,didEvict:false,
      sourceOnly:true,gameplayAffected:false};
  }
  clear():void {
    this.sessions.length=0;this.selected=null;this.revision++;
  }
  /** Remove a source only after the caller has explicitly confirmed any unsaved review. */
  clearExcept(key:number):ShelfReceipt {
    const item=this.sessions.find(s=>s.entry.key===key);
    if(!item)return this.refuse('missing');
    this.sessions.splice(0,this.sessions.length,item);
    this.selected=key;this.revision++;
    return {accepted:true,status:'ok',key,size:1,didEvict:false,
      sourceOnly:true,gameplayAffected:false};
  }
  summarize():string {
    return `${this.size}/${this.maxSessions} source-only local archive(s) retained in memory; `+
      `${(this.retainedSourceBytes/1024).toFixed(1)} KB metadata and frame evidence. `+
      'No network or persistent storage.';
  }
}
