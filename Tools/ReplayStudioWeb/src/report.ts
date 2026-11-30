import {CAR_COUNT,COLORS,checksumLabel,secondsLabel,numberLabel,
  type Slot} from './domain.js';
import {ReplayTimeline} from './timeline.js';
import {buildDebrief,type Debrief} from './insights.js';
import {auditReplay,type AuditSummary,groupAuditFindings} from './audit.js';
import {type ReviewNote} from './annotations.js';
import {type ReviewClip} from './clips.js';
import {type ExportConsent,validConsent} from './privacy.js';
import {compareSessions} from './comparison.js';
import {telemetrySeries,downsampleExtrema,type Channel} from './telemetry.js';

export interface ReportOptions {
  readonly title:string;
  readonly includeInsights:boolean;
  readonly includeEvents:boolean;
  readonly includeAudit:boolean;
  readonly includeNotes:boolean;
  readonly includeClips:boolean;
  readonly includeCharts:boolean;
  readonly includeComparison:boolean;
  readonly selectedSlots:readonly Slot[];
  readonly eventCap:number;
  readonly showPreciseTimes:boolean;
}
export const DEFAULT_REPORT:ReportOptions={
  title:'LateBrake Replay Studio — Offline source review',
  includeInsights:true,includeEvents:true,includeAudit:true,
  includeNotes:true,includeClips:true,includeCharts:true,
  includeComparison:true,selectedSlots:[0,1,2,3,4,5],
  eventCap:100,showPreciseTimes:false
};
export interface ReportArtifact {
  readonly valid:boolean;readonly reason:string|null;
  readonly html:string;readonly bytes:number;readonly sourceOnly:true;
  readonly official:false;readonly networkTransfer:false;
  readonly containsRawActorIds:false;
}
const MAX_TITLE=128;
export function escapeHtml(value:unknown):string {
  return String(value??'').replace(/&/g,'&amp;').replace(/</g,'&lt;')
    .replace(/>/g,'&gt;').replace(/"/g,'&quot;').replace(/'/g,'&#39;');
}
function safeText(value:string,max=320):string {
  return escapeHtml(value.slice(0,max));
}
function formatTime(timeline:ReplayTimeline,time:number,precise:boolean):string {
  return precise?time.toFixed(6):secondsLabel(time-timeline.firstSeconds);
}
function row(label:string,value:unknown):string {
  return `<tr><th scope="row">${escapeHtml(label)}</th><td>${escapeHtml(value)}</td></tr>`;
}
function table(headers:readonly string[],rows:readonly (readonly string[])[],
  caption:string):string {
  return `<table><caption>${escapeHtml(caption)}</caption><thead><tr>`+
    headers.map(header=>`<th scope="col">${escapeHtml(header)}</th>`).join('')+
    '</tr></thead><tbody>'+rows.map(cells=>'<tr>'+cells.map(value=>
      `<td>${escapeHtml(value)}</td>`).join('')+'</tr>').join('')+'</tbody></table>';
}
function chartSvg(timeline:ReplayTimeline,slots:readonly Slot[],channel:Channel):string {
  const width=860,height=230,left=50,top=20,graphWidth=width-left-20,
    graphHeight=height-top-36;
  const lines: string[]=[];
  let min=Infinity,max=-Infinity;
  for(const slot of slots) {
    const source=telemetrySeries(timeline,slot,channel);
    min=Math.min(min,source.min);max=Math.max(max,source.max);
  }
  if(!Number.isFinite(min)||!Number.isFinite(max))return '';
  if(min===max){min-=1;max+=1;}
  const y=(value:number)=>top+graphHeight-(value-min)/(max-min)*graphHeight;
  const x=(time:number)=>left+(time-timeline.firstSeconds)/timeline.duration*graphWidth;
  for(const slot of slots) {
    const source=telemetrySeries(timeline,slot,channel);
    const decimated=downsampleExtrema(source.points,300);
    const points=decimated.map(p=>`${x(p.time).toFixed(2)},${y(p.value).toFixed(2)}`).join(' ');
    lines.push(`<polyline fill="none" stroke="${COLORS[slot]}" stroke-width="2" points="${points}"/>`);
  }
  const labels=Array.from({length:5},(_,i)=>{
    const value=min+(max-min)*i/4,baseline=y(value);
    return `<g><line x1="${left}" y1="${baseline.toFixed(2)}" `+
      `x2="${width-20}" y2="${baseline.toFixed(2)}" stroke="#CAD4E0"/>`+
      `<text x="${left-6}" y="${baseline+3}" fill="#345" text-anchor="end" `+
      `font-size="10">${value.toFixed(1)}</text></g>`;
  }).join('');
  return `<svg role="img" aria-label="Source-only ${escapeHtml(channel)} chart for `+
    `${slots.length} cars" viewBox="0 0 ${width} ${height}" `+
    `xmlns="http://www.w3.org/2000/svg" class="chart">`+
    `<rect x="0" y="0" width="${width}" height="${height}" fill="#F7F9FC"/>`+
    labels+lines.join('')+
    `<text x="${left}" y="${height-9}" fill="#345" font-size="10">`+
    `Elapsed sample window: ${escapeHtml(secondsLabel(timeline.duration))}</text></svg>`;
}
function statsSection(debrief:Debrief,timeline:ReplayTimeline,slots:readonly Slot[]):string {
  const body=slots.map(slot=>{
    const stats=debrief.stats.cars[slot];
    return [`Car ${slot+1}`,numberLabel(stats.speedKmh.mean,2),
      numberLabel(stats.speedKmh.maximum,2),numberLabel(stats.pathMeters,2),
      numberLabel(stats.brakingSeconds,3),numberLabel(stats.roadConfidence.minimum,3)];
  });
  return `<section id="cars"><h2>Six-car sampled statistics</h2>`+
    `<p>Source window: ${escapeHtml(secondsLabel(timeline.duration))}; `+
    `no official ranking is known.</p>`+
    table(['Slot','Mean speed (km/h)','Peak speed','Sampled path (m)',
      'Braking time (s)','Minimum contact confidence'],body,'Read-only car metrics')+
    '</section>';
}
function insightsSection(debrief:Debrief):string {
  const rows=debrief.insights.map(i=>
    `<li class="insight"><strong>${escapeHtml(i.title)}</strong> `+
    `<span class="tag">${escapeHtml(i.strength)}</span>`+
    `<p>${escapeHtml(i.detail)}</p></li>`);
  return `<section id="insights"><h2>Advisory insights</h2><ul>${rows.join('')}</ul></section>`;
}
function eventsSection(timeline:ReplayTimeline,debrief:Debrief,cap:number,
  includeTimes:boolean):string {
  const rows=debrief.events.slice(0,cap).map(e=>[
    formatTime(timeline,e.time,includeTimes),`Car ${e.slot+1}`,
    e.other===null?'—':`Car ${e.other+1}`,e.summary,numberLabel(e.value,3)]);
  return `<section id="events"><h2>Source advisory events</h2><p>Showing `+
    `${rows.length} of ${debrief.events.length}. Markers are not official penalties.</p>`+
    table(['Elapsed','Car','Other','Observed marker','Value'],rows,'Sampled event markers')+'</section>';
}
function auditSection(audit:AuditSummary):string {
  const grouped=groupAuditFindings(audit).map(g=>[
    g.code,String(g.count),g.severity,g.firstFrame.toString()]);
  return `<section id="audit"><h2>Integrity and sampling audit</h2>`+
    `<p>${audit.inspectedFrames} parsed frames, ${audit.uniqueActors} observed identities, `+
    `${audit.frameGaps} source gaps. ${audit.warnings} warnings, `+
    `${audit.notices} notices. Format-valid does not authenticate game provenance.</p>`+
    table(['Finding','Count','Severity','First source frame'],grouped,
      'Non-authoritative source audit')+'</section>';
}
function notesSection(timeline:ReplayTimeline,notes:readonly ReviewNote[],
  precise:boolean):string {
  const rows=notes.map(note=>[formatTime(timeline,note.time,precise),
    note.slot===null?'All':`Car ${note.slot+1}`,note.kind,
    note.severity,note.text,note.reviewed?'Reviewed':'Pending']);
  return `<section id="notes"><h2>Human review notes</h2>`+
    table(['Elapsed','Car','Type','Importance','Note','Status'],rows,
      'Explicitly added local annotations')+'</section>';
}
function clipsSection(timeline:ReplayTimeline,clips:readonly ReviewClip[],
  precise:boolean):string {
  const rows=clips.map(clip=>[clip.label,`Car ${clip.focus+1}`,
    formatTime(timeline,clip.start,precise),formatTime(timeline,clip.end,precise),
    numberLabel(clip.end-clip.start,2),clip.notes]);
  return `<section id="clips"><h2>Review segments</h2>`+
    table(['Label','Car','Start','End','Duration','Notes'],rows,
      'Local timeline clips — no video media created')+'</section>';
}
function compareSection(timeline:ReplayTimeline,other:ReplayTimeline):string {
  const result=compareSessions(timeline,other);
  const rows=result.cars.map(c=>[`Car ${c.slot+1}`,
    numberLabel(c.first.speedKmh.mean,2),numberLabel(c.second.speedKmh.mean,2),
    numberLabel(c.meanSpeedDeltaKmh,2),numberLabel(c.pathDeltaMeters,2)]);
  return `<section id="comparison"><h2>Second imported recording</h2>`+
    '<p>Sampled deltas are not finish order, standings, or official timing.</p>'+
    table(['Car','First mean km/h','Second mean km/h','Difference','Path delta (m)'],
      rows,'Non-authoritative comparative telemetry')+'</section>';
}
const PRINT_CSS=`
:root{font-family:system-ui,-apple-system,sans-serif;color:#172638;background:#eef3f9}
*{box-sizing:border-box}body{margin:0;line-height:1.6}
header{background:#0c1b2c;color:#f5f8fc;padding:38px max(22px,calc((100vw - 1020px)/2))}
header h1{font-size:29px;letter-spacing:-.04em;margin:7px 0}
header p{max-width:800px;color:#cadaed;margin:5px 0}
main{max-width:1020px;margin:auto;padding:25px 22px 55px}
section{background:white;border:1px solid #cbd6e5;border-radius:11px;margin:16px 0;
 padding:22px;break-inside:avoid}
section h2{margin:0 0 12px;font-size:21px;color:#14263e}
p{font-size:13px;line-height:1.7}h3{margin:0 0 8px}ul{padding-left:24px}
pre{white-space:pre-wrap;word-break:break-word}
summary,th,td{font-size:12px}table{border-collapse:collapse;width:100%;margin:14px 0}
table caption{font-size:11px;text-align:left;color:#546a82;padding-bottom:6px}
th,td{padding:9px;text-align:left;border-bottom:1px solid #e0e7f0;vertical-align:top;overflow-wrap:anywhere}
thead th{background:#eaf1f8;font-size:11px;color:#27425d}
th[scope=row]{min-width:135px}.tag{color:#43627b;background:#edf3f8;
 border-radius:5px;padding:2px 5px;font-size:10px}.insight{margin-bottom:12px}
.insight p{margin:4px 0 10px}.chart{display:block;width:100%;height:auto;margin:12px 0}
.marker{border-radius:5px;background:#ffe7ad;color:#463316;padding:3px 6px;display:inline-block}
footer{max-width:1020px;margin:auto;padding:0 22px 35px;color:#546a82;font-size:11px}
@media print{body{background:white}header{padding:20px;background:#fff;color:#111;border-bottom:3px solid #126959}
header p{color:#345}main{padding:10px}section{padding:10px;margin:8px 0;border:0;border-top:1px solid #bbb}
footer{padding:5px}a{color:#111}thead{display:table-header-group}tr{break-inside:avoid}}
`;
export function reportOptionsValid(o:ReportOptions):boolean {
  return o.title.length>0&&o.title.length<=MAX_TITLE&&
    Number.isInteger(o.eventCap)&&o.eventCap>=0&&o.eventCap<=500&&
    o.selectedSlots.length>0&&o.selectedSlots.length<=CAR_COUNT&&
    new Set(o.selectedSlots).size===o.selectedSlots.length&&
    o.selectedSlots.every(slot=>Number.isInteger(slot)&&slot>=0&&slot<CAR_COUNT);
}
export function buildHtmlReport(timeline:ReplayTimeline,consent:ExportConsent,
  options:ReportOptions=DEFAULT_REPORT,notes:readonly ReviewNote[]=[],
  clips:readonly ReviewClip[]=[],comparison:ReplayTimeline|null=null):ReportArtifact {
  if(!validConsent(consent))return {valid:false,reason:'consent',html:'',bytes:0,
    sourceOnly:true,official:false,networkTransfer:false,containsRawActorIds:false};
  if(!reportOptionsValid(options))return {valid:false,reason:'options',html:'',bytes:0,
    sourceOnly:true,official:false,networkTransfer:false,containsRawActorIds:false};
  const debrief=buildDebrief(timeline);
  const audit=auditReplay(timeline);
  const sections=[statsSection(debrief,timeline,options.selectedSlots)];
  if(options.includeCharts){
    const speed=chartSvg(timeline,options.selectedSlots,'speed');
    const brakes=chartSvg(timeline,options.selectedSlots,'brake');
    sections.push(`<section id="charts"><h2>Sampled telemetry charts</h2>`+
      '<p>Chart lines are imported observations, not engine-rendered gameplay.</p>'+
      speed+brakes+'</section>');
  }
  if(options.includeInsights)sections.push(insightsSection(debrief));
  if(options.includeEvents)sections.push(eventsSection(timeline,debrief,options.eventCap,
    options.showPreciseTimes&&consent.includeSourceTimes));
  if(options.includeAudit)sections.push(auditSection(audit));
  if(options.includeNotes)sections.push(notesSection(timeline,notes,
    options.showPreciseTimes&&consent.includeSourceTimes));
  if(options.includeClips)sections.push(clipsSection(timeline,clips,
    options.showPreciseTimes&&consent.includeSourceTimes));
  if(options.includeComparison&&comparison)sections.push(compareSection(timeline,comparison));
  const html='<!doctype html><html lang="en"><head><meta charset="utf-8">'+
    '<meta name="viewport" content="width=device-width,initial-scale=1">'+
    '<meta name="referrer" content="no-referrer">'+
    '<meta http-equiv="Content-Security-Policy" content="default-src &#39;none&#39;; '+
    'style-src &#39;unsafe-inline&#39;; img-src data:; connect-src &#39;none&#39;; '+
    'script-src &#39;none&#39;; object-src &#39;none&#39;">'+
    `<title>${safeText(options.title,MAX_TITLE)}</title><style>${PRINT_CSS}</style>`+
    '</head><body><header><small>LateBrake · Offline Replay Studio</small>'+
    `<h1>${safeText(options.title,MAX_TITLE)}</h1>`+
    '<p class="marker">SOURCE-ONLY / IMPORTED / NOT GAMEPLAY CERTIFICATION</p>'+
    '<p>This private report was explicitly exported from a local replay. '+
    'No official ranking, race time, credit, record or engine authenticity is implied.</p></header>'+
    '<main><section><h2>Source evidence</h2><table><tbody>'+
    row('Format','LBRSTUD2 v2')+
    row('Archive checksum (CRC32)',checksumLabel(timeline.archive.checksum))+
    row('Source identity',timeline.identity)+
    row('Frame count',timeline.size)+row('Window length',secondsLabel(timeline.duration))+
    row('Review quality',`${debrief.quality.grade} (${debrief.quality.score}/100)`)+
    row('Official or native authenticated','No')+
    '</tbody></table></section>'+sections.join('')+'</main>'+
    '<footer>Offline evidence review only. No remote resources, scripts, analytics, '+
    'upload, engine control or official scoring.</footer></body></html>';
  return {valid:true,reason:null,html,bytes:new TextEncoder().encode(html).length,
    sourceOnly:true,official:false,networkTransfer:false,containsRawActorIds:false};
}
