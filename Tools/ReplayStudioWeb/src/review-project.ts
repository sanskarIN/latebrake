import {finite,type Slot} from './domain.js';
import {ReplayTimeline} from './timeline.js';
import {crc32Hex} from './crc32.js';
import {ReviewNotebook,type NoteRequest,type NoteKind,type NoteSeverity,
  MAX_NOTES,MAX_NOTE_LENGTH,MAX_TAGS,MAX_TAG_LENGTH} from './annotations.js';
import {ClipLibrary,type ClipInput,MAX_CLIPS} from './clips.js';
import {HumanChecklist,type CheckId,type CheckStatus} from './qa-checklist.js';
import {validConsent,type ExportConsent} from './privacy.js';

/** Human annotations and ranges only. Original source recording is never persisted here. */
export interface ProjectNote {
  readonly kind:NoteKind;readonly severity:NoteSeverity;readonly time:number;
  readonly focus:Slot|null;readonly text:string;readonly tags:readonly string[];
  readonly reviewed:boolean;
}
export interface ProjectClip {
  readonly label:string;readonly start:number;readonly end:number;
  readonly focus:Slot;readonly notes:string;readonly tags:readonly string[];
  readonly pinned:boolean;
}
export interface ProjectCheck {
  readonly id:CheckId;readonly status:CheckStatus;readonly note:string;
  readonly reviewedAt:number;readonly sourceFrame:string|null;readonly focus:Slot|null;
}
export interface ReviewProjectData {
  readonly format:'latebrake-replay-review-project';readonly version:1;
  readonly archiveIdentity:string;readonly sourceFrames:number;
  readonly sourceFirst:string;readonly sourceLast:string;
  readonly sourceOnly:true;readonly official:false;readonly cloudTransfer:false;
  readonly notes:readonly ProjectNote[];readonly clips:readonly ProjectClip[];
  readonly checks:readonly ProjectCheck[];
}
export interface ProjectPackage {
  readonly accepted:boolean;readonly reason:ProjectFailure;
  readonly serialized:string;readonly checksum:string|null;
  readonly containsSourceFrames:false;readonly cloudTransfer:false;
}
export type ProjectFailure='none'|'consent'|'too-large'|'invalid-json'|'invalid-envelope'|
  'foreign-archive'|'corrupt'|'invalid-note'|'invalid-clip'|'invalid-check'|
  'resource-limit'|'duplicate'|'internal-error';
export interface ProjectImport {
  readonly valid:boolean;readonly reason:ProjectFailure;
  readonly notes:ReviewNotebook|null;readonly clips:ClipLibrary|null;
  readonly checklist:HumanChecklist|null;readonly acceptedNotes:number;
  readonly acceptedClips:number;readonly acceptedChecks:number;
  readonly sourceOnly:true;readonly gameplayChanged:false;
}
export const MAX_PROJECT_BYTES=256000;
function bad(reason:ProjectFailure):ProjectImport {
  return {valid:false,reason,notes:null,clips:null,checklist:null,
    acceptedNotes:0,acceptedClips:0,acceptedChecks:0,
    sourceOnly:true,gameplayChanged:false};
}
function record(v:unknown):v is Record<string,unknown> {
  return v!==null&&typeof v==='object'&&!Array.isArray(v);
}
function int(v:unknown,min:number,max:number):v is number {
  return typeof v==='number'&&Number.isInteger(v)&&v>=min&&v<=max;
}
function numberIn(v:unknown,min:number,max:number):v is number {
  return typeof v==='number'&&finite(v)&&v>=min&&v<=max;
}
function textIn(v:unknown,max:number,allowEmpty=false):v is string {
  return typeof v==='string'&&v.length<=max&&(allowEmpty||v.trim().length>0)&&
    !/[\u0000-\u0008\u000b\u000c\u000e-\u001f]/u.test(v);
}
function slotOrNull(value:unknown):value is Slot|null {
  return value===null||int(value,0,5);
}
function tags(value:unknown):value is string[] {
  return Array.isArray(value)&&value.length<=MAX_TAGS&&
    value.every(tag=>textIn(tag,MAX_TAG_LENGTH)&&/^[\p{L}\p{N}._-]+$/u.test(tag));
}
const KINDS:readonly NoteKind[]=['observation','question','action','clip','review','quality'];
const SEVERITIES:readonly NoteSeverity[]=['info','watch','important'];
const STATUS:readonly CheckStatus[]=['pending','needs-attention','observed','not-applicable'];
function noteValid(v:unknown,timeline:ReplayTimeline):v is ProjectNote {
  if(!record(v))return false;
  return KINDS.includes(v.kind as NoteKind)&&
    SEVERITIES.includes(v.severity as NoteSeverity)&&
    numberIn(v.time,timeline.firstSeconds,timeline.lastSeconds)&&
    slotOrNull(v.focus)&&textIn(v.text,MAX_NOTE_LENGTH)&&
    tags(v.tags)&&typeof v.reviewed==='boolean';
}
function clipValid(v:unknown,timeline:ReplayTimeline):v is ProjectClip {
  if(!record(v))return false;
  return textIn(v.label,80)&&numberIn(v.start,timeline.firstSeconds,timeline.lastSeconds)&&
    numberIn(v.end,timeline.firstSeconds,timeline.lastSeconds)&&
    Number(v.end)-Number(v.start)>=0.05&&int(v.focus,0,5)&&
    textIn(v.notes,500,true)&&tags(v.tags)&&typeof v.pinned==='boolean';
}
function checkValid(v:unknown,checklist:HumanChecklist):v is ProjectCheck {
  if(!record(v)||typeof v.id!=='string'||typeof v.status!=='string'||
    !STATUS.includes(v.status as CheckStatus)||!textIn(v.note,360,true)||
    !numberIn(v.reviewedAt,0,8.64e15)||!slotOrNull(v.focus))return false;
  const entry=checklist.read(v.id as CheckId);
  if(!entry||entry.automatic)return false;
  if((v.status==='observed'||v.status==='not-applicable')&&v.note.trim().length<8)
    return false;
  if(!(v.sourceFrame===null||typeof v.sourceFrame==='string'&&
    /^[1-9]\d{0,19}$/.test(v.sourceFrame)&&
    checklist.timeline.sourceFrameIndex(BigInt(v.sourceFrame))>=0))return false;
  return true;
}
function encodeProject(data:ReviewProjectData):string {
  // A versioned envelope allows accidental corruption detection while not
  // pretending that CRC-32 authenticates the identity or human review claims.
  const content=JSON.stringify(data);
  const checksum=crc32Hex(new TextEncoder().encode(content));
  return JSON.stringify({format:'latebrake-local-review-envelope',version:1,
    checksum,algorithm:'CRC-32 (accidental-corruption only)',content},null,2);
}
export function createReviewProject(timeline:ReplayTimeline,notes:ReviewNotebook,
  clips:ClipLibrary,checklist:HumanChecklist,consent:ExportConsent):ProjectPackage {
  const refused=(reason:ProjectFailure):ProjectPackage=>({accepted:false,reason,
    serialized:'',checksum:null,containsSourceFrames:false,cloudTransfer:false});
  if(!validConsent(consent))return refused('consent');
  if(timeline.identity!==notes.timeline.identity||
    timeline.identity!==clips.timeline.identity||
    timeline.identity!==checklist.timeline.identity)return refused('foreign-archive');
  const data:ReviewProjectData={format:'latebrake-replay-review-project',version:1,
    archiveIdentity:timeline.identity,sourceFrames:timeline.size,
    sourceFirst:timeline.frames[0].sourceFrame.toString(),
    sourceLast:timeline.frames.at(-1)!.sourceFrame.toString(),sourceOnly:true,
    official:false,cloudTransfer:false,
    notes:notes.list().map(n=>({kind:n.kind,severity:n.severity,time:n.time,
      focus:n.slot,text:n.text,tags:n.tags,reviewed:n.reviewed})),
    clips:clips.list().map(c=>({label:c.label,start:c.start,end:c.end,
      focus:c.focus,notes:c.notes,tags:c.tags,pinned:c.pinned})),
    checks:checklist.list().filter(c=>!c.automatic&&c.status!=='pending').map(c=>({
      id:c.definition.id,status:c.status,note:c.reviewerNote,
      reviewedAt:c.reviewedAt??0,sourceFrame:c.sourceFrame?.toString()??null,focus:c.focus}))};
  const serialized=encodeProject(data);
  if(new TextEncoder().encode(serialized).byteLength>MAX_PROJECT_BYTES)
    return refused('too-large');
  const checksum=JSON.parse(serialized).checksum as string;
  return {accepted:true,reason:'none',serialized,checksum,
    containsSourceFrames:false,cloudTransfer:false};
}
/** Import is completely transactional: invalid entries never replace existing notes. */
export function importReviewProject(timeline:ReplayTimeline,raw:string):ProjectImport {
  if(typeof raw!=='string'||new TextEncoder().encode(raw).byteLength>MAX_PROJECT_BYTES)
    return bad('too-large');
  let decoded:unknown;
  try{decoded=JSON.parse(raw);}catch{return bad('invalid-json');}
  if(!record(decoded)||decoded.format!=='latebrake-local-review-envelope'||
     decoded.version!==1||typeof decoded.content!=='string'||
     typeof decoded.checksum!=='string'||!/^([a-f0-9]{8})$/.test(decoded.checksum)||
     decoded.algorithm!=='CRC-32 (accidental-corruption only)')return bad('invalid-envelope');
  if(crc32Hex(new TextEncoder().encode(decoded.content))!==decoded.checksum)
    return bad('corrupt');
  let content:unknown;
  try{content=JSON.parse(decoded.content);}catch{return bad('invalid-json');}
  if(!record(content)||content.format!=='latebrake-replay-review-project'||
     content.version!==1||content.sourceOnly!==true||
     content.official!==false||content.cloudTransfer!==false||
     !int(content.sourceFrames,2,480)||typeof content.sourceFirst!=='string'||
     typeof content.sourceLast!=='string'||
     !Array.isArray(content.notes)||!Array.isArray(content.clips)||
     !Array.isArray(content.checks))return bad('invalid-envelope');
  if(content.archiveIdentity!==timeline.identity||content.sourceFrames!==timeline.size||
    content.sourceFirst!==timeline.frames[0].sourceFrame.toString()||
    content.sourceLast!==timeline.frames.at(-1)!.sourceFrame.toString())
    return bad('foreign-archive');
  if(content.notes.length>MAX_NOTES||content.clips.length>MAX_CLIPS||content.checks.length>28)
    return bad('resource-limit');
  const notebook=new ReviewNotebook(timeline),clips=new ClipLibrary(timeline);
  const checklist=new HumanChecklist(timeline),uniqueChecks=new Set<string>();
  for(const item of content.notes) {
    if(!noteValid(item,timeline))return bad('invalid-note');
    const req:NoteRequest={kind:item.kind,severity:item.severity,time:item.time,
      slot:item.focus,text:item.text,tags:item.tags};
    const added=notebook.add(req);if(!added.ok)return bad('invalid-note');
    if(item.reviewed)notebook.toggleReviewed(added.note.id);
  }
  for(const item of content.clips) {
    if(!clipValid(item,timeline))return bad('invalid-clip');
    const req:ClipInput={label:item.label,start:item.start,end:item.end,
      focus:item.focus,notes:item.notes,tags:item.tags,pinned:item.pinned};
    if(!clips.add(req).accepted)return bad('invalid-clip');
  }
  for(const item of content.checks) {
    if(!checkValid(item,checklist))return bad('invalid-check');
    if(uniqueChecks.has(item.id))return bad('duplicate');
    uniqueChecks.add(item.id);
    const frame=item.sourceFrame===null?null:BigInt(item.sourceFrame);
    if(!checklist.mark(item.id,item.status,item.note,item.reviewedAt,
      frame,item.focus).accepted)return bad('invalid-check');
  }
  return {valid:true,reason:'none',notes:notebook,clips,checklist,
    acceptedNotes:notebook.size,acceptedClips:clips.size,acceptedChecks:uniqueChecks.size,
    sourceOnly:true,gameplayChanged:false};
}
export function projectSummary(imported:ProjectImport):string {
  if(!imported.valid)return `Import refused: ${imported.reason}. Existing review unchanged.`;
  return `Restored ${imported.acceptedNotes} notes, ${imported.acceptedClips} clips, `+
    `${imported.acceptedChecks} human QA observations; source-only, no gameplay changes.`;
}
