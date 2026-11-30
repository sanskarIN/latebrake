/** Safe DOM utilities: all untrusted labels pass through textContent, never HTML. */
export function requireElement<T extends HTMLElement>(id:string):T {
  const element=document.getElementById(id);
  if(!element)throw new Error(`Missing required Replay Studio element #${id}`);
  return element as T;
}
export function text<T extends HTMLElement>(id:string,value:string):T {
  const el=requireElement<T>(id);el.textContent=value;return el;
}
export function clear(el:Element):void {el.replaceChildren();}
export function node<K extends keyof HTMLElementTagNameMap>(tag:K,
  opts:{className?:string;text?:string;title?:string;role?:string;
    ariaLabel?:string;tabIndex?:number}={}):HTMLElementTagNameMap[K] {
  const element=document.createElement(tag);
  if(opts.className)element.className=opts.className;
  if(opts.text!==undefined)element.textContent=opts.text;
  if(opts.title)element.title=opts.title;
  if(opts.role)element.setAttribute('role',opts.role);
  if(opts.ariaLabel)element.setAttribute('aria-label',opts.ariaLabel);
  if(opts.tabIndex!==undefined)element.tabIndex=opts.tabIndex;
  return element;
}
export function button(label:string,onClick:(event:MouseEvent)=>void,
  className='button button-muted'):HTMLButtonElement {
  const b=node('button',{text:label,className});b.type='button';b.addEventListener('click',onClick);
  return b;
}
export function span(value:string,className=''):HTMLSpanElement {
  return node('span',{text:value,className});
}
export function paragraph(value:string,className=''):HTMLParagraphElement {
  return node('p',{text:value,className});
}
export function replaceList(container:HTMLElement,rows:readonly HTMLElement[],empty:string):void {
  if(rows.length)container.replaceChildren(...rows);
  else container.replaceChildren(node('div',{className:'empty-state',text:empty}));
}
export function toggleHidden(el:Element,hidden:boolean):void {el.classList.toggle('hidden',hidden);}
export function getSelectValue(id:string):string {
  return requireElement<HTMLSelectElement>(id).value;
}
export function checked(id:string):boolean {return requireElement<HTMLInputElement>(id).checked;}
export function setChecked(id:string,value:boolean):void {
  requireElement<HTMLInputElement>(id).checked=value;
}
export function setDisabled(id:string,disabled:boolean):void {
  (requireElement<HTMLInputElement|HTMLButtonElement|HTMLSelectElement>(id)).disabled=disabled;
}
export function selectedRadio(name:string):string|null {
  const input=document.querySelector<HTMLInputElement>(`input[name="${name}"]:checked`);
  return input?.value??null;
}
export function focusFirst(dialog:HTMLDialogElement):void {
  const target=dialog.querySelector<HTMLElement>('button:not([disabled]), input:not([disabled])');
  target?.focus();
}
export function addStat(container:HTMLElement,label:string,value:string,detail:string):void {
  const tile=node('div',{className:'stat-tile'});
  tile.append(span(label,'stat-label'),span(value,'stat-value'),span(detail,'stat-detail'));
  container.append(tile);
}
export function smallMetric(label:string,value:string):HTMLElement {
  const cell=node('div',{className:'focus-cell'});
  cell.append(span(label),node('strong',{text:value}));return cell;
}
export function ariaAnnounce(message:string):void {
  const live=document.querySelector<HTMLElement>('[data-announcer]');
  if(live)live.textContent=message;
}
