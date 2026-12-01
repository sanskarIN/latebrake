import {CAR_COUNT,clamp,finite,distance2,type Point2,type Slot} from './domain.js';
import {ReplayTimeline} from './timeline.js';

/** Geometry inferred from recorded positions, never from the official track mesh. */
export interface RoutePoint {
  readonly frameIndex:number;readonly sourceFrame:bigint;readonly activeSeconds:number;
  readonly x:number;readonly y:number;readonly lengthMeters:number;
  readonly sampledSpeedKmh:number;readonly headingRadians:number;
  readonly brake:number;readonly steering:number;readonly roadConfidence:number;
  readonly retained:true;
}
export interface RouteSegment {
  readonly start:number;readonly end:number;readonly firstFrame:bigint;
  readonly lastFrame:bigint;readonly lengthMeters:number;
  readonly meanSpeedKmh:number;readonly peakSpeedKmh:number;
  readonly maxBrake:number;readonly turnRadians:number;
  readonly direction:'left'|'right'|'straight';readonly kind:'corner'|'straight';
  readonly sampledSeconds:number;readonly roadConfidenceMinimum:number;
  readonly advisoryOnly:true;
}
export interface RouteSummary {
  readonly slot:Slot;readonly points:readonly RoutePoint[];
  readonly segments:readonly RouteSegment[];readonly totalLengthMeters:number;
  readonly startSeconds:number;readonly endSeconds:number;
  readonly minX:number;readonly minY:number;readonly maxX:number;readonly maxY:number;
  readonly averageSpeedKmh:number;readonly turningDegrees:number;
  readonly skippedDuplicates:number;readonly sourceGaps:number;
  readonly sourceOnly:true;readonly officialTrackGeometry:false;
}
export interface RouteSettings {
  readonly minimumDisplacementCm:number;readonly turnThresholdRadians:number;
  readonly minimumSegmentMeters:number;readonly minimumSegmentFrames:number;
  readonly minimumSampleSpeedKmh:number;readonly maxPoints:number;
}
export const ROUTE_DEFAULTS:RouteSettings={
  minimumDisplacementCm:5,turnThresholdRadians:0.16,minimumSegmentMeters:3,
  minimumSegmentFrames:3,minimumSampleSpeedKmh:0.5,maxPoints:480
};
export function validRouteSettings(settings:RouteSettings):boolean {
  return Object.values(settings).every(finite)&&
    settings.minimumDisplacementCm>=0&&settings.minimumDisplacementCm<=1000&&
    settings.turnThresholdRadians>0&&settings.turnThresholdRadians<=Math.PI&&
    settings.minimumSegmentMeters>=0&&settings.minimumSegmentMeters<=10000&&
    Number.isInteger(settings.minimumSegmentFrames)&&
    settings.minimumSegmentFrames>=2&&settings.minimumSegmentFrames<=100&&
    settings.minimumSampleSpeedKmh>=0&&settings.minimumSampleSpeedKmh<=540&&
    Number.isInteger(settings.maxPoints)&&settings.maxPoints>=2&&settings.maxPoints<=480;
}
function heading(ax:number,ay:number,bx:number,by:number):number {
  return Math.atan2(by-ay,bx-ax);
}
function angleDifference(a:number,b:number):number {
  return Math.atan2(Math.sin(b-a),Math.cos(b-a));
}
function point2(p:RoutePoint):Point2 {return {x:p.x,y:p.y};}
export function extractRoute(timeline:ReplayTimeline,slot:Slot,
  settings:RouteSettings=ROUTE_DEFAULTS):RouteSummary {
  if(!Number.isInteger(slot)||slot<0||slot>=CAR_COUNT||!validRouteSettings(settings))
    throw new RangeError('Invalid route sampling configuration');
  const result:RoutePoint[]=[];
  let skipped=0,gaps=0,travel=0,minX=Infinity,minY=Infinity,maxX=-Infinity,
    maxY=-Infinity,speedSum=0;
  for(let i=0;i<timeline.frames.length;i++) {
    const frame=timeline.frames[i],car=frame.cars[slot];
    if(i&&frame.sourceFrame-timeline.frames[i-1].sourceFrame>1n)gaps++;
    const last=result.at(-1),now={x:car.position.x,y:car.position.y};
    const displacement=last?distance2(point2(last),now):0;
    const speed=Math.hypot(car.velocity.x,car.velocity.y,car.velocity.z)*0.036;
    if(last&&displacement<settings.minimumDisplacementCm&&i<timeline.size-1){skipped++;continue;}
    travel+=displacement/100;
    result.push({frameIndex:i,sourceFrame:frame.sourceFrame,
      activeSeconds:frame.activeSeconds,x:now.x,y:now.y,lengthMeters:travel,
      sampledSpeedKmh:speed,headingRadians:car.heading,
      brake:car.brake,steering:car.steering,roadConfidence:car.roadConfidence,
      retained:true});
    speedSum+=speed;minX=Math.min(minX,now.x);minY=Math.min(minY,now.y);
    maxX=Math.max(maxX,now.x);maxY=Math.max(maxY,now.y);
    if(result.length>settings.maxPoints)throw new RangeError('Sampled route exceeds retained point cap');
  }
  let totalTurning=0;
  const classes:Array<{turn:number;kind:'corner'|'straight';direction:'left'|'right'|'straight'}>=[];
  for(let i=0;i<result.length;i++) {
    if(i===0||i===result.length-1){classes.push({turn:0,kind:'straight',direction:'straight'});continue;}
    const a=result[i-1],b=result[i],c=result[i+1];
    const ab=heading(a.x,a.y,b.x,b.y),bc=heading(b.x,b.y,c.x,c.y);
    const turn=angleDifference(ab,bc);
    totalTurning+=Math.abs(turn);
    const corner=Math.abs(turn)>=settings.turnThresholdRadians&&
      b.sampledSpeedKmh>=settings.minimumSampleSpeedKmh;
    classes.push({turn,kind:corner?'corner':'straight',
      direction:!corner?'straight':turn>0?'left':'right'});
  }
  const segments:RouteSegment[]=[];
  const segment=(start:number,end:number,kind:'corner'|'straight')=>{
    if(end-start+1<settings.minimumSegmentFrames)return;
    const first=result[start],last=result[end],length=last.lengthMeters-first.lengthMeters;
    if(length<settings.minimumSegmentMeters)return;
    const values=result.slice(start,end+1),turn=values.reduce((sum,_,i)=>
      sum+(classes[start+i]?.turn??0),0);
    segments.push({start,end,firstFrame:first.sourceFrame,lastFrame:last.sourceFrame,
      lengthMeters:length,meanSpeedKmh:values.reduce((sum,p)=>sum+p.sampledSpeedKmh,0)/values.length,
      peakSpeedKmh:Math.max(...values.map(p=>p.sampledSpeedKmh)),
      maxBrake:Math.max(...values.map(p=>p.brake)),turnRadians:turn,
      direction:kind==='straight'?'straight':turn>=0?'left':'right',kind,
      sampledSeconds:last.activeSeconds-first.activeSeconds,
      roadConfidenceMinimum:Math.min(...values.map(p=>p.roadConfidence)),advisoryOnly:true});
  };
  if(result.length>0) {
    let begin=0,kind=classes[0].kind;
    for(let i=1;i<result.length;i++)if(classes[i].kind!==kind) {
      segment(begin,i,kind);begin=i;kind=classes[i].kind;
    }
    segment(begin,result.length-1,kind);
  }
  return {slot,points:result,segments,totalLengthMeters:travel,
    startSeconds:timeline.firstSeconds,endSeconds:timeline.lastSeconds,
    minX,minY,maxX,maxY,averageSpeedKmh:result.length?speedSum/result.length:0,
    turningDegrees:totalTurning*180/Math.PI,skippedDuplicates:skipped,
    sourceGaps:gaps,sourceOnly:true,officialTrackGeometry:false};
}
export interface NearestRoutePoint {
  readonly valid:true;readonly x:number;readonly y:number;
  readonly distanceMeters:number;readonly progressMeters:number;
  readonly fraction:number;readonly firstIndex:number;readonly lastIndex:number;
  readonly sourceFrame:bigint;readonly activeSeconds:number;
  readonly officialSurface:false;
}
export function nearestOnRoute(route:RouteSummary,world:Point2):NearestRoutePoint|null {
  if(!finite(world.x)||!finite(world.y)||route.points.length===0)return null;
  const points=route.points;let bestDistance=Infinity;
  let best:NearestRoutePoint|null=null;
  for(let i=0;i<points.length-1;i++) {
    const a=points[i],b=points[i+1],dx=b.x-a.x,dy=b.y-a.y;
    const lengthSquared=dx*dx+dy*dy;
    const fraction=lengthSquared>1e-8?
      clamp(((world.x-a.x)*dx+(world.y-a.y)*dy)/lengthSquared,0,1):0;
    const x=a.x+fraction*dx,y=a.y+fraction*dy;
    const gap=Math.hypot(world.x-x,world.y-y);
    if(gap>=bestDistance)continue;
    bestDistance=gap;
    best={valid:true,x,y,distanceMeters:gap/100,
      progressMeters:a.lengthMeters+(b.lengthMeters-a.lengthMeters)*fraction,
      fraction,firstIndex:i,lastIndex:i+1,sourceFrame:a.sourceFrame,
      activeSeconds:a.activeSeconds+fraction*(b.activeSeconds-a.activeSeconds),
      officialSurface:false};
  }
  if(best)return best;
  const p=points[0];return {valid:true,x:p.x,y:p.y,
    distanceMeters:distance2(world,point2(p))/100,
    progressMeters:0,fraction:0,firstIndex:0,lastIndex:0,
    sourceFrame:p.sourceFrame,activeSeconds:p.activeSeconds,officialSurface:false};
}
export interface RouteDifference {
  readonly valid:boolean;readonly samples:number;readonly firstSlot:Slot;
  readonly secondSlot:Slot;readonly meanSeparationMeters:number;
  readonly peakSeparationMeters:number;readonly medianSeparationMeters:number;
  readonly maximumAtFraction:number;readonly lengthDeltaMeters:number;
  readonly confidence:'advisory';readonly sameOfficialTrackProven:false;
}
/** Compare normalized *recorded progress*, not authoritative lane or checkpoint distance. */
export function compareRoutes(first:RouteSummary,second:RouteSummary,
  samples=100):RouteDifference {
  if(!Number.isInteger(samples)||samples<2||samples>1000)
    throw new RangeError('Route comparison sample count must be 2..1000');
  const invalid:RouteDifference={valid:false,samples:0,firstSlot:first.slot,
    secondSlot:second.slot,meanSeparationMeters:0,peakSeparationMeters:0,
    medianSeparationMeters:0,maximumAtFraction:0,lengthDeltaMeters:0,
    confidence:'advisory',sameOfficialTrackProven:false};
  if(first.points.length<2||second.points.length<2||
    first.totalLengthMeters<1||second.totalLengthMeters<1)return invalid;
  const at=(route:RouteSummary,fraction:number):Point2=>{
    const target=route.totalLengthMeters*fraction;
    let low=0,high=route.points.length;
    while(low<high) {
      const mid=low+Math.floor((high-low)/2);
      if(route.points[mid].lengthMeters<target)low=mid+1;else high=mid;
    }
    const end=Math.min(low,route.points.length-1),start=Math.max(0,end-1);
    const a=route.points[start],b=route.points[end],length=b.lengthMeters-a.lengthMeters;
    const t=length>1e-8?clamp((target-a.lengthMeters)/length,0,1):0;
    return {x:a.x+t*(b.x-a.x),y:a.y+t*(b.y-a.y)};
  };
  const separations:number[]=[];let max=0,atFraction=0,total=0;
  for(let i=0;i<samples;i++) {
    const progress=i/(samples-1),gap=distance2(at(first,progress),at(second,progress))/100;
    separations.push(gap);total+=gap;
    if(gap>max){max=gap;atFraction=progress;}
  }
  const sorted=[...separations].sort((a,b)=>a-b),mid=Math.floor(samples/2);
  return {valid:true,samples,firstSlot:first.slot,secondSlot:second.slot,
    meanSeparationMeters:total/samples,peakSeparationMeters:max,
    medianSeparationMeters:samples%2?sorted[mid]:(sorted[mid-1]+sorted[mid])/2,
    maximumAtFraction:atFraction,
    lengthDeltaMeters:second.totalLengthMeters-first.totalLengthMeters,
    confidence:'advisory',sameOfficialTrackProven:false};
}
export function routeSummaryText(summary:RouteSummary):string {
  return `Car ${summary.slot+1}: ${summary.totalLengthMeters.toFixed(2)} m sampled XY path, `+
    `${summary.segments.length} inferred geometry segments, `+
    `${summary.sourceGaps} source gaps, no official track limits inferred.`;
}
