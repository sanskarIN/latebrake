import {finite,type Slot} from './domain.js';
import {ReplayTimeline} from './timeline.js';
import {auditReplay,type AuditSummary} from './audit.js';
import {assessQuality} from './quality.js';

export type CheckKind='format'|'source'|'human'|'engine'|'installed'|'release';
export type CheckStatus='pending'|'needs-attention'|'observed'|'not-applicable';
export type CheckId=
  'archive-format'|'source-roster'|'source-clock'|'source-continuity'|'source-quality'|
  'review-annotations'|'review-traffic'|'review-inputs'|'review-gates'|'review-cameras'|
  'ue-build'|'ue-race-loop'|'ue-physics'|'ue-hud'|'ue-garage'|'ue-replay-summary'|
  'win64-packaging'|'win64-install'|'win64-wheel-input'|'win64-gamepad'|
  'win64-race-restart'|'win64-resume'|'win64-export'|'win64-sound'|
  'release-provenance'|'release-artifacts'|'release-tags'|'release-checks';
export interface CheckDefinition {
  readonly id:CheckId;readonly section:string;readonly label:string;
  readonly kind:CheckKind;readonly howToReview:string;
  readonly sourceCanValidate:boolean;readonly requiresHandsOn:boolean;
  readonly canCertifyRelease:false;
}
export interface CheckEntry {
  readonly definition:CheckDefinition;readonly status:CheckStatus;
  readonly automatic:boolean;readonly reviewerNote:string;readonly reviewedAt:number|null;
  readonly sourceFrame:bigint|null;readonly focus:Slot|null;
  readonly archiveIdentity:string;readonly evidenceOnly:true;
  readonly realEngineCertified:false;
}
export interface ChecklistState {
  readonly identity:string;readonly checks:readonly CheckEntry[];
  readonly sourceChecks:number;readonly sourceObserved:number;
  readonly humanObserved:number;readonly humanPending:number;
  readonly requiresRealUnrealQA:true;readonly requiresInstalledDeviceQA:true;
  readonly releaseApproved:false;readonly altersRelease:false;
}
export interface ChecklistReceipt {
  readonly accepted:boolean;readonly reason:'ok'|'missing'|'immutable'|'invalid'|'full'|'stale';
  readonly entry:CheckEntry|null;readonly revision:number;
}
export const CHECK_DEFINITIONS:readonly CheckDefinition[]=[
  {id:'archive-format',section:'Source',label:'Canonical v2 archive layout and checksum',kind:'format',howToReview:'Confirm decoder accepted exact length and CRC32.',sourceCanValidate:true,requiresHandsOn:false,canCertifyRelease:false},
  {id:'source-roster',section:'Source',label:'Six physical source actor identities',kind:'source',howToReview:'Confirm all six distinct actor identities are observed per sample.',sourceCanValidate:true,requiresHandsOn:false,canCertifyRelease:false},
  {id:'source-clock',section:'Source',label:'Monotonic active-clock samples',kind:'source',howToReview:'Check increasing active seconds and validated frame deltas.',sourceCanValidate:true,requiresHandsOn:false,canCertifyRelease:false},
  {id:'source-continuity',section:'Source',label:'Source-frame sequence continuity',kind:'source',howToReview:'Review any source gaps and whether captures span the desired period.',sourceCanValidate:true,requiresHandsOn:false,canCertifyRelease:false},
  {id:'source-quality',section:'Source',label:'Advisory source-quality thresholds',kind:'source',howToReview:'Review quality score and warnings, not official driving correctness.',sourceCanValidate:true,requiresHandsOn:false,canCertifyRelease:false},
  {id:'review-annotations',section:'Human review',label:'Review observations and annotate uncertain segments',kind:'human',howToReview:'Seek each flagged source time and record visible supporting samples.',sourceCanValidate:false,requiresHandsOn:false,canCertifyRelease:false},
  {id:'review-traffic',section:'Human review',label:'Inspect all five opponents per focus car',kind:'human',howToReview:'Check proximity and closing-speed windows without assigning collisions.',sourceCanValidate:false,requiresHandsOn:false,canCertifyRelease:false},
  {id:'review-inputs',section:'Human review',label:'Inspect steering, throttle and brake traces',kind:'human',howToReview:'Compare source inputs against telemetry and recorded driving context.',sourceCanValidate:false,requiresHandsOn:false,canCertifyRelease:false},
  {id:'review-gates',section:'Human review',label:'Do not infer gate authority from source frames',kind:'human',howToReview:'Verify authoritative gate receipts separately in Unreal gameplay.',sourceCanValidate:false,requiresHandsOn:false,canCertifyRelease:false},
  {id:'review-cameras',section:'Human review',label:'Check camera and schematic limitations',kind:'human',howToReview:'Compare sampled map and real rendered camera independently.',sourceCanValidate:false,requiresHandsOn:false,canCertifyRelease:false},
  {id:'ue-build',section:'Native Unreal',label:'UE 5.8 Editor and UHT clean compilation',kind:'engine',howToReview:'Build exact source SHA in licensed Unreal 5.8 workstation; retain real compiler logs.',sourceCanValidate:false,requiresHandsOn:true,canCertifyRelease:false},
  {id:'ue-race-loop',section:'Native Unreal',label:'Actual race start and finish lifecycle',kind:'engine',howToReview:'Drive a complete fresh race including countdown, gates and Results.',sourceCanValidate:false,requiresHandsOn:true,canCertifyRelease:false},
  {id:'ue-physics',section:'Native Unreal',label:'Six-body Chaos physics under load',kind:'engine',howToReview:'Inspect real actor movement, collisions, spawning and recovery on track.',sourceCanValidate:false,requiresHandsOn:true,canCertifyRelease:false},
  {id:'ue-hud',section:'Native Unreal',label:'Live HUD readability and input isolation',kind:'engine',howToReview:'Check compact and desktop HUD without altering race input routing.',sourceCanValidate:false,requiresHandsOn:true,canCertifyRelease:false},
  {id:'ue-garage',section:'Native Unreal',label:'Six-car Garage appearance and purchase guards',kind:'engine',howToReview:'Verify visuals, ownership, cosmetic controls and no unauthorized spending.',sourceCanValidate:false,requiresHandsOn:true,canCertifyRelease:false},
  {id:'ue-replay-summary',section:'Native Unreal',label:'Frozen-only Replay Studio Results summary',kind:'engine',howToReview:'Check frozen sample isolation, restart cleanup and read-only Results bridge.',sourceCanValidate:false,requiresHandsOn:true,canCertifyRelease:false},
  {id:'win64-packaging',section:'Installed Win64',label:'Cooked Win64 package from exact commit',kind:'installed',howToReview:'Cook and package real game; source archives are not an installer.',sourceCanValidate:false,requiresHandsOn:true,canCertifyRelease:false},
  {id:'win64-install',section:'Installed Win64',label:'Fresh install and cold boot',kind:'installed',howToReview:'Install on supported Windows hardware and launch without editor.',sourceCanValidate:false,requiresHandsOn:true,canCertifyRelease:false},
  {id:'win64-wheel-input',section:'Installed Win64',label:'Keyboard and steering input behavior',kind:'installed',howToReview:'Drive actual vehicle and inspect focus/pause/input loss.',sourceCanValidate:false,requiresHandsOn:true,canCertifyRelease:false},
  {id:'win64-gamepad',section:'Installed Win64',label:'Gamepad navigation and active controls',kind:'installed',howToReview:'Test controls without accidental Garage or HUD click-through.',sourceCanValidate:false,requiresHandsOn:true,canCertifyRelease:false},
  {id:'win64-race-restart',section:'Installed Win64',label:'Repeated fresh races and resets',kind:'installed',howToReview:'Verify teardown, respawns and counters after repeated runs.',sourceCanValidate:false,requiresHandsOn:true,canCertifyRelease:false},
  {id:'win64-resume',section:'Installed Win64',label:'Focus loss and suspension recovery',kind:'installed',howToReview:'Alt-tab, pause, resume and confirm correct stopped-state behavior.',sourceCanValidate:false,requiresHandsOn:true,canCertifyRelease:false},
  {id:'win64-export',section:'Installed Win64',label:'Local archive export with explicit consent',kind:'installed',howToReview:'Export real frozen capture; validate standalone offline and inspect privacy.',sourceCanValidate:false,requiresHandsOn:true,canCertifyRelease:false},
  {id:'win64-sound',section:'Installed Win64',label:'Audio and frame-time stability',kind:'installed',howToReview:'Measure frame-time and inspect engine/audio against actual hardware.',sourceCanValidate:false,requiresHandsOn:true,canCertifyRelease:false},
  {id:'release-provenance',section:'Release readiness',label:'Exact release source SHA and provenance',kind:'release',howToReview:'Inspect signed or documented source, CI inputs and human approvals.',sourceCanValidate:false,requiresHandsOn:true,canCertifyRelease:false},
  {id:'release-artifacts',section:'Release readiness',label:'Tested executable assets exist',kind:'release',howToReview:'Verify attached binaries, checksums and installer behavior independently.',sourceCanValidate:false,requiresHandsOn:true,canCertifyRelease:false},
  {id:'release-tags',section:'Release readiness',label:'Tag points to the reviewed commit',kind:'release',howToReview:'Check immutable tag, base/main history and build identification.',sourceCanValidate:false,requiresHandsOn:true,canCertifyRelease:false},
  {id:'release-checks',section:'Release readiness',label:'All required source and native gates pass',kind:'release',howToReview:'Review complete CI, Unreal, Win64 and manual QA evidence before publishing.',sourceCanValidate:false,requiresHandsOn:true,canCertifyRelease:false}
];
const MAX_NOTE=360;
const IDS=new Set(CHECK_DEFINITIONS.map(d=>d.id));
export function validCheckDefinitions():boolean {
  return IDS.size===CHECK_DEFINITIONS.length&&CHECK_DEFINITIONS.length===28&&
    CHECK_DEFINITIONS.every(d=>d.id.length>0&&d.label.length>0&&
      d.howToReview.length>0&&d.canCertifyRelease===false&&
      d.sourceCanValidate===(d.kind==='source'||d.kind==='format'));
}
export function autoCheckStatus(id:CheckId,audit:AuditSummary,
  timeline:ReplayTimeline):CheckStatus {
  switch(id){
    case 'archive-format':return 'observed';
    case 'source-roster':return audit.uniqueActors===6?'observed':'needs-attention';
    case 'source-clock':return audit.blocking===0?'observed':'needs-attention';
    case 'source-continuity':return timeline.sourceGaps===0?'observed':'needs-attention';
    case 'source-quality':return assessQuality(timeline).grade==='insufficient'?
      'needs-attention':'observed';
    default:return 'pending';
  }
}
export class HumanChecklist {
  private entries=new Map<CheckId,CheckEntry>();
  private serial=0;
  constructor(readonly timeline:ReplayTimeline,readonly audit=auditReplay(timeline)) {
    for(const definition of CHECK_DEFINITIONS){
      const automatic=definition.sourceCanValidate;
      this.entries.set(definition.id,{definition,
        status:automatic?autoCheckStatus(definition.id,audit,timeline):'pending',
        automatic,reviewerNote:'',reviewedAt:null,sourceFrame:null,focus:null,
        archiveIdentity:timeline.identity,evidenceOnly:true,realEngineCertified:false});
    }
  }
  get revision():number{return this.serial;}
  get size():number{return this.entries.size;}
  read(id:CheckId):CheckEntry|null{return this.entries.get(id)??null;}
  list(kind?:CheckKind):readonly CheckEntry[] {
    const values=[...this.entries.values()];
    return kind?values.filter(e=>e.definition.kind===kind):values;
  }
  /** A browser review can record a human claim, not certify actual hardware. */
  mark(id:CheckId,status:CheckStatus,reviewerNote:string,reviewedAt:number,
    sourceFrame:bigint|null=null,focus:Slot|null=null):ChecklistReceipt {
    if(!IDS.has(id)||!this.entries.has(id))return this.refuse('missing');
    const previous=this.entries.get(id)!;
    if(previous.automatic)return this.refuse('immutable');
    if(!['pending','needs-attention','observed','not-applicable'].includes(status)||
      typeof reviewerNote!=='string'||reviewerNote.length>MAX_NOTE||
      !finite(reviewedAt)||reviewedAt<0||reviewedAt>8.64e15||
      (status==='observed'&&reviewerNote.trim().length<8)||
      (status==='not-applicable'&&reviewerNote.trim().length<8)||
      (sourceFrame!==null&&this.timeline.sourceFrameIndex(sourceFrame)<0)||
      (focus!==null&&(!Number.isInteger(focus)||focus<0||focus>=6)))
      return this.refuse('invalid');
    const entry:CheckEntry={...previous,status,
      reviewedAt:status==='pending'?null:reviewedAt,
      reviewerNote:status==='pending'?'':reviewerNote.trim(),
      sourceFrame:status==='pending'?null:sourceFrame,
      focus:status==='pending'?null:focus};
    this.entries.set(id,entry);this.serial++;
    return {accepted:true,reason:'ok',entry,revision:this.serial};
  }
  clearHuman():void {
    for(const [id,entry] of this.entries)if(!entry.automatic)this.entries.set(id,{
      ...entry,status:'pending',reviewerNote:'',reviewedAt:null,sourceFrame:null,focus:null});
    this.serial++;
  }
  summary():ChecklistState {
    const checks=this.list(),source=checks.filter(c=>c.automatic),human=checks.filter(c=>!c.automatic);
    return {identity:this.timeline.identity,checks,sourceChecks:source.length,
      sourceObserved:source.filter(c=>c.status==='observed').length,
      humanObserved:human.filter(c=>c.status==='observed').length,
      humanPending:human.filter(c=>c.status==='pending').length,
      requiresRealUnrealQA:true,requiresInstalledDeviceQA:true,
      releaseApproved:false,altersRelease:false};
  }
  exportLocal(explicitConsent:boolean):string|null {
    if(!explicitConsent)return null;
    const data=this.summary();
    return JSON.stringify({format:'latebrake-source-human-qa',version:1,
      identity:data.identity,sourceOnly:true,releaseApproved:false,
      requiresRealUnrealQA:true,requiresInstalledDeviceQA:true,
      checks:data.checks.map(e=>({id:e.definition.id,label:e.definition.label,
        status:e.status,automatic:e.automatic,reviewerNote:e.reviewerNote,
        reviewedAt:e.reviewedAt,sourceFrame:e.sourceFrame?.toString()??null,
        focus:e.focus,realEngineCertified:false}))},null,2);
  }
  private refuse(reason:ChecklistReceipt['reason']):ChecklistReceipt {
    return {accepted:false,reason,entry:null,revision:this.serial};
  }
}
