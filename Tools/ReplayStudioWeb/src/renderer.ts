import {CAR_COUNT,COLORS,clamp,
  type Observation,type Point2,type Slot} from './domain.js';
import {ReplayTimeline} from './timeline.js';
import {buildHeatmap,heatmapLegend,colorForValue,cellMetric,heatmapPoint,
  type HeatmapMetric} from './heatmap.js';
import {fitTransform,trackBounds,worldToScreen,screenToWorld,
  panTransform,zoomTransform,nearestTrackFrame,samplePolyline,
  type Transform,type Polyline} from './geometry.js';

export interface MapOptions {
  readonly paths:boolean;readonly labels:boolean;readonly grid:boolean;
  readonly headings:boolean;readonly focus:Slot;readonly followCar:boolean;
  readonly showComparison:boolean;readonly dense:boolean;
}
export const DEFAULT_MAP:MapOptions={paths:true,labels:true,grid:true,
  headings:true,focus:0,followCar:false,showComparison:false,dense:false};
export interface MapSelection {readonly slot:Slot;readonly time:number;
  readonly sourceFrame:bigint;readonly gapMeters:number;}
export interface MapFrame {
  readonly primary:Observation|null;readonly secondary:Observation|null;
  readonly options:MapOptions;readonly selection:MapSelection|null;
}
export interface MapPalette {
  readonly background:string;readonly panel:string;readonly grid:string;
  readonly ink:string;readonly subtle:string;readonly focus:string;
}
export const DARK_MAP:MapPalette={background:'#0B1220',panel:'#12203A',
  grid:'#203149',ink:'#ECF4FF',subtle:'#A5B4C8',focus:'#F8FAFC'};
export const LIGHT_MAP:MapPalette={background:'#F4F7FB',panel:'#E7EDF5',
  grid:'#CDD8E8',ink:'#11213B',subtle:'#415676',focus:'#142544'};
interface HeatmapVisual {
  readonly cells:readonly {position:Point2;color:string}[];
  readonly cellWidth:number;readonly cellHeight:number;readonly caption:string;
}
/** Canvas draws a schematic observation, not a reconstructed track/collision simulation. */
export class ReplayMapCanvas {
  private ctx:CanvasRenderingContext2D;
  private width=600;private height=400;private dpi=1;
  private transform:Transform|null=null;
  private originalTransform:Transform|null=null;
  private paths:Polyline[]=[];
  private scene:ReplayTimeline|null=null;
  private comparison:ReplayTimeline|null=null;
  private comparisonPaths:readonly Polyline[]|null=null;
  private selection:MapSelection|null=null;
  private palette:MapPalette=DARK_MAP;
  private heatmapMetric:HeatmapMetric|null=null;
  private heatmap:HeatmapVisual|null=null;
  private options:MapOptions=DEFAULT_MAP;
  private pointerDown:Point2|null=null;
  private lastPointer:Point2|null=null;
  private dragDistance=0;
  onSelect:((selection:MapSelection)=>void)|null=null;
  constructor(readonly canvas:HTMLCanvasElement) {
    const ctx=canvas.getContext('2d',{alpha:false});
    if(!ctx)throw new Error('Canvas 2D context is unavailable');
    this.ctx=ctx;
    this.installPointerListeners();
    this.resize();
  }
  load(timeline:ReplayTimeline):void {
    this.scene=timeline;this.selection=null;
    this.paths=[];
    for(let s=0;s<CAR_COUNT;s++)this.paths.push(samplePolyline(timeline,s as Slot,480));
    this.rebuildHeatmap();
    this.fit();
  }
  setComparison(timeline:ReplayTimeline|null):void {
    if(this.comparison===timeline)return;
    this.comparison=timeline;this.comparisonPaths=null;
  }
  setPalette(palette:MapPalette):void {this.palette=palette;}
  setHeatmap(metric:HeatmapMetric|null):void {
    if(this.heatmapMetric===metric)return;
    this.heatmapMetric=metric;this.rebuildHeatmap();
  }
  private rebuildHeatmap():void {
    this.heatmap=null;
    if(!this.scene||!this.heatmapMetric)return;
    const grid=buildHeatmap(this.scene,{metric:this.heatmapMetric,excludeStationary:false});
    const legend=heatmapLegend(grid);
    this.heatmap={
      cellWidth:(grid.bounds.maxX-grid.bounds.minX)/grid.width,
      cellHeight:(grid.bounds.maxY-grid.bounds.minY)/grid.height,
      caption:`${legend.label}: ${legend.occupiedCells} occupied cells`,
      cells:grid.cells.filter(cell=>cell.samples>0).map(cell=>({
        position:heatmapPoint(grid,cell.x,cell.y),
        color:colorForValue(cellMetric(cell,grid.metric),legend.minimum,legend.maximum,0.48)
      }))
    };
  }
  setOptions(options:Partial<MapOptions>):void {this.options={...this.options,...options};}
  getOptions():MapOptions {return this.options;}
  getTransform():Transform|null {return this.transform;}
  resize():void {
    const rect=this.canvas.getBoundingClientRect();
    this.width=Math.max(1,Math.round(rect.width||600));
    this.height=Math.max(1,Math.round(rect.height||400));
    this.dpi=clamp(typeof devicePixelRatio==='number'?devicePixelRatio:1,1,2);
    this.canvas.width=Math.ceil(this.width*this.dpi);
    this.canvas.height=Math.ceil(this.height*this.dpi);
    this.ctx.setTransform(this.dpi,0,0,this.dpi,0,0);
    if(this.scene)this.fit();
  }
  fit():void {
    if(!this.scene)return;
    const bounds=trackBounds(this.scene);
    this.originalTransform=fitTransform(bounds,{x:0,y:0,width:this.width,height:this.height},36);
    this.transform=this.originalTransform;
  }
  draw(frame:MapFrame):void {
    const ctx=this.ctx,palette=this.palette,options={...this.options,...frame.options};
    ctx.save();ctx.setTransform(this.dpi,0,0,this.dpi,0,0);
    ctx.fillStyle=palette.background;ctx.fillRect(0,0,this.width,this.height);
    const transform=this.transform;
    if(!transform){this.writeEmpty('Import a local replay archive to begin.');ctx.restore();return;}
    if(options.followCar&&frame.primary) {
      const car=frame.primary.cars[options.focus];
      const screen=worldToScreen(car.position,transform);
      this.transform=panTransform(transform,this.width/2-screen.x,this.height/2-screen.y);
    }
    const t=this.transform!;
    if(options.grid)this.drawGrid(t);
    if(this.heatmap)this.drawHeatmap(t);
    if(options.paths)this.drawTrails(t,options.dense);
    if(options.showComparison&&this.comparison)this.drawComparisonTrails(t);
    if(frame.secondary&&options.showComparison)this.drawGhosts(frame.secondary,t);
    if(frame.primary)this.drawCars(frame.primary,t,options);
    if(frame.selection)this.drawSelection(frame.selection,t);
    this.drawCompass();this.drawLegend(options);
    this.drawEvidenceWatermark();
    ctx.restore();
  }
  private writeEmpty(message:string):void {
    const ctx=this.ctx;ctx.fillStyle=this.palette.subtle;
    ctx.font='15px system-ui, sans-serif';ctx.textAlign='center';
    ctx.fillText(message,this.width/2,this.height/2);
  }
  private drawGrid(t:Transform):void {
    const ctx=this.ctx,worldStep=chooseGridStep(t.scale);
    const a=screenToWorld({x:0,y:0},t),b=screenToWorld({x:this.width,y:this.height},t);
    const minX=Math.min(a.x,b.x),maxX=Math.max(a.x,b.x),
      minY=Math.min(a.y,b.y),maxY=Math.max(a.y,b.y);
    const startX=Math.floor(minX/worldStep)*worldStep;
    const startY=Math.floor(minY/worldStep)*worldStep;
    ctx.strokeStyle=this.palette.grid;ctx.lineWidth=1;
    ctx.beginPath();
    for(let x=startX,count=0;x<=maxX&&count<100;x+=worldStep,count++) {
      const screen=worldToScreen({x,y:0},t);
      ctx.moveTo(Math.round(screen.x)+0.5,0);ctx.lineTo(Math.round(screen.x)+0.5,this.height);
    }
    for(let y=startY,count=0;y<=maxY&&count<100;y+=worldStep,count++) {
      const screen=worldToScreen({x:0,y},t);
      ctx.moveTo(0,Math.round(screen.y)+0.5);ctx.lineTo(this.width,Math.round(screen.y)+0.5);
    }
    ctx.stroke();
  }
  private drawHeatmap(t:Transform):void {
    const visual=this.heatmap;
    if(!visual)return;
    const ctx=this.ctx,width=Math.max(1,visual.cellWidth*t.scale),
      height=Math.max(1,visual.cellHeight*t.scale);
    for(const cell of visual.cells) {
      const screen=worldToScreen(cell.position,t);
      ctx.fillStyle=cell.color;
      ctx.fillRect(screen.x-width/2,screen.y-height/2,width+1,height+1);
    }
    ctx.fillStyle=this.palette.ink;ctx.font='11px system-ui,sans-serif';
    ctx.textAlign='right';ctx.fillText(visual.caption,this.width-14,this.height-15);
  }
  private drawTrails(t:Transform,dense:boolean):void {
    const ctx=this.ctx;
    for(const line of this.paths) {
      if(line.points.length<2)continue;
      ctx.beginPath();ctx.strokeStyle=COLORS[line.slot];ctx.globalAlpha=dense?0.75:0.45;
      ctx.lineWidth=line.slot===this.options.focus?2.8:1.4;
      for(let i=0;i<line.points.length;i++) {
        const p=worldToScreen(line.points[i],t);
        if(i===0)ctx.moveTo(p.x,p.y);else ctx.lineTo(p.x,p.y);
      }
      ctx.stroke();ctx.globalAlpha=1;
    }
  }
  private drawComparisonTrails(t:Transform):void {
    const timeline=this.comparison;
    if(!timeline)return;
    // A timeline owns sealed samples; pan, zoom, and playback only change projection.
    const paths=this.comparisonPaths??=Array.from({length:CAR_COUNT},
      (_,slot)=>samplePolyline(timeline,slot as Slot,400));
    const ctx=this.ctx;
    for(const line of paths) {
      if(line.points.length<2)continue;
      ctx.beginPath();ctx.strokeStyle=COLORS[line.slot];ctx.globalAlpha=0.38;
      ctx.lineWidth=1.6;ctx.setLineDash([5,6]);
      for(let i=0;i<line.points.length;i++) {
        const p=worldToScreen(line.points[i],t);
        if(i===0)ctx.moveTo(p.x,p.y);else ctx.lineTo(p.x,p.y);
      }
      ctx.stroke();ctx.setLineDash([]);ctx.globalAlpha=1;
    }
  }
  private drawCars(observation:Observation,t:Transform,options:MapOptions):void {
    const ctx=this.ctx;
    for(let s=CAR_COUNT-1;s>=0;s--) {
      const slot=s as Slot,car=observation.cars[slot],p=worldToScreen(car.position,t);
      if(p.x<-60||p.x>this.width+60||p.y<-60||p.y>this.height+60)continue;
      const selected=slot===options.focus,scale=selected?1.25:1;
      ctx.save();ctx.translate(p.x,p.y);ctx.rotate(-car.heading);
      ctx.fillStyle=COLORS[slot];ctx.strokeStyle=selected?this.palette.focus:'#07101B';
      ctx.lineWidth=selected?2.5:1.5;
      // Simplified directional vehicle glyph, not a licensed body mesh.
      ctx.beginPath();ctx.moveTo(12*scale,0);
      ctx.lineTo(-9*scale,-6*scale);ctx.lineTo(-6*scale,0);
      ctx.lineTo(-9*scale,6*scale);ctx.closePath();ctx.fill();ctx.stroke();
      ctx.restore();
      if(options.labels) {
        ctx.font=`${selected?'bold ':''}12px system-ui,sans-serif`;
        ctx.textAlign='center';ctx.fillStyle=this.palette.ink;
        ctx.fillText(`CAR ${s+1}`,p.x,p.y-17*scale);
      }
      if(options.headings&&selected) {
        ctx.beginPath();ctx.strokeStyle=COLORS[slot];ctx.lineWidth=2;
        ctx.moveTo(p.x,p.y);
        ctx.lineTo(p.x+Math.cos(car.heading)*35,p.y-Math.sin(car.heading)*35);
        ctx.stroke();
      }
    }
  }
  private drawGhosts(observation:Observation,t:Transform):void {
    const ctx=this.ctx;
    for(let s=0;s<CAR_COUNT;s++) {
      const p=worldToScreen(observation.cars[s].position,t);
      ctx.strokeStyle=COLORS[s];ctx.lineWidth=1.4;
      ctx.setLineDash([4,4]);ctx.beginPath();ctx.arc(p.x,p.y,11,0,Math.PI*2);ctx.stroke();
      ctx.setLineDash([]);
    }
  }
  private drawSelection(selection:MapSelection,t:Transform):void {
    if(!this.scene)return;
    const obs=this.scene.observe(selection.time);
    if(!obs)return;
    const p=worldToScreen(obs.cars[selection.slot].position,t),ctx=this.ctx;
    ctx.beginPath();ctx.strokeStyle='#FFFFFF';ctx.lineWidth=2;
    ctx.arc(p.x,p.y,16,0,Math.PI*2);ctx.stroke();
  }
  private drawCompass():void {
    const ctx=this.ctx,x=this.width-31,y=34;
    ctx.save();ctx.translate(x,y);
    ctx.strokeStyle=this.palette.ink;ctx.lineWidth=1.5;
    ctx.beginPath();ctx.moveTo(0,13);ctx.lineTo(0,-12);ctx.stroke();
    ctx.beginPath();ctx.moveTo(0,-15);ctx.lineTo(-4,-7);ctx.lineTo(4,-7);ctx.closePath();
    ctx.fillStyle=this.palette.ink;ctx.fill();
    ctx.font='bold 11px system-ui,sans-serif';ctx.textAlign='center';
    ctx.fillText('N',0,-21);ctx.restore();
  }
  private drawLegend(options:MapOptions):void {
    const ctx=this.ctx,x=14,y=this.height-15;
    ctx.font='11px system-ui,sans-serif';ctx.textAlign='left';
    ctx.fillStyle=this.palette.subtle;
    ctx.fillText(`SCHEMATIC • ${options.followCar?'FOLLOW':'OVERVIEW'} • ${options.showComparison?'COMPARE':'SINGLE'}`,x,y);
  }
  private drawEvidenceWatermark():void {
    const ctx=this.ctx;
    ctx.fillStyle=this.palette.subtle;ctx.font='bold 10px system-ui,sans-serif';
    ctx.textAlign='left';ctx.fillText('SOURCE-ONLY / NOT GAMEPLAY',14,20);
  }
  private installPointerListeners():void {
    this.canvas.addEventListener('pointerdown',event=>{
      this.canvas.setPointerCapture(event.pointerId);
      this.pointerDown={x:event.offsetX,y:event.offsetY};
      this.lastPointer=this.pointerDown;this.dragDistance=0;
    });
    this.canvas.addEventListener('pointermove',event=>{
      if(!this.lastPointer||!this.transform)return;
      const current={x:event.offsetX,y:event.offsetY};
      const dx=current.x-this.lastPointer.x,dy=current.y-this.lastPointer.y;
      this.dragDistance+=Math.hypot(dx,dy);
      this.transform=panTransform(this.transform,dx,dy);
      this.lastPointer=current;
    });
    this.canvas.addEventListener('pointerup',event=>{
      if(this.pointerDown&&this.dragDistance<8&&this.scene&&this.transform) {
        const world=screenToWorld({x:event.offsetX,y:event.offsetY},this.transform);
        const nearest=nearestTrackFrame(this.scene,world,[0,1,2,3,4,5]);
        if(nearest&&nearest.meters<50) {
          this.selection={slot:nearest.slot,time:nearest.frame.activeSeconds,
            sourceFrame:nearest.frame.sourceFrame,gapMeters:nearest.meters};
          this.onSelect?.(this.selection);
        }
      }
      this.pointerDown=null;this.lastPointer=null;
    });
    this.canvas.addEventListener('pointercancel',()=>{
      this.pointerDown=null;this.lastPointer=null;
    });
    this.canvas.addEventListener('wheel',event=>{
      if(!this.transform)return;
      event.preventDefault();
      this.transform=zoomTransform(this.transform,
        {x:event.offsetX,y:event.offsetY},event.deltaY<0?1.12:1/1.12);
    },{passive:false});
    this.canvas.addEventListener('keydown',event=>{
      if(!this.transform)return;
      const pan=event.shiftKey?60:20;
      const delta:Record<string,Point2>={ArrowLeft:{x:-pan,y:0},
        ArrowRight:{x:pan,y:0},ArrowUp:{x:0,y:-pan},ArrowDown:{x:0,y:pan}};
      if(delta[event.key]) {
        event.preventDefault();this.transform=panTransform(this.transform,
          delta[event.key].x,delta[event.key].y);
      } else if(event.key==='+'||event.key==='=') {
        event.preventDefault();this.transform=zoomTransform(this.transform,
          {x:this.width/2,y:this.height/2},1.2);
      } else if(event.key==='-') {
        event.preventDefault();this.transform=zoomTransform(this.transform,
          {x:this.width/2,y:this.height/2},1/1.2);
      } else if(event.key==='0'){event.preventDefault();this.fit();}
    });
  }
}
function chooseGridStep(scale:number):number {
  const preferred=100/Math.max(1e-9,scale);
  const decade=10**Math.floor(Math.log10(preferred));
  for(const candidate of [1,2,5,10])if(candidate*decade>=preferred)return candidate*decade;
  return 10*decade;
}
