import { clamp,finite,distance2,type Point2,type Rect,type Slot,type Frame} from './domain.js';
import {ReplayTimeline} from './timeline.js';

export interface Bounds {readonly minX:number;readonly minY:number;readonly maxX:number;readonly maxY:number;}
export interface Transform {readonly scale:number;readonly offsetX:number;readonly offsetY:number;
  readonly bounds:Bounds;readonly viewport:Rect;readonly invertedY:boolean;}
export interface Polyline {readonly slot:Slot;readonly points:readonly Point2[];readonly decimated:boolean;}
export interface SamplePoint extends Point2 {readonly index:number;readonly time:number;}
export function emptyBounds():Bounds {return {minX:0,minY:0,maxX:1,maxY:1};}
export function trackBounds(timeline:ReplayTimeline,slots:readonly Slot[]= [0,1,2,3,4,5],
  padPercent=0.10):Bounds {
  let minX=Infinity,minY=Infinity,maxX=-Infinity,maxY=-Infinity;
  for(const frame of timeline.frames)for(const slot of slots) {
    const p=frame.cars[slot].position;
    if(!finite(p.x)||!finite(p.y))continue;
    minX=Math.min(minX,p.x);minY=Math.min(minY,p.y);
    maxX=Math.max(maxX,p.x);maxY=Math.max(maxY,p.y);
  }
  if(!finite(minX)||!finite(minY))return emptyBounds();
  const pad=Math.max(maxX-minX,maxY-minY,100)*clamp(padPercent,0,0.5);
  return {minX:minX-pad,minY:minY-pad,maxX:maxX+pad,maxY:maxY+pad};
}
export function fitTransform(bounds:Bounds,viewport:Rect,padding=20,invertedY=true):Transform {
  const width=Math.max(1,viewport.width-2*padding),height=Math.max(1,viewport.height-2*padding);
  const trackW=Math.max(1,bounds.maxX-bounds.minX),trackH=Math.max(1,bounds.maxY-bounds.minY);
  const scale=Math.max(1e-9,Math.min(width/trackW,height/trackH));
  const offsetX=viewport.x+viewport.width/2-(bounds.minX+bounds.maxX)/2*scale;
  const offsetY=viewport.y+viewport.height/2+
    (invertedY?1:-1)*(bounds.minY+bounds.maxY)/2*scale;
  return {scale,offsetX,offsetY,bounds,viewport,invertedY};
}
export function worldToScreen(p:Point2,t:Transform):Point2 {
  return {x:p.x*t.scale+t.offsetX,
    y:(t.invertedY?-p.y:p.y)*t.scale+t.offsetY};
}
export function screenToWorld(p:Point2,t:Transform):Point2 {
  return {x:(p.x-t.offsetX)/t.scale,
    y:(p.y-t.offsetY)/(t.scale*(t.invertedY?-1:1))};
}
export function zoomTransform(t:Transform,anchor:Point2,factor:number):Transform {
  const zoom=clamp(factor,0.1,10),newScale=clamp(t.scale*zoom,1e-9,1e6);
  const world=screenToWorld(anchor,t);
  return {...t,scale:newScale,offsetX:anchor.x-world.x*newScale,
    offsetY:anchor.y+(t.invertedY?world.y:-world.y)*newScale};
}
export function panTransform(t:Transform,dx:number,dy:number):Transform {
  return finite(dx)&&finite(dy)?{...t,offsetX:t.offsetX+dx,offsetY:t.offsetY+dy}:t;
}
export function samplePolyline(timeline:ReplayTimeline,slot:Slot,
  limit=1000):Polyline {
  const points=timeline.samplePath(slot).map(p=>({x:p.x,y:p.y}));
  if(points.length<=limit)return {slot,points,decimated:false};
  return {slot,points:simplifyPolyline(points,limit),decimated:true};
}
/** Distance-based deterministic decimation preserves endpoints and sharp turns. */
export function simplifyPolyline(points:readonly Point2[],maxPoints:number):readonly Point2[] {
  if(!Number.isInteger(maxPoints)||maxPoints<2)throw new RangeError('Minimum 2 points');
  if(points.length<=maxPoints)return [...points];
  // Ramer-Douglas-Peucker threshold searched with a bounded number of passes.
  let minX=Infinity,minY=Infinity,maxX=-Infinity,maxY=-Infinity;
  for(const p of points){minX=Math.min(minX,p.x);maxX=Math.max(maxX,p.x);
    minY=Math.min(minY,p.y);maxY=Math.max(maxY,p.y);}
  let low=0,high=Math.hypot(maxX-minX,maxY-minY);
  let best:readonly number[]=[];
  for(let iteration=0;iteration<32;iteration++) {
    const mid=(low+high)/2,chosen=simplifyIndices(points,mid);
    if(chosen.length>maxPoints)low=mid;else {high=mid;best=chosen;}
  }
  if(best.length<2||best.length>maxPoints)return evenSample(points,maxPoints);
  return best.map(index=>points[index]);
}
function simplifyIndices(points:readonly Point2[],epsilon:number):number[] {
  const keep=new Set<number>([0,points.length-1]);
  const stack:Array<[number,number]>=[[0,points.length-1]];
  const epsilonSquared=epsilon*epsilon;
  while(stack.length) {
    const [start,end]=stack.pop()!;
    let best=-1,bestDistance=epsilonSquared;
    for(let i=start+1;i<end;i++) {
      const distance=pointSegmentDistanceSquared(points[i],points[start],points[end]);
      if(distance>bestDistance){best=i;bestDistance=distance;}
    }
    if(best>=0){keep.add(best);stack.push([start,best],[best,end]);}
  }
  return [...keep].sort((a,b)=>a-b);
}
export function pointSegmentDistanceSquared(p:Point2,a:Point2,b:Point2):number {
  const dx=b.x-a.x,dy=b.y-a.y,length=dx*dx+dy*dy;
  if(length<=1e-12)return (p.x-a.x)**2+(p.y-a.y)**2;
  const t=clamp(((p.x-a.x)*dx+(p.y-a.y)*dy)/length,0,1);
  return (p.x-a.x-dx*t)**2+(p.y-a.y-dy*t)**2;
}
function evenSample(points:readonly Point2[],limit:number):readonly Point2[] {
  const chosen:Array<Point2>=[];
  for(let i=0;i<limit;i++)chosen.push(points[Math.round(i*(points.length-1)/(limit-1))]);
  return chosen;
}
export function nearestTrackFrame(timeline:ReplayTimeline,world:Point2,
  slots:readonly Slot[]):{frame:Frame;slot:Slot;meters:number}|null {
  let best:{frame:Frame;slot:Slot;meters:number}|null=null;
  for(const frame of timeline.frames)for(const slot of slots) {
    const point=frame.cars[slot].position;
    const meters=distance2(world,{x:point.x,y:point.y})/100;
    if(!best||meters<best.meters)best={frame,slot,meters};
  }
  return best;
}
export function headingArrow(x:number,y:number,radians:number,size:number):[Point2,Point2,Point2] {
  const dx=Math.cos(radians),dy=Math.sin(radians);
  return [
    {x:x+dx*size,y:y+dy*size},
    {x:x-dx*size*0.65-dy*size*0.5,y:y-dy*size*0.65+dx*size*0.5},
    {x:x-dx*size*0.65+dy*size*0.5,y:y-dy*size*0.65-dx*size*0.5}
  ];
}
