import {CAR_COUNT,COLORS,secondsLabel,numberLabel,speedKmh,
  type Slot} from './domain.js';
import {ReplayPlayer} from './playback.js';
import {ReplayMapCanvas,DARK_MAP,LIGHT_MAP,DEFAULT_MAP} from './renderer.js';
import {TelemetryCanvas} from './charts.js';
import {CHANNELS,type Channel} from './telemetry.js';
import {buildDebrief,type Debrief} from './insights.js';
import {filterEvents,nearestEvent} from './events.js';
import {ReviewNotebook,type NoteKind,type NoteSeverity} from './annotations.js';
import {ClipLibrary} from './clips.js';
import {compareSessions,alignTime,type SessionComparison} from './comparison.js';
import {DEFAULT_CONSENT,makeSummary,makeDetailedExport,notesCsv,clipsCsv,
  safeExportName,createLocalDownload,type ExportConsent} from './privacy.js';
import {loadLocalReplay,filenameLabel,type LocalLoadResult} from './fileio.js';
import {requireElement as el,text,clear,node,button,span,paragraph,
  replaceList,toggleHidden,getSelectValue,checked,selectedRadio,addStat,smallMetric} from './dom.js';
import {resolveShortcut,shouldHandleShortcut} from './keyboard.js';
import {EvidenceWorkbench} from './workbench.js';
import type {HeatmapMetric} from './heatmap.js';
import {auditReplay,groupAuditFindings,auditStatusText,type AuditSummary} from './audit.js';
import {buildHtmlReport} from './report.js';
import {analyzeTraffic,trafficSummaryLines,type TrafficReview} from './traffic-review.js';
import {HumanChecklist,type CheckId,type CheckStatus} from './qa-checklist.js';
import {ClipSequencer} from './montage.js';
import {createReviewProject,importReviewProject,projectSummary,MAX_PROJECT_BYTES} from './review-project.js';
import {calculateReviewCoverage,coverageReadout,reviewWorklist} from './review-coverage.js';
import {extractRoute,routeSummaryText} from './route-review.js';
import {makePracticePlan} from './practice-review.js';
import {SessionShelf} from './session-shelf.js';
import {triageReplay,summarizeTriage} from './review-triage.js';
import {diagnoseCapture} from './capture-diagnostics.js';
import {calculatePace} from './pace-review.js';
import {analyzeKinematics} from './kinematics-review.js';
import {KinematicsWorkbench} from './kinematics-workbench.js';

class ReplayStudioApp {
  private readonly player=new ReplayPlayer();
  private readonly map=new ReplayMapCanvas(el<HTMLCanvasElement>('mapCanvas'));
  private readonly charts=new TelemetryCanvas(el<HTMLCanvasElement>('chartCanvas'));
  private readonly workbench=new EvidenceWorkbench();
  private readonly kinematics=new KinematicsWorkbench();
  private readonly shelf=new SessionShelf();
  private primary:LocalLoadResult|null=null;
  private secondary:LocalLoadResult|null=null;
  private debrief:Debrief|null=null;
  private audit:AuditSummary|null=null;
  private traffic:TrafficReview|null=null;
  private checklist:HumanChecklist|null=null;
  private montage:ClipSequencer|null=null;
  private notebook:ReviewNotebook|null=null;
  private clips:ClipLibrary|null=null;
  private focus:Slot=0;
  private visibleSlots=new Set<Slot>([0,1,2,3,4,5]);
  private compareReport:SessionComparison|null=null;
  private clipStart:number|null=null;
  private dark=true;
  private dirty=true;
  private loadController:AbortController|null=null;
  private toastTimeout=0;
  private lastRosterTick=-1;
  constructor() {
    this.bindImport();this.bindPlayback();this.bindMap();this.bindCharts();
    this.workbench.onSelect=selection=>{
      this.montage?.stop();this.player.pause('query-select');this.player.seek(selection.time,'query-select');
      this.focusCar(selection.slot);
    };
    this.workbench.onMessage=(message,error)=>this.announce(message,error);
    this.kinematics.onJump=entry=>{
      this.montage?.stop();this.player.pause('kinematics');
      this.player.seek(entry.time,'kinematics');this.focusCar(entry.slot);
    };
    this.bindNotes();this.bindClips();this.bindCompare();this.bindExport();
    this.bindTrafficReview();this.bindChecklist();this.bindReviewProject();
    this.bindShelf();
    el<HTMLSelectElement>('triageLevel').addEventListener('change',()=>this.renderTriage());
    this.bindDialogs();this.bindKeyboard();this.bindVisibility();
    this.player.subscribe(change=>{
      this.dirty=true;
      if(change.reason!=='tick')this.renderControls();
    });
    this.map.onSelect=selection=>{
      this.montage?.stop();this.focusCar(selection.slot);this.player.pause('map-select');
      this.player.seek(selection.time,'map-select');this.announce(`Car ${selection.slot+1}, ${secondsLabel(selection.time)}`);
    };
    this.charts.onSeek=seconds=>{this.montage?.stop();this.player.pause('chart-select');this.player.seek(seconds);};
    this.loop(0);
  }
  private loop(timestamp:number):void {
    if(this.montage?.active)this.montage.tick(timestamp);
    else this.player.tick(timestamp);
    if(this.dirty){this.renderDynamic();this.dirty=false;}
    requestAnimationFrame(time=>this.loop(time));
  }
  private announce(message:string,error=false):void {
    const toast=el<HTMLElement>('toast');toast.textContent=message;
    toast.classList.toggle('error',error);toast.classList.remove('hidden');
    window.clearTimeout(this.toastTimeout);
    this.toastTimeout=window.setTimeout(()=>toast.classList.add('hidden'),5000);
  }
  private bindImport():void {
    for(const name of ['primaryFile','dropzoneFile']) {
      el<HTMLInputElement>(name).addEventListener('change',event=>{
        const input=event.currentTarget as HTMLInputElement;
        void this.importPrimary(input.files?.[0]??null);input.value='';
      });
    }
    const drop=el<HTMLElement>('dropzone');
    for(const name of ['dragenter','dragover'])drop.addEventListener(name,event=>{
      event.preventDefault();drop.classList.add('dragging');
    });
    drop.addEventListener('dragleave',event=>{
      event.preventDefault();drop.classList.remove('dragging');
    });
    drop.addEventListener('drop',event=>{
      event.preventDefault();drop.classList.remove('dragging');
      const file=(event as DragEvent).dataTransfer?.files[0]??null;
      void this.importPrimary(file);
    });
    // Never navigate away when a user drops a file outside the dedicated region.
    document.addEventListener('dragover',event=>event.preventDefault());
    document.addEventListener('drop',event=>event.preventDefault());
  }
  private async importPrimary(file:File|null):Promise<void> {
    this.loadController?.abort();
    const controller=new AbortController();this.loadController=controller;
    if(file)text('fileStatus',`Loading ${filenameLabel(file.name)}…`);
    let declined=false;
    try {
      const loaded=await loadLocalReplay(file,controller.signal);
      if(controller.signal.aborted)return;
      if(this.primary&&this.primary.timeline.identity!==loaded.timeline.identity&&
        ((this.notebook?.size??0)>0||(this.clips?.size??0)>0)&&
        !window.confirm('Opening another replay resets unsaved local notes and clips. Continue?')){
        declined=true;
        return;
      }
      const added=this.shelf.add(loaded);
      if(added.status==='eviction-required'){
        if(!window.confirm('Session shelf is full. Remove oldest in-memory replay to add this source?')){
          declined=true;
          return;
        }
        this.shelf.add(loaded,true);
      }
      this.activate(loaded);
      this.renderShelf();
      this.announce(`Imported ${loaded.timeline.size} frames from ${filenameLabel(loaded.filename)}. Local only.`);
    } catch(error) {
      if(controller.signal.aborted)return;
      text('fileStatus',this.primary?filenameLabel(this.primary.filename):'No replay loaded');
      this.announce(error instanceof Error?error.message:'Unable to load replay',true);
    } finally {
      if(this.loadController===controller){
        this.loadController=null;
        if(declined){
          text('fileStatus',this.primary?filenameLabel(this.primary.filename):'No replay loaded');
          this.announce(this.primary?'Replay import cancelled. Current replay kept.':'Replay import cancelled.');
        }
      }
    }
  }
  private activate(loaded:LocalLoadResult):void {
    this.primary=loaded;this.secondary=null;this.compareReport=null;
    this.debrief=buildDebrief(loaded.timeline);
    this.audit=auditReplay(loaded.timeline);
    this.traffic=analyzeTraffic(loaded.timeline);
    this.checklist=new HumanChecklist(loaded.timeline,this.audit);
    this.notebook=new ReviewNotebook(loaded.timeline);
    this.clips=new ClipLibrary(loaded.timeline);
    this.montage=new ClipSequencer(loaded.timeline,this.clips,(seconds,slot)=>{
      this.player.seek(seconds,'montage');
      if(slot!==this.focus)this.focusCar(slot);
      this.dirty=true;
    });
    this.clipStart=null;this.focus=0;
    this.visibleSlots=new Set([0,1,2,3,4,5]);
    this.player.load(loaded.timeline);
    this.map.load(loaded.timeline);this.map.setComparison(null);
    this.map.setHeatmap(null);el<HTMLSelectElement>('mapHeatmap').value='none';
    this.workbench.load(loaded.timeline);
    this.kinematics.load(loaded.timeline);
    this.map.setOptions({...DEFAULT_MAP,focus:this.focus});
    this.charts.load(loaded.timeline);this.charts.setComparison(null);
    this.charts.configure({channel:'speed',selected:[0,1,2,3,4,5],comparison:false});
    toggleHidden(el('welcome'),true);toggleHidden(el('review'),false);
    toggleHidden(el('clearComparison'),true);
    text('fileStatus',filenameLabel(loaded.filename));
    text('sessionSummary',`${loaded.timeline.size} recorded frames · ${loaded.filename} · `+
      `Attempt ${loaded.timeline.attempt.toString()} · imported source only`);
    text('durationClock',secondsLabel(loaded.timeline.duration));
    const quality=el<HTMLElement>('qualityBadge');
    quality.dataset.grade=this.debrief.quality.grade;
    quality.textContent=`${this.debrief.quality.grade} · ${this.debrief.quality.score}/100`;
    const scrub=el<HTMLInputElement>('scrubber');scrub.value='0';
    this.renderGlobalStats();this.renderRoster();this.renderLegend();
    this.renderInsights();this.renderAudit();this.renderEvents();this.renderNotes();this.renderClips();
    this.renderComparison();this.renderTrafficReview();this.renderChecklist();
    this.renderPractice();this.renderTriage();this.renderCoverage();this.renderShelf();this.renderControls();
    requestAnimationFrame(()=>{this.map.resize();this.charts.resize();this.dirty=true;});
  }
  private renderGlobalStats():void {
    const timeline=this.primary?.timeline,report=this.debrief;
    if(!timeline||!report)return;
    const box=el<HTMLElement>('globalStats');clear(box);
    addStat(box,'Sampled duration',secondsLabel(timeline.duration),'Engine active clock');
    addStat(box,'Recorded frames',String(timeline.size),'Fixed-capacity source timeline');
    addStat(box,'Physical slots','6 / 6','Observed source identities');
    addStat(box,'Frame gaps',String(timeline.sourceGaps),
      `${report.quality.missingSourceFrames} missing source frames`);
    addStat(box,'Advisory events',String(report.events.length),'No official judgments');
    const kinematics=analyzeKinematics(timeline);
    addStat(box,'Velocity / position review',
      String(kinematics.cars.reduce((sum,car)=>sum+
        car.flagCounts['position-velocity-residual'],0)),
      'Source-only kinematic residual advisories; not a physics verdict');
  }
  private bindPlayback():void {
    el<HTMLButtonElement>('playPause').addEventListener('click',()=>{
      if(this.montage?.active)this.montage.toggle();else this.player.toggle();
      this.renderControls();
    });
    el<HTMLButtonElement>('previousFrame').addEventListener('click',()=>{this.montage?.stop();this.player.step(-1);});
    el<HTMLButtonElement>('nextFrame').addEventListener('click',()=>{this.montage?.stop();this.player.step(1);});
    el<HTMLInputElement>('scrubber').addEventListener('input',event=>{
      const value=Number((event.target as HTMLInputElement).value);
      this.montage?.stop();this.player.seekFraction(value/1000);
    });
    el<HTMLSelectElement>('speedSelect').addEventListener('change',event=>{
      const rate=Number((event.target as HTMLSelectElement).value);
      this.player.setRate(rate);this.montage?.setRate(rate);
    });
    el<HTMLInputElement>('loopToggle').addEventListener('change',event=>{
      this.player.setLoop((event.target as HTMLInputElement).checked);
      this.montage?.setLoop((event.target as HTMLInputElement).checked);
    });
  }
  private renderControls():void {
    const timeline=this.primary?.timeline,state=this.player.state;
    const button=el<HTMLButtonElement>('playPause');
    const playing=this.montage?.active?this.montage.playing:state.mode==='play';
    button.textContent=playing?'Ⅱ Pause':'▶ Play';
    button.setAttribute('aria-label',playing?'Pause':'Play');
    if(!timeline)return;
    const elapsed=state.cursorSeconds-timeline.firstSeconds;
    el<HTMLInputElement>('scrubber').value=String(Math.round(1000*elapsed/timeline.duration));
    text('elapsedClock',secondsLabel(elapsed));
    text('frameLabel',`SOURCE FRAME ${state.frameId}`);
    text('mapClock',secondsLabel(elapsed));
    document.title=`${secondsLabel(elapsed)} — LateBrake Replay Studio`;
  }
  private bindMap():void {
    el<HTMLInputElement>('pathsToggle').addEventListener('change',()=>{
      this.map.setOptions({paths:checked('pathsToggle')});this.dirty=true;
    });
    el<HTMLInputElement>('labelsToggle').addEventListener('change',()=>{
      this.map.setOptions({labels:checked('labelsToggle')});this.dirty=true;
    });
    el<HTMLInputElement>('followToggle').addEventListener('change',()=>{
      this.map.setOptions({followCar:checked('followToggle')});this.dirty=true;
    });
    el<HTMLButtonElement>('fitMap').addEventListener('click',()=>{this.map.fit();this.dirty=true;});
    el<HTMLSelectElement>('mapHeatmap').addEventListener('change',event=>{
      const value=(event.target as HTMLSelectElement).value;
      this.map.setHeatmap(value==='none'?null:value as HeatmapMetric);this.dirty=true;
    });
    const observer=new ResizeObserver(()=>{this.map.resize();this.charts.resize();this.dirty=true;});
    observer.observe(el('mapCanvas'));observer.observe(el('chartCanvas'));
  }
  private bindCharts():void {
    el<HTMLSelectElement>('chartChannel').addEventListener('change',()=>{
      const channel=getSelectValue('chartChannel') as Channel;
      if(!(channel in CHANNELS))return;
      this.charts.configure({channel});this.dirty=true;
    });
  }
  private renderLegend():void {
    const box=el<HTMLElement>('chartLegend');clear(box);
    for(let i=0;i<CAR_COUNT;i++) {
      const slot=i as Slot,b=node('button',{className:'legend-pill',text:`Car ${i+1}`});
      b.type='button';b.style.setProperty('--car-color',COLORS[i]);
      const dot=span('','legend-dot');dot.style.background=COLORS[i];b.prepend(dot);
      b.setAttribute('aria-pressed',this.visibleSlots.has(slot)?'true':'false');
      b.addEventListener('click',()=>{
        if(this.visibleSlots.has(slot)&&this.visibleSlots.size>1)this.visibleSlots.delete(slot);
        else this.visibleSlots.add(slot);
        this.charts.configure({selected:[...this.visibleSlots].sort()});
        this.renderLegend();text('chartHint',`${this.visibleSlots.size} car(s) selected`);
      });
      box.append(b);
    }
  }
  private focusCar(slot:Slot):void {
    this.focus=slot;this.map.setOptions({focus:slot});
    this.kinematics.setFocus(slot);
    this.renderRoster();this.renderLegend();this.renderPractice();this.renderTriage();this.dirty=true;
  }
  private renderRoster():void {
    const timeline=this.primary?.timeline;
    if(!timeline)return;
    const box=el<HTMLElement>('carRoster');clear(box);
    const obs=this.player.observe();
    for(let i=0;i<CAR_COUNT;i++) {
      const slot=i as Slot,car=obs?.cars[slot]??timeline.frames[0].cars[slot];
      const b=node('button',{className:'car-card',role:'radio',
        ariaLabel:`Focus car ${i+1}`,tabIndex:0});
      b.type='button';b.style.setProperty('--car-color',COLORS[i]);
      b.setAttribute('aria-checked',this.focus===slot?'true':'false');
      const head=node('div',{className:'car-card-top'});
      head.append(span(`CAR ${i+1}`,'car-card-title'),span('','car-card-color'));
      b.append(head,node('div',{className:'car-card-speed',text:
        `${numberLabel(speedKmh(car),1)} km/h`}),span('Observed source chassis','car-card-label'));
      b.addEventListener('click',()=>this.focusCar(slot));
      box.append(b);
    }
    this.renderFocusStats();
  }
  private renderFocusStats():void {
    const report=this.debrief,obs=this.player.observe();
    if(!report||!obs)return;
    const stats=report.stats.cars[this.focus],car=obs.cars[this.focus],
      box=el<HTMLElement>('focusStats');clear(box);
    const heading=node('h3',{className:'focus-heading',text:`CAR ${this.focus+1} · SAMPLED DETAILS`});
    const grid=node('div',{className:'focus-grid'});
    grid.append(smallMetric('Current speed',`${numberLabel(speedKmh(car),1)} km/h`),
      smallMetric('Mean speed',`${numberLabel(stats.speedKmh.mean,1)} km/h`),
      smallMetric('Peak speed',`${numberLabel(stats.speedKmh.maximum,1)} km/h`),
      smallMetric('Observed path',`${numberLabel(stats.pathMeters,1)} m`),
      smallMetric('Brake active',`${numberLabel(stats.brakingSeconds,2)} s`),
      smallMetric('Road confidence',`${numberLabel(car.roadConfidence*100,0)}%`));
    box.append(heading,grid);
    const bars=node('div',{className:'focus-bars'});
    for(const [label,value,color] of [
      ['Throttle',car.throttle,'#60A5FA'],['Brake',car.brake,'#FB7185'],
      ['Steering',Math.abs(car.steering),'#FBBF24']] as const) {
      const row=node('div',{className:'focus-bar-row'}),meter=node('div',{className:'meter'}),
        fill=span('');fill.style.width=`${Math.round(value*100)}%`;fill.style.background=color;
      meter.append(fill);row.append(span(label),meter,span(`${Math.round(value*100)}%`));
      bars.append(row);
    }
    box.append(bars);
  }
  private renderDynamic():void {
    const timeline=this.primary?.timeline;
    if(!timeline)return;
    const state=this.player.state,obs=this.player.observe();
    const compared=this.secondary&&this.compareReport?.compatible?
      this.secondary.timeline.observe(alignTime(timeline,this.secondary.timeline,
        state.cursorSeconds,'progress')??this.secondary.timeline.firstSeconds):null;
    this.map.draw({primary:obs,secondary:compared,
      options:{...this.map.getOptions(),showComparison:Boolean(compared)},selection:null});
    this.charts.setCursor({time:state.cursorSeconds,focus:this.focus});
    this.renderControls();
    // Car cards refresh only every tenth source time frame, avoiding DOM churn every tick.
    const marker=Math.floor((state.cursorSeconds-timeline.firstSeconds)*10);
    if(marker!==this.lastRosterTick){this.lastRosterTick=marker;this.renderRoster();}
  }
  private renderInsights():void {
    const report=this.debrief;if(!report)return;
    const box=el<HTMLElement>('insightList');clear(box);
    for(const insight of report.insights.slice(0,12)) {
      const card=node('div',{className:`insight-card ${insight.priority===1?'high':''}`});
      card.append(node('div',{className:'insight-meta',text:
        `${insight.category.toUpperCase()} · ${insight.strength.toUpperCase()}`}),
        node('h3',{className:'insight-title',text:insight.title}),
        paragraph(insight.detail,'insight-detail'));
      box.append(card);
    }
  }
  private renderAudit():void {
    const audit=this.audit;
    if(!audit)return;
    text('auditGrade',`${audit.confidence}/100`);
    const summary=el<HTMLElement>('auditSummary');
    summary.replaceChildren(node('strong',{text:`${audit.warnings} warnings · ${audit.notices} notices`}),
      paragraph(auditStatusText(audit)));
    const groups=groupAuditFindings(audit);
    const rows=groups.slice(0,20).map(group=>{
      const entry=node('div',{className:`audit-finding ${group.severity}`});
      const head=node('div',{className:'audit-finding-header'});
      head.append(span(group.code.replaceAll('-',' ').toUpperCase()),
        span(String(group.count)));
      const body=paragraph(`First observed at source frame ${group.firstFrame}. `+
        'This is an advisory data-quality observation, not a race verdict.');
      entry.append(head,body);return entry;
    });
    replaceList(el('auditFindings'),rows,'No additional source integrity warnings were observed.');
  }
  private bindEvents():void {
    el<HTMLInputElement>('eventQuery').addEventListener('input',()=>this.renderEvents());
    el<HTMLSelectElement>('eventSlot').addEventListener('change',()=>this.renderEvents());
    el<HTMLButtonElement>('nextEvent').addEventListener('click',()=>this.nextEvent());
  }
  private renderEvents():void {
    const events=this.debrief?.events??[];
    const slot=getSelectValue('eventSlot');
    const filter={query:el<HTMLInputElement>('eventQuery').value,
      ...(slot==='all'?{}:{slots:[Number(slot) as Slot]})};
    const filtered=filterEvents(events,filter);
    text('eventCount',String(filtered.length));
    const rows=filtered.slice(0,150).map(event=>{
      const b=node('button',{className:'event-row',
        ariaLabel:`Seek to ${event.summary} for car ${event.slot+1}`});
      b.type='button';
      const timeline=this.primary!.timeline;
      b.append(span(secondsLabel(event.time-timeline.firstSeconds),'event-row-time'),
        span(event.summary,'event-row-message'),
        span(`C${event.slot+1}${event.other===null?'':`/C${event.other+1}`}`,'event-row-slot'));
      b.addEventListener('click',()=>{
        this.player.pause('event-select');this.player.seek(event.time,'event-select');
        this.focusCar(event.slot);
      });return b;
    });
    replaceList(el('eventList'),rows,events.length?'No markers match your filters.':
      'No advisory markers were observed in this recording.');
    if(filtered.length>150)el('eventList').append(paragraph(
      `Showing first 150 of ${filtered.length} markers; refine the search.`,'secondary'));
  }
  private nextEvent():void {
    const events=this.debrief?.events??[];
    const next=nearestEvent(events,this.player.state.cursorSeconds,1);
    if(!next){this.announce('No later advisory event.');return;}
    this.player.pause('next-event');this.player.seek(next.time,'next-event');this.focusCar(next.slot);
  }
  private bindNotes():void {
    this.bindEvents();
    el<HTMLFormElement>('noteForm').addEventListener('submit',event=>{
      event.preventDefault();
      if(!this.notebook)return;
      const input=el<HTMLTextAreaElement>('noteText');
      const result=this.notebook.add({kind:getSelectValue('noteKind') as NoteKind,
        severity:getSelectValue('noteSeverity') as NoteSeverity,
        time:this.player.state.cursorSeconds,slot:this.focus,text:input.value});
      if(!result.ok){this.announce(`Unable to add note: ${result.reason}`,true);return;}
      input.value='';this.renderNotes();this.renderCoverage();
      this.announce('Note added to in-memory review.');
    });
  }
  private renderNotes():void {
    const notes=this.notebook?.list()??[];
    text('noteCount',String(notes.length));
    const rows=notes.map(note=>{
      const row=node('div',{className:`note-row ${note.severity==='important'?'important':''} ${note.reviewed?'reviewed':''}`});
      const header=node('div',{className:'note-row-header'});
      header.append(span(`${note.kind.toUpperCase()} · CAR ${(note.slot??0)+1}`),
        span(secondsLabel(note.time-(this.primary?.timeline.firstSeconds??0))));
      const footer=node('div',{className:'note-row-footer'});
      footer.append(button('Go to',()=>this.player.seek(note.time,'note-seek')),
        button(note.reviewed?'Reopen':'Mark reviewed',()=>{
          this.notebook?.toggleReviewed(note.id);this.renderNotes();this.renderCoverage();
        }),button('Delete',()=>{this.notebook?.remove(note.id);this.renderNotes();this.renderCoverage();}));
      row.append(header,paragraph(note.text),footer);return row;
    });
    replaceList(el('noteList'),rows,'No local annotations yet. Add a review note at the current source time.');
  }
  private startMontage(ids:readonly string[]):void {
    if(!this.montage||!this.player)return;
    const start=this.montage.start(ids);
    if(!start.accepted){this.announce(`Montage refused: ${start.reason}`,true);return;}
    this.player.pause('montage-source-only');this.renderControls();
    this.announce(`Playing ${start.segments} local review segment(s), not video.`);
  }
  private bindClips():void {
    el<HTMLButtonElement>('playMontage').addEventListener('click',()=>
      this.startMontage(this.clips?.list().map(c=>c.id)??[]));
    el<HTMLButtonElement>('stopMontage').addEventListener('click',()=>{
      this.montage?.stop();this.renderControls();
    });
    el<HTMLButtonElement>('markClipStart').addEventListener('click',()=>this.markClipStart());
    el<HTMLButtonElement>('markClipEnd').addEventListener('click',()=>this.markClipEnd());
  }
  private markClipStart():void {
    if(!this.primary)return;
    this.clipStart=this.player.state.cursorSeconds;
    text('clipDraft',`Start at ${secondsLabel(this.clipStart-this.primary.timeline.firstSeconds)}. Seek and mark end.`);
  }
  private markClipEnd():void {
    if(!this.clips||!this.primary)return;
    const end=this.player.state.cursorSeconds,start=this.clipStart;
    if(start===null){this.announce('Mark the clip start first.',true);return;}
    const result=this.clips.add({label:`Review clip ${this.clips.size+1}`,start,end,focus:this.focus});
    if(!result.accepted){this.announce(`Unable to create clip: ${result.status}`,true);return;}
    this.clipStart=null;text('clipDraft','Mark a new range to create another clip.');
    this.renderClips();this.renderCoverage();
    this.announce('Review segment created; no video file generated.');
  }
  private renderClips():void {
    const clips=this.clips?.list()??[];
    text('clipCount',String(clips.length));
    const rows=clips.map(clip=>{
      const row=node('div',{className:'clip-row'}),body=node('div',{className:'clip-main'});
      const origin=this.primary?.timeline.firstSeconds??0;
      body.append(span(clip.label,'clip-name'),span(
        `${secondsLabel(clip.start-origin)} — ${secondsLabel(clip.end-origin)}`,'clip-times'));
      row.append(body,button('▶',()=>{this.startMontage([clip.id]);},'clip-play'),
        button('✕',()=>{this.clips?.remove(clip.id);this.renderClips();this.renderCoverage();},'clip-remove'));
      return row;
    });
    replaceList(el('clipList'),rows,'No review clips yet. A clip stores a local time range, not video.');
    el<HTMLButtonElement>('playMontage').disabled=clips.length===0;
  }
  private bindCompare():void {
    el<HTMLInputElement>('secondaryFile').addEventListener('change',event=>{
      const input=event.currentTarget as HTMLInputElement;
      void this.importSecondary(input.files?.[0]??null);input.value='';
    });
    el<HTMLButtonElement>('clearComparison').addEventListener('click',()=>{
      this.secondary=null;this.compareReport=null;this.map.setComparison(null);
      this.charts.setComparison(null);this.charts.configure({comparison:false});
      toggleHidden(el('clearComparison'),true);this.renderComparison();this.dirty=true;
    });
  }
  private async importSecondary(file:File|null):Promise<void> {
    if(!this.primary){this.announce('Open a primary replay first.',true);return;}
    try {
      const loaded=await loadLocalReplay(file);
      if(loaded.timeline.identity===this.primary.timeline.identity){
        this.announce('Comparison is the same archive; choose another recording.',true);return;
      }
      this.secondary=loaded;
      this.compareReport=compareSessions(this.primary.timeline,loaded.timeline);
      this.map.setComparison(loaded.timeline);this.charts.setComparison(loaded.timeline);
      this.charts.configure({comparison:true});
      toggleHidden(el('clearComparison'),false);
      this.renderComparison();this.dirty=true;
      this.announce('Secondary session loaded locally for comparison.');
    } catch(error){this.announce(error instanceof Error?error.message:'Comparison failed',true);}
  }
  private renderComparison():void {
    const box=el<HTMLElement>('comparisonContent');clear(box);
    const report=this.compareReport;
    if(!report){box.append(paragraph('Choose a second local archive to compare sampled speeds and paths. Nothing is uploaded.','secondary'));return;}
    box.append(paragraph('Mean speed difference: second recording minus first. Not an official race winner.','secondary'));
    for(const car of report.cars) {
      const row=node('div',{className:'comparison-row'});
      row.append(span(`CAR ${car.slot+1} · mean speed`),
        span(`${car.meanSpeedDeltaKmh>=0?'+':''}${numberLabel(car.meanSpeedDeltaKmh,2)} km/h`,'comparison-delta'));
      box.append(row);
    }
    box.append(paragraph(`Review quality: ${report.qualityFirst} vs ${report.qualitySecond}. Time alignment: ${report.alignment}.`,'secondary'));
  }
  private bindExport():void {
    const modal=el<HTMLDialogElement>('exportDialog');
    el<HTMLButtonElement>('exportButton').addEventListener('click',()=>{
      el<HTMLInputElement>('exportConsent').checked=false;
      el<HTMLInputElement>('exportTimes').checked=false;
      el<HTMLInputElement>('exportCoordinates').checked=false;
      el<HTMLInputElement>('exportActors').checked=false;
      modal.showModal();
    });
    for(const id of ['closeExport','cancelExport'])el<HTMLButtonElement>(id)
      .addEventListener('click',()=>modal.close());
    el<HTMLFormElement>('exportForm').addEventListener('submit',event=>{
      event.preventDefault();
      if(!this.primary||!this.debrief||!this.notebook||!this.clips)return;
      const consent:ExportConsent={...DEFAULT_CONSENT,
        explicitlyConfirmed:checked('exportConsent'),
        includeSourceTimes:checked('exportTimes'),
        includeWorldCoordinates:checked('exportCoordinates'),
        includeRawActorIds:checked('exportActors')};
      if(!consent.explicitlyConfirmed){this.announce('Consent is required for local export.',true);return;}
      const kind=selectedRadio('exportKind')??'summary';
      const timeline=this.primary.timeline;
      let content:string|null=null,extension='json',type='application/json';
      if(kind==='summary'){
        const summary=makeSummary(timeline,this.debrief,consent);
        if(summary)content=JSON.stringify(summary,null,2);
      } else if(kind==='telemetry') {
        const data=makeDetailedExport(timeline,consent,[...this.visibleSlots]);
        if(data)content=JSON.stringify(data,null,2);
      } else if(kind==='html') {
        const document=buildHtmlReport(timeline,consent,undefined,
          this.notebook.list(),this.clips.list(),this.secondary?.timeline??null);
        if(document.valid){content=document.html;extension='html';type='text/html';}
      } else if(kind==='notes') {
        content=notesCsv(this.notebook.list(),consent);extension='csv';type='text/csv';
      } else if(kind==='clips') {
        content=clipsCsv(this.clips.list(),consent);extension='csv';type='text/csv';
      }
      if(content===null){this.announce('Export refused by privacy policy.',true);return;}
      createLocalDownload(content,safeExportName(`${timeline.identity}-${kind}`,extension),type);
      modal.close();this.announce('Local download created. Nothing was uploaded.');
    });
  }
  private bindTrafficReview():void {
    el<HTMLSelectElement>('trafficPair').addEventListener('change',()=>this.renderTrafficReview());
  }
  private renderTrafficReview():void {
    const review=this.traffic;
    if(!review)return;
    text('trafficSummary',trafficSummaryLines(review)[0]);
    const box=el<HTMLElement>('trafficRows');clear(box);
    const pairIndex=Number(getSelectValue('trafficPair'));
    const chosen=review.pairs[pairIndex];
    if(!chosen)return;
    box.append(paragraph(`Closest sampled distance ${numberLabel(chosen.minimumDistanceMeters,2)} m; `+
      `proximity ${numberLabel(chosen.proximitySeconds,2)} s; `+
      `maximum radial closure ${numberLabel(chosen.peakClosureMps,2)} m/s.`,'secondary'));
    for(const episode of chosen.episodes.slice(0,24)) {
      const line=button(`${episode.category}: ${secondsLabel(episode.start-
        (this.primary?.timeline.firstSeconds??0))} · ${numberLabel(episode.minimumDistanceMeters,1)} m`,()=>{
        this.montage?.stop();this.player.pause('traffic-review');
        this.player.seek(episode.start,'traffic-review');this.focusCar(episode.first);
      },'traffic-episode');
      line.setAttribute('aria-label',`Review traffic source frame ${episode.firstFrame}`);
      box.append(line);
    }
    if(chosen.episodes.length===0)box.append(paragraph('No threshold-matching traffic episodes.','secondary'));
  }
  private bindChecklist():void {
    el<HTMLSelectElement>('checkItem').addEventListener('change',()=>this.renderChecklist());
    el<HTMLButtonElement>('markCheck').addEventListener('click',()=>{
      const list=this.checklist;if(!list)return;
      const id=getSelectValue('checkItem') as CheckId;
      const status=getSelectValue('checkStatus') as CheckStatus;
      const note=el<HTMLTextAreaElement>('checkNote').value;
      const result=list.mark(id,status,note,Date.now());
      if(!result.accepted){this.announce(`QA note refused: ${result.reason}`,true);return;}
      el<HTMLTextAreaElement>('checkNote').value='';this.renderChecklist();
      this.announce('Evidence-only human QA note recorded locally. No release approval.');
    });
    el<HTMLButtonElement>('downloadChecklist').addEventListener('click',()=>{
      if(!this.checklist)return;
      const requested=window.confirm('Download a local source-only QA checklist? This does not certify a release.');
      const raw=this.checklist.exportLocal(requested);if(raw===null)return;
      createLocalDownload(raw,safeExportName(this.checklist.timeline.identity+'-qa','json'));
    });
  }
  private renderChecklist():void {
    const checklist=this.checklist;if(!checklist)return;
    const state=checklist.summary();
    text('checkSummary',`${state.sourceObserved}/${state.sourceChecks} source checks observed; `+
      `${state.humanObserved} human observations, ${state.humanPending} pending. `+
      'No Unreal or Win64 certification implied.');
    const selector=el<HTMLSelectElement>('checkItem'),previous=selector.value;
    clear(selector);
    for(const row of checklist.list()) {
      const option=document.createElement('option');option.value=row.definition.id;
      option.textContent=`${row.status==='observed'?'✓':row.status==='needs-attention'?'!':'·'} `+
        `${row.definition.section}: ${row.definition.label}`;
      option.disabled=row.automatic;
      selector.append(option);
    }
    if([...selector.options].some(o=>o.value===previous&&!o.disabled))selector.value=previous;
    else selector.value=checklist.list().find(row=>!row.automatic)?.definition.id??'';
    const selected=checklist.read(selector.value as CheckId);
    text('checkGuidance',selected?.definition.howToReview??'Select a manual check.');
    const rows=el<HTMLElement>('checkPending');clear(rows);
    for(const row of checklist.list().filter(r=>r.status!=='observed').slice(0,8)) {
      rows.append(paragraph(`${row.definition.section}: ${row.definition.label} — ${row.status}`,'secondary'));
    }
  }

  private bindShelf():void {
    el<HTMLButtonElement>('clearShelf').addEventListener('click',()=>{
      if(!window.confirm('Forget all previously opened in-memory archives? Active replay remains visible.'))return;
      this.shelf.clear();this.renderShelf();
    });
  }
  private renderShelf():void {
    text('shelfSummary',this.shelf.summarize());
    const container=el<HTMLElement>('shelfList');clear(container);
    for(const entry of this.shelf.list()) {
      const row=node('div',{className:'shelf-row'});
      const isCurrent=entry.identity===this.primary?.timeline.identity;
      const choice=button(`${entry.filename} · ${entry.frames} frames` ,()=>{
        const source=this.shelf.read(entry.key);if(!source||isCurrent)return;
        if((this.notebook?.size??0)>0||(this.clips?.size??0)>0){
          if(!window.confirm('Switching to this recording discards current unsaved notes and clips. Continue?'))return;
        }
        this.shelf.select(entry.key);this.activate(source);
        this.renderShelf();this.announce('Selected previously imported local archive.');
      },'shelf-select');
      choice.setAttribute('aria-current',isCurrent?'true':'false');
      if(isCurrent)choice.disabled=true;
      row.append(choice,button('Remove',()=>{
        if(isCurrent){this.announce('Current replay cannot be removed from shelf.');return;}
        this.shelf.remove(entry.key);this.renderShelf();
      },'shelf-remove'));
      container.append(row);
    }
    if(this.shelf.size===0)container.append(paragraph('No retained local replay sources.','secondary'));
  }
  private renderPractice():void {
    const timeline=this.primary?.timeline;if(!timeline)return;
    const route=extractRoute(timeline,this.focus),practice=makePracticePlan(timeline,this.focus);
    text('routeBrief',routeSummaryText(route));
    const box=el<HTMLElement>('practiceList');clear(box);
    for(const suggestion of practice.suggestions.slice(0,6)) {
      const row=node('div',{className:'practice-row'});
      row.append(node('strong',{text:suggestion.title}),
        paragraph(suggestion.observation,'secondary'),
        button('Go to source',()=>{
          this.montage?.stop();this.player.pause('practice-review');
          this.player.seek(suggestion.sourceStart,'practice-review');
        },'button button-small button-muted'));
      box.append(row);
    }
  }
  private renderTriage():void {
    const timeline=this.primary?.timeline;if(!timeline)return;
    const report=triageReplay(timeline,undefined,this.focus),
      capture=diagnoseCapture(timeline),pace=calculatePace(timeline,this.focus),
      level=el<HTMLSelectElement>('triageLevel').value;
    const summary=summarizeTriage(report);
    text('triageSummary',`${summary[0]}. ${summary[1]}. `+
      `${capture.missingSourceFrames} missing source frames; `+
      `${pace.bins.length-pace.samplingLoss}/${pace.bins.length} usable distance bins.`);
    const list=el<HTMLElement>('triageList');clear(list);
    const results=report.findings.filter(f=>level==='all'||f.level===level);
    for(const finding of results.slice(0,30)) {
      const description=`${finding.signal.replaceAll('-',' ')} · `+
        `${secondsLabel(finding.startSeconds)}–${secondsLabel(finding.endSeconds)} `+
        `· ${finding.observedFrames} source frames`;
      const trigger=button(description,()=>{
        this.montage?.stop();this.player.pause('triage-review');
        this.player.seek(finding.startSeconds,'triage-review');
        this.announce(`Observed source ${finding.firstFrame} (${finding.level}); `+
          'review only, never an official violation.');
      },`triage-row triage-${finding.level}`);
      trigger.setAttribute('aria-label',`Review source observation: ${description}`);
      const row=node('div',{className:'triage-entry'});
      row.append(trigger,paragraph(finding.evidence,'secondary'));
      list.append(row);
    }
    if(results.length===0)list.append(paragraph(
      'No source observations match this severity filter. This is not native game certification.',
      'secondary'));
    if(results.length>30)list.append(paragraph(
      `${results.length-30} additional local findings omitted from compact view; use CLI triage for detail.`,
      'secondary'));
    if(report.truncated)list.append(paragraph(
      'Bounded finding limit reached; selected observations do not represent complete proof.',
      'warning'));
  }
  private renderCoverage():void {
    if(!this.primary||!this.notebook||!this.clips)return;
    const report=calculateReviewCoverage(this.primary.timeline,this.notebook,this.clips,
      this.debrief?.events??[],this.audit!);
    text('coverageBrief',coverageReadout(report));
    const box=el<HTMLElement>('coverageList');clear(box);
    for(const gap of reviewWorklist(report,7)) {
      const b=button(`${gap.priority.toUpperCase()}: ${secondsLabel(gap.seconds)} unreviewed — `+
        gap.reason,()=>{
          this.montage?.stop();this.player.pause('coverage-review');
          this.player.seek(gap.start,'coverage-review');
        },'coverage-gap');
      box.append(b);
    }
    if(report.gaps.length===0)box.append(paragraph(
      'Every sampled interval is marked for human review. Native QA still required.','secondary'));
  }
  private bindReviewProject():void {
    el<HTMLButtonElement>('saveReviewProject').addEventListener('click',()=>{
      if(!this.primary||!this.notebook||!this.clips||!this.checklist)return;
      const consent=window.confirm('Export local notes, clips and human QA observations? ' +
        'Raw frame data is excluded; this does not authorize any race or release.');
      if(!consent)return;
      const bundle=createReviewProject(this.primary.timeline,this.notebook,
        this.clips,this.checklist,{...DEFAULT_CONSENT,explicitlyConfirmed:true});
      if(!bundle.accepted){this.announce(`Review export refused: ${bundle.reason}`,true);return;}
      createLocalDownload(bundle.serialized,
        safeExportName(this.primary.timeline.identity+'-review','lbrreview'));
      this.announce('Portable local review exported without raw source frames.');
    });
    el<HTMLInputElement>('importReviewProject').addEventListener('change',event=>{
      const input=event.currentTarget as HTMLInputElement;
      const file=input.files?.[0]??null;input.value='';
      if(!this.primary||!file)return;
      if(file.size>MAX_PROJECT_BYTES){this.announce('Review file exceeds safe size.',true);return;}
      const expectedIdentity=this.primary.timeline.identity;
      void file.text().then(raw=>{
        if(!this.primary||this.primary.timeline.identity!==expectedIdentity)return;
        const result=importReviewProject(this.primary.timeline,raw);
        if(!result.valid){this.announce(projectSummary(result),true);return;}
        if(!window.confirm('Replace current unsaved local notes and clips with this ' +
          'untrusted review? This cannot certify hardware.'))return;
        this.notebook=result.notes;this.clips=result.clips;this.checklist=result.checklist;
        this.montage?.stop();this.montage=new ClipSequencer(this.primary.timeline,
          this.clips!, (seconds,slot)=>{
            this.player.seek(seconds,'montage');if(slot!==this.focus)this.focusCar(slot);
          });
        this.renderNotes();this.renderClips();this.renderChecklist();this.renderCoverage();
        this.announce(projectSummary(result));
      }).catch(error=>this.announce(error instanceof Error?error.message:
        'Unable to read the local review bundle.',true));
    });
  }
  private bindDialogs():void {
    const help=el<HTMLDialogElement>('helpDialog');
    el<HTMLButtonElement>('helpButton').addEventListener('click',()=>help.showModal());
    el<HTMLButtonElement>('closeHelp').addEventListener('click',()=>help.close());
    el<HTMLButtonElement>('themeToggle').addEventListener('click',()=>{
      this.dark=!this.dark;
      document.body.dataset.theme=this.dark?'dark':'light';
      this.map.setPalette(this.dark?DARK_MAP:LIGHT_MAP);
      this.charts.setDark(this.dark);
      el('themeToggle').setAttribute('aria-pressed',String(!this.dark));
      this.dirty=true;
    });
  }
  private bindKeyboard():void {
    document.addEventListener('keydown',event=>{
      if(!this.primary||!shouldHandleShortcut(event))return;
      const command=resolveShortcut(event);
      if(!command)return;
      event.preventDefault();
      switch(command.shortcut) {
        case 'toggle-play':if(this.montage?.active)this.montage.toggle();else this.player.toggle();break;
        case 'step-prev':this.montage?.stop();this.player.step(-1);break;
        case 'step-next':this.montage?.stop();this.player.step(1);break;
        case 'skip-prev':this.montage?.stop();this.player.skip(-5);break;
        case 'skip-next':this.montage?.stop();this.player.skip(5);break;
        case 'next-event':this.nextEvent();break;
        case 'clip-start':this.markClipStart();break;
        case 'clip-end':this.markClipEnd();break;
        case 'fit-map':this.map.fit();this.dirty=true;break;
        case 'focus-slot':if(command.slot!==undefined)this.focusCar(command.slot);break;
      }
    });
  }
  private bindVisibility():void {
    window.addEventListener('blur',()=>{this.player.focusLost();this.montage?.pause();});
    document.addEventListener('visibilitychange',()=>{
      if(document.hidden){this.player.documentHidden();this.montage?.pause();}
    });
  }
}

// Boot only inside an actual browser document; pure modules remain Node-testable.
if(typeof document!=='undefined') {
  document.addEventListener('DOMContentLoaded',()=>{new ReplayStudioApp();});
}
