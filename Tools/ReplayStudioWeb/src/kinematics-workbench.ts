import {type Slot,secondsLabel,numberLabel} from './domain.js';
import {ReplayTimeline} from './timeline.js';
import {analyzeKinematics,kinematicWindow,kinematicIssueCount,
  type KinematicFlag,type KinematicReport,type KinematicEpisode,
  DEFAULT_KINEMATIC_SETTINGS} from './kinematics-review.js';
import {requireElement as el,node,button,clear,text} from './dom.js';

const FILTERS:ReadonlyArray<KinematicFlag|'all'>=[
  'all','acceleration-spike','jerk-spike','yaw-spike','heading-motion-divergence',
  'position-velocity-residual','opposed-pedals','contact-confidence'
];
const DISPLAY:Readonly<Record<KinematicFlag,string>>={
  'acceleration-spike':'Acceleration change',
  'jerk-spike':'Acceleration rate change',
  'yaw-spike':'Rapid sampled heading change',
  'heading-motion-divergence':'Motion direction / heading',
  'position-velocity-residual':'Position / velocity mismatch',
  'opposed-pedals':'Concurrent throttle and brake',
  'contact-confidence':'Reduced contact confidence'
};
const METRIC_UNIT:Readonly<Record<KinematicFlag,string>>={
  'acceleration-spike':'m/s²',
  'jerk-spike':'m/s³',
  'yaw-spike':'°/s',
  'heading-motion-divergence':'°',
  'position-velocity-residual':'m',
  'opposed-pedals':'normalized pedal overlap',
  'contact-confidence':'confidence deficit'
};
export interface KinematicJump {
  readonly time:number;readonly slot:Slot;
  readonly firstSource:bigint;readonly lastSource:bigint;
  readonly sourceOnly:true;
}
/**
 * Browser UI for offline evidence differentiation. Never writes to the
 * imported timeline, player state, native game or user filesystem.
 */
export class KinematicsWorkbench {
  private report:KinematicReport|null=null;
  private focus:Slot=0;
  private kind:KinematicFlag|'all'='all';
  private page=0;
  readonly pageSize=16;
  onJump:((entry:KinematicJump)=>void)|null=null;
  constructor() {this.bind();}
  get sourceIdentity():string|null{return this.report?.identity??null;}
  get selectedSlot():Slot{return this.focus;}
  private bind():void {
    el<HTMLSelectElement>('kinematicCar').addEventListener('change',()=>{
      const value=Number(el<HTMLSelectElement>('kinematicCar').value);
      if(!Number.isInteger(value)||value<0||value>=6)return;
      this.focus=value as Slot;this.page=0;this.render();
    });
    el<HTMLSelectElement>('kinematicFlag').addEventListener('change',()=>{
      const value=el<HTMLSelectElement>('kinematicFlag').value;
      if(!FILTERS.includes(value as KinematicFlag|'all'))return;
      this.kind=value as KinematicFlag|'all';this.page=0;this.render();
    });
    el<HTMLButtonElement>('kinematicPrevious').addEventListener('click',()=>{
      if(this.page<=0)return;this.page--;this.render();
    });
    el<HTMLButtonElement>('kinematicNext').addEventListener('click',()=>{
      const count=this.filtered().length;
      if((this.page+1)*this.pageSize>=count)return;
      this.page++;this.render();
    });
  }
  load(timeline:ReplayTimeline):void {
    this.report=analyzeKinematics(timeline,DEFAULT_KINEMATIC_SETTINGS);
    this.focus=0;this.kind='all';this.page=0;
    el<HTMLSelectElement>('kinematicCar').value='0';
    el<HTMLSelectElement>('kinematicFlag').value='all';
    this.render();
  }
  clear():void {
    this.report=null;this.focus=0;this.kind='all';this.page=0;
    clear(el('kinematicEpisodes'));
    text('kinematicSummary','Open a local source recording first.');
  }
  setFocus(slot:Slot):void {
    if(this.focus===slot)return;
    this.focus=slot;this.page=0;
    el<HTMLSelectElement>('kinematicCar').value=String(slot);
    this.render();
  }
  private filtered():readonly KinematicEpisode[] {
    const report=this.report;
    return report?.episodes.filter(item=>
      item.slot===this.focus&&(this.kind==='all'||item.kind===this.kind))??[];
  }
  private render():void {
    const report=this.report;if(!report)return;
    const car=report.cars[this.focus];
    const total=this.filtered().length;
    const maxPage=Math.max(0,Math.ceil(total/this.pageSize)-1);
    this.page=Math.min(this.page,maxPage);
    const start=this.page*this.pageSize;
    const list=this.filtered().slice(start,start+this.pageSize);
    text('kinematicSummary',
      'Car '+String(this.focus+1)+' · '+String(car.eligibleIntervals)+' / '+
      String(car.observedIntervals)+' source intervals suitable for derivatives · '+
      String(car.gapIntervals)+' discontinuities · '+
      String(car.peakAccelerationMps2.toFixed(2))+' m/s² sampled acceleration peak.');
    text('kinematicIssueCount',
      String(kinematicIssueCount(report))+' advisory flags across six cars; '+
      String(total)+' episodes match this view. None establish a vehicle defect.');
    const box=el<HTMLElement>('kinematicEpisodes');clear(box);
    if(list.length===0)box.append(node('p',{className:'inline-hint',
      text:'No contiguous source intervals exceed the selected advisory thresholds.'}));
    for(const episode of list) {
      const card=node('div',{className:'kinematic-episode'});
      const detail=node('div',{className:'kinematic-episode-info'});
      detail.append(node('strong',{text:DISPLAY[episode.kind]}),
        node('p',{className:'inline-hint',text:
          secondsLabel(episode.startSeconds)+' – '+secondsLabel(episode.endSeconds)+
          ' · '+String(episode.observedIntervals)+' observed interval(s) · '+
          numberLabel(episode.peakMetric,3)+' '+METRIC_UNIT[episode.kind]+
          ' sampled advisory peak'}));
      card.append(detail,button('Inspect source',()=>this.onJump?.({
        time:episode.startSeconds,slot:episode.slot,
        firstSource:episode.firstSource,lastSource:episode.lastSource,
        sourceOnly:true
      }),'button button-small button-muted'));
      box.append(card);
    }
    el<HTMLButtonElement>('kinematicPrevious').disabled=this.page===0;
    el<HTMLButtonElement>('kinematicNext').disabled=this.page>=maxPage;
    text('kinematicPage',total===0?'0 episodes':
      String(start+1)+'–'+String(Math.min(start+this.pageSize,total))+
      ' of '+String(total));
  }
  /** Public read-only source intervals for external report consumers. */
  sourceWindow(startSeconds:number,endSeconds:number) {
    if(!this.report)return [];
    return kinematicWindow(this.report,this.focus,startSeconds,endSeconds);
  }
}
