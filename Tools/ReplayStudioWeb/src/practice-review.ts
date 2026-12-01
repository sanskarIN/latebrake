import {CAR_COUNT,clamp,finite,type Slot} from './domain.js';
import {ReplayTimeline} from './timeline.js';
import {analyzeSession,type SessionStats} from './statistics.js';
import {detectReplayEvents,type ReplayEvent} from './events.js';
import {assessQuality,type QualityReport} from './quality.js';
import {extractRoute,type RouteSummary} from './route-review.js';

/** A training suggestion is not a race goal, achievement or saved reward. */
export type PracticeCategory='braking'|'steering'|'consistency'|'contact'|
  'timing'|'traffic'|'motion'|'review';
export type PracticePriority='first'|'next'|'optional';
export interface PracticeSuggestion {
  readonly id:string;readonly slot:Slot;readonly category:PracticeCategory;
  readonly priority:PracticePriority;readonly title:string;
  readonly instruction:string;readonly observation:string;
  readonly evidenceFrames:number;readonly sourceStart:number;readonly sourceEnd:number;
  readonly expectedMetric:string;readonly sourceOnly:true;readonly affectsGame:false;
  readonly officialGoal:false;
}
export interface PracticePlan {
  readonly slot:Slot;readonly quality:string;
  readonly suggestions:readonly PracticeSuggestion[];
  readonly caution:string;readonly measuredSamples:number;
  readonly observedSeconds:number;readonly revision:string;
  readonly sourceOnly:true;readonly gameplayScoreAffected:false;
}
export interface PracticeSettings {
  readonly brakeHigh:number;readonly steeringHigh:number;readonly lowRoad:number;
  readonly minimumSeconds:number;readonly minimumSamples:number;
  readonly minimumVariationKmh:number;readonly maximumSuggestions:number;
  readonly nearbyMeters:number;
}
export const PRACTICE_DEFAULTS:PracticeSettings={
  brakeHigh:0.65,steeringHigh:0.85,lowRoad:0.88,
  minimumSeconds:1,minimumSamples:15,minimumVariationKmh:5,
  maximumSuggestions:8,nearbyMeters:12
};
export function validPracticeSettings(p:PracticeSettings):boolean {
  return Object.values(p).every(finite)&&p.brakeHigh>0&&p.brakeHigh<=1&&
    p.steeringHigh>0&&p.steeringHigh<=1&&p.lowRoad>=0.8&&p.lowRoad<=1&&
    p.minimumSeconds>=0&&p.minimumSeconds<=300&&
    Number.isInteger(p.minimumSamples)&&p.minimumSamples>=2&&p.minimumSamples<=480&&
    p.minimumVariationKmh>=0&&p.minimumVariationKmh<=540&&
    Number.isInteger(p.maximumSuggestions)&&p.maximumSuggestions>=1&&p.maximumSuggestions<=32&&
    p.nearbyMeters>0&&p.nearbyMeters<=1000;
}
interface Candidate {
  category:PracticeCategory;priority:PracticePriority;score:number;
  title:string;instruction:string;observation:string;
  evidenceFrames:number;start:number;end:number;metric:string;
}
function priorityScore(priority:PracticePriority):number {
  return priority==='first'?3:priority==='next'?2:1;
}
function rollingMetric(timeline:ReplayTimeline,
  predicate:(index:number)=>boolean):{count:number;start:number;end:number} {
  let count=0,start=timeline.lastSeconds,end=timeline.firstSeconds;
  for(let i=0;i<timeline.size;i++)if(predicate(i)){
    count++;start=Math.min(start,timeline.frames[i].activeSeconds);
    end=Math.max(end,timeline.frames[i].activeSeconds);
  }
  return {count,start:count?start:timeline.firstSeconds,end:count?end:timeline.lastSeconds};
}
export function makePracticePlan(timeline:ReplayTimeline,slot:Slot,
  settings:PracticeSettings=PRACTICE_DEFAULTS,
  precomputed?:{stats:SessionStats;events:readonly ReplayEvent[];
    quality:QualityReport;route:RouteSummary}):PracticePlan {
  if(!validPracticeSettings(settings)||!Number.isInteger(slot)||slot<0||slot>=CAR_COUNT)
    throw new RangeError('Invalid practice review configuration');
  const stats=precomputed?.stats??analyzeSession(timeline),
    events=precomputed?.events??detectReplayEvents(timeline),
    quality=precomputed?.quality??assessQuality(timeline),
    route=precomputed?.route??extractRoute(timeline,slot);
  const candidates:Candidate[]=[];
  const add=(category:PracticeCategory,priority:PracticePriority,score:number,
    title:string,instruction:string,observation:string,evidenceFrames:number,
    start:number,end:number,metric:string)=>candidates.push({category,priority,
    score,title,instruction,observation,evidenceFrames,start,end,metric});
  const car=stats.cars[slot];
  if(timeline.size<settings.minimumSamples||timeline.duration<settings.minimumSeconds||
     quality.grade==='insufficient') {
    add('review','first',100,'Collect a longer physical-source capture',
      'Record a complete valid attempt and recheck source continuity before reviewing driving.',
      `${timeline.size} frames over ${timeline.duration.toFixed(2)} s; quality ${quality.grade}.`,
      timeline.size,timeline.firstSeconds,timeline.lastSeconds,'source coverage');
  }
  const highBrake=rollingMetric(timeline,i=>timeline.frames[i].cars[slot].brake>=settings.brakeHigh);
  const brakeShare=highBrake.count/timeline.size;
  if(brakeShare>=0.15)add('braking',brakeShare>=0.4?'first':'next',brakeShare*100,
    'Inspect sustained brake demand',
    'Review the brake trace beside the sampled speed and path; do not infer braking effectiveness without a real playtest.',
    `High brake input in ${(brakeShare*100).toFixed(1)}% of recorded frames.`,
    highBrake.count,highBrake.start,highBrake.end,'brake-input fraction');
  const hardSteer=rollingMetric(timeline,i=>
    Math.abs(timeline.frames[i].cars[slot].steering)>=settings.steeringHigh);
  const steerShare=hardSteer.count/timeline.size;
  if(steerShare>=0.1)add('steering',steerShare>=0.35?'first':'next',steerShare*80,
    'Review sharp steering windows',
    'Compare steering, velocity direction and XY trajectory; source steering does not establish traction loss.',
    `Large signed steering input in ${(steerShare*100).toFixed(1)}% of frames.`,
    hardSteer.count,hardSteer.start,hardSteer.end,'steering-input fraction');
  const weakRoad=rollingMetric(timeline,i=>
    timeline.frames[i].cars[slot].roadConfidence<settings.lowRoad);
  if(weakRoad.count>0)add('contact','first',Math.min(99,weakRoad.count*2),
    'Investigate weaker road-contact confidence',
    'Seek the marked source region and confirm road evidence in the actual Unreal simulation before interpreting limits.',
    `${weakRoad.count} lower-confidence chassis frame(s); no official off-road violation.`,
    weakRoad.count,weakRoad.start,weakRoad.end,'source contact confidence');
  if(quality.sourceFrameGaps>0)add('timing','first',90,
    'Review missing source frames before interpreting timing',
    'Check capture cadence and avoid reconstructing precise engine events across gaps.',
    `${quality.missingSourceFrames} absent source frames across ${quality.sourceFrameGaps} gaps.`,
    quality.sourceFrameGaps,timeline.firstSeconds,timeline.lastSeconds,'source continuity');
  if(quality.jitterPercent>20)add('timing','next',65,
    'Inspect uneven source timing',
    'Review interval jitter and avoid sub-frame acceleration claims.',
    `${quality.jitterPercent.toFixed(1)}% observed interval jitter.`,
    timeline.size,timeline.firstSeconds,timeline.lastSeconds,'capture cadence');
  const speedRange=car.speedKmh.maximum-car.speedKmh.minimum;
  if(quality.grade!=='insufficient'&&speedRange>=settings.minimumVariationKmh)
    add('consistency','optional',20+clamp(speedRange/5,0,60),
      'Compare repeated speed patterns',
      'Find similar source sections and compare pace without assigning a best lap or official record.',
      `${speedRange.toFixed(1)} km/h span across captured source samples.`,
      timeline.size,timeline.firstSeconds,timeline.lastSeconds,'sampled speed span');
  const movingIndices=timeline.frames.map((_,i)=>i).filter(i=>
    Math.hypot(...Object.values(timeline.frames[i].cars[slot].velocity))>100);
  if(movingIndices.length<Math.floor(timeline.size*0.2))
    add('motion','next',45,'Check long low-motion intervals',
      'Inspect whether the recording contains setup, staging or a stationary test rather than active driving.',
      `${movingIndices.length} moving (>1 m/s) frames of ${timeline.size}.`,
      timeline.size-movingIndices.length,timeline.firstSeconds,timeline.lastSeconds,'sampled moving frames');
  const paired=stats.pairs.filter(pair=>(pair.a===slot||pair.b===slot)&&
    pair.minimumMeters<settings.nearbyMeters);
  if(paired.length>0)
    add('traffic','next',45+Math.min(30,paired.length*4),
      'Review nearby car source pairs',
      'Compare six-car separation and radial closing rate; do not label a collision or pass without real gameplay.',
      `${paired.length} observed pair(s) within ${settings.nearbyMeters.toFixed(1)} m.`,
      paired.length,timeline.firstSeconds,timeline.lastSeconds,'source pair separation');
  if(route.turningDegrees>35&&route.segments.some(s=>s.kind==='corner'))
    add('steering','optional',25,'Check inferred corner geometry',
      'Inspect source XY turning segments and compare braking context; this is not the track mesh.',
      `${route.turningDegrees.toFixed(1)} degrees of accumulated sampled route turning.`,
      route.segments.length,timeline.firstSeconds,timeline.lastSeconds,'inferred turning');
  const alertCount=events.filter(e=>e.slot===slot&&e.kind==='sharp-steer').length;
  if(alertCount>=3)add('review','next',Math.min(70,alertCount*7),
    'Prioritize repeated source steering markers',
    'Seek each advisory marker and attach a human note for the actual driving question.',
    `${alertCount} advisory steering events in this review window.`,
    alertCount,timeline.firstSeconds,timeline.lastSeconds,'source event count');
  candidates.sort((a,b)=>priorityScore(b.priority)-priorityScore(a.priority)||
    b.score-a.score||a.category.localeCompare(b.category));
  const unique=new Set<PracticeCategory>();const suggestions:PracticeSuggestion[]=[];
  for(const candidate of candidates) {
    // Different suggestions of the same category are ranked by evidence, not duplicated.
    if(unique.has(candidate.category))continue;
    unique.add(candidate.category);
    suggestions.push({id:`practice-${slot}-${candidate.category}`,slot,
      category:candidate.category,priority:candidate.priority,title:candidate.title,
      instruction:candidate.instruction,observation:candidate.observation,
      evidenceFrames:candidate.evidenceFrames,sourceStart:candidate.start,
      sourceEnd:candidate.end,expectedMetric:candidate.metric,
      sourceOnly:true,affectsGame:false,officialGoal:false});
    if(suggestions.length>=settings.maximumSuggestions)break;
  }
  if(suggestions.length===0)suggestions.push({id:`practice-${slot}-review`,slot,
    category:'review',priority:'optional',title:'Review the complete source recording',
    instruction:'Compare inputs against sampled movement and record observations for native validation.',
    observation:'No configured advisory threshold was exceeded.',evidenceFrames:timeline.size,
    sourceStart:timeline.firstSeconds,sourceEnd:timeline.lastSeconds,
    expectedMetric:'review coverage',sourceOnly:true,affectsGame:false,officialGoal:false});
  return {slot,quality:quality.grade,suggestions,
    caution:'Practice suggestions are observational and cannot change credits, physics, official times or awards.',
    measuredSamples:timeline.size,observedSeconds:timeline.duration,
    revision:timeline.identity,sourceOnly:true,gameplayScoreAffected:false};
}
export interface PracticeReviewMark {
  readonly suggestionId:string;readonly reviewed:boolean;
  readonly humanNote:string;readonly observedAt:number;
  readonly changedOfficialResult:false;
}
/** Review flags are intentionally run-local and must never modify replay source. */
export class PracticeNotebook {
  private readonly marks=new Map<string,PracticeReviewMark>();
  constructor(readonly plan:PracticePlan){}
  list():readonly PracticeReviewMark[]{return [...this.marks.values()];}
  mark(id:string,reviewed:boolean,humanNote:string,observedAt:number):boolean {
    if(!this.plan.suggestions.some(p=>p.id===id)||typeof reviewed!=='boolean'||
      typeof humanNote!=='string'||humanNote.length>320||
      !finite(observedAt)||observedAt<0||observedAt>8.64e15||
      (reviewed&&humanNote.trim().length<8))return false;
    this.marks.set(id,{suggestionId:id,reviewed,humanNote:humanNote.trim(),
      observedAt,changedOfficialResult:false});return true;
  }
  unreviewed():readonly PracticeSuggestion[]{
    return this.plan.suggestions.filter(p=>!this.marks.get(p.id)?.reviewed);
  }
  clear():void{this.marks.clear();}
  summary():string {
    return `${this.plan.suggestions.length-this.unreviewed().length} of `+
      `${this.plan.suggestions.length} source-review prompts marked by human. Not an achievement.`;
  }
}
