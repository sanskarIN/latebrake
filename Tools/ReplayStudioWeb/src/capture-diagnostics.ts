import {clamp,finite,type Slot} from './domain.js';
import {ReplayTimeline} from './timeline.js';

/** Frame-capture diagnostics; never treats missing source frames as simulated physics. */
export interface CaptureInterval {
  readonly index:number;readonly sourceA:bigint;readonly sourceB:bigint;
  readonly elapsedSeconds:number;readonly sourceFrameStep:number;
  readonly missingFrames:number;readonly nominalSecondsPerFrame:number;
  readonly frameRateEstimate:number;readonly jitterFraction:number;
  readonly classification:'regular'|'jitter'|'gap'|'invalid';
  readonly sourceOnly:true;
}
export interface CaptureHistogramBin {
  readonly lowMilliseconds:number;readonly highMilliseconds:number;
  readonly count:number;readonly percentage:number;
}
export interface CaptureDiagnostics {
  readonly intervals:readonly CaptureInterval[];readonly histogram:readonly CaptureHistogramBin[];
  readonly totalFrames:number;readonly observedIntervals:number;
  readonly medianMilliseconds:number;readonly p05Milliseconds:number;
  readonly p95Milliseconds:number;readonly p99Milliseconds:number;
  readonly peakMilliseconds:number;readonly minimumMilliseconds:number;
  readonly meanMilliseconds:number;readonly medianFrameRate:number;
  readonly irregularCount:number;readonly sourceGapCount:number;
  readonly missingSourceFrames:number;readonly largestGap:number;
  readonly longestObservedHitchMilliseconds:number;
  readonly gapFraction:number;readonly sourceOnly:true;
  readonly engineFrameRateCertified:false;readonly nativePerformanceCertified:false;
}
export interface CaptureSettings {
  readonly jitterThreshold:number;readonly histogramBuckets:number;
  readonly nominalSampleSeconds:number;readonly maximumAllowedGap:number;
}
export const CAPTURE_DEFAULTS:CaptureSettings={
  jitterThreshold:0.35,histogramBuckets:12,nominalSampleSeconds:0.05,
  maximumAllowedGap:8
};
export function validCaptureSettings(settings:CaptureSettings):boolean {
  return Object.values(settings).every(finite)&&
    settings.jitterThreshold>=0&&settings.jitterThreshold<=3&&
    Number.isInteger(settings.histogramBuckets)&&
    settings.histogramBuckets>=2&&settings.histogramBuckets<=100&&
    settings.nominalSampleSeconds>0&&settings.nominalSampleSeconds<=0.1&&
    Number.isInteger(settings.maximumAllowedGap)&&
    settings.maximumAllowedGap>=1&&settings.maximumAllowedGap<=8;
}
export function percentile(sorted:readonly number[],fraction:number):number {
  if(!sorted.length||!finite(fraction)||fraction<0||fraction>1)return 0;
  const index=fraction*(sorted.length-1),low=Math.floor(index),high=Math.ceil(index);
  return sorted[low]+(sorted[high]-sorted[low])*(index-low);
}
export function diagnoseCapture(timeline:ReplayTimeline,
  settings:CaptureSettings=CAPTURE_DEFAULTS):CaptureDiagnostics {
  if(!validCaptureSettings(settings))throw new RangeError('Invalid capture diagnostics thresholds');
  const raw=timeline.frames;const intervals:CaptureInterval[]=[];
  let missing=0,gaps=0,largest=0,irregular=0;
  for(let i=1;i<raw.length;i++){
    const prior=raw[i-1],current=raw[i];
    const dt=current.activeSeconds-prior.activeSeconds,
      frameStep=Number(current.sourceFrame-prior.sourceFrame),
      absent=Math.max(0,frameStep-1),
      perSource=dt/frameStep,
      jitter=Math.abs(perSource-settings.nominalSampleSeconds)/settings.nominalSampleSeconds;
    const classification:CaptureInterval['classification']=
      dt<=0||!finite(dt)?'invalid':absent>0?'gap':
      jitter>settings.jitterThreshold?'jitter':'regular';
    if(absent>0){missing+=absent;gaps++;largest=Math.max(largest,absent);}
    if(classification!=='regular')irregular++;
    intervals.push({index:i,sourceA:prior.sourceFrame,sourceB:current.sourceFrame,
      elapsedSeconds:dt,sourceFrameStep:frameStep,missingFrames:absent,
      nominalSecondsPerFrame:perSource,frameRateEstimate:perSource>0?1/perSource:0,
      jitterFraction:jitter,classification,sourceOnly:true});
  }
  const times=intervals.map(i=>i.elapsedSeconds*1000).sort((a,b)=>a-b);
  const median=percentile(times,0.5),min=times[0]??0,max=times.at(-1)??0;
  const width=Math.max(1e-6,max-min),bins:Array<CaptureHistogramBin>=[];
  for(let i=0;i<settings.histogramBuckets;i++){
    const low=min+width*i/settings.histogramBuckets,
      high=min+width*(i+1)/settings.histogramBuckets;
    const count=times.filter(value=>value>=low&&
      (i===settings.histogramBuckets-1?value<=high:value<high)).length;
    bins.push({lowMilliseconds:low,highMilliseconds:high,count,
      percentage:100*count/Math.max(1,times.length)});
  }
  return {intervals,histogram:bins,totalFrames:raw.length,
    observedIntervals:intervals.length,medianMilliseconds:median,
    p05Milliseconds:percentile(times,0.05),p95Milliseconds:percentile(times,0.95),
    p99Milliseconds:percentile(times,0.99),peakMilliseconds:max,
    minimumMilliseconds:min,meanMilliseconds:times.reduce((a,b)=>a+b,0)/
      Math.max(1,times.length),medianFrameRate:median>0?1000/median:0,
    irregularCount:irregular,sourceGapCount:gaps,missingSourceFrames:missing,
    largestGap:largest,longestObservedHitchMilliseconds:max,
    gapFraction:clamp(missing/Math.max(1,raw.length-1+missing),0,1),
    sourceOnly:true,engineFrameRateCertified:false,nativePerformanceCertified:false};
}
export interface CaptureIssue {
  readonly code:'large-source-gap'|'timing-jitter'|'slow-interval'|'capture-sparse';
  readonly severity:'warning'|'notice';readonly sourceFrame:bigint;
  readonly seconds:number;readonly message:string;readonly advisoryOnly:true;
}
export function captureIssues(timeline:ReplayTimeline,
  diagnostics:CaptureDiagnostics,limit=128):readonly CaptureIssue[] {
  if(!Number.isInteger(limit)||limit<1||limit>4096)
    throw new RangeError('Capture issue limit must be 1..4096');
  const result:CaptureIssue[]=[];
  const add=(code:CaptureIssue['code'],severity:CaptureIssue['severity'],
    index:number,message:string)=>{
    if(result.length>=limit)return;
    result.push({code,severity,sourceFrame:timeline.frames[index].sourceFrame,
      seconds:timeline.frames[index].activeSeconds,message,advisoryOnly:true});
  };
  for(const interval of diagnostics.intervals){
    if(interval.missingFrames>0)
      add('large-source-gap','warning',interval.index,
        `${interval.missingFrames} absent source frames across this sampled interval.`);
    else if(interval.classification==='jitter')
      add('timing-jitter','notice',interval.index,
        'Uneven sampled clock interval; physics performance cannot be inferred.');
    if(interval.elapsedSeconds>=0.095)
      add('slow-interval','notice',interval.index,
        'Large observed source interval; no actual rendered frame rate established.');
  }
  if(timeline.size<30)add('capture-sparse','notice',0,
    'Few source frames retained; collect a longer observation if possible.');
  return result;
}
export interface CaptureCarReadout {
  readonly slot:Slot;readonly retainedFrames:number;
  readonly minimumConfidence:number;readonly lowConfidenceFrames:number;
  readonly bodyConfirmedFrames:number;readonly clockConfirmedFrames:number;
  readonly officialGripKnown:false;
}
export function captureCarReadout(timeline:ReplayTimeline,slot:Slot):CaptureCarReadout {
  if(!Number.isInteger(slot)||slot<0||slot>=6)throw new RangeError('Invalid car slot');
  let low=0,minimum=1,body=0,clock=0;
  for(const frame of timeline.frames){
    const car=frame.cars[slot];minimum=Math.min(minimum,car.roadConfidence);
    if(car.roadConfidence<0.9)low++;
    if(car.physicalBodyObserved)body++;
    if(car.engineClockRunning)clock++;
  }
  return {slot,retainedFrames:timeline.size,minimumConfidence:minimum,
    lowConfidenceFrames:low,bodyConfirmedFrames:body,clockConfirmedFrames:clock,
    officialGripKnown:false};
}
export function captureSummary(diagnostics:CaptureDiagnostics):string {
  return `${diagnostics.observedIntervals} sampled intervals, median `+
    `${diagnostics.medianMilliseconds.toFixed(2)} ms, `+
    `${diagnostics.missingSourceFrames} source frame(s) missing. `+
    'Not a rendered or certified Unreal frame rate.';
}
