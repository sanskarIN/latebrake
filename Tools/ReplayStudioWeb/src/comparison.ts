import {CAR_COUNT,clamp,finite,distance3,speedKmh,type Slot,type TimeWindow} from './domain.js';
import {ReplayTimeline} from './timeline.js';
import {computeDrivingStats,type DrivingStats} from './statistics.js';
import {assessQuality,type QualityGrade} from './quality.js';

/** Comparisons are between sampled performances, never authoritative positions. */
export type AlignmentMode='elapsed'|'progress'|'source-frame';
export interface CarComparison {
  readonly slot:Slot;readonly first:DrivingStats;readonly second:DrivingStats;
  readonly meanSpeedDeltaKmh:number;readonly peakSpeedDeltaKmh:number;
  readonly pathDeltaMeters:number;readonly brakeSecondsDelta:number;
  readonly meanSteeringAbsDelta:number;readonly qualityCaution:boolean;
  readonly officialResult:false;
}
export interface ComparisonPoint {
  readonly firstSeconds:number;readonly secondSeconds:number;
  readonly elapsedFraction:number;readonly firstSpeedKmh:number;
  readonly secondSpeedKmh:number;readonly speedDeltaKmh:number;
  readonly spatialGapMeters:number|null;
  readonly alignedBy:AlignmentMode;
}
export interface SessionComparison {
  readonly compatible:boolean;readonly reason:string;
  readonly alignment:AlignmentMode;readonly sampleCount:number;
  readonly firstIdentity:string;readonly secondIdentity:string;
  readonly cars:readonly CarComparison[];
  readonly qualityFirst:QualityGrade;readonly qualitySecond:QualityGrade;
  readonly officialClassification:false;
  readonly winnerKnown:false;
  readonly scoringChanged:false;
}
export function alignTime(first:ReplayTimeline,second:ReplayTimeline,time:number,
  mode:AlignmentMode='progress'):number|null {
  if(!finite(time)||time<first.firstSeconds||time>first.lastSeconds)return null;
  if(mode==='elapsed') {
    const elapsed=time-first.firstSeconds;
    const requested=second.firstSeconds+elapsed;
    return requested<=second.lastSeconds?requested:null;
  }
  if(mode==='progress') {
    const fraction=first.duration>0?(time-first.firstSeconds)/first.duration:0;
    return second.firstSeconds+clamp(fraction,0,1)*second.duration;
  }
  const source=first.nearestFrame(time)?.sourceFrame;
  const index=source===undefined?-1:second.sourceFrameIndex(source);
  return index>=0?second.frames[index].activeSeconds:null;
}
export function sampleComparison(first:ReplayTimeline,second:ReplayTimeline,slot:Slot,
  count=100,mode:AlignmentMode='progress'):readonly ComparisonPoint[] {
  if(!Number.isInteger(count)||count<2||count>2000)
    throw new RangeError('Comparison sample limit must be 2..2000');
  const result:ComparisonPoint[]=[];
  for(let i=0;i<count;i++) {
    const fraction=i/(count-1);
    const time=first.firstSeconds+first.duration*fraction;
    const matched=alignTime(first,second,time,mode);
    if(matched===null)continue;
    const a=first.observe(time),b=second.observe(matched);
    if(!a||!b)continue;
    result.push({firstSeconds:time,secondSeconds:matched,elapsedFraction:fraction,
      firstSpeedKmh:speedKmh(a.cars[slot]),secondSpeedKmh:speedKmh(b.cars[slot]),
      speedDeltaKmh:speedKmh(b.cars[slot])-speedKmh(a.cars[slot]),
      // Spatial proximity only has meaning for the same coordinate frame.
      spatialGapMeters:first.attempt===second.attempt&&first.revision===second.revision?
        distance3(a.cars[slot].position,b.cars[slot].position)/100:null,
      alignedBy:mode});
  }
  return result;
}
export function compareSessions(first:ReplayTimeline,second:ReplayTimeline,
  alignment:AlignmentMode='progress'):SessionComparison {
  const qualityFirst=assessQuality(first).grade,qualitySecond=assessQuality(second).grade;
  const compatible=first.duration>0&&second.duration>0;
  const cars:Array<CarComparison>=[];
  if(compatible)for(let slot=0;slot<CAR_COUNT;slot++) {
    const s=slot as Slot,a=computeDrivingStats(first,s),b=computeDrivingStats(second,s);
    cars.push({slot:s,first:a,second:b,
      meanSpeedDeltaKmh:b.speedKmh.mean-a.speedKmh.mean,
      peakSpeedDeltaKmh:b.speedKmh.maximum-a.speedKmh.maximum,
      pathDeltaMeters:b.pathMeters-a.pathMeters,
      brakeSecondsDelta:b.brakingSeconds-a.brakingSeconds,
      meanSteeringAbsDelta:Math.abs(b.steering.mean)-Math.abs(a.steering.mean),
      qualityCaution:qualityFirst==='insufficient'||qualitySecond==='insufficient',
      officialResult:false});
  }
  return {compatible,reason:compatible?'Offline sampled-performance comparison only':
    'Insufficient time window for comparison',alignment,sampleCount:Math.min(first.size,second.size),
    firstIdentity:first.identity,secondIdentity:second.identity,cars,qualityFirst,qualitySecond,
    officialClassification:false,winnerKnown:false,scoringChanged:false};
}
export interface ComparisonHighlights {
  readonly fasterMean:number;readonly slowerMean:number;readonly nearEqual:number;
  readonly largerDistance:number;readonly moreBraking:number;readonly uncertain:boolean;
}
export function summarizeComparisons(comparison:SessionComparison):ComparisonHighlights {
  let fasterMean=0,slowerMean=0,nearEqual=0,largerDistance=0,moreBraking=0;
  for(const car of comparison.cars) {
    if(car.meanSpeedDeltaKmh>1)fasterMean++;
    else if(car.meanSpeedDeltaKmh<-1)slowerMean++;
    else nearEqual++;
    if(car.pathDeltaMeters>1)largerDistance++;
    if(car.brakeSecondsDelta>0.1)moreBraking++;
  }
  return {fasterMean,slowerMean,nearEqual,largerDistance,moreBraking,
    uncertain:comparison.qualityFirst==='insufficient'||comparison.qualitySecond==='insufficient'};
}
export function comparisonAtWindow(first:ReplayTimeline,second:ReplayTimeline,
  range:TimeWindow,alignment:AlignmentMode='elapsed'):SessionComparison {
  if(range.start<first.firstSeconds||range.end>first.lastSeconds||range.end<=range.start)
    throw new RangeError('Range outside primary replay source');
  const a=first.window(range.start,range.end);
  const bStart=alignTime(first,second,range.start,alignment);
  const bEnd=alignTime(first,second,range.end,alignment);
  if(!a||bStart===null||bEnd===null||!second.window(bStart,bEnd))
    return {...compareSessions(first,second,alignment),compatible:false,
      reason:'No overlapping source interval',cars:[]};
  const cars:Array<CarComparison>=[];
  for(let slot=0;slot<CAR_COUNT;slot++) {
    const s=slot as Slot,firstStats=computeDrivingStats(first,s,range),
      secondStats=computeDrivingStats(second,s,{start:bStart,end:bEnd});
    cars.push({slot:s,first:firstStats,second:secondStats,
      meanSpeedDeltaKmh:secondStats.speedKmh.mean-firstStats.speedKmh.mean,
      peakSpeedDeltaKmh:secondStats.speedKmh.maximum-firstStats.speedKmh.maximum,
      pathDeltaMeters:secondStats.pathMeters-firstStats.pathMeters,
      brakeSecondsDelta:secondStats.brakingSeconds-firstStats.brakingSeconds,
      meanSteeringAbsDelta:Math.abs(secondStats.steering.mean)-Math.abs(firstStats.steering.mean),
      qualityCaution:false,officialResult:false});
  }
  return {...compareSessions(first,second,alignment),cars};
}
