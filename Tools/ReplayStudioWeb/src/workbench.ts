import {secondsLabel,numberLabel,type Slot} from './domain.js';
import {ReplayTimeline} from './timeline.js';
import {DEFAULT_QUERY,validateQuery,runEvidenceQuery,queryEpisodes,
  queryPageLabel,pageQuery,previousPage,type EvidenceQuery,type QueryField,
  type QueryOperator,type QueryPage} from './query.js';
import {requireElement as el,node,span,button,replaceList,text} from './dom.js';

export interface QueryNavigation {
  readonly time:number;readonly slot:Slot;
}
/** Dedicated, bounded source-query UI. Does not read or mutate game state. */
export class EvidenceWorkbench {
  private timeline:ReplayTimeline|null=null;
  private query:EvidenceQuery=DEFAULT_QUERY;
  private page:QueryPage|null=null;
  onSelect:((selection:QueryNavigation)=>void)|null=null;
  onMessage:((message:string,error:boolean)=>void)|null=null;
  constructor(){this.bind();}
  load(timeline:ReplayTimeline):void {
    this.timeline=timeline;this.query=DEFAULT_QUERY;this.page=null;
    el<HTMLSelectElement>('queryCar').value='0';
    el<HTMLSelectElement>('queryField').value='speed-kmh';
    el<HTMLSelectElement>('queryOperator').value='gte';
    el<HTMLInputElement>('queryValue').value='30';
    this.clear();
  }
  private bind():void {
    el<HTMLFormElement>('queryForm').addEventListener('submit',event=>{
      event.preventDefault();this.search(false);
    });
    el<HTMLButtonElement>('queryEpisodes').addEventListener('click',()=>this.search(true));
    el<HTMLButtonElement>('queryReset').addEventListener('click',()=>{
      if(this.timeline)this.load(this.timeline);
    });
    el<HTMLButtonElement>('queryNext').addEventListener('click',()=>{
      if(!this.page)return;
      const next=pageQuery(this.query,this.page);
      if(next){this.query=next;this.execute();}
    });
    el<HTMLButtonElement>('queryPrevious').addEventListener('click',()=>{
      if(!this.page)return;this.query=previousPage(this.query);this.execute();
    });
    el<HTMLSelectElement>('queryField').addEventListener('change',()=>{
      const field=el<HTMLSelectElement>('queryField').value;
      const pair=el<HTMLSelectElement>('queryPair');
      pair.disabled=field!=='pair-distance-m';
      if(field==='road-confidence')el<HTMLInputElement>('queryValue').value='0.9';
      if(field==='brake'||field==='throttle')el<HTMLInputElement>('queryValue').value='0.5';
      if(field==='abs-steering')el<HTMLInputElement>('queryValue').value='0.75';
      if(field==='pair-distance-m')el<HTMLInputElement>('queryValue').value='15';
      if(field==='source-frame-gap')el<HTMLInputElement>('queryValue').value='1';
    });
    el<HTMLSelectElement>('queryPair').disabled=true;
  }
  private parseForm():EvidenceQuery|null {
    const field=el<HTMLSelectElement>('queryField').value as QueryField;
    const op=el<HTMLSelectElement>('queryOperator').value as QueryOperator;
    const value=el<HTMLInputElement>('queryValue').valueAsNumber;
    const slotValue=el<HTMLSelectElement>('queryCar').value;
    const slots=slotValue==='all'?[0,1,2,3,4,5] as Slot[]:[Number(slotValue) as Slot];
    const pair=Number(el<HTMLSelectElement>('queryPair').value) as Slot;
    const query:EvidenceQuery={slots,clauses:[{field,operator:op,value}],
      ...(field==='pair-distance-m'?{pairWith:pair}:{}),
      match:'all',offset:0,limit:60};
    const issue=validateQuery(query);
    if(issue){this.onMessage?.(issue,true);return null;}
    return query;
  }
  private search(episodes:boolean):void {
    if(!this.timeline){this.onMessage?.('Open a local replay first.',true);return;}
    const query=this.parseForm();if(!query)return;
    this.query=query;
    if(episodes)this.showEpisodes();else this.execute();
  }
  private execute():void {
    if(!this.timeline)return;
    const page=runEvidenceQuery(this.timeline,this.query);
    this.page=page;
    text('querySummary',queryPageLabel(page));
    const box=el<HTMLElement>('queryResults');
    const field=this.query.clauses[0].field;
    const header=node('div',{className:'query-row-header'});
    header.append(span('Time'),span('Slot'),span('Frame'),span('Observed value'));
    const rows=page.rows.map(row=>{
      const b=node('button',{className:'query-row',
        ariaLabel:`Seek to car ${row.slot+1}, source frame ${row.sourceFrame}`});
      b.type='button';
      b.append(span(secondsLabel(row.activeSeconds-this.timeline!.firstSeconds)),
        span(`CAR ${row.slot+1}`,'query-car'),
        span(row.sourceFrame.toString(),'query-source'),
        span(numberLabel(row.fields[field],3),'query-value'));
      b.addEventListener('click',()=>this.onSelect?.({time:row.activeSeconds,slot:row.slot}));
      return b;
    });
    if(rows.length)box.replaceChildren(header,...rows);
    else replaceList(box,[],page.error??'No source frames match these filter conditions.');
    el<HTMLButtonElement>('queryPrevious').disabled=this.query.offset===0;
    el<HTMLButtonElement>('queryNext').disabled=!page.hasMore;
  }
  private showEpisodes():void {
    if(!this.timeline)return;
    const episodes=queryEpisodes(this.timeline,this.query,this.query.clauses[0].field);
    text('querySummary',`${episodes.length} contiguous episode(s), never bridged across source gaps.`);
    const rows=episodes.slice(0,100).map((episode,index)=>{
      const row=node('div',{className:'query-episode'});
      const info=node('div',{className:'query-episode-detail'});
      info.append(node('strong',{text:`EPISODE ${index+1} · CAR ${episode.slot+1}`}),
        node('div',{text:`${secondsLabel(episode.startSeconds-this.timeline!.firstSeconds)} — `+
          `${secondsLabel(episode.endSeconds-this.timeline!.firstSeconds)} · `+
          `${episode.samples} sampled frames · peak ${numberLabel(episode.peakObservedValue,2)}`}));
      row.append(info,button('View',()=>this.onSelect?.({
        time:episode.startSeconds,slot:episode.slot}),'button button-small button-muted'));
      return row;
    });
    replaceList(el('queryResults'),rows,
      'No continuous episode matches the selected observed source threshold.');
    el<HTMLButtonElement>('queryPrevious').disabled=true;
    el<HTMLButtonElement>('queryNext').disabled=true;
  }
  private clear():void {
    text('querySummary','Choose a measure to search canonical source evidence.');
    el('queryResults').replaceChildren();
    el<HTMLButtonElement>('queryPrevious').disabled=true;
    el<HTMLButtonElement>('queryNext').disabled=true;
  }
}
