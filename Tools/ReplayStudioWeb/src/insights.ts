import {CAR_COUNT,type Slot} from './domain.js';
import {ReplayTimeline} from './timeline.js';
import {analyzeSession,type SessionStats} from './statistics.js';
import {detectReplayEvents,countByKind,type ReplayEvent} from './events.js';
import {assessQuality,type QualityReport} from './quality.js';

export type InsightCategory='coverage'|'controls'|'pace'|'traffic'|'road'|'sampling';
export type InsightStrength='observed'|'tentative'|'insufficient';
export interface Insight {
  readonly id:string;readonly category:InsightCategory;readonly slot:Slot|null;
  readonly priority:1|2|3;readonly title:string;readonly detail:string;
  readonly strength:InsightStrength;readonly evidenceCount:number;
  readonly sourceOnly:true;readonly gameplayEffect:false;
}
export interface Debrief {
  readonly sourceOnly:true;readonly officialResult:false;
  readonly quality:QualityReport;readonly stats:SessionStats;
  readonly events:readonly ReplayEvent[];readonly insights:readonly Insight[];
  readonly overview:string;readonly cautions:readonly string[];
}
function withSlot(slot:Slot):string {return `Car ${slot+1}`;}
export function buildInsights(timeline:ReplayTimeline,stats:SessionStats,
  events:readonly ReplayEvent[],quality:QualityReport):readonly Insight[] {
  const output:Insight[]=[];
  const add=(id:string,category:InsightCategory,slot:Slot|null,priority:1|2|3,
    title:string,detail:string,strength:InsightStrength,evidenceCount:number)=>{
    output.push({id,category,slot,priority,title,detail,strength,evidenceCount,
      sourceOnly:true,gameplayEffect:false});
  };
  const baseStrength:InsightStrength=quality.grade==='insufficient'?'insufficient':
    quality.grade==='limited'?'tentative':'observed';
  if(quality.grade==='insufficient')
    add('quality-insufficient','coverage',null,1,'More physical samples needed',
      'This recording is too limited for dependable driving conclusions.',
      'insufficient',timeline.size);
  else add('quality-source','coverage',null,3,'Source-only replay review',
    'These are local sampled measurements, not verified in-engine race results.',
    'observed',timeline.size);
  if(quality.sourceFrameGaps>0)
    add('missing-frames','sampling',null,1,'Frame continuity gaps',
      `${quality.missingSourceFrames} engine source frame(s) missing across ${quality.sourceFrameGaps} gap(s).`,
      baseStrength,quality.sourceFrameGaps);
  if(quality.jitterPercent>25)
    add('clock-jitter','sampling',null,2,'Variable sampling cadence',
      'Use caution interpreting acceleration and very short timing differences.',
      baseStrength,quality.observedFrames);
  for(let slot=0;slot<CAR_COUNT;slot++) {
    const car=stats.cars[slot],s=slot as Slot;
    if(car.speedKmh.count<3)continue;
    if(car.brakingSeconds>Math.max(0.5,car.seconds*0.45))
      add(`sustained-brake-${slot}`,'controls',s,2,`${withSlot(s)}: prolonged braking`,
        'Brake input is active for much of the sampled window; review the braking plot.',
        baseStrength,car.samples);
    if(car.steeringSeconds>Math.max(0.5,car.seconds*0.65))
      add(`steering-${slot}`,'controls',s,2,`${withSlot(s)}: sustained steering`,
        'Measured steering remains above 20% for a large share of the window.',
        baseStrength,car.samples);
    if(car.speedKmh.maximum>180)
      add(`high-speed-${slot}`,'pace',s,3,`${withSlot(s)}: high sampled speed`,
        `Observed peak ${car.speedKmh.maximum.toFixed(1)} km/h; not an official lap or speed record.`,
        baseStrength,car.samples);
    if(car.roadConfidence.minimum<0.90)
      add(`road-${slot}`,'road',s,2,`${withSlot(s)}: weaker contact evidence`,
        'Some chassis samples have lower road confidence; no track-limit verdict is implied.',
        baseStrength,car.samples);
    if(car.stoppedSeconds>Math.max(0.3,car.seconds*0.25))
      add(`stopped-${slot}`,'pace',s,2,`${withSlot(s)}: long stationary interval`,
        'Check whether this run includes setup, grid settling or intentional pause segments.',
        baseStrength,car.samples);
    if(car.pathMeters>0&&car.distanceVsDisplacement>4)
      add(`direction-${slot}`,'pace',s,3,`${withSlot(s)}: curved or returning route`,
        'Distance travelled exceeds straight-line displacement; inspect the schematic trajectory.',
        baseStrength,car.samples);
  }
  const counts=countByKind(events);
  if((counts.get('sharp-steer')??0)>5)
    add('repeated-sharp-steering','controls',null,2,'Repeated sharp steering inputs',
      'Several source samples crossed the steering threshold. Review actual chassis trajectories before drawing conclusions.',
      baseStrength,counts.get('sharp-steer')??0);
  const near=stats.pairs.filter(pair=>pair.nearSeconds>0);
  if(near.length) {
    const strongest=[...near].sort((a,b)=>a.minimumMeters-b.minimumMeters)[0];
    add('traffic-close','traffic',null,2,'Observed nearby traffic',
      `Cars ${strongest.a+1} and ${strongest.b+1} approached within ${strongest.minimumMeters.toFixed(1)} m. No collision or overtake verdict is available.`,
      baseStrength,near.length);
  } else add('traffic-unseen','traffic',null,3,'No close traffic observed',
    'This window does not support close-racing safety or overtaking conclusions.',
    'tentative',timeline.size);
  output.sort((a,b)=>a.priority-b.priority || b.evidenceCount-a.evidenceCount || a.id.localeCompare(b.id));
  return output;
}
export function buildDebrief(timeline:ReplayTimeline):Debrief {
  const stats=analyzeSession(timeline),quality=assessQuality(timeline),
    events=detectReplayEvents(timeline),insights=buildInsights(timeline,stats,events,quality);
  const cautions=[
    'Replay Studio is read-only and cannot authenticate imported archive provenance.',
    'Measurements are based on observed frames; no official classification or credits are inferred.'
  ];
  if(quality.issues.length>0)cautions.push(`Quality warnings: ${quality.issues.map(i=>i.code).join(', ')}.`);
  return {sourceOnly:true,officialResult:false,stats,quality,events,insights,
    overview:`${timeline.size} verified-format frames, ${timeline.duration.toFixed(2)} seconds, six physical-identity slots.`,
    cautions};
}
export function filterInsights(insights:readonly Insight[],opts:{
  slots?:readonly Slot[];minimumPriority?:1|2|3;categories?:readonly InsightCategory[]
}):readonly Insight[] {
  return insights.filter(i=>(!opts.slots||i.slot===null||opts.slots.includes(i.slot))&&
    (!opts.minimumPriority||i.priority<=opts.minimumPriority)&&
    (!opts.categories||opts.categories.includes(i.category)));
}
