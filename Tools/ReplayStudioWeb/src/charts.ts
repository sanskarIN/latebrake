import {COLORS,clamp,numberLabel,secondsLabel,type Slot} from './domain.js';
import {ReplayTimeline} from './timeline.js';
import {CHANNELS,telemetrySeries,axisBounds,downsampleExtrema,
  type Channel,type TelemetrySeries} from './telemetry.js';

export interface ChartSettings {
  readonly channel:Channel;readonly selected:readonly Slot[];readonly comparison:boolean;
  readonly grid:boolean;readonly points:boolean;readonly stacked:boolean;
}
export const DEFAULT_CHART:ChartSettings={channel:'speed',selected:[0,1,2,3,4,5],
  comparison:false,grid:true,points:false,stacked:false};
export interface ChartCursor {readonly time:number;readonly focus:Slot;}
/** A bounded 2D chart whose cursor uses the same recorded time as the map. */
export class TelemetryCanvas {
  private readonly ctx:CanvasRenderingContext2D;
  private width=800;private height=230;private dpi=1;
  private timeline:ReplayTimeline|null=null;
  private secondary:ReplayTimeline|null=null;
  private settings:ChartSettings=DEFAULT_CHART;
  private cursor:ChartCursor|null=null;
  private hover:number|null=null;
  private dark=true;
  private readonly margins={left:58,right:20,top:25,bottom:39};
  onSeek:((seconds:number)=>void)|null=null;
  constructor(readonly canvas:HTMLCanvasElement) {
    const ctx=canvas.getContext('2d',{alpha:false});
    if(!ctx)throw new Error('Telemetry canvas is unavailable');
    this.ctx=ctx;this.resize();this.installEvents();
  }
  resize():void {
    const rect=this.canvas.getBoundingClientRect();
    this.width=Math.max(1,Math.round(rect.width||800));
    this.height=Math.max(1,Math.round(rect.height||230));
    this.dpi=clamp(window.devicePixelRatio||1,1,2);
    this.canvas.width=Math.ceil(this.width*this.dpi);
    this.canvas.height=Math.ceil(this.height*this.dpi);
  }
  load(timeline:ReplayTimeline):void {this.timeline=timeline;this.draw();}
  setComparison(timeline:ReplayTimeline|null):void {this.secondary=timeline;this.draw();}
  configure(settings:Partial<ChartSettings>):void {
    this.settings={...this.settings,...settings};this.draw();
  }
  setCursor(cursor:ChartCursor|null):void {this.cursor=cursor;this.draw();}
  setDark(enabled:boolean):void {this.dark=enabled;this.draw();}
  get channel():Channel {return this.settings.channel;}
  private viewport(){return {x:this.margins.left,y:this.margins.top,
    width:Math.max(1,this.width-this.margins.left-this.margins.right),
    height:Math.max(1,this.height-this.margins.top-this.margins.bottom)};}
  draw():void {
    const ctx=this.ctx,background=this.dark?'#111D33':'#F7F9FD',
      text=this.dark?'#B8C8DF':'#415676',grid=this.dark?'#253650':'#D9E3EF';
    ctx.save();ctx.setTransform(this.dpi,0,0,this.dpi,0,0);
    ctx.fillStyle=background;ctx.fillRect(0,0,this.width,this.height);
    const timeline=this.timeline;
    if(!timeline){ctx.fillStyle=text;ctx.textAlign='center';ctx.font='14px system-ui';
      ctx.fillText('Telemetry appears after loading a replay',this.width/2,this.height/2);
      ctx.restore();return;}
    const area=this.viewport(),channel=this.settings.channel,
      channels=[...this.settings.selected];
    const series=channels.map(slot=>telemetrySeries(timeline,slot,channel));
    const overlay=this.secondary&&this.settings.comparison?
      channels.map(slot=>telemetrySeries(this.secondary!,slot,channel)):[];
    const axis=axisBounds([...series,...overlay],channel),
      tmin=timeline.firstSeconds,tmax=timeline.lastSeconds,
      toX=(time:number)=>area.x+(time-tmin)/(tmax-tmin)*area.width,
      toY=(value:number)=>area.y+area.height-(value-axis.min)/(axis.max-axis.min)*area.height;
    if(this.settings.grid) {
      ctx.strokeStyle=grid;ctx.lineWidth=1;ctx.beginPath();
      for(let row=0;row<=5;row++) {
        const y=area.y+area.height*row/5;
        ctx.moveTo(area.x,y);ctx.lineTo(area.x+area.width,y);
      }
      for(let col=0;col<=6;col++) {
        const x=area.x+area.width*col/6;
        ctx.moveTo(x,area.y);ctx.lineTo(x,area.y+area.height);
      }
      ctx.stroke();
    }
    ctx.fillStyle=text;ctx.font='11px system-ui';ctx.textAlign='right';
    for(let row=0;row<=5;row++) {
      const value=axis.max-(axis.max-axis.min)*row/5;
      ctx.fillText(numberLabel(value,1),area.x-9,area.y+area.height*row/5+4);
    }
    ctx.textAlign='center';
    for(let col=0;col<=6;col++) {
      const time=tmin+(tmax-tmin)*col/6;
      ctx.fillText(secondsLabel(time-tmin),area.x+area.width*col/6,
        area.y+area.height+19);
    }
    ctx.textAlign='left';ctx.fillText(`${CHANNELS[channel].name} (${CHANNELS[channel].unit})`,
      area.x,15);
    ctx.save();ctx.beginPath();ctx.rect(area.x,area.y,area.width,area.height);ctx.clip();
    const drawSeries=(item:TelemetrySeries,dashed:boolean)=>{
      const points=downsampleExtrema(item.points,Math.max(4,Math.round(area.width*2)));
      ctx.strokeStyle=COLORS[item.slot];ctx.lineWidth= item.slot===this.cursor?.focus?2.8:1.6;
      ctx.globalAlpha=dashed?0.48:0.95;ctx.setLineDash(dashed?[5,4]:[]);
      ctx.beginPath();points.forEach((point,index)=>{
        const x=toX(point.time),y=toY(point.value);
        if(index===0)ctx.moveTo(x,y);else ctx.lineTo(x,y);
      });ctx.stroke();
      if(this.settings.points&&!dashed)for(const point of points) {
        ctx.beginPath();ctx.arc(toX(point.time),toY(point.value),2,0,Math.PI*2);
        ctx.fillStyle=COLORS[item.slot];ctx.fill();
      }
      ctx.setLineDash([]);ctx.globalAlpha=1;
    };
    for(const seriesItem of series)drawSeries(seriesItem,false);
    for(const seriesItem of overlay)drawSeries(seriesItem,true);
    const cursorTime=this.hover??this.cursor?.time;
    if(cursorTime!==undefined&&cursorTime!==null) {
      const x=toX(cursorTime);
      ctx.strokeStyle=this.dark?'#E6EDF7':'#1E293B';ctx.lineWidth=1.5;
      ctx.beginPath();ctx.moveTo(x,area.y);ctx.lineTo(x,area.y+area.height);ctx.stroke();
    }
    ctx.restore();
    if(this.hover!==null) {
      const focus=this.cursor?.focus??0;
      const point=series.find(s=>s.slot===focus)?.points;
      if(point&&point.length) {
        const idx=timeline.lowerBound(this.hover);
        const sample=point[Math.min(point.length-1,idx)];
        ctx.fillStyle=text;ctx.font='11px system-ui';ctx.textAlign='right';
        ctx.fillText(`Car ${focus+1}: ${numberLabel(sample.value,2)} ${CHANNELS[channel].unit}`,
          this.width-12,16);
      }
    }
    ctx.restore();
  }
  private installEvents():void {
    const position=(event:MouseEvent)=>{
      const area=this.viewport();
      if(!this.timeline)return null;
      const x=clamp(event.offsetX-area.x,0,area.width);
      return this.timeline.firstSeconds+x/area.width*this.timeline.duration;
    };
    this.canvas.addEventListener('pointermove',event=>{this.hover=position(event);this.draw();});
    this.canvas.addEventListener('pointerleave',()=>{this.hover=null;this.draw();});
    this.canvas.addEventListener('click',event=>{
      const time=position(event);if(time!==null)this.onSeek?.(time);
    });
    this.canvas.addEventListener('keydown',event=>{
      if(!this.timeline)return;
      if(event.key==='Home'){event.preventDefault();this.onSeek?.(this.timeline.firstSeconds);}
      if(event.key==='End'){event.preventDefault();this.onSeek?.(this.timeline.lastSeconds);}
      if(event.key==='ArrowLeft'||event.key==='ArrowRight') {
        event.preventDefault();const step=event.key==='ArrowRight'?0.1:-0.1;
        this.onSeek?.(this.timeline.clampTime((this.cursor?.time??this.timeline.firstSeconds)+step));
      }
    });
  }
}
