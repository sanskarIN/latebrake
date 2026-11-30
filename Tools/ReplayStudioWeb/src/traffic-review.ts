import {CAR_COUNT,clamp,distance3,finite,type CarSample,type Frame,
  type Slot} from './domain.js';
import {ReplayTimeline} from './timeline.js';

/** All traffic calculations describe sampled relative chassis motion, not collision truth. */
export interface PairSample {
  readonly first:Slot;readonly second:Slot;readonly frameIndex:number;
  readonly sourceFrame:bigint;readonly seconds:number;
  readonly distanceMeters:number;readonly xyDistanceMeters:number;
  readonly horizontalClosureMps:number;readonly relativeSpeedMps:number;
  readonly timeToContactSeconds:number|null;readonly closing:boolean;
  readonly coLocated:boolean;readonly dataValid:true;
  readonly collisionProven:false;readonly officialPositionKnown:false;
}
export interface PairEpisode {
  readonly first:Slot;readonly second:Slot;readonly start:number;readonly end:number;
  readonly firstFrame:bigint;readonly lastFrame:bigint;
  readonly durationSeconds:number;readonly minimumDistanceMeters:number;
  readonly maximumClosureMps:number;readonly minimumTtcSeconds:number|null;
  readonly observedFrames:number;readonly category:'near'|'rapid-closure'|'persistent-proximity';
  readonly advisoryOnly:true;
}
export interface PairDebrief {
  readonly first:Slot;readonly second:Slot;readonly samples:number;
  readonly firstSeconds:number;readonly lastSeconds:number;
  readonly minimumDistanceMeters:number;readonly maximumDistanceMeters:number;
  readonly meanDistanceMeters:number;readonly nearestFrame:bigint;
  readonly closestTime:number;readonly nearestTtcSeconds:number|null;
  readonly meanClosureMps:number;readonly peakClosureMps:number;
  readonly proximitySeconds:number;readonly closingSeconds:number;
  readonly rapidClosureSeconds:number;readonly episodes:readonly PairEpisode[];
  readonly sourceOnly:true;readonly collisionJudgement:false;
  readonly officialClassification:false;
}
export interface TrafficReviewSettings {
  readonly nearMeters:number;readonly farMeters:number;readonly rapidClosureMps:number;
  readonly ttcWarningSeconds:number;readonly minEpisodeSeconds:number;
  readonly maxEpisodeGapSeconds:number;readonly maxEpisodesPerPair:number;
}
export const DEFAULT_TRAFFIC_SETTINGS:TrafficReviewSettings={
  nearMeters:8,farMeters:18,rapidClosureMps:12,ttcWarningSeconds:2.5,
  minEpisodeSeconds:0.05,maxEpisodeGapSeconds:0.12,maxEpisodesPerPair:64
};
export interface TrafficReview {
  readonly pairs:readonly PairDebrief[];readonly pairCount:15;
  readonly nearest:PairSample|null;readonly mostRapid:PairSample|null;
  readonly totalEpisodes:number;readonly sampledDurationSeconds:number;
  readonly sourceOnly:true;readonly raceMutated:false;
}
export function validTrafficSettings(settings:TrafficReviewSettings):boolean {
  return Object.values(settings).every(finite)&&settings.nearMeters>0&&
    settings.farMeters>settings.nearMeters&&settings.farMeters<=10000&&
    settings.rapidClosureMps>=0&&settings.rapidClosureMps<=300&&
    settings.ttcWarningSeconds>0&&settings.ttcWarningSeconds<=60&&
    settings.minEpisodeSeconds>=0&&settings.minEpisodeSeconds<=30&&
    settings.maxEpisodeGapSeconds>=0&&settings.maxEpisodeGapSeconds<=2&&
    Number.isInteger(settings.maxEpisodesPerPair)&&
    settings.maxEpisodesPerPair>=1&&settings.maxEpisodesPerPair<=256;
}
function makeSlots(first:number,second:number):[Slot,Slot] {
  if(!Number.isInteger(first)||!Number.isInteger(second)||first<0||second<0||
     first>=CAR_COUNT||second>=CAR_COUNT||first===second)
    throw new RangeError('Traffic review requires two distinct car slots');
  return [first as Slot,second as Slot];
}
/** Positive closure means the Euclidean XY distance is decreasing at this instant. */
export function pairSample(first:CarSample,second:CarSample,
  firstSlot:number,secondSlot:number,frameIndex:number,frame:Frame):PairSample {
  const [a,b]=makeSlots(firstSlot,secondSlot);
  const dx=second.position.x-first.position.x,dy=second.position.y-first.position.y;
  const vx=second.velocity.x-first.velocity.x,vy=second.velocity.y-first.velocity.y;
  const xy=Math.hypot(dx,dy),relative=Math.hypot(vx,vy);
  const rawClosure=xy>1e-6?-(dx*vx+dy*vy)/xy/100:0;
  const closure=rawClosure===0?0:rawClosure;
  const closing=xy>1e-6&&closure>0.05;
  const ttc=closing?clamp(xy/100/closure,0,86400):null;
  return {first:a,second:b,frameIndex,sourceFrame:frame.sourceFrame,
    seconds:frame.activeSeconds,distanceMeters:distance3(first.position,second.position)/100,
    xyDistanceMeters:xy/100,horizontalClosureMps:closure,
    relativeSpeedMps:relative/100,timeToContactSeconds:ttc,
    closing,coLocated:xy<1e-6,dataValid:true,collisionProven:false,
    officialPositionKnown:false};
}
export function sampleTrafficFrame(frame:Frame,frameIndex:number):readonly PairSample[] {
  const all:PairSample[]=[];
  for(let a=0;a<CAR_COUNT;a++)for(let b=a+1;b<CAR_COUNT;b++)
    all.push(pairSample(frame.cars[a],frame.cars[b],a,b,frameIndex,frame));
  return all;
}
export function sampleTrafficPair(timeline:ReplayTimeline,a:number,b:number):readonly PairSample[] {
  const [first,second]=makeSlots(a,b);
  return timeline.frames.map((frame,index)=>
    pairSample(frame.cars[first],frame.cars[second],first,second,index,frame));
}
function classifyEpisode(minimumMeters:number,rapidSeconds:number,
  duration:number,settings:TrafficReviewSettings):PairEpisode['category'] {
  if(rapidSeconds>=settings.minEpisodeSeconds&&minimumMeters>settings.nearMeters)
    return 'rapid-closure';
  if(duration>=1.0)return 'persistent-proximity';
  return 'near';
}
export function analyzePair(timeline:ReplayTimeline,a:number,b:number,
  settings:TrafficReviewSettings=DEFAULT_TRAFFIC_SETTINGS):PairDebrief {
  if(!validTrafficSettings(settings))throw new RangeError('Invalid traffic review thresholds');
  const [first,second]=makeSlots(a,b);
  const samples=sampleTrafficPair(timeline,first,second);
  let closest=samples[0],largest=samples[0],mean=0,meanClosure=0,
    maximum=0,proximity=0,closing=0,rapid=0;
  const episodes:PairEpisode[]=[];
  let window:PairSample[]=[];
  let rapidInWindow=0;
  const flush=()=>{
    if(window.length===0)return;
    const begin=window[0],end=window[window.length-1];
    const seconds=end.seconds-begin.seconds;
    if(seconds>=settings.minEpisodeSeconds&&episodes.length<settings.maxEpisodesPerPair){
      const minimum=Math.min(...window.map(s=>s.xyDistanceMeters));
      const ttc=window.reduce<number|null>((best,s)=>s.timeToContactSeconds===null?
        best:(best===null? s.timeToContactSeconds:Math.min(best,s.timeToContactSeconds)),null);
      episodes.push({first,second,start:begin.seconds,end:end.seconds,
        firstFrame:begin.sourceFrame,lastFrame:end.sourceFrame,
        durationSeconds:seconds,minimumDistanceMeters:minimum,
        maximumClosureMps:Math.max(0,...window.map(s=>s.horizontalClosureMps)),
        minimumTtcSeconds:ttc,observedFrames:window.length,
        category:classifyEpisode(minimum,rapidInWindow,seconds,settings),advisoryOnly:true});
    }
    window=[];rapidInWindow=0;
  };
  samples.forEach((sample,index)=>{
    const dt=index===0?0:Math.max(0,sample.seconds-samples[index-1].seconds);
    if(sample.distanceMeters<closest.distanceMeters)closest=sample;
    if(sample.distanceMeters>largest.distanceMeters)largest=sample;
    mean+=sample.distanceMeters;meanClosure+=sample.horizontalClosureMps;
    maximum=Math.max(maximum,sample.horizontalClosureMps);
    if(sample.xyDistanceMeters<=settings.nearMeters)proximity+=dt;
    if(sample.closing)closing+=dt;
    if(sample.horizontalClosureMps>=settings.rapidClosureMps)rapid+=dt;
    const warning=sample.xyDistanceMeters<=settings.farMeters&&
      (sample.xyDistanceMeters<=settings.nearMeters||
       sample.horizontalClosureMps>=settings.rapidClosureMps||
       sample.timeToContactSeconds!==null&&
       sample.timeToContactSeconds<=settings.ttcWarningSeconds);
    if(!warning){flush();return;}
    if(window.length&&sample.seconds-window[window.length-1].seconds>
      settings.maxEpisodeGapSeconds+1e-8)flush();
    window.push(sample);
    if(sample.horizontalClosureMps>=settings.rapidClosureMps)rapidInWindow+=dt;
  });
  flush();
  const n=samples.length;
  return {first,second,samples:n,firstSeconds:samples[0].seconds,
    lastSeconds:samples[n-1].seconds,minimumDistanceMeters:closest.distanceMeters,
    maximumDistanceMeters:largest.distanceMeters,meanDistanceMeters:mean/n,
    nearestFrame:closest.sourceFrame,closestTime:closest.seconds,
    nearestTtcSeconds:closest.timeToContactSeconds,meanClosureMps:meanClosure/n,
    peakClosureMps:maximum,proximitySeconds:proximity,closingSeconds:closing,
    rapidClosureSeconds:rapid,episodes,sourceOnly:true,collisionJudgement:false,
    officialClassification:false};
}
export function analyzeTraffic(timeline:ReplayTimeline,
  settings:TrafficReviewSettings=DEFAULT_TRAFFIC_SETTINGS):TrafficReview {
  if(!validTrafficSettings(settings))throw new RangeError('Invalid traffic review thresholds');
  const pairs:PairDebrief[]=[];
  let nearest:PairSample|null=null,mostRapid:PairSample|null=null;
  for(let a=0;a<CAR_COUNT;a++)for(let b=a+1;b<CAR_COUNT;b++) {
    const pair=analyzePair(timeline,a,b,settings);pairs.push(pair);
    for(const sample of sampleTrafficPair(timeline,a,b)) {
      if(nearest===null||sample.distanceMeters<nearest.distanceMeters)nearest=sample;
      if(mostRapid===null||sample.horizontalClosureMps>mostRapid.horizontalClosureMps)
        mostRapid=sample;
    }
  }
  return {pairs,pairCount:15,nearest,mostRapid,
    totalEpisodes:pairs.reduce((n,p)=>n+p.episodes.length,0),
    sampledDurationSeconds:timeline.duration,sourceOnly:true,raceMutated:false};
}
export interface TrafficQuery {
  readonly focus:number;readonly thresholdMeters:number;
  readonly minimumClosureMps:number;readonly maximumTtcSeconds:number;
  readonly from:number;readonly to:number;readonly limit:number;
}
export interface TrafficMatch {
  readonly pair:PairSample;readonly separationClass:'near'|'within-window';
  readonly rapidClosure:boolean;readonly imminentTtc:boolean;
}
export function searchTraffic(timeline:ReplayTimeline,query:TrafficQuery):readonly TrafficMatch[] {
  if(!Number.isInteger(query.focus)||query.focus<0||query.focus>=CAR_COUNT||
    !Number.isInteger(query.limit)||query.limit<1||query.limit>5000||
    !finite(query.from)||!finite(query.to)||query.from>query.to||
    !finite(query.thresholdMeters)||query.thresholdMeters<=0||query.thresholdMeters>10000||
    !finite(query.minimumClosureMps)||query.minimumClosureMps<0||
    !finite(query.maximumTtcSeconds)||query.maximumTtcSeconds<0)
    throw new RangeError('Invalid traffic search request');
  const matches:TrafficMatch[]=[];
  for(let index=0;index<timeline.size;index++) {
    const frame=timeline.frames[index];
    if(frame.activeSeconds<query.from||frame.activeSeconds>query.to)continue;
    for(let other=0;other<CAR_COUNT;other++) {
      if(other===query.focus)continue;
      const a=Math.min(query.focus,other),b=Math.max(query.focus,other);
      const sample=pairSample(frame.cars[a],frame.cars[b],a,b,index,frame);
      const rapid=sample.horizontalClosureMps>=query.minimumClosureMps;
      const imminent=sample.timeToContactSeconds!==null&&
        sample.timeToContactSeconds<=query.maximumTtcSeconds;
      if(sample.xyDistanceMeters>query.thresholdMeters||(!rapid&&!imminent))continue;
      matches.push({pair:sample,separationClass:sample.xyDistanceMeters<=5?
        'near':'within-window',rapidClosure:rapid,imminentTtc:imminent});
      if(matches.length>=query.limit)return matches;
    }
  }
  return matches;
}
export function pairLabel(first:Slot,second:Slot):string {
  return `Car ${first+1} / Car ${second+1}`;
}
export function trafficSummaryLines(review:TrafficReview):readonly string[] {
  const lines=[`${review.pairCount} observed pairings; ${review.totalEpisodes} advisory episodes`];
  const ranked=[...review.pairs].sort((a,b)=>a.minimumDistanceMeters-b.minimumDistanceMeters);
  for(const pair of ranked.slice(0,5)) {
    lines.push(`${pairLabel(pair.first,pair.second)}: closest ${pair.minimumDistanceMeters.toFixed(2)} m; `+
      `${pair.proximitySeconds.toFixed(2)} s sampled proximity; ${pair.episodes.length} episodes`);
  }
  lines.push('No official positions, collisions, fault or penalties established.');
  return lines;
}
