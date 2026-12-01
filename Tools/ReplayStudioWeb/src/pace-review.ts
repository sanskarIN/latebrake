import {CAR_COUNT,distance3,finite,speedKmh,type Slot} from './domain.js';
import {ReplayTimeline} from './timeline.js';

/** Equal-distance sampled path bins; these are NOT official track sectors. */
export interface PaceBin {
  readonly index:number;readonly fromProgress:number;readonly toProgress:number;
  readonly distanceMeters:number;readonly startTime:number;readonly endTime:number;
  readonly meanSpeedKmh:number;readonly minSpeedKmh:number;readonly maxSpeedKmh:number;
  readonly meanBrake:number;readonly meanThrottle:number;readonly meanAbsoluteSteering:number;
  readonly roadConfidenceMinimum:number;readonly sourceSamples:number;
  readonly sourceGaps:number;readonly observedSeconds:number;
  readonly originalSector:false;readonly valid:boolean;
}
export interface PaceProfile {
  readonly focus:Slot;readonly bins:readonly PaceBin[];
  readonly totalPathMeters:number;readonly observedSeconds:number;
  readonly averageSampledSpeedKmh:number;readonly samplingLoss:number;
  readonly shortestBinSeconds:number;readonly longestBinSeconds:number;
  readonly slowestBin:number|null;readonly fastestBin:number|null;
  readonly sourceOnly:true;readonly officialSectorTiming:false;
}
export interface PaceSettings {
  readonly binCount:number;readonly minimumBinSamples:number;
  readonly maxSourceGap:number;readonly minimumDistanceMeters:number;
}
export const PACE_DEFAULTS:PaceSettings={
  binCount:12,minimumBinSamples:2,maxSourceGap:2,minimumDistanceMeters:0.2
};
export function validPaceSettings(settings:PaceSettings):boolean {
  return Object.values(settings).every(finite)&&
    Number.isInteger(settings.binCount)&&settings.binCount>=2&&settings.binCount<=60&&
    Number.isInteger(settings.minimumBinSamples)&&settings.minimumBinSamples>=1&&
    settings.minimumBinSamples<=480&&Number.isInteger(settings.maxSourceGap)&&
    settings.maxSourceGap>=0&&settings.maxSourceGap<=8&&
    settings.minimumDistanceMeters>=0&&settings.minimumDistanceMeters<=1000;
}
interface Sample {
  frameIndex:number;time:number;distance:number;speed:number;brake:number;
  throttle:number;steering:number;confidence:number;frameGap:number;
}
function routeSamples(timeline:ReplayTimeline,slot:Slot):readonly Sample[] {
  const samples:Sample[]=[];let distance=0;
  for(let index=0;index<timeline.size;index++){
    const frame=timeline.frames[index],car=frame.cars[slot],previous=index?
      timeline.frames[index-1]:null;
    if(previous)distance+=distance3(car.position,previous.cars[slot].position)/100;
    samples.push({frameIndex:index,time:frame.activeSeconds,distance,
      speed:speedKmh(car),brake:car.brake,throttle:car.throttle,
      steering:Math.abs(car.steering),confidence:car.roadConfidence,
      frameGap:previous?Number(frame.sourceFrame-previous.sourceFrame-1n):0});
  }
  return samples;
}
function emptyBin(index:number,total:number):PaceBin {
  return {index,fromProgress:index/total,toProgress:(index+1)/total,
    distanceMeters:0,startTime:0,endTime:0,meanSpeedKmh:0,
    minSpeedKmh:0,maxSpeedKmh:0,meanBrake:0,meanThrottle:0,
    meanAbsoluteSteering:0,roadConfidenceMinimum:0,sourceSamples:0,
    sourceGaps:0,observedSeconds:0,originalSector:false,valid:false};
}
export function calculatePace(timeline:ReplayTimeline,slot:Slot,
  settings:PaceSettings=PACE_DEFAULTS):PaceProfile {
  if(!Number.isInteger(slot)||slot<0||slot>=CAR_COUNT||!validPaceSettings(settings))
    throw new RangeError('Invalid source pace profile');
  const source=routeSamples(timeline,slot),total=source.at(-1)!.distance,
    bins:Array<PaceBin>=[];
  let shortest=Infinity,longest=0,sampleLoss=0;
  let slowest:number|null=null,fastest:number|null=null;
  for(let index=0;index<settings.binCount;index++) {
    const startDistance=total*index/settings.binCount,
      endDistance=total*(index+1)/settings.binCount;
    const matches=source.filter(s=>s.distance>=startDistance&&
      (index===settings.binCount-1?s.distance<=endDistance:s.distance<endDistance));
    const sampleCount=matches.length,first=matches[0],last=matches.at(-1);
    if(!sampleCount||!first||!last){bins.push(emptyBin(index,settings.binCount));continue;}
    const observed=Math.max(0,last.time-first.time);
    let weightedSpeed=0,brake=0,throttle=0,steering=0,weightSum=0;
    let minSpeed=Infinity,maxSpeed=0,minContact=1,gaps=0,missing=0;
    for(let j=0;j<matches.length;j++) {
      const sample=matches[j],next=matches[j+1];
      const weight=next?Math.max(1e-8,next.time-sample.time):
        Math.max(1e-8,j>0?sample.time-matches[j-1].time:0.05);
      weightSum+=weight;weightedSpeed+=sample.speed*weight;
      brake+=sample.brake*weight;throttle+=sample.throttle*weight;
      steering+=sample.steering*weight;
      minSpeed=Math.min(minSpeed,sample.speed);
      maxSpeed=Math.max(maxSpeed,sample.speed);minContact=Math.min(minContact,sample.confidence);
      if(sample.frameGap>0){gaps++;missing+=sample.frameGap;}
    }
    const measured=matches.length>=settings.minimumBinSamples&&
      endDistance-startDistance>=settings.minimumDistanceMeters&&
      missing<=settings.maxSourceGap;
    if(!measured)sampleLoss++;
    const bin:PaceBin={index,fromProgress:index/settings.binCount,
      toProgress:(index+1)/settings.binCount,
      distanceMeters:Math.max(0,last.distance-first.distance),
      startTime:first.time,endTime:last.time,
      meanSpeedKmh:weightedSpeed/weightSum,minSpeedKmh:minSpeed,maxSpeedKmh:maxSpeed,
      meanBrake:brake/weightSum,meanThrottle:throttle/weightSum,
      meanAbsoluteSteering:steering/weightSum,roadConfidenceMinimum:minContact,
      sourceSamples:sampleCount,sourceGaps:gaps,observedSeconds:observed,
      originalSector:false,valid:measured};
    bins.push(bin);
    if(measured){
      shortest=Math.min(shortest,observed);longest=Math.max(longest,observed);
      if(slowest===null||bin.meanSpeedKmh<bins[slowest].meanSpeedKmh)slowest=index;
      if(fastest===null||bin.meanSpeedKmh>bins[fastest].meanSpeedKmh)fastest=index;
    }
  }
  return {focus:slot,bins,totalPathMeters:total,
    observedSeconds:timeline.duration,
    averageSampledSpeedKmh:source.reduce((sum,s)=>sum+s.speed,0)/source.length,
    samplingLoss:sampleLoss,shortestBinSeconds:shortest===Infinity?0:shortest,
    longestBinSeconds:longest,slowestBin:slowest,fastestBin:fastest,
    sourceOnly:true,officialSectorTiming:false};
}
export interface PaceDifference {
  readonly bin:number;readonly primaryValid:boolean;readonly secondaryValid:boolean;
  readonly meanSpeedDeltaKmh:number|null;readonly brakingShareDelta:number|null;
  readonly sourceConfidence:'matched-source-progress-only';
  readonly officialSectorWinner:false;
}
export interface PaceComparison {
  readonly bins:readonly PaceDifference[];readonly comparable:number;
  readonly firstSlot:Slot;readonly secondSlot:Slot;
  readonly officialRaceResult:false;readonly mapCorrespondenceProven:false;
}
export function comparePaceProfiles(first:PaceProfile,second:PaceProfile):PaceComparison {
  if(first.bins.length!==second.bins.length)
    throw new RangeError('Pace profiles have different bin counts');
  const bins=first.bins.map((a,index)=>{
    const b=second.bins[index],compatible=a.valid&&b.valid;
    return {bin:index,primaryValid:a.valid,secondaryValid:b.valid,
      meanSpeedDeltaKmh:compatible?b.meanSpeedKmh-a.meanSpeedKmh:null,
      brakingShareDelta:compatible?b.meanBrake-a.meanBrake:null,
      sourceConfidence:'matched-source-progress-only' as const,officialSectorWinner:false as const};
  });
  return {bins,comparable:bins.filter(b=>b.meanSpeedDeltaKmh!==null).length,
    firstSlot:first.focus,secondSlot:second.focus,
    officialRaceResult:false,mapCorrespondenceProven:false};
}
export function paceWindow(profile:PaceProfile,fromFraction:number,toFraction:number):
  readonly PaceBin[] {
  if(!finite(fromFraction)||!finite(toFraction)||fromFraction<0||
    toFraction>1||fromFraction>toFraction)return [];
  return profile.bins.filter(b=>b.toProgress>=fromFraction&&b.fromProgress<=toFraction);
}
export function paceInterpretation(profile:PaceProfile):readonly string[] {
  const lines=[`Car ${profile.focus+1}: ${profile.totalPathMeters.toFixed(2)} m sampled path; `+
    `${profile.bins.length-profile.samplingLoss}/${profile.bins.length} usable distance bins`];
  if(profile.slowestBin!==null) {
    const slow=profile.bins[profile.slowestBin];
    lines.push(`Slowest mean-speed source bin ${slow.index+1}: `+
      `${slow.meanSpeedKmh.toFixed(1)} km/h; not an official sector.`);
  }
  if(profile.fastestBin!==null){
    const fast=profile.bins[profile.fastestBin];
    lines.push(`Fastest mean-speed source bin ${fast.index+1}: ${fast.meanSpeedKmh.toFixed(1)} km/h.`);
  }
  lines.push('This is normalized source-path evidence, not checkpoint timing or track limits.');
  return lines;
}
