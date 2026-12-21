import {catalog, sourceUrl, types, prepare, install} from './files.mjs?v=130';

const sizeLabel = bytes => Math.ceil(bytes/1024) + ' KB';

export function libraryView(root, {el, storage, demo, state, refresh}) {
  let entries;
  let playing;
  const search = el('input',{type:'search',placeholder:'Search sounds and packs','aria-label':'Search library'});
  const filter = el('select',{'aria-label':'File type'});
  const list = el('div',{class:'library-list'});
  const notice = el('p',{role:'status',class:'library-notice'});
  const panel = el('div',{class:'panel'},el('h2',{},'Official Library'),
    el('div',{class:'row'},search,filter),notice,list);
  root.append(panel);

  function stop() {
    if (!playing) return;
    playing.audio.pause();
    playing.button.textContent = 'Play';
    playing = null;
  }

  async function preview(sound,button) {
    const same = playing?.button === button;
    stop();
    if (same) return;
    const audio = new Audio(sourceUrl(sound));
    playing = {audio,button};
    button.textContent = 'Stop';
    audio.onended = ()=>{ if (playing?.audio === audio) stop(); };
    try { await audio.play(); }
    catch {
      if (playing?.audio === audio) {
        stop();
        notice.textContent = 'Preview unavailable. Check your connection.';
      }
    }
  }

  function review(item) {
    stop();
    const dialog = el('dialog',{class:'kit-dialog','aria-labelledby':'library-title'});
    const close = el('button',{type:'button',onclick:()=>dialog.close()},'Cancel');
    const save = el('button',{type:'button',class:'primary'},demo ? 'Try in demo' : 'Add to SD');
    const message = el('p',{role:'status'});
    const progress = el('progress',{max:'1',hidden:''});
    const path = '/sampler/'+item.kind+'/'+item.file;
    dialog.append(el('h2',{id:'library-title'},item.title),
      el('p',{class:'folder-path'},path),
      el('p',{},item.kind === 'projects' ? 'Project + ' + (item.sounds || item.assets).length + ' audio files' : types[item.category]));
    if (demo) dialog.append(el('p',{},'Demo only. Changes last until you reload.'));
    const compatible = demo || (state()?.libraryImport === 1 &&
      (item.kind !== 'projects' || state().projectFormat === 11));
    if (compatible && !demo) {
      message.textContent = 'Requires Library firmware' + (item.kind === 'projects' ? ' · Project v11' : '');
    }
    if (!compatible) {
      message.textContent = 'Connect a Sampler with Library support to save to SD.';
      save.hidden = true;
      close.textContent = 'Close';
    }
    dialog.append(message,progress,el('div',{class:'actions'},close,save));
    dialog.addEventListener('cancel',event=>{if (close.disabled) event.preventDefault();});
    dialog.addEventListener('close',()=>dialog.remove(),{once:true});
    save.onclick = async ()=>{
      if (save.disabled) return;
      save.disabled = close.disabled = true;
      message.textContent = 'Checking files…';
      progress.hidden = false;
      progress.removeAttribute('value');
      try {
        const files = await prepare(item);
        await install(item,files,storage,fraction=>{
          progress.value = fraction;
          message.textContent = fraction === 1 ? 'Finishing…' : 'Saving… ' + Math.floor(fraction*100) + '%';
        });
        save.hidden = true;
        close.textContent = 'Done';
        const hint = item.kind === 'kits' ? (item.kitType === 'beat'
          ? ' Beat → Pad Assignment → Open Kit (Pattern Beat)'
          : ' Sample → Open Kit') : '';
        message.textContent = (demo ? 'Added to demo.' : 'Saved to SD.') + hint;
        await refresh(item.kind);
      } catch(error) {
        message.textContent = error.message;
        save.textContent = 'Retry';
      } finally {
        progress.hidden = true;
        save.disabled = close.disabled = false;
      }
    };
    document.body.append(dialog);
    dialog.showModal();
  }

  function playButton(sound) {
    return el('button',{type:'button','aria-label':'Preview '+sound.title,
      onclick:event=>preview(sound,event.currentTarget)},'Play');
  }

  function draw() {
    stop();
    list.replaceChildren();
    const term = search.value.trim().toLowerCase();
    const results = entries.filter(item=>(!filter.value || filter.value === item.category) &&
      [item.title,types[item.category],item.tag,item.file,...(item.sounds || []).map(s=>s.title)]
        .some(field=>field.toLowerCase().includes(term)));
    notice.textContent = results.length ? '' : 'No matches.';
    for (const item of results) {
      const detail = item.sounds ? item.sounds.length+' pads' :
        (item.frames ? (item.frames/item.rate).toFixed(2)+' s' : item.file.split('.').pop().toUpperCase());
      const info = el('div',{class:'library-info'},el('strong',{},item.title),
        el('small',{},[types[item.category],item.tag,detail,(item.sounds?'~':'')+sizeLabel(item.total || item.size)].join(' · ')));
      const add = el('button',{type:'button',class:'primary',onclick:()=>review(item)},demo?'Try':'Add to SD');
      const row = el('article',{},el('div',{class:'row'},info,
        /\.(wav|mp3)$/i.test(item.file) ? playButton(item) : null,add));
      if (item.sounds) {
        const sounds = el('details',{},el('summary',{},'Preview pads'));
        sounds.ontoggle = ()=>{if (!sounds.open && playing && sounds.contains(playing.button)) stop();};
        item.sounds.forEach((sound,index)=>sounds.append(el('div',{class:'row'},
          el('span',{},'P'+(index+1)+' · '+sound.title),playButton(sound))));
        row.append(sounds);
      }
      list.append(row);
    }
  }
  search.oninput = filter.onchange = draw;
  async function open() {
    if (entries || panel.ariaBusy === 'true') return;
    search.disabled = filter.disabled = true;
    panel.ariaBusy = 'true';
    notice.textContent = 'Loading library…';
    try {
      const response = await fetch(new URL('./catalog.json',import.meta.url),{cache:'no-cache'});
      if (!response.ok) throw new Error();
      entries = catalog(await response.json());
      filter.replaceChildren(el('option',{value:''},'All types'));
      for (const [kind,title] of Object.entries(types)) {
        if (entries.some(item=>item.category===kind)) filter.append(el('option',{value:kind},title));
      }
      search.disabled = filter.disabled = false;
      draw();
    } catch {
      entries = null;
      notice.replaceChildren('Library unavailable. ',el('button',{onclick:open},'Retry'));
    } finally { panel.ariaBusy = 'false'; }
  }
  window.addEventListener('pagehide',stop);
  return {open,stop};
}
