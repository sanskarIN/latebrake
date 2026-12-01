import {clamp,finite,type Slot,type TimeWindow} from './domain.js';
import {ReplayTimeline} from './timeline.js';
import {ReviewNotebook,type ReviewNote} from './annotations.js';
import {ClipLibrary,type ReviewClip} from './clips.js';
import {detectReplayEvents,type ReplayEvent} from './events.js';
import {auditReplay,type AuditSummary} from './audit.js';

/** Human-review coverage is distinct from source sample coverage and race qualification. */
export interface ReviewInterval {
  readonly start:number;readonly end:number;readonly kinds:readonly string[];
  readonly notes:number;readonly clips:number;readonly observed:true;
}
export interface ReviewGap {
  readonly start:number;readonly end:number;readonly seconds:number;
  readonly priority:'high'|'medium'|'low';readonly reason:string;
  readonly firstFrame:bigint;readonly lastFrame:bigint;
  readonly sourceOnly:true;
}
export interface CoverageSnapshot {
  readonly identity:string;readonly sourceFrameCount:number;
  readonly sampledSeconds:number;readonly reviewedSeconds:number;
  readonly reviewedFraction:number;readonly notes:number;readonly reviewedNotes:number;
  readonly clips:number;readonly intervals:readonly ReviewInterval[];
  readonly gaps:readonly ReviewGap[];readonly highPriorityGaps:number;
  readonly sourceGaps:number;readonly completeness:'partial'|'marked-all';
  readonly officialValidated:false;readonly realEngineCertified:false;
}
export interface ReviewCoveragePolicy {
  readonly annotationRadiusSeconds:number;readonly minimumGapSeconds:number;
  readonly maxGaps:number;readonly eventPriorityRadiusSeconds:number;
}
export const COVERAGE_DEFAULTS:ReviewCoveragePolicy={
  annotationRadiusSeconds:0.25,minimumGapSeconds:0.1,
  maxGaps:128,eventPriorityRadiusSeconds:0.3
};
export function validCoveragePolicy(policy:ReviewCoveragePolicy):boolean {
  return Object.values(policy).every(finite)&&
    policy.annotationRadiusSeconds>=0&&policy.annotationRadiusSeconds<=30&&
    policy.minimumGapSeconds>=0&&policy.minimumGapSeconds<=120&&
    Number.isInteger(policy.maxGaps)&&policy.maxGaps>=1&&policy.maxGaps<=1024&&
    policy.eventPriorityRadiusSeconds>=0&&policy.eventPriorityRadiusSeconds<=30;
}
function overlap(a:TimeWindow,b:TimeWindow):number {
  return Math.max(0,Math.min(a.end,b.end)-Math.max(a.start,b.start));
}
export function mergeReviewWindows(windows:readonly (TimeWindow&{
  kinds?:readonly string[];notes?:number;clips?:number})[],range:TimeWindow):readonly ReviewInterval[] {
  const bounded=windows.filter(w=>finite(w.start)&&finite(w.end)&&w.start<=w.end)
    .map(w=>({start:clamp(w.start,range.start,range.end),
      end:clamp(w.end,range.start,range.end),
      kinds:w.kinds??[],notes:w.notes??0,clips:w.clips??0}))
    .filter(w=>w.start<=w.end)
    .sort((a,b)=>a.start-b.start||a.end-b.end);
  const result:ReviewInterval[]=[];
  for(const w of bounded){
    const last=result.at(-1);
    if(last&&w.start<=last.end+1e-8){
      result[result.length-1]={start:last.start,end:Math.max(last.end,w.end),
        kinds:[...new Set([...last.kinds,...w.kinds])],
        notes:last.notes+w.notes,clips:last.clips+w.clips,observed:true};
    } else result.push({...w,observed:true});
  }
  return result;
}
export function complementWindows(range:TimeWindow,
  reviewed:readonly ReviewInterval[]):readonly TimeWindow[] {
  const result:TimeWindow[]=[];let cursor=range.start;
  for(const w of reviewed){
    if(w.start>cursor+1e-8)result.push({start:cursor,end:w.start});
    cursor=Math.max(cursor,w.end);
  }
  if(cursor<range.end-1e-8)result.push({start:cursor,end:range.end});
  return result;
}
function relevantEvents(events:readonly ReplayEvent[],range:TimeWindow):readonly ReplayEvent[] {
  return events.filter(e=>e.time>=range.start&&e.time<=range.end);
}
function priorityForGap(gap:TimeWindow,events:readonly ReplayEvent[],
  audit:AuditSummary,policy:ReviewCoveragePolicy):{priority:ReviewGap['priority'];reason:string} {
  const high=events.some(event=>[
    'source-gap','low-road-evidence','sharp-steer','nearby-traffic'
  ].includes(event.kind)&&event.time>=gap.start-policy.eventPriorityRadiusSeconds&&
    event.time<=gap.end+policy.eventPriorityRadiusSeconds);
  const auditNear=audit.selectedFindings.some(f=>f.severity==='blocking'&&
    f.activeSeconds>=gap.start-policy.eventPriorityRadiusSeconds&&
    f.activeSeconds<=gap.end+policy.eventPriorityRadiusSeconds);
  if(high||auditNear)return {priority:'high',reason:'Unreviewed source marker or audit warning'};
  if(gap.end-gap.start>=1)return {priority:'medium',reason:'Long unreviewed sampled interval'};
  return {priority:'low',reason:'Unannotated sampled interval'};
}
function localFrames(timeline:ReplayTimeline,range:TimeWindow):[bigint,bigint] {
  const start=timeline.nearestFrame(range.start)?.sourceFrame??timeline.frames[0].sourceFrame;
  const end=timeline.nearestFrame(range.end)?.sourceFrame??timeline.frames.at(-1)!.sourceFrame;
  return [start,end];
}
export function calculateReviewCoverage(timeline:ReplayTimeline,notebook:ReviewNotebook,
  library:ClipLibrary,events:readonly ReplayEvent[]=detectReplayEvents(timeline),
  audit:AuditSummary=auditReplay(timeline),
  policy:ReviewCoveragePolicy=COVERAGE_DEFAULTS):CoverageSnapshot {
  if(timeline.identity!==notebook.timeline.identity||
    timeline.identity!==library.timeline.identity||
    timeline.identity!==audit.archiveIdentity||!validCoveragePolicy(policy))
    throw new Error('Review coverage cannot combine foreign or invalid evidence');
  const notes=notebook.list(),clips=library.list(),range=timeline.range;
  const windows:Array<TimeWindow&{kinds:readonly string[];notes:number;clips:number}>=[];
  for(const note of notes)if(note.reviewed){
    windows.push({start:note.time-policy.annotationRadiusSeconds,
      end:note.time+policy.annotationRadiusSeconds,kinds:[note.kind],notes:1,clips:0});
  }
  for(const clip of clips){
    windows.push({start:clip.start,end:clip.end,kinds:['clip'],notes:0,clips:1});
  }
  const intervals=mergeReviewWindows(windows,range);
  const reviewedSeconds=intervals.reduce((sum,w)=>sum+w.end-w.start,0);
  const candidates=complementWindows(range,intervals)
    .filter(gap=>gap.end-gap.start>=policy.minimumGapSeconds);
  const gaps=candidates.map(gap=>{
    const nearby=relevantEvents(events,gap),level=priorityForGap(gap,nearby,audit,policy),
      frames=localFrames(timeline,gap);
    return {start:gap.start,end:gap.end,seconds:gap.end-gap.start,
      priority:level.priority,reason:level.reason,firstFrame:frames[0],
      lastFrame:frames[1],sourceOnly:true as const};
  }).sort((a,b)=>a.priority===b.priority?b.seconds-a.seconds:
    a.priority==='high'?-1:b.priority==='high'?1:
    a.priority==='medium'?-1:1).slice(0,policy.maxGaps);
  const covered=reviewedSeconds/timeline.duration;
  return {identity:timeline.identity,sourceFrameCount:timeline.size,
    sampledSeconds:timeline.duration,reviewedSeconds,
    reviewedFraction:clamp(covered,0,1),notes:notes.length,
    reviewedNotes:notes.filter(n=>n.reviewed).length,clips:clips.length,
    intervals,gaps,highPriorityGaps:gaps.filter(g=>g.priority==='high').length,
    sourceGaps:timeline.sourceGaps,completeness:covered>=1-1e-8?'marked-all':'partial',
    officialValidated:false,realEngineCertified:false};
}
export function reviewWorklist(snapshot:CoverageSnapshot,limit=10):readonly ReviewGap[] {
  if(!Number.isInteger(limit)||limit<1||limit>1024)
    throw new RangeError('Review worklist limit must be 1..1024');
  return snapshot.gaps.slice(0,limit);
}
export function coverageReadout(snapshot:CoverageSnapshot):string {
  return `${(snapshot.reviewedFraction*100).toFixed(1)}% marked for human review, `+
    `${snapshot.highPriorityGaps} priority gap(s). This is not an official QA pass.`;
}
/** How much of a selected interval falls inside reviewed windows. */
export function intervalCoverage(snapshot:CoverageSnapshot,range:TimeWindow):number {
  if(!finite(range.start)||!finite(range.end)||range.end<=range.start)return 0;
  const covered=snapshot.intervals.reduce((sum,w)=>sum+overlap(w,range),0);
  return clamp(covered/(range.end-range.start),0,1);
}
export function reviewerFocusCounts(notes:readonly ReviewNote[],clips:readonly ReviewClip[]):
  readonly {slot:Slot;reviewedNotes:number;clips:number;unreviewedNotes:number}[] {
  const result:Array<{slot:Slot;reviewedNotes:number;clips:number;unreviewedNotes:number}>=[];
  for(let slot=0;slot<6;slot++) {
    result.push({slot:slot as Slot,reviewedNotes:notes.filter(n=>n.slot===slot&&n.reviewed).length,
      clips:clips.filter(c=>c.focus===slot).length,
      unreviewedNotes:notes.filter(n=>n.slot===slot&&!n.reviewed).length});
  }
  return result;
}
