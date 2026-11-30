import {speedKmh,checksumLabel,
  type Archive,type ReportProvenance,type Slot} from './domain.js';
import {ReplayTimeline} from './timeline.js';
import {buildDebrief,type Debrief} from './insights.js';
import type {ReviewNote} from './annotations.js';
import type {ReviewClip} from './clips.js';

/** Browser policy deliberately never stores consent or private recordings. */
export interface ExportConsent {
  readonly explicitlyConfirmed:boolean;
  readonly localDownloadOnly:true;
  readonly includeSourceTimes:boolean;
  readonly includeWorldCoordinates:boolean;
  readonly includeRawActorIds:boolean;
  readonly publishToNetwork:false;
  readonly permitGameplayImport:false;
}
export const DEFAULT_CONSENT:ExportConsent={explicitlyConfirmed:false,
  localDownloadOnly:true,includeSourceTimes:false,includeWorldCoordinates:false,
  includeRawActorIds:false,publishToNetwork:false,permitGameplayImport:false};
export function validConsent(value:ExportConsent):boolean {
  return value.explicitlyConfirmed&&value.localDownloadOnly&&
    !value.publishToNetwork&&!value.permitGameplayImport;
}
export interface ExportSummary {
  readonly provenance:ReportProvenance;
  readonly quality:string;readonly score:number;
  readonly durationSeconds:number;readonly frames:number;readonly sourceGaps:number;
  readonly observations:readonly {slot:Slot;meanSpeedKmh:number;
    peakSpeedKmh:number;pathMeters:number;brakingSeconds:number}[];
  readonly events:readonly {kind:string;slot:Slot;other:Slot|null;value:number;
    seconds?:number}[];
  readonly includesPrivateCoordinates:false;
  readonly includesRawActors:false;
  readonly officialTiming:false;
  readonly awards:false;
  readonly gameplayImportAllowed:false;
}
export function provenance(archive:Archive):ReportProvenance {
  return {format:'latebrake-replay-web-review',version:1,sourceOnly:true,
    official:false,imported:true,checksum:checksumLabel(archive.checksum)};
}
export function makeSummary(timeline:ReplayTimeline,debrief:Debrief,
  consent:ExportConsent):ExportSummary|null {
  if(!validConsent(consent))return null;
  return {provenance:provenance(timeline.archive),quality:debrief.quality.grade,
    score:debrief.quality.score,durationSeconds:timeline.duration,frames:timeline.size,
    sourceGaps:timeline.sourceGaps,observations:debrief.stats.cars.map(car=>({
      slot:car.slot,meanSpeedKmh:car.speedKmh.mean,peakSpeedKmh:car.speedKmh.maximum,
      pathMeters:car.pathMeters,brakingSeconds:car.brakingSeconds})),
    events:debrief.events.slice(0,512).map(e=>({kind:e.kind,slot:e.slot,
      other:e.other,value:e.value,...(consent.includeSourceTimes?{seconds:e.time}:{})})),
    includesPrivateCoordinates:false,includesRawActors:false,
    officialTiming:false,awards:false,gameplayImportAllowed:false};
}
export interface DetailedExport {
  readonly format:'latebrake-replay-web-data';readonly version:1;
  readonly sourceOnly:true;readonly networkTransfer:false;
  readonly recordIdentity:string;readonly count:number;
  readonly rows:readonly Record<string,string|number>[];
  readonly includesSourceTimes:boolean;readonly includesCoordinates:boolean;
  readonly includesActorIds:boolean;
}
export function makeDetailedExport(timeline:ReplayTimeline,consent:ExportConsent,
  slots:readonly Slot[]):DetailedExport|null {
  if(!validConsent(consent)||slots.length===0||slots.length>6)return null;
  const unique=new Set(slots);
  if(unique.size!==slots.length||slots.some(slot=>slot<0||slot>=6))return null;
  const rows:Array<Record<string,string|number>>=[];
  for(const frame of timeline.frames)for(const slot of slots) {
    const car=frame.cars[slot];
    const item:Record<string,string|number>={sourceFrame:frame.sourceFrame.toString(),
      slot,speedKmh:speedKmh(car),steering:car.steering,
      throttle:car.throttle,brake:car.brake,roadConfidence:car.roadConfidence};
    if(consent.includeSourceTimes)item.activeSeconds=frame.activeSeconds;
    if(consent.includeWorldCoordinates){item.worldXcm=car.position.x;
      item.worldYcm=car.position.y;item.worldZcm=car.position.z;}
    if(consent.includeRawActorIds)item.actorId=car.actor.toString();
    rows.push(item);
  }
  return {format:'latebrake-replay-web-data',version:1,sourceOnly:true,
    networkTransfer:false,recordIdentity:timeline.identity,count:rows.length,rows,
    includesSourceTimes:consent.includeSourceTimes,
    includesCoordinates:consent.includeWorldCoordinates,
    includesActorIds:consent.includeRawActorIds};
}
/** Spreadsheet formula guards protect user-generated annotations on CSV exports. */
export function csvEscape(value:unknown):string {
  let raw=String(value??'');
  raw=raw.replace(/\r\n?|\n/g,' ');
  if(/^[\s]*[=+\-@]/u.test(raw))raw="'"+raw;
  return '"'+raw.replace(/"/g,'""')+'"';
}
export function notesCsv(notes:readonly ReviewNote[],consent:ExportConsent):string|null {
  if(!validConsent(consent))return null;
  const lines=['kind,severity,slot,source_frame,reviewed,tags,note'];
  if(consent.includeSourceTimes)lines[0]+=',active_seconds';
  for(const note of notes) {
    const cells=[note.kind,note.severity,note.slot===null?'':String(note.slot),
      note.frame,note.reviewed?'true':'false',note.tags.join(';'),note.text];
    if(consent.includeSourceTimes)cells.push(String(note.time));
    lines.push(cells.map(csvEscape).join(','));
  }
  return lines.join('\r\n')+'\r\n';
}
export function clipsCsv(clips:readonly ReviewClip[],consent:ExportConsent):string|null {
  if(!validConsent(consent))return null;
  const lines=['label,slot,duration_seconds,notes,pinned'];
  if(consent.includeSourceTimes)lines[0]+=',start_seconds,end_seconds';
  for(const clip of clips) {
    const row=[clip.label,String(clip.focus),String(clip.end-clip.start),
      clip.notes,String(clip.pinned)];
    if(consent.includeSourceTimes)row.push(String(clip.start),String(clip.end));
    lines.push(row.map(csvEscape).join(','));
  }
  return lines.join('\r\n')+'\r\n';
}
export function safeExportName(identity:string,suffix:string):string {
  const safe=identity.replace(/[^a-zA-Z0-9_-]/g,'_').slice(0,64);
  const ext=suffix.replace(/[^a-zA-Z0-9]/g,'').slice(0,12);
  return `latebrake-${safe||'review'}.${ext||'json'}`;
}
export function createLocalDownload(content:string,filename:string,
  mediaType='application/json'):void {
  if(typeof document==='undefined'||typeof URL==='undefined')
    throw new Error('Local download requires a browser context');
  const data=new Blob([content],{type:mediaType+';charset=utf-8'});
  const href=URL.createObjectURL(data),a=document.createElement('a');
  a.href=href;a.download=filename;a.rel='noopener noreferrer';a.hidden=true;
  document.body.append(a);
  try{a.click();}finally{a.remove();URL.revokeObjectURL(href);}
}
export function downloadWithConsent(timeline:ReplayTimeline,
  consent:ExportConsent,format:'summary'|'telemetry',slots:readonly Slot[]):boolean {
  if(!validConsent(consent))return false;
  if(format==='summary') {
    const data=makeSummary(timeline,buildDebrief(timeline),consent);
    if(!data)return false;
    createLocalDownload(JSON.stringify(data,null,2),safeExportName(timeline.identity,'json'));
    return true;
  }
  const data=makeDetailedExport(timeline,consent,slots);
  if(!data)return false;
  createLocalDownload(JSON.stringify(data,null,2),
    safeExportName(timeline.identity+'-telemetry','json'));
  return true;
}
