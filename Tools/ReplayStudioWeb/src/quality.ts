import {CAR_COUNT,EPS,clamp,distance3,speedKmh,
  type Frame} from './domain.js';
import {ReplayTimeline} from './timeline.js';

export type QualityGrade='insufficient'|'limited'|'reviewable'|'strong';
export type QualityIssueCode='short-recording'|'sparse-sampling'|'frame-gap'|
  'clock-jitter'|'near-physical-bound'|'low-road-confidence'|'stationary-source'|
  'no-traffic-context'|'uniform-input'|'insufficient-motion';
export interface QualityIssue {
  readonly code:QualityIssueCode;
  readonly severity:'info'|'caution'|'critical';
  readonly firstSourceFrame:bigint;
  readonly count:number;
  readonly description:string;
}
export interface QualityReport {
  readonly grade:QualityGrade;
  readonly usableForReview:boolean;
  readonly sourceOnly:true;
  readonly authenticEngineEvidence:false;
  readonly score:number;
  readonly duration:number;
  readonly observedFrames:number;
  readonly sourceFrameGaps:number;
  readonly missingSourceFrames:number;
  readonly largestGap:number;
  readonly meanInterval:number;
  readonly jitterPercent:number;
  readonly movingCarSamples:number;
  readonly nearPairs:number;
  readonly issues:readonly QualityIssue[];
}
const DESCRIPTIONS:Record<QualityIssueCode,string>={
  'short-recording':'The available recording is short; trends may be misleading.',
  'sparse-sampling':'Source sampling has fewer temporal observations than expected.',
  'frame-gap':'One or more engine source frames are absent from the recording.',
  'clock-jitter':'Irregular source intervals reduce the precision of comparisons.',
  'near-physical-bound':'Motion approaches source plausibility limits; verify sampling.',
  'low-road-confidence':'Physical road-contact evidence is below maximum confidence.',
  'stationary-source':'The recording includes extensive stationary chassis observations.',
  'no-traffic-context':'No close cars were observed; traffic conclusions are unsupported.',
  'uniform-input':'Control values barely change; input coaching may be unhelpful.',
  'insufficient-motion':'Travelled distance is too low for racing-line analysis.'
};
export function assessQuality(timeline:ReplayTimeline):QualityReport {
  const frames=timeline.frames;
  const intervals:number[]=[];
  let gaps=0,missing=0,largestGap=0,moving=0,lowRoad=0,nearPairs=0,
    extreme=0,stationary=0,totalDistance=0,changedInput=0;
  const firstIssues=new Map<QualityIssueCode,{frame:bigint;count:number}>();
  const note=(code:QualityIssueCode,frame:Frame)=>{
    const existing=firstIssues.get(code);
    if(existing)existing.count++;
    else firstIssues.set(code,{frame:frame.sourceFrame,count:1});
  };
  for(let i=0;i<frames.length;i++) {
    const frame=frames[i],prev=i>0?frames[i-1]:null;

    for(let slot=0;slot<CAR_COUNT;slot++) {
      const car=frame.cars[slot],speed=speedKmh(car);
      if(speed>5)moving++;else stationary++;
      if(car.roadConfidence<0.9){lowRoad++;note('low-road-confidence',frame);}
      if(speed>500||Math.abs(car.position.x)>900000||Math.abs(car.position.y)>900000)
        {extreme++;note('near-physical-bound',frame);}
      if(prev) {
        totalDistance+=distance3(car.position,prev.cars[slot].position)/100;
        if(car.throttle!==prev.cars[slot].throttle||car.brake!==prev.cars[slot].brake||
          car.steering!==prev.cars[slot].steering)changedInput++;
      }
    }
    for(let a=0;a<CAR_COUNT;a++)for(let b=a+1;b<CAR_COUNT;b++) {
      const d=distance3(frame.cars[a].position,frame.cars[b].position)/100;
      if(d<15)nearPairs++;
    }
    if(prev) {
      const dt=frame.activeSeconds-prev.activeSeconds;
      intervals.push(dt);
      const gap=frame.sourceFrame-prev.sourceFrame-1n;
      if(gap>0n) {
        gaps++;const count=Number(gap);missing+=count;largestGap=Math.max(largestGap,count);
        note('frame-gap',frame);
      }
    }
  }
  const meanInterval=intervals.reduce((sum,dt)=>sum+dt,0)/Math.max(1,intervals.length);
  const variance=intervals.reduce((sum,dt)=>sum+(dt-meanInterval)**2,0)/Math.max(1,intervals.length);
  const jitterPercent=meanInterval>EPS?Math.sqrt(variance)/meanInterval*100:0;
  const duration=timeline.duration;
  if(duration<2)note('short-recording',frames[0]);
  if(frames.length<30 ||meanInterval>0.095)note('sparse-sampling',frames[0]);
  if(jitterPercent>25)note('clock-jitter',frames[0]);
  if(stationary>moving*3)note('stationary-source',frames[0]);
  if(nearPairs===0)note('no-traffic-context',frames[0]);
  if(changedInput<frames.length*0.01)note('uniform-input',frames[0]);
  if(totalDistance<5)note('insufficient-motion',frames[0]);
  let score=100;
  score-=duration<2?28:duration<5?12:0;
  score-=frames.length<30?18:0;
  score-=Math.min(25,missing*2);
  score-=jitterPercent>30?Math.min(20,(jitterPercent-30)*0.3):0;
  score-=extreme>0?10:0;
  score-=lowRoad>frames.length?8:0;
  score-=totalDistance<5?15:0;
  score=clamp(Math.round(score),0,100);
  const grade:QualityGrade=score>=90?'strong':score>=70?'reviewable':
    score>=45?'limited':'insufficient';
  const severity=(code:QualityIssueCode):QualityIssue['severity']=>
    code==='frame-gap'||code==='near-physical-bound'?'critical':
      code==='clock-jitter'||code==='short-recording'||code==='sparse-sampling'?
        'caution':'info';
  const issues=Array.from(firstIssues,([code,data])=>({code,severity:severity(code),
    firstSourceFrame:data.frame,count:data.count,description:DESCRIPTIONS[code]}));
  issues.sort((a,b)=>a.severity===b.severity?0:a.severity==='critical'?-1:
    b.severity==='critical'?1:a.severity==='caution'?-1:1);
  return {grade,usableForReview:score>=45,sourceOnly:true,authenticEngineEvidence:false,
    score,duration,observedFrames:frames.length,sourceFrameGaps:gaps,
    missingSourceFrames:missing,largestGap,meanInterval,jitterPercent,
    movingCarSamples:moving,nearPairs,issues};
}
export function qualitySummary(report:QualityReport):string {
  const description:Record<QualityGrade,string>={
    strong:'Sufficient sampled coverage for detailed source-only review',
    reviewable:'Useful for source-only analysis with stated sampling limitations',
    limited:'Only provisional insights; confirm with additional physical samples',
    insufficient:'Insufficient source evidence for meaningful conclusions'
  };
  return `${description[report.grade]}. Never official race evidence.`;
}
