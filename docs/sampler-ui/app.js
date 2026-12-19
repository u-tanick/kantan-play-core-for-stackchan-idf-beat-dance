import * as beatRange from './converter/beat-range.js?v=138';
import { parseSf2, listSoundPrograms, initialSoundProgramIndex, resolvePresetRegions, extractRegionPcm } from './converter/sf2.js?v=104-kts2-layer2';
import { resamplePcm, trimLoopTail, PreviewPlayer } from './converter/audio.js?v=104-kts2-layer2';
import { encodeKtSynth, parseKtSynth, estimateKtSynthBytes, gainPercentToQ8, attenuationCbToGainPercent, KTSYNTH_MAX_BYTES } from './converter/ktsynth.js?v=104-kts2-layer2';
import { decodeAudioFile, midiNoteName } from './converter/audio-input.js?v=104-kts2-layer2';
import { inspectMidiBeat, writeMidiBeat } from './converter/midi-tracks.js?v=139';
import { decodeKitWav, splitKitWav, encodeBeatKit, defaultPadSoundName, KIT_PAD_COUNT, KIT_SAMPLE_RATE } from './converter/beat-kit.js?v=130-kit-types';

(() => {
  const PREVIEW = !(window.KANPLAY && window.KANPLAY.api) || new URLSearchParams(location.search).has('demo');
  const API = PREVIEW ? '' : window.KANPLAY.api;
  const $ = (s, root = document) => root.querySelector(s);
  const el = (tag, attrs = {}, ...children) => {
    const node = document.createElement(tag);
    for (const [k, v] of Object.entries(attrs)) {
      if (k === 'class') node.className = v;
      else if (k.startsWith('on')) node.addEventListener(k.slice(2), v);
      else if (v !== undefined && v !== null) node.setAttribute(k, v);
    }
    node.append(...children.flat().filter(v => v !== null && v !== undefined && v !== false)
      .map(v => typeof v === 'string' ? document.createTextNode(v) : v));
    return node;
  };
  let state = null;
  let selectedPad = 0;
  let selectedBeatPad = 0;
  let draggedSample = null;
  let beatSection = 'pattern';
  let assigningBeatPattern = false;
  const managingFiles = {pattern:false, sample:false, beat:false};
  let kitDialog = null;
  const cleanKitSnapshots = {};
  let activePreview = null;
  let previewQueue = Promise.resolve();
  let legacyPreviewAction = null;
  let previewId = Math.floor(Math.random() * 0x3ffffffe);
  let files = { samples: [], loops: [], kits: [], projects: [], music: [] };
  let folders = { samples: [], loops: [], kits: [], projects: [], music: [] };
  const DEVICE_PRESET = '@device-preset';
  let browseFolders = { samples:DEVICE_PRESET, loops:'', kits:'', projects:'', music:'' };
  let loopEventsDraft = null;
  const sf2Player = new PreviewPlayer();
  const newSf2Layer = () => ({regionId:null,pcmMode:'own',sampleRate:32000,crossfadeMs:0,delayMs:null,attackMs:null,holdMs:null,decayMs:null,sustainPercent:null,releaseMs:null,tuneOffset:0,volumePercent:100,volumeCustomized:false,settingsOpen:false});
  const newAudioLayer = () => ({file:null,audio:null,pitchSuggestion:null,pitchNote:60,pitchConfirmed:false,sampleRate:32000,tuneOffset:0,volumePercent:100,delayMs:0,attackMs:0,holdMs:0,decayMs:0,sustainPercent:100,releaseMs:120});
  const newSf2Editor = () => ({open:false,method:null,file:null,sf2:null,programs:[],programIndex:null,
    regions:[],sf2Layers:[newSf2Layer()],audio:newAudioLayer(),ktsLayers:[],includeSmpl:true,key:60,velocity:110,
    name:'',error:'',busy:false,devicePlaying:false,output:null,savedPath:'',overwrite:false});
  let sf2Editor = newSf2Editor();

  function previewWave(seed) {
    return Array.from({ length:96 }, (_, i) => {
      const envelope = Math.max(0.08, 1 - i / 110);
      const a = Math.sin((i + seed * 7) * (0.31 + seed * 0.013)) * envelope;
      const b = Math.sin((i + seed * 11) * (0.57 + seed * 0.009)) * envelope * .6;
      const peak = Math.round(Math.min(1, Math.abs(a + b)) * 27000);
      return [-peak, peak];
    });
  }
  function previewPad(index, name) {
    const active = Boolean(name);
    const frames = active ? 48000 : 0;
    return { pad:index, label:index + 1, name:name || '', frames, sampleRate:48000,
      start:active ? 160 : 0, end:active ? frames - 480 : 0, volume:256, pitch:256,
      reverse:false, hold:false, loop:false, wave:active ? previewWave(index + 1) : [] };
  }
  function createPreviewState() {
    const names = ['KICK 808', 'SNARE', 'CLAP', 'HAT', 'PIKO', 'COWBELL', 'CHIN', 'TOM', '', '', '', ''];
    return {
      renamePad:true,
      pads:names.map((name, index) => previewPad(index, name)),
      builtinSamples:names.slice(0,8).map((name, index) => ({
        name,file:'builtin:'+name,
        category:['Kick','Snare','Percussion','HiHat','FX','Percussion','Cymbal','Tom'][index]
      })),
      builtinBackgrounds:[],
      builtinBeatPatterns:[
        {name:'FOUR ON FLOOR',file:'pattern:FOUR ON FLOOR'},
        {name:'HOUSE',file:'pattern:HOUSE'},
        {name:'DEEP HOUSE',file:'pattern:DEEP HOUSE'},
        {name:'TECH HOUSE',file:'pattern:TECH HOUSE'},
        {name:'DISCO FEVER',file:'pattern:DISCO'},
        {name:'EUROBEAT',file:'pattern:EUROBEAT'},
        {name:'TECHNO',file:'pattern:TECHNO'},
        {name:'ACID',file:'pattern:ACID'},
        {name:'TRANCE',file:'pattern:TRANCE'},
        {name:'BIG ROOM',file:'pattern:BIG ROOM'},
        {name:'UK GARAGE',file:'pattern:UK GARAGE'},
        {name:'BREAKBEATS',file:'pattern:BREAK'},
        {name:'DRUM & BASS',file:'pattern:DRUM & BASS'},
        {name:'BOOM BAP',file:'pattern:HIP HOP'},
        {name:'LO-FI',file:'pattern:LO-FI'},
        {name:'TRAP',file:'pattern:TRAP'},
        {name:'DUBSTEP',file:'pattern:DUBSTEP'},
        {name:'JERSEY CLUB',file:'pattern:JERSEY CLUB'},
        {name:'PHONK',file:'pattern:PHONK'},
        {name:'BAILE FUNK',file:'pattern:BAILE FUNK'},
        {name:'8 BEAT',file:'pattern:ROCK'},
        {name:'CITY POP',file:'pattern:CITY POP'},
        {name:'FUNK',file:'pattern:FUNK'},
        {name:'SHUFFLE',file:'pattern:SHUFFLE'},
        {name:'JAZZ SWING',file:'pattern:JAZZ SWING'},
        {name:'REGGAE',file:'pattern:REGGAE'},
        {name:'REGGAETON',file:'pattern:REGGAETON'},
        {name:'BOSSA NOVA',file:'pattern:BOSSA NOVA'},
        {name:'AMAPIANO',file:'pattern:AMAPIANO'},
        {name:'ARABIAN',file:'pattern:ARABIAN'},
        {name:'MATSURI',file:'pattern:MATSURI'},
        {name:'POP',file:'pattern:POP'},
      ],
      beat:{format:'pattern',name:'DISCO PATTERN',volume:100,drumKit:'dance',
        pads:['Kick Dance','Snare Dance','Side Stick Dance','Clap Dance','Tom Low Dance',
          'Tom Mid Dance','Tom High Dance','HiHat Closed Dance','Shaker Dance',
          'Crash Dance','Ride Dance','HiHat Open Dance'].map((name, index) => previewPad(index,name))},
      loop:{ lengthMs:4000, lengthFixed:true, quantize:true, noteGridIndex:4, noteOffGridIndex:4,
        background:{ file:'', name:'', frames:0, sampleRate:48000, volume:208 },
        events:[
          {pad:0,pos:0,type:'on',layer:0,velocity:127}, {pad:3,pos:500,type:'on',layer:0,velocity:80},
          {pad:1,pos:1000,type:'on',layer:0,velocity:110}, {pad:3,pos:1500,type:'on',layer:0,velocity:80},
          {pad:0,pos:2000,type:'on',layer:0,velocity:110}, {pad:4,pos:2250,type:'on',layer:0,velocity:50},
          {pad:1,pos:3000,type:'on',layer:0,velocity:110}, {pad:3,pos:3500,type:'on',layer:0,velocity:80}
        ] },
      folders:{ samples:'/sampler/samples', loops:'/sampler/loops', kits:'/sampler/kits', projects:'/sampler/projects', music:'/sampler/music' },
      project:{file:''}, kit:{sampleFile:'',beatFile:'',revision:0,error:''}, commandRevision:0
    };
  }
  const previewState = createPreviewState();
  const previewFiles = {
    samples:[
      {name:'Vocal Hit.wav',size:20032,folder:''},
      {name:'Kick.wav',size:44482,folder:'Drum'}, {name:'Snare.wav',size:8620,folder:'Drum'},
      {name:'Song Intro.wav',size:80896,folder:'Song1'}
    ],
    loops:[{name:'night-drive.wav',size:704000},{name:'groove.mid',size:1200},{name:'break.mp3',size:68000}],
    kits:[{name:'Starter Beat.ktkit',size:184320,kitType:'beat'},
      {name:'Pentatonic Jam.ktkit',size:233472,kitType:'sample'}],
    projects:[{name:'First Jam.json',size:8420}, {name:'Night Session.json',size:9172}],
    music:[{name:'Demo Track.mp3',size:3840000}]
  };
  const previewFolders = {
    samples:['Drum', 'Song1', 'Song1/Vocal'], loops:['Practice'], kits:['Favorites'],
    projects:['Ideas','Live Sets'], music:['DJ Sets']
  };

  function rootFolder(kind) { return '/sampler/' + kind; }
  function audioPath(kind, value) {
    return value && (value.startsWith('builtin:') || value.startsWith('pattern:'))
      ? value : state.folders[kind] + '/' + value;
  }
  function builtinFiles(kind) {
    const source = kind === 'samples' ? state.builtinSamples
      : kind === 'loops' ? [...(state.builtinBeatPatterns || []), ...(state.builtinBackgrounds || [])] : [];
    return (source || []).map(item => ({...item, builtin:true}));
  }
  function relativeFolder(kind, full = state && state.folders && state.folders[kind]) {
    const root = rootFolder(kind);
    return full && full.startsWith(root + '/') ? full.slice(root.length + 1) : '';
  }
  function activeFolder(kind) {
    return browseFolders[kind];
  }
  function browserFilePath(kind, name) {
    const relative = activeFolder(kind);
    return rootFolder(kind) + '/' + (relative ? relative + '/' : '') + name;
  }
  async function listFiles(kind, path = activeFolder(kind)) {
    if ((kind === 'samples' || kind === 'loops') && path === DEVICE_PRESET) return {files:[]};
    const response = await request('/api/sampler/files/' + kind + (path ? '?path=' + encodeURIComponent(path) : ''));
    const body = await response.text();
    try {
      return JSON.parse(body);
    } catch (error) {
      // The Kit-enabled firmware omitted separators between file objects.
      // Skip quoted strings so filenames containing braces stay unchanged.
      const repaired = body.replace(/"(?:\\.|[^"\\])*"|\}\s*(?=\{)/g,
        token => token[0] === '}' ? '},' : token);
      if (repaired === body) throw error;
      return JSON.parse(repaired);
    }
  }
  async function listFolders(kind, relative = activeFolder(kind)) {
    const path = relative ? '?path=' + encodeURIComponent(relative) : '';
    return request('/api/sampler/folders/' + kind + path).then(r => r.json());
  }
  async function listFolderTree(kind) {
    const result = [];
    const queue = [''];
    while (queue.length && result.length < 128) {
      const parent = queue.shift();
      const response = await listFolders(kind, parent);
      for (const name of response.folders || []) {
        const path = parent ? parent + '/' + name : name;
        result.push(path);
        queue.push(path);
        if (result.length >= 128) break;
      }
    }
    return {folders:result.sort((a,b) => a.localeCompare(b, undefined, {numeric:true}))};
  }

  async function request(path, options = {}) {
    const res = await fetch(API + path, options);
    if (!res.ok) { let msg = res.statusText; try { msg = (await res.json()).error || msg; } catch (_) {} throw new Error(msg); }
    return res;
  }
  function status(text, error = false) { const n = $('#status'); n.textContent = text; n.toggleAttribute('data-connected',text === 'Connected'); n.style.color = error ? 'var(--danger)' : ''; }
  const sleep = ms => new Promise(resolve => setTimeout(resolve, ms));
  async function waitForCommandApplied(payload) {
    if (payload.action === 'renamePad') {
      const until = Date.now() + 4000;
      while (Date.now() < until) {
        const next = await request('/api/sampler/state').then(r => r.json());
        const pads = payload.target === 'beat' ? next.beat?.pads : next.pads;
        if (pads?.some(p => p.pad === payload.pad && p.frames && p.name === payload.name)) {
          state = next;
          return true;
        }
        await sleep(120);
      }
      throw new Error('Could not confirm the Pad name.');
    }
    if (['loadKit','saveKit'].includes(payload.action) && state.kit) {
      const revision = state.kit.revision;
      const until = Date.now() + 30000;
      const compact = state.kit.compactStatus;
      while (Date.now() < until) {
        await sleep(compact ? 500 : 350);
        if (compact) {
          const progress = await request('/api/sampler/state?kit=1', {cache:'no-store'}).then(r=>r.json());
          if (progress.revision === revision) continue;
        }
        const next = await request('/api/sampler/state').then(r=>r.json());
        if (next.kit.revision !== revision) {
          state = next;
          if (next.kit.error) throw new Error(next.kit.error);
          return true;
        }
      }
      throw new Error('Kit operation timed out.');
    }
    if (payload.target === 'beat' && ['assignSample', 'clearPad'].includes(payload.action)) {
      const revision = state.beat.padRevision;
      const until = Date.now() + 20000;
      while (Date.now() < until) {
        const next = await request('/api/sampler/state').then(r => r.json());
        if (next.beat.padRevision !== revision) {
          state = next;
          if (next.beat.padError) throw new Error(next.beat.padError);
          return;
        }
        await sleep(150);
      }
      throw new Error('Beat Pad operation timed out');
    }
    if (['loadBeat','saveProject','loadProject','newProject','projectRenamed','kitRenamed','documentDeleted'].includes(payload.action)) {
      const revision = Number(state && state.commandRevision || 0);
      const until = Date.now() + (payload.beatRequest ? 45000 : 20000);
      while (Date.now() < until) {
        if (payload.beatRequest) {
          await sleep(300);
          const result = await request('/api/sampler/state?beatRequest=1',{cache:'no-store'}).then(r=>r.json());
          if (result.id !== payload.beatRequest) continue;
        }
        const next = await request('/api/sampler/state').then(r => r.json());
        if (Number(next.commandRevision || 0) !== revision) {
          state = next;
          if (payload.action === 'loadBeat' && next.beatLoadError) {
            throw new Error(next.beatLoadError);
          }
          return true;
        }
        await sleep(150);
      }
      throw new Error(payload.action === 'loadBeat' ? 'Beat assignment timed out.' : 'project operation timed out');
    }
    if (!['assignSample', 'clearPad'].includes(payload.action)) {
      await sleep(180);
      return false;
    }
    const until = Date.now() + 4000;
    const matches = next => {
      const pad = next.pads && next.pads.find(p => p.pad === payload.pad);
      if (payload.action === 'assignSample') {
        return pad && pad.frames > 0 && (pad.file === payload.file || pad.name === previewFileName(payload.file));
      }
      if (payload.action === 'clearPad') return pad && !pad.frames;
      return true;
    };
    while (Date.now() < until) {
      const next = await request('/api/sampler/state').then(r => r.json());
      if (matches(next)) { state = next; return true; }
      await sleep(120);
    }
    return false;
  }
  async function showAssignmentProgress(message, apply) {
    const dialog = el('dialog',{class:'assignment-progress','aria-labelledby':'assignment-progress-label'},
      el('span',{class:'upload-spinner','aria-hidden':'true'}),
      el('p',{id:'assignment-progress-label',role:'status'},message));
    dialog.addEventListener('cancel',event=>event.preventDefault());
    document.body.append(dialog);
    dialog.showModal();
    const visible = sleep(350);
    try {
      return await apply();
    } finally {
      await visible;
      dialog.close();
      dialog.remove();
    }
  }
  function command(payload, refreshAfter = true) {
    const message = {
      assignSample:'Assigning sound to Pad…',
      loadBeat:'Applying Beat…',
      loadKit:'Applying Kit…',
    }[payload.action];
    const apply = ()=>sendCommand(payload,refreshAfter);
    return message && refreshAfter ? showAssignmentProgress(message,apply) : apply();
  }
  async function sendCommand(payload, refreshAfter) {
    if (PREVIEW) {
      applyPreviewCommand(payload);
      loopEventsDraft = null;
      if (refreshAfter) await refresh();
      status('Preview mode');
      return;
    }
    status('Applying…');
    await request('/api/sampler/command', { method:'POST', headers:{'Content-Type':'application/json'}, body:JSON.stringify(payload) });
    if (!refreshAfter) {
      status(payload.action === 'previewWav' ? 'Previewing…' : 'Playing…');
      return;
    }
    const applied = await waitForCommandApplied(payload);
    await refresh(applied === true && ['loadKit','saveKit','loadBeat'].includes(payload.action));
    if (payload.action === 'assignSample' && applied === false) {
      throw new Error('Could not confirm Pad assignment.');
    }
  }
  async function refresh(reuseState = false) {
    if (PREVIEW) {
      state = previewState;
      files = Object.fromEntries(Object.entries(previewFiles).map(([kind, entries]) => [
        kind,
        (kind === 'samples' || kind === 'loops') && activeFolder(kind) === DEVICE_PRESET
          ? [] : entries.filter(file => (file.folder || '') === activeFolder(kind))
      ]));
      folders = previewFolders;
      loopEventsDraft = null;
      if (!state.pads.some(p => p.pad === selectedPad)) selectedPad = 0;
      render(); status('Preview mode');
      return;
    }
    try {
      if (reuseState !== true) state = await request('/api/sampler/state').then(r => r.json());
      const projectApi = Boolean(state.folders && state.folders.projects && $('#project-view'));
      const musicApi = Boolean(state.folders && state.folders.music && $('#music-view'));
      const results = await Promise.allSettled([
        listFiles('samples'), listFiles('loops'), listFiles('kits'),
        projectApi ? listFiles('projects') : Promise.resolve({files:[]}),
        musicApi ? listFiles('music') : Promise.resolve({files:[]}),
        listFolderTree('samples'), listFolderTree('loops'), listFolderTree('kits'),
        projectApi ? listFolderTree('projects') : Promise.resolve({folders:[]}),
        musicApi ? listFolderTree('music') : Promise.resolve({folders:[]})
      ]);
      const value = (index, fallback) => results[index].status === 'fulfilled' ? results[index].value : fallback;
      files = {
        samples:value(0,{files:[]}).files || [],
        loops:value(1,{files:[]}).files || [],
        kits:value(2,{files:[]}).files || [],
        projects:value(3,{files:[]}).files || [],
        music:value(4,{files:[]}).files || []
      };
      folders = {
        samples:value(5,{folders:[]}).folders || [],
        loops:value(6,{folders:[]}).folders || [],
        kits:value(7,{folders:[]}).folders || [],
        projects:value(8,{folders:[]}).folders || [],
        music:value(9,{folders:[]}).folders || []
      };
      loopEventsDraft = null;
      if (!state.pads.some(p => p.pad === selectedPad)) selectedPad = 0;
      render(); status(results.some(result => result.status === 'rejected') ? 'Connected / SD unavailable' : 'Connected');
    } catch (err) { status('Connection error: ' + err.message, true); }
  }
  function previewFileName(path) { return (path || '').split('/').pop().replace(/\.(wav|mp3)$/i, ''); }
  function applyPreviewCommand(payload) {
    const pads = payload.target === 'beat' ? previewState.beat.pads : previewState.pads;
    const pad = pads?.find(p => p.pad === payload.pad);
    if (payload.action === 'setPad' && pad) Object.assign(pad, payload);
    if (payload.action === 'renamePad' && pad?.frames) pad.name = payload.name;
    if (payload.action === 'clearPad' && pad) Object.assign(pad, previewPad(pad.pad, ''));
    if (payload.action === 'assignSample' && pad) {
      const name = payload.file.startsWith('builtin:') ? payload.file.slice(8) : previewFileName(payload.file);
      Object.assign(pad, previewPad(pad.pad, name), {file:payload.file});
    }
    if (payload.action === 'loadBeat' || payload.action === 'loadBgm') {
      if (payload.file.startsWith('pattern:') || /\.(mid|midi)$/i.test(payload.file)) {
        const name = payload.file.startsWith('pattern:') ? payload.file.slice(8) : previewFileName(payload.file);
        Object.assign(previewState.beat,{format:'pattern',name});
        previewState.loop.background = { file:'', name:'', frames:0, sampleRate:48000, volume:208 };
        return;
      }
      const name = previewFileName(payload.file);
      Object.assign(previewState.beat,{format:'audio',name});
      previewState.loop.background = { file:payload.file, name, frames:192000, sampleRate:48000, volume:208 };
    }
    if (payload.action === 'newBeatPattern') previewState.beat = {format:'pattern',name:'NEW PATTERN',volume:previewState.beat.volume};
    if (payload.action === 'clearBeat' || payload.action === 'clearBgm') {
      previewState.beat = {format:'none',name:'',volume:previewState.beat.volume};
      previewState.loop.background = { file:'', name:'', frames:0, sampleRate:48000, volume:208 };
    }
    if (payload.action === 'setLoop') {
      const patch = {...payload}; delete patch.action;
      if (patch.backgroundVolume !== undefined) {
        previewState.loop.background.volume = patch.backgroundVolume;
        delete patch.backgroundVolume;
      }
      if (patch.beatVolume !== undefined) {
        previewState.beat.volume = patch.beatVolume;
        delete patch.beatVolume;
      }
      Object.assign(previewState.loop, patch);
    }
    if (payload.action === 'setEvents') previewState.loop.events = payload.events.map(event => ({...event}));
    if (payload.action === 'saveKit' || payload.action === 'loadKit') {
      const relative = payload.file.slice(rootFolder('kits').length + 1);
      const parts = relative.split('/');
      const name = parts.pop();
      const folder = parts.join('/');
      const file = previewFiles.kits.find(item => item.name.toLowerCase() === name.toLowerCase() && (item.folder || '') === folder);
      const pads = payload.target === 'beat' ? previewState.beat.pads : previewState.pads;
      if (payload.action === 'saveKit') {
        if (file && !payload.overwrite) throw new Error('This filename already exists. Choose a new name.');
        const entry = {name,folder,size:2200,kitType:payload.target,pads:structuredClone(pads)};
        if (file) Object.assign(file,entry);
        else previewFiles.kits.push(entry);
      } else if (file?.pads) {
        pads.splice(0,pads.length,...structuredClone(file.pads));
      }
      previewState.kit[payload.target + 'File'] = payload.file;
    }
    if (payload.action === 'saveProject') {
      const name = payload.file.split('/').pop();
      if (!previewFiles.projects.some(file => file.name === name)) previewFiles.projects.push({name,size:8600});
      previewState.project.file = payload.file;
    }
    if (payload.action === 'loadProject') previewState.project.file = payload.file;
    if (payload.action === 'projectRenamed' && previewState.project.file === payload.old) previewState.project.file = payload.file;
    if (payload.action === 'documentDeleted' && payload.kind === 'projects' && previewState.project.file === payload.file) previewState.project.file = '';
    if (payload.action === 'newProject') previewState.project.file = '';
    previewState.commandRevision++;
    if (payload.action === 'setFolder' && previewState.folders[payload.kind] !== undefined) {
      previewState.folders[payload.kind] = payload.path;
    }
  }
  function fileDisplayLabel(kind, file) {
    const name = String(file.name || file.file || '');
    return kind === 'kits' ? name.replace(/\.(ktkit|json)$/i,'') : name;
  }
  function updatePreviewControls(root = document) {
    for (const control of root.querySelectorAll('[data-preview-key]')) {
      const current = activePreview?.key === control.dataset.previewKey ? activePreview : null;
      control.setAttribute('aria-pressed', String(Boolean(current)));
      control.querySelector('.preview-status').textContent = current
        ? (current.playing ? 'Playing · Tap to stop' : 'Loading… · Tap to stop') : '';
    }
  }
  async function previewRequest(payload) {
    const id = previewId = previewId % 0x3fffffff + 1;
    await request('/api/sampler/command', {
      method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({...payload,previewId:id})
    });
    const deadline = Date.now() + 10000;
    while (Date.now() < deadline) {
      const result = await readPreviewState();
      if (result.id === id) return result;
      await sleep(100);
    }
    throw new Error('Preview timed out');
  }
  function readPreviewState() {
    return request('/api/sampler/state?preview=1', {cache:'no-store'}).then(r=>r.json());
  }
  async function followPreview(item, result) {
    while (activePreview === item && result.playing) {
      item.playing = true;
      updatePreviewControls();
      await sleep(150);
      if (activePreview !== item) return;
      const next = await readPreviewState();
      if (next.id !== result.id) break;
      result = next;
    }
  }
  function togglePreview(key, payload, duration = 1000, onError = err=>status(err.message,true)) {
    const previous = activePreview;
    const item = payload && previous?.key !== key ? {key,playing:false} : null;
    if (!item && !previous) return;
    activePreview = item;
    updatePreviewControls();
    const queued = previewQueue.then(async () => {
      if (activePreview !== item) return;
      if (PREVIEW) return {playing:Boolean(item)};
      if (state.tapPreview) {
        return previewRequest(item ? payload : {action:'stopFilePreview'});
      }
      if (legacyPreviewAction) {
        await command({action:legacyPreviewAction === 'previewPad' ? 'stopAudio' : 'stopSynthPreview'},false);
        legacyPreviewAction = null;
        await sleep(120);
      }
      if (item) {
        await command({...payload,action:payload.action === 'previewPad' ? 'playPad' : payload.action},false);
        legacyPreviewAction = payload.action;
        return {playing:true};
      }
    });
    previewQueue = queued.catch(()=>{});
    queued.then(async result => {
      if (!item || !result || activePreview !== item) return;
      if (state.tapPreview && !PREVIEW) {
        if (!result.started) throw new Error('Preview unavailable');
        await followPreview(item,result);
      } else {
        item.playing = true;
        updatePreviewControls();
        await sleep(duration);
      }
    }).catch(err => {
      if (activePreview === item) onError(err);
    }).finally(() => {
      if (item && activePreview === item) {
        activePreview = null;
        updatePreviewControls();
      }
    });
  }
  function previewFileLabel(name, file) {
    const key = 'file:' + file;
    return el('button',{type:'button',class:'name preview-name','data-preview-key':key,
      onclick:()=>togglePreview(key,{action:'previewWav',file,maxMs:1000})},
      el('span',{},name),el('small',{class:'preview-status'}));
  }
  function clearSampleDrag() {
    if (!draggedSample) return;
    draggedSample.view.classList.remove('sample-drag-active');
    draggedSample.view.querySelectorAll('.pad.drop-hover').forEach(pad => pad.classList.remove('drop-hover'));
    draggedSample = null;
  }
  function draggableSampleLabel(label, file, name, target) {
    const handle = el('span',{class:'sample-drag-handle',draggable:'true',title:'Drag ' + name + ' to a Pad','aria-hidden':'true'},'⠿');
    handle.addEventListener('dragstart',event=>{
      if (!event.dataTransfer) return;
      clearSampleDrag();
      const view = $(target === 'beat' ? '#beat-view' : '#sample-view');
      event.dataTransfer.effectAllowed = 'copy';
      event.dataTransfer.setData('application/x-kantan-sample', 'assign');
      draggedSample = {file,target,view};
      view.classList.add('sample-drag-active');
    });
    handle.addEventListener('dragend', clearSampleDrag);
    return el('div',{class:'name sample-drag-source'},handle,label);
  }
  function padCard(pad, target) {
    const beat = target === 'beat';
    const key = target + ':pad:' + pad.pad;
    const card = el('button', {
      class:'pad' + (pad.pad === (beat ? selectedBeatPad : selectedPad) ? ' selected' : '') + (!pad.frames ? ' empty' : ''),
      'data-preview-key':pad.frames ? key : null,
      onclick:() => {
        const changed = pad.pad !== (beat ? selectedBeatPad : selectedPad);
        if (beat) { selectedBeatPad = pad.pad; if (changed) renderBeat(); }
        else { selectedPad = pad.pad; if (changed) renderSamples(); }
        togglePreview(key,pad.frames ? {action:'previewPad',target,pad:pad.pad} : null,
          1000 * pad.frames / (pad.sampleRate || 48000));
        if (changed) {
          const view = $(beat ? '#beat-view' : '#sample-view');
          $('.pad.selected', view)?.focus({preventScroll:true});
        }
      }
    }, el('strong', {}, 'P' + pad.label), el('small', {}, pad.name || 'Empty'),
    el('small',{class:'preview-status'}));
    card.addEventListener('dragover',event=>{
      if (draggedSample?.target !== target) return;
      event.preventDefault();
      event.dataTransfer.dropEffect = 'copy';
      card.classList.add('drop-hover');
    });
    card.addEventListener('dragleave',event=>{
      if (!card.contains(event.relatedTarget)) card.classList.remove('drop-hover');
    });
    card.addEventListener('drop',event=>{
      if (draggedSample?.target !== target) return;
      event.preventDefault();
      const {file} = draggedSample;
      clearSampleDrag();
      assignSampleToPad(file,target,pad.pad);
    });
    return card;
  }
  async function padCommand(payload, target) {
    try { await command({...payload, ...(target === 'beat' ? {target} : {})}); }
    catch(err) { status(err.message, true); }
  }
  function openPadRenameDialog(pad, target) {
    const fallback = defaultPadSoundName(pad.label - 1);
    const dialog = el('dialog',{class:'kit-dialog','aria-labelledby':'rename-pad-title'});
    const input = el('input',{type:'text',value:pad.name,placeholder:fallback,autofocus:'',autocomplete:'off'});
    const feedback = el('p',{role:'alert',class:'error',hidden:''});
    const cancel = el('button',{type:'button',onclick:()=>dialog.close()},'Cancel');
    const save = el('button',{type:'submit',class:'primary'},'Save');
    const form = el('form',{},
      el('label',{class:'kit-name'},'Display name',input),feedback,
      el('div',{class:'actions'},cancel,save));
    form.addEventListener('submit',async event=>{
      event.preventDefault();
      if (save.disabled) return;
      const name = input.value.trim() || fallback;
      if (/[\x00-\x1f\x7f]/.test(name) || new TextEncoder().encode(name).length >= 96) {
        feedback.textContent = 'Use up to 95 UTF-8 bytes with no control characters.';
        feedback.hidden = false;
        return;
      }
      feedback.hidden = true;
      input.disabled = cancel.disabled = save.disabled = true;
      try {
        if (name !== pad.name) await command({action:'renamePad',target,pad:pad.pad,name});
        dialog.close();
      } catch(err) {
        feedback.textContent = err.message;
        feedback.hidden = false;
      } finally {
        input.disabled = cancel.disabled = save.disabled = false;
        if (dialog.open) input.focus();
      }
    });
    dialog.addEventListener('cancel',event=>{ if (save.disabled) event.preventDefault(); });
    dialog.addEventListener('close',()=>{
      dialog.remove();
      const view = $(target === 'beat' ? '#beat-view' : '#sample-view');
      $('[data-pad-rename]',view)?.focus({preventScroll:true});
    },{once:true});
    dialog.append(el('h2',{id:'rename-pad-title'},'Rename Pad ' + pad.label),form);
    document.body.append(dialog);
    dialog.showModal();
    input.select();
  }
  function assignmentPanel(target) {
    const beat = target === 'beat';
    const pads = beat ? state.beat.pads : state.pads;
    const pad = pads.find(item => item.pad === (beat ? selectedBeatPad : selectedPad)) || pads[0];
    const panel = el('div', {class:'panel assignment-panel'},
      el('h2', {}, beat ? 'Beat Pads' : 'Pad Assignment'),
      state.kit ? kitToolbar(target) : null,
      el('div', {class:'pad-grid compact'}, [...pads].sort((a,b) => a.pad - b.pad).map(p => padCard(p,target))),
      el('p', {class:'assignment-current'}, 'Selected: Pad ' + pad.label + ' · ' + (pad.name || 'Empty')));
    panel.append(el('div', {class:'actions'},
      el('button', {type:'button','data-pad-rename':'',disabled:!pad.frames || !state.renamePad ? '' : null,
        title:state.renamePad ? null : 'Update the device firmware to rename Pads.',
        onclick:()=>openPadRenameDialog(pad,target)}, 'Rename'),
      el('button', {class:'danger',onclick:()=>padCommand({action:'clearPad',pad:pad.pad},target)}, 'Clear assignment')));
    return panel;
  }
  function assignButton(file, target) {
    return el('button',{class:'primary',onclick:()=>assignSampleToPad(
      file,target,target === 'beat' ? selectedBeatPad : selectedPad)},'Assign');
  }
  function assignSampleToPad(file, target, pad) {
    return padCommand({action:'assignSample',pad,file},target);
  }
  function filesHeading(title, key, device) {
    const manage = !device && managingFiles[key];
    const id = key === 'pattern' ? 'beat-files-toggle' : key + '-sources-toggle';
    const toggle = el('button',{id,type:'button',disabled:device ? '' : null,
      'aria-pressed':String(manage),onclick:()=>{
        managingFiles[key] = !manage;
        if (key === 'sample') renderSamples();
        else renderBeat();
        document.getElementById(id).focus({preventScroll:true});
      }},manage ? 'Done' : 'Manage Files');
    return el('div',{class:'files-heading'},el('h2',{},title),toggle);
  }
  function sampleLibrary(target) {
    const device = activeFolder('samples') === DEVICE_PRESET;
    const accept = target === 'beat' || device ? '.wav,.mp3' : '.wav,.mp3,.ktsynth';
    const library = el('div',{class:'panel sample-library'},
      filesHeading('Sample source',target,device),folderPanel('samples',accept));
    if (!device && managingFiles[target]) {
      library.append(filePanel('samples'));
      return library;
    }
    const list = el('ul',{class:'file-list sample-choices'});
    for (const file of device ? builtinFiles('samples') : files.samples) {
      if (!device && target === 'beat' && !/\.(wav|mp3)$/i.test(file.name)) continue;
      const name = device && target === 'beat' && file.beatName ? file.beatName : fileDisplayLabel('samples',file);
      const path = device ? file.file : browserFilePath('samples',file.name);
      const label = draggableSampleLabel(previewFileLabel(name,path),path,name,target);
      list.append(el('li',{},label,assignButton(path,target)));
    }
    library.append(list.childElementCount ? list : el('p',{},'No samples here.'));
    return library;
  }
  function renderSamples() {
    if (draggedSample?.target === 'sample') clearSampleDrag();
    const root = $('#sample-view'); root.innerHTML = '';
    root.append(assignmentPanel('sample'), sampleLibrary('sample'));
    updatePreviewControls(root);
    renderSynth();
  }
  function renderSynth() {
    const root = $('#synth-view');
    if (!root) return;
    root.innerHTML = '';
    sf2Editor.open = true;
    root.append(synthConverterPanel());
  }
  const safeSynthName = value => {
    const clean=String(value||'').trim().replace(/[\\/:*?"<>|]/g,'_').replace(/^\.+/,''),encoder=new TextEncoder();let result='';
    for(const character of clean){if(encoder.encode(result+character).length>63)break;result+=character;}
    return result;
  };
  const sf2Field = (label,control,hint='') => el('label',{class:'sf2-field'},el('span',{},label),control,hint?el('small',{},hint):null);
  const selectedSf2Layers = () => sf2Editor.sf2Layers.filter(layer=>layer.regionId).map(layer=>({settings:layer,region:sf2Editor.regions.find(region=>region.id===layer.regionId)})).filter(layer=>layer.region);
  const totalLayerGain = layers => layers.reduce((sum,layer)=>sum+gainPercentToQ8(layer.volumePercent),0);
  const percentLabel = value => `${Math.round(Number(value)*10)/10}%`;
  function invalidateSynth(){sf2Editor.output=null;sf2Editor.overwrite=false;}
  function numberControl(target,key,min,max,label,hint='',step=1){
    const input=el('input',{type:'number',value:target[key]===null?'':target[key],min,max,step,placeholder:target[key]===null?'SoundFont value':''});
    input.addEventListener('change',()=>{target[key]=input.value===''?null:Math.max(min,Math.min(max,Number(input.value)));if(target===sf2Editor&&(key==='key'||key==='velocity'))updateSf2Regions(true);else invalidateSynth();renderSamples();});
    return sf2Field(label,input,hint);
  }
  function rateControl(target,label='Sample Rate'){
    const rates=[...new Set([8000,12000,18000,24000,32000,44100,48000,target.sampleRate])].sort((a,b)=>a-b),input=el('select',{},rates.map(rate=>el('option',{value:rate,selected:rate===target.sampleRate?'':null},rate/1000+' kHz')));
    input.addEventListener('change',()=>{target.sampleRate=Number(input.value);invalidateSynth();renderSamples();});return sf2Field(label,input);
  }
  function volumeControl(target,reset){
    const value=el('output',{class:'range-value','aria-live':'polite'},percentLabel(target.volumePercent)),input=el('input',{type:'range',min:0,max:200,step:1,value:target.volumePercent,'aria-label':'Layer volume'});
    input.addEventListener('input',()=>{target.volumePercent=Number(input.value);target.volumeCustomized=true;invalidateSynth();value.textContent=percentLabel(target.volumePercent);sf2Player.setGainQ8(gainPercentToQ8(target.volumePercent));});
    const resetButton=reset?el('button',{type:'button',onclick:()=>{reset();invalidateSynth();renderSamples();}},'Reset to SF2 value'):null;
    return el('div',{class:'sf2-volume'},el('div',{class:'sf2-volume-heading'},el('strong',{},'Volume'),resetButton),el('div',{class:'sf2-volume-row'},input,value));
  }
  const q15ToPercent = value => Math.max(0,Math.min(100,Number(value)*100/32768));
  const percentToQ15 = value => Math.max(0,Math.min(32768,Math.round((Number(value)||0)*32768/100)));
  const envelopeControls = target => [numberControl(target,'delayMs',0,6553.5,'Delay (ms)','',0.1),numberControl(target,'attackMs',0,5000,'Attack (ms)'),numberControl(target,'holdMs',0,5000,'Hold (ms)'),numberControl(target,'decayMs',0,60000,'Decay (ms)'),numberControl(target,'sustainPercent',0,100,'Sustain Level (%)'),numberControl(target,'releaseMs',10,10000,'Release (ms)')];
  function synthFilePicker(label,accept,hint,current,onFile){
    const input=el('input',{type:'file',accept,class:'upload-input'}),title=el('strong',{},current||'Drop file here'),detail=el('span',{},current?'Drop or click to replace':hint),zone=el('div',{class:'upload-dropzone'+(current?' has-files':''),role:'button',tabindex:'0'},title,detail);
    const accepts=file=>accept.split(',').map(rule=>rule.trim().toLowerCase()).filter(rule=>rule[0]==='.').some(rule=>file.name.toLowerCase().endsWith(rule));
    const choose=files=>{const file=Array.from(files||[])[0];if(!file)return;if(!accepts(file)){sf2Editor.error='Choose '+hint+'.';renderSamples();return;}onFile(file);};
    zone.addEventListener('click',()=>input.click());zone.addEventListener('keydown',event=>{if(event.key==='Enter'||event.key===' '){event.preventDefault();input.click();}});input.addEventListener('change',()=>choose(input.files));
    for(const eventName of ['dragenter','dragover'])zone.addEventListener(eventName,event=>{event.preventDefault();event.stopPropagation();zone.classList.add('dragging');if(event.dataTransfer)event.dataTransfer.dropEffect='copy';});
    for(const eventName of ['dragleave','drop'])zone.addEventListener(eventName,event=>{event.preventDefault();event.stopPropagation();zone.classList.remove('dragging');});zone.addEventListener('drop',event=>choose(event.dataTransfer?.files));
    return el('div',{class:'sf2-field'},el('span',{},label),el('div',{class:'upload-area synth-upload'},input,zone));
  }
  function friendlySynthError(error){
    const message=String(error&&error.message||error||'An unknown error occurred.');
    if(/same name|already exists|409/i.test(message))return'A synth sound with the same name already exists. Rename it or choose overwrite.';
    if(/full|storage|write failed|507/i.test(message))return'The SD card does not have enough free space or could not be written. Check the card and try again.';
    if(/connection|interrupted|timed out|network/i.test(message))return'The connection was interrupted. Check the Wi-Fi connection to KANTAN Sampler and try again.';
    return message;
  }
  async function previewSynthOnDevice(buildOutput){
    sf2Player.stop(true);sf2Editor.busy=true;sf2Editor.error='';renderSamples();
    try{if(PREVIEW)await sleep(100);else await command({action:'stopSynthPreview'},false);sf2Editor.devicePlaying=false;const bytes=buildOutput();parseKtSynth(bytes);if(PREVIEW){await sleep(250);sf2Editor.devicePlaying=true;status('Preview mode');return;}await uploadRequest('/api/sampler/preview-ktsynth',new Blob([bytes],{type:'application/vnd.instachord.ktsynth'}),()=>{});await command({action:'previewWav',file:'/sampler/samples/Synth/.web-preview.ktsynth',maxMs:2000,hold:true},false);sf2Editor.devicePlaying=true;status('Playing on Device');}
    catch(err){sf2Editor.devicePlaying=false;sf2Editor.error=friendlySynthError(err);}finally{sf2Editor.busy=false;renderSamples();}
  }
  async function stopSynthOnDevice(){try{if(PREVIEW)await sleep(100);else await command({action:'stopSynthPreview'},false);sf2Editor.devicePlaying=false;status('Stopped');}catch(err){sf2Editor.error=friendlySynthError(err);}finally{renderSamples();}}
  function devicePreviewControl(buildOutput,disabled=false){return el('div',{class:'device-preview'},el('div',{class:'actions'},el('button',{class:'primary',disabled:disabled?'':null,onclick:()=>previewSynthOnDevice(buildOutput)},sf2Editor.busy?'Sending…':'Play on Device'),el('button',{disabled:sf2Editor.devicePlaying?null:'',onclick:stopSynthOnDevice},'Off')),el('small',{},'Sustain loops until Off. Not saved.'));}
  function chooseSynthMethod(method){sf2Player.stop(true);sf2Editor={...newSf2Editor(),open:true,method};renderSamples();}
  function synthMethodPanel(){return el('section',{class:'panel sf2-converter'},el('h2',{},'Synth Sound'),el('p',{},'Make sounds for Bass, Melody, and Chord.'),el('div',{class:'synth-methods'},el('button',{class:'primary',onclick:()=>chooseSynthMethod('sf2')},el('strong',{},'From SoundFont'),el('small',{},'.sf2 · up to 2 layers')),el('button',{class:'primary',onclick:()=>chooseSynthMethod('audio')},el('strong',{},'From WAV / MP3'),el('small',{},'1 audio file')),el('button',{class:'primary',onclick:()=>chooseSynthMethod('ktsynth')},el('strong',{},'Edit Synth'),el('small',{},'.ktsynth file'))));}
  async function ensureSynthFolder(){if(PREVIEW){if(!previewFolders.samples.includes('Synth'))previewFolders.samples.push('Synth');return;}try{await request('/api/sampler/folders/samples?path=&name=Synth',{method:'POST'});}catch(err){if(!/exist|failed|conflict/i.test(err.message))throw err;}}
  async function saveSynthOutput(builder){
    sf2Editor.busy=true;sf2Editor.error='';renderSamples();
    try{const bytes=builder(),filename=safeSynthName(sf2Editor.name)+'.ktsynth',path='Synth/'+filename;parseKtSynth(bytes);if(PREVIEW){await sleep(350);const at=previewFiles.samples.findIndex(file=>file.name===filename&&file.folder==='Synth'),entry={name:filename,size:bytes.length,folder:'Synth'};if(at>=0&&!sf2Editor.overwrite)throw new Error('a KANTAN Synth tone with the same name already exists');if(at>=0)previewFiles.samples[at]=entry;else previewFiles.samples.push(entry);}else{await ensureSynthFolder();await uploadRequest('/api/sampler/files/samples/'+encodeURIComponent(path)+'?overwrite='+(sf2Editor.overwrite?'1':'0'),new Blob([bytes],{type:'application/vnd.instachord.ktsynth'}),()=>{});}sf2Editor.savedPath='/sampler/samples/'+path;sf2Editor.overwrite=false;}
    catch(err){sf2Editor.error=friendlySynthError(err);if(/already exists|same name/i.test(err.message))sf2Editor.overwrite=true;}finally{sf2Editor.busy=false;renderSamples();}
  }
  function downloadSynthOutput(builder){try{const bytes=sf2Editor.output||builder();parseKtSynth(bytes);const a=el('a',{href:URL.createObjectURL(new Blob([bytes],{type:'application/vnd.instachord.ktsynth'})),download:safeSynthName(sf2Editor.name)+'.ktsynth'});a.click();setTimeout(()=>URL.revokeObjectURL(a.href),1000);renderSamples();}catch(err){sf2Editor.error=friendlySynthError(err);renderSamples();}}

  function applySf2RegionDefaults(layer,region){
    if(!region)return;if(layer.delayMs===null)layer.delayMs=region.delayMs;if(layer.attackMs===null)layer.attackMs=region.attackMs;if(layer.holdMs===null)layer.holdMs=region.holdMs;if(layer.decayMs===null)layer.decayMs=region.decayMs;if(layer.sustainPercent===null)layer.sustainPercent=q15ToPercent(region.sustainLevelQ15);if(layer.releaseMs===null)layer.releaseMs=region.releaseMs;
  }
  const sameSf2Waveform = (a,b) => Boolean(a&&b&&a.sampleIndex===b.sampleIndex&&a.start===b.start&&a.end===b.end&&a.loopStart===b.loopStart&&a.loopEnd===b.loopEnd&&a.sustainMode===b.sustainMode&&a.sampleType===b.sampleType&&a.sampleLink===b.sampleLink);
  function updateSf2Regions(preserve=true){
    const former=preserve?sf2Editor.sf2Layers.map(layer=>layer.regionId):[];
    sf2Editor.regions=sf2Editor.sf2&&sf2Editor.programIndex!==null?resolvePresetRegions(sf2Editor.sf2,Number(sf2Editor.programIndex),sf2Editor.key,sf2Editor.velocity):[];
    sf2Editor.sf2Layers=sf2Editor.sf2Layers.filter(layer=>sf2Editor.regions.some(region=>region.id===layer.regionId));
    if(!preserve||!sf2Editor.sf2Layers.length){sf2Editor.sf2Layers=[newSf2Layer()];if(sf2Editor.regions.length===1)sf2Editor.sf2Layers[0].regionId=sf2Editor.regions[0].id;}
    else sf2Editor.sf2Layers.sort((a,b)=>former.indexOf(a.regionId)-former.indexOf(b.regionId));
    for(const [index,layer] of sf2Editor.sf2Layers.entries()){const region=sf2Editor.regions.find(item=>item.id===layer.regionId);if(region&&!layer.volumeCustomized)layer.volumePercent=attenuationCbToGainPercent(region.initialAttenuationCb);applySf2RegionDefaults(layer,region);if(index===1&&sameSf2Waveform(sf2Editor.regions.find(item=>item.id===sf2Editor.sf2Layers[0].regionId),region))layer.pcmMode='same';}
    invalidateSynth();
  }
  async function loadSoundFont(file){
    sf2Player.stop(true);sf2Editor={...newSf2Editor(),open:true,method:'sf2',file,busy:true};renderSamples();
    try{if(!/\.sf2$/i.test(file.name))throw new Error(/\.sf3$/i.test(file.name)?'SF3 is not supported. Choose an uncompressed SoundFont 2 (.sf2) file.':'Choose an .sf2 file.');sf2Editor.sf2=parseSf2(await file.arrayBuffer());sf2Editor.programs=listSoundPrograms(sf2Editor.sf2);if(!sf2Editor.programs.length)throw new Error('No presets were found.');sf2Editor.programIndex=initialSoundProgramIndex(sf2Editor.programs);if(sf2Editor.programIndex!==null){const selected=sf2Editor.programs.find(program=>program.index===sf2Editor.programIndex);sf2Editor.name=selected?selected.name:sf2Editor.sf2.name;}updateSf2Regions(false);}
    catch(err){sf2Editor.error=err.message;}finally{sf2Editor.busy=false;renderSamples();}
  }
  function toggleSf2Region(region){
    const at=sf2Editor.sf2Layers.findIndex(layer=>layer.regionId===region.id);
    if(at>=0){sf2Editor.sf2Layers.splice(at,1);if(!sf2Editor.sf2Layers.length)sf2Editor.sf2Layers.push(newSf2Layer());}
    else{const empty=sf2Editor.sf2Layers.find(layer=>!layer.regionId);if(empty)empty.regionId=region.id;else if(sf2Editor.sf2Layers.length<2)sf2Editor.sf2Layers.push({...newSf2Layer(),regionId:region.id});const layer=sf2Editor.sf2Layers.find(item=>item.regionId===region.id);if(layer){layer.volumePercent=attenuationCbToGainPercent(region.initialAttenuationCb);layer.volumeCustomized=false;applySf2RegionDefaults(layer,region);const index=sf2Editor.sf2Layers.indexOf(layer),first=sf2Editor.regions.find(item=>item.id===sf2Editor.sf2Layers[0].regionId);if(index===1&&sameSf2Waveform(first,region))layer.pcmMode='same';}}
    invalidateSynth();renderSamples();
  }
  async function previewSf2Layer(waveRegion,settings,parameterRegion=waveRegion){
    try{const source=extractRegionPcm(sf2Editor.sf2,waveRegion);await sf2Player.play(source.pcm,{sampleRate:waveRegion.sampleRate,previewNote:sf2Editor.key,rootNote:parameterRegion.rootNote,tuneCents:parameterRegion.tuneCents+(settings.tuneOffset||0),sustainMode:waveRegion.sustainMode,loopStart:source.loopStart,loopEnd:source.loopEnd,delayMs:settings.delayMs??parameterRegion.delayMs,attackMs:settings.attackMs??parameterRegion.attackMs,holdMs:settings.holdMs??parameterRegion.holdMs,decayMs:settings.decayMs??parameterRegion.decayMs,sustainLevelQ15:settings.sustainPercent===null?parameterRegion.sustainLevelQ15:percentToQ15(settings.sustainPercent),releaseMs:settings.releaseMs??parameterRegion.releaseMs,gainQ8:gainPercentToQ8(settings.volumePercent)});sf2Editor.error='';}
    catch(err){sf2Editor.error='Could not preview: '+err.message;renderSamples();}
  }
  function sf2Candidate(region,index){
    const selected=sf2Editor.sf2Layers.findIndex(layer=>layer.regionId===region.id),id='sf2-region-'+index,input=el('input',{id,type:'checkbox',value:region.id,checked:selected>=0?'':null,disabled:selected<0&&selectedSf2Layers().length>=2?'':null});input.addEventListener('change',()=>toggleSf2Region(region));
    return el('div',{class:'sf2-candidate'+(selected>=0?' selected':'')},input,el('label',{for:id,class:'sf2-candidate-name'},`${selected>=0?`Layer ${selected+1} · `:''}${region.sampleName||`Sound ${index+1}`}`),el('small',{},`${region.instrumentName} · Key ${region.keyRange[0]}–${region.keyRange[1]} · Velocity ${region.velRange[0]}–${region.velRange[1]}`),el('button',{type:'button',onclick:()=>previewSf2Layer(region,selected>=0?sf2Editor.sf2Layers[selected]:newSf2Layer())},'Preview'));
  }
  function buildSf2Layer(waveRegion,settings,parameterRegion=waveRegion,pcmSourceLayer=0,sharedRate=null){
    const outputRate=sharedRate||settings.sampleRate,source=extractRegionPcm(sf2Editor.sf2,waveRegion),ratio=outputRate/waveRegion.sampleRate,looped=waveRegion.sustainMode==='loop';let pcm=resamplePcm(source.pcm,waveRegion.sampleRate,outputRate),loopStart=looped?Math.round(source.loopStart*ratio):0,loopEnd=looped?Math.round(source.loopEnd*ratio):0;if(looped){pcm=trimLoopTail(pcm,loopEnd,true);loopEnd=Math.min(loopEnd,pcm.length);}const crossfade=looped?Math.max(0,Math.min(65535,Math.floor((loopEnd-loopStart)/4),Math.round(settings.crossfadeMs*outputRate/1000))):0;return{pcm,sampleRate:outputRate,startFrame:0,endFrameExclusive:pcm.length,loopStartFrame:looped?loopStart:0,loopEndFrameExclusive:looped?loopEnd:0,loopCrossfadeFrames:crossfade,sustainMode:looped?1:0,delayMs:settings.delayMs,attackMs:Math.round(settings.attackMs),holdMs:Math.round(settings.holdMs),decayMs:Math.round(settings.decayMs),sustainLevelQ15:percentToQ15(settings.sustainPercent),releaseMs:Math.round(settings.releaseMs),tuneCents:Math.max(-100,Math.min(100,Math.round(parameterRegion.tuneCents+(settings.tuneOffset||0)))),defaultGainQ8:gainPercentToQ8(settings.volumePercent),rootNote:parameterRegion.rootNote,pcmSourceLayer};
  }
  function buildSf2Output(){const selected=selectedSf2Layers(),name=safeSynthName(sf2Editor.name);if(!selected.length)throw new Error('Choose at least one source sound.');if(!name)throw new Error('Enter a sound name.');const layers=[buildSf2Layer(selected[0].region,selected[0].settings,selected[0].region,0)];if(selected[1]){const shared=selected[1].settings.pcmMode==='same';layers.push(buildSf2Layer(shared?selected[0].region:selected[1].region,selected[1].settings,selected[1].region,shared?0:1,shared?layers[0].sampleRate:null));}const bytes=encodeKtSynth(layers,{name});parseKtSynth(bytes);sf2Editor.output=bytes;return bytes;}
  function synthSettingsDetails(settings,label,controls){const details=el('details',{class:'sf2-advanced',open:settings.settingsOpen?'':null},el('summary',{},label),el('div',{class:'sf2-grid'},controls));details.addEventListener('toggle',()=>{settings.settingsOpen=details.open;});return details;}
  function sf2LayerCard(item,index){
    const {region,settings}=item,selected=selectedSf2Layers(),waveRegion=index===1&&settings.pcmMode==='same'?selected[0].region:region,source=index===1?el('select',{},el('option',{value:'same',selected:settings.pcmMode==='same'?'':null},'Same as Layer 1'),el('option',{value:'own',selected:settings.pcmMode!=='same'?'':null},'Different sound')):null;if(source)source.addEventListener('change',()=>{settings.pcmMode=source.value;invalidateSynth();renderSamples();});const card=el('section',{class:'synth-layer'},el('div',{class:'sf2-launcher'},el('h3',{},`Layer ${index+1}: ${region.sampleName||'Sound'}`),index===1?el('button',{onclick:()=>toggleSf2Region(region)},'Remove Layer 2'):null),index===1?sf2Field('Layer 2 Source',source):null,el('div',{class:'actions'},el('button',{onclick:()=>previewSf2Layer(waveRegion,settings,region)},`Preview Layer ${index+1}`),el('button',{onclick:()=>sf2Player.stop(true)},'Stop')));
    card.append(volumeControl(settings,()=>{settings.volumePercent=attenuationCbToGainPercent(region.initialAttenuationCb);settings.volumeCustomized=false;}));
    const controls=[index===1&&settings.pcmMode==='same'?sf2Field('Sample Rate',el('output',{},`${selected[0].settings.sampleRate/1000} kHz`),'Shared with Layer 1'):rateControl(settings),numberControl(settings,'crossfadeMs',0,1000,'Loop Crossfade (ms)'),numberControl(settings,'tuneOffset',-100,100,'Pitch Correction (cents)'),...envelopeControls(settings)];card.append(synthSettingsDetails(settings,`Layer ${index+1} Settings`,controls));return card;
  }
  function sf2Panel(){
    const panel=el('section',{class:'panel sf2-converter'},el('div',{class:'sf2-launcher'},el('h2',{},'SoundFont'),el('button',{onclick:()=>chooseSynthMethod(null)},'Back')),synthFilePicker('SF2 File','.sf2','an .sf2 file',sf2Editor.file?.name,loadSoundFont));
    if(sf2Editor.busy)panel.append(el('p',{class:'sf2-working','aria-live':'polite'},'Processing…'));if(sf2Editor.error)panel.append(el('p',{class:'error',role:'alert'},sf2Editor.error));if(!sf2Editor.sf2)return panel;
    const program=el('select',{},sf2Editor.programs.length>1?el('option',{value:'',selected:sf2Editor.programIndex===null?'':null},'Choose a preset'):null,sf2Editor.programs.map(item=>el('option',{value:item.index,selected:item.index===sf2Editor.programIndex?'':null},item.label)));program.addEventListener('change',()=>{sf2Editor.programIndex=program.value===''?null:Number(program.value);const selected=sf2Editor.programs.find(item=>item.index===sf2Editor.programIndex);if(selected)sf2Editor.name=selected.name;updateSf2Regions(false);renderSamples();});panel.append(sf2Field('Preset',program,`${sf2Editor.sf2.name} · SF2 ${sf2Editor.sf2.version}`));if(sf2Editor.programIndex===null)return panel;
    panel.append(el('details',{class:'sf2-advanced'},el('summary',{},'Sound Matching Settings'),el('div',{class:'sf2-grid'},numberControl(sf2Editor,'key',0,127,'Root Note','Updates the sound choices'),numberControl(sf2Editor,'velocity',1,127,'Reference Velocity','Updates the sound choices'))));
    panel.append(el('h3',{},'Sounds'));if(sf2Editor.regions.length>1)panel.append(el('p',{class:'warning',role:'status'},sf2Editor.regions.length>2?'Choose up to 2. Extra features are ignored.':'Choose 1 or 2. Unsupported features are ignored.'));if(!sf2Editor.regions.length)panel.append(el('p',{class:'error'},'No matching sound.'));else panel.append(el('fieldset',{class:'sf2-candidates'},el('legend',{},'Choose up to 2'),sf2Editor.regions.map(sf2Candidate)));
    const selected=selectedSf2Layers();for(const item of selected)if(item.region.unsupported.length)panel.append(el('p',{class:'warning'},`${item.region.sampleName} — ignored: ${item.region.unsupported.join(', ')}`));selected.forEach((item,index)=>panel.append(sf2LayerCard(item,index)));
    const layerFrames=selected.map((item,index)=>{const shared=index===1&&item.settings.pcmMode==='same',wave=shared?selected[0]:item,rate=shared?selected[0].settings.sampleRate:item.settings.sampleRate,frames=Math.round((wave.region.sustainMode==='loop'?wave.region.loopEnd-wave.region.start:wave.region.end-wave.region.start)*rate/wave.region.sampleRate);return{frames,looped:wave.region.sustainMode==='loop',pcmSourceLayer:shared?0:index};}),estimated=selected.length?estimateKtSynthBytes(sf2Editor.name||'tone',layerFrames):0,gainTooHigh=totalLayerGain(selected.map(item=>item.settings))>512,tooLarge=estimated>KTSYNTH_MAX_BYTES;if(gainTooHigh)panel.append(el('p',{class:'error'},'Combined Layer 1 and Layer 2 volume cannot exceed 200%.'));if(tooLarge)panel.append(el('p',{class:'error'},'The output exceeds 2 MiB. Reduce a sample rate or choose shorter sounds.'));
    const name=el('input',{type:'text',value:sf2Editor.name,maxlength:80,autocomplete:'off'});name.addEventListener('input',()=>{sf2Editor.name=name.value;invalidateSynth();});panel.append(sf2Field('Sound Name',name,'Filename: '+(safeSynthName(sf2Editor.name)||'(not entered)')+'.ktsynth'),el('p',{class:'sf2-size'},`KTS2 · ${selected.length||0} layer${selected.length===1?'':'s'} · ${estimated?Math.ceil(estimated/1024):0} KB`));
    const disabled=!selected.length||!safeSynthName(sf2Editor.name)||sf2Editor.busy||gainTooHigh||tooLarge;panel.append(devicePreviewControl(buildSf2Output,disabled),el('div',{class:'sf2-save-row'},el('button',{class:'primary',disabled:disabled?'':null,onclick:()=>saveSynthOutput(buildSf2Output)},sf2Editor.overwrite?'Overwrite on SD':'Save to SD'),el('button',{disabled:disabled?'':null,onclick:()=>downloadSynthOutput(buildSf2Output)},'Download')));return panel;
  }

  const gainQ8ToPercent = value => Math.max(0,Math.min(200,Number(value)*100/256));
  async function loadKtSynth(file){
    sf2Player.stop(true);sf2Editor={...newSf2Editor(),open:true,method:'ktsynth',file,busy:true};renderSamples();
    try{
      if(!/\.ktsynth$/i.test(file.name))throw new Error('Choose a .ktsynth file.');
      const parsed=parseKtSynth(new Uint8Array(await file.arrayBuffer()));sf2Editor.name=parsed.name;sf2Editor.includeSmpl=parsed.hasSmpl;
      sf2Editor.ktsLayers=parsed.layers.map((layer,index)=>({sourcePcm:layer.pcm,independentPcm:index===1&&layer.pcmSourceLayer===1?layer.pcm:null,sourceSampleRate:layer.sampleRate,sourceStartFrame:layer.startFrame,sourceEndFrame:layer.endFrameExclusive,sourceLoopStart:layer.loopStartFrame,sourceLoopEnd:layer.loopEndFrameExclusive,sustainMode:layer.sustainMode,pcmMode:index===1&&layer.pcmSourceLayer===0?'same':'own',sampleRate:layer.sampleRate,crossfadeMs:layer.sampleRate?layer.loopCrossfadeFrames*1000/layer.sampleRate:0,delayMs:layer.delay100us/10,attackMs:layer.attackMs,holdMs:layer.holdMs,decayMs:layer.decayMs,sustainPercent:q15ToPercent(layer.sustainLevelQ15),releaseMs:layer.releaseMs,tuneOffset:layer.tuneCents,volumePercent:gainQ8ToPercent(layer.defaultGainQ8),volumeCustomized:true,rootNote:layer.rootNote,settingsOpen:false}));
    }catch(err){sf2Editor.error=friendlySynthError(err);}finally{sf2Editor.busy=false;invalidateSynth();renderSamples();}
  }
  function buildImportedKtsLayer(settings,index,built){
    const shared=index===1&&settings.pcmMode==='same',sourcePcm=shared?sf2Editor.ktsLayers[0].sourcePcm:(settings.independentPcm||settings.sourcePcm),sourceRate=shared?sf2Editor.ktsLayers[0].sourceSampleRate:settings.sourceSampleRate,outputRate=shared?built[0].sampleRate:settings.sampleRate,ratio=outputRate/sourceRate,pcm=shared?built[0].pcm:resamplePcm(sourcePcm,sourceRate,outputRate),limit=value=>Math.max(0,Math.min(pcm.length,Math.round(value*ratio))),startFrame=Math.min(pcm.length-1,limit(settings.sourceStartFrame)),endFrameExclusive=Math.max(startFrame+1,limit(settings.sourceEndFrame)),looped=settings.sustainMode===1;
    const loopStartFrame=looped?Math.max(startFrame,Math.min(endFrameExclusive-1,limit(settings.sourceLoopStart))):0,loopEndFrameExclusive=looped?Math.max(loopStartFrame+1,Math.min(endFrameExclusive,limit(settings.sourceLoopEnd))):0,loopLimit=looped?Math.min(65535,Math.floor((loopEndFrameExclusive-loopStartFrame)/4)):0,loopCrossfadeFrames=looped?Math.max(0,Math.min(loopLimit,Math.round(settings.crossfadeMs*outputRate/1000))):0;
    return{pcm,pcmSourceLayer:shared?0:index,sampleRate:outputRate,startFrame,endFrameExclusive,loopStartFrame,loopEndFrameExclusive,loopCrossfadeFrames,sustainMode:looped?1:0,delayMs:settings.delayMs,attackMs:Math.round(settings.attackMs),holdMs:Math.round(settings.holdMs),decayMs:Math.round(settings.decayMs),sustainLevelQ15:percentToQ15(settings.sustainPercent),releaseMs:Math.round(settings.releaseMs),tuneCents:Math.max(-100,Math.min(100,Math.round(settings.tuneOffset||0))),defaultGainQ8:gainPercentToQ8(settings.volumePercent),rootNote:Math.round(settings.rootNote)};
  }
  function buildImportedKtsOutput(){const name=safeSynthName(sf2Editor.name);if(!sf2Editor.ktsLayers.length)throw new Error('Choose a KANTAN Synth file.');if(!name)throw new Error('Enter a sound name.');const layers=[];sf2Editor.ktsLayers.forEach((settings,index)=>layers.push(buildImportedKtsLayer(settings,index,layers)));const bytes=encodeKtSynth(layers,{name},{includeSmpl:sf2Editor.includeSmpl});parseKtSynth(bytes);sf2Editor.output=bytes;return bytes;}
  async function previewImportedKtsLayer(settings){
    try{const index=sf2Editor.ktsLayers.indexOf(settings),built=[];for(let i=0;i<=index;i++)built.push(buildImportedKtsLayer(sf2Editor.ktsLayers[i],i,built));const layer=built[index];await sf2Player.play(layer.pcm,{sampleRate:layer.sampleRate,previewNote:layer.rootNote,rootNote:layer.rootNote,tuneCents:layer.tuneCents,sustainMode:layer.sustainMode===1?'loop':'off',loopStart:layer.loopStartFrame,loopEnd:layer.loopEndFrameExclusive,delayMs:layer.delayMs,attackMs:layer.attackMs,holdMs:layer.holdMs,decayMs:layer.decayMs,sustainLevelQ15:layer.sustainLevelQ15,releaseMs:layer.releaseMs,gainQ8:layer.defaultGainQ8});sf2Editor.error='';}
    catch(err){sf2Editor.error='Could not preview: '+err.message;renderSamples();}
  }
  function importedKtsLayerCard(settings,index){
    const remove=index===1?el('button',{onclick:()=>{sf2Editor.ktsLayers.splice(index,1);invalidateSynth();renderSamples();}},'Remove Layer 2'):null,source=index===1?el('select',{},el('option',{value:'same',selected:settings.pcmMode==='same'?'':null},'Same as Layer 1'),el('option',{value:'own',selected:settings.pcmMode!=='same'?'':null,disabled:settings.independentPcm?null:''},'Different sound')):null;if(source)source.addEventListener('change',()=>{settings.pcmMode=source.value;invalidateSynth();renderSamples();});const card=el('section',{class:'synth-layer'},el('div',{class:'sf2-launcher'},el('h3',{},`Layer ${index+1}`),remove),index===1?sf2Field('Layer 2 Source',source,settings.independentPcm?'':'Shared sound'):null,el('div',{class:'actions'},el('button',{onclick:()=>previewImportedKtsLayer(settings)},`Preview Layer ${index+1}`),el('button',{onclick:()=>sf2Player.stop(true)},'Stop')));
    card.append(volumeControl(settings));
    const controls=[index===1&&settings.pcmMode==='same'?sf2Field('Sample Rate',el('output',{},`${sf2Editor.ktsLayers[0].sampleRate/1000} kHz`),'Shared with Layer 1'):rateControl(settings),numberControl(settings,'rootNote',0,127,'Root Note'),numberControl(settings,'tuneOffset',-100,100,'Pitch Correction (cents)'),...envelopeControls(settings)];if(settings.sustainMode===1)controls.splice(1,0,numberControl(settings,'crossfadeMs',0,1000,'Loop Crossfade (ms)'));
    card.append(synthSettingsDetails(settings,`Layer ${index+1} Settings`,controls));return card;
  }
  function ktsynthPanel(){
    const panel=el('section',{class:'panel sf2-converter'},el('div',{class:'sf2-launcher'},el('h2',{},'Edit Synth'),el('button',{onclick:()=>chooseSynthMethod(null)},'Back')),synthFilePicker('Synth File','.ktsynth','a .ktsynth file',sf2Editor.file?.name,loadKtSynth));
    if(sf2Editor.busy)panel.append(el('p',{class:'sf2-working','aria-live':'polite'},'Processing…'));if(sf2Editor.error)panel.append(el('p',{class:'error',role:'alert'},sf2Editor.error));if(!sf2Editor.ktsLayers.length)return panel;
    sf2Editor.ktsLayers.forEach((layer,index)=>panel.append(importedKtsLayerCard(layer,index)));
    const estimated=estimateKtSynthBytes(sf2Editor.name||'tone',sf2Editor.ktsLayers.map((layer,index)=>({frames:Math.round(layer.sourcePcm.length*layer.sampleRate/layer.sourceSampleRate),looped:layer.sustainMode===1,pcmSourceLayer:index===1&&layer.pcmMode==='same'?0:index})),{includeSmpl:sf2Editor.includeSmpl}),gainTooHigh=totalLayerGain(sf2Editor.ktsLayers)>512,tooLarge=estimated>KTSYNTH_MAX_BYTES;if(gainTooHigh)panel.append(el('p',{class:'error'},'Combined Layer 1 and Layer 2 volume cannot exceed 200%.'));if(tooLarge)panel.append(el('p',{class:'error'},'The output exceeds 2 MiB. Reduce a sample rate.'));
    const name=el('input',{type:'text',value:sf2Editor.name,maxlength:80,autocomplete:'off'});name.addEventListener('input',()=>{sf2Editor.name=name.value;invalidateSynth();});panel.append(sf2Field('Sound Name',name,'Filename: '+(safeSynthName(sf2Editor.name)||'(not entered)')+'.ktsynth'),el('p',{class:'sf2-size'},`KTS2 · ${sf2Editor.ktsLayers.length} layer${sf2Editor.ktsLayers.length===1?'':'s'} · ${Math.ceil(estimated/1024)} KB`));
    const disabled=!safeSynthName(sf2Editor.name)||sf2Editor.busy||gainTooHigh||tooLarge;panel.append(devicePreviewControl(buildImportedKtsOutput,disabled),el('div',{class:'sf2-save-row'},el('button',{class:'primary',disabled:disabled?'':null,onclick:()=>saveSynthOutput(buildImportedKtsOutput)},sf2Editor.overwrite?'Overwrite on SD':'Save to SD'),el('button',{disabled:disabled?'':null,onclick:()=>downloadSynthOutput(buildImportedKtsOutput)},'Download')));return panel;
  }

  async function loadAudioSource(file){
    const layer=sf2Editor.audio;sf2Player.stop(true);layer.file=file;layer.audio=null;layer.pitchConfirmed=false;sf2Editor.busy=true;sf2Editor.error='';if(!sf2Editor.name)sf2Editor.name=safeSynthName(file.name.replace(/\.(wav|mp3)$/i,''));renderSamples();
    try{if(!/\.(wav|mp3)$/i.test(file.name))throw new Error('Choose a WAV or MP3 file.');const audio=await decodeAudioFile(file);if(audio.duration>20)throw new Error(`The audio must be 20 seconds or shorter (currently ${audio.duration.toFixed(1)} seconds).`);layer.audio=audio;layer.pitchSuggestion=audio.suggestion;const suggestion=audio.suggestion;layer.pitchNote=suggestion&&suggestion.note!==undefined&&suggestion.reliable!==false?suggestion.note:60;layer.tuneOffset=suggestion&&suggestion.note!==undefined&&suggestion.reliable!==false?suggestion.tuneCents||0:0;}
    catch(err){sf2Editor.error=err.message;}finally{sf2Editor.busy=false;invalidateSynth();renderSamples();}
  }
  function setPitchPart(layer,part,value){const current=layer.pitchNote,pitchClass=part==='name'?Number(value):current%12,octave=part==='octave'?Number(value):Math.floor(current/12)-1;layer.pitchNote=Math.max(0,Math.min(127,(octave+1)*12+pitchClass));layer.pitchConfirmed=false;invalidateSynth();renderSamples();}
  function pitchControls(layer){const note=layer.pitchNote,names=['C','C♯','D','D♯','E','F','F♯','G','G♯','A','A♯','B'],pitch=el('select',{'aria-label':'Note'},names.map((name,index)=>el('option',{value:index,selected:index===note%12?'':null},name))),octave=el('select',{'aria-label':'Octave'},Array.from({length:11},(_,index)=>index-1).map(value=>el('option',{value,selected:value===Math.floor(note/12)-1?'':null},value)));pitch.addEventListener('change',()=>setPitchPart(layer,'name',pitch.value));octave.addEventListener('change',()=>setPitchPart(layer,'octave',octave.value));return el('div',{class:'pitch-controls'},el('label',{},'Note',pitch),el('label',{},'Octave',octave));}
  function audioSourceCard(layer){
    const card=el('section',{class:'synth-layer'},synthFilePicker('Audio File','.wav,.mp3','WAV or MP3 · max 20 sec',layer.file?.name,loadAudioSource));if(!layer.audio)return card;
    const suggestion=layer.pitchSuggestion,usable=suggestion&&suggestion.note!==undefined&&suggestion.reliable!==false;card.append(el('section',{class:'pitch-confirm'},el('h3',{},'Source Pitch'),usable?el('p',{class:'warning'},`Detected: ${midiNoteName(suggestion.note)} (please confirm) · ${suggestion.source}`):el('p',{class:'warning'},'The pitch could not be detected. Choose the source pitch.'),pitchControls(layer),el('button',{class:layer.pitchConfirmed?'':'primary',onclick:()=>{layer.pitchConfirmed=true;invalidateSynth();renderSamples();}},layer.pitchConfirmed?`✓ Use ${midiNoteName(layer.pitchNote)}`:'Use This Pitch')));
    card.append(el('div',{class:'actions'},el('button',{onclick:()=>sf2Player.play(layer.audio.pcm,{sampleRate:layer.audio.sampleRate,previewNote:layer.pitchNote,rootNote:layer.pitchNote,tuneCents:layer.tuneOffset||0,sustainMode:'off',loopStart:0,loopEnd:0,delayMs:layer.delayMs,attackMs:layer.attackMs,holdMs:layer.holdMs,decayMs:layer.decayMs,sustainLevelQ15:percentToQ15(layer.sustainPercent),releaseMs:layer.releaseMs,gainQ8:gainPercentToQ8(layer.volumePercent)})},'Preview Source Sound'),el('button',{onclick:()=>sf2Player.stop(true)},'Stop')),volumeControl(layer));
    card.append(el('details',{class:'sf2-advanced'},el('summary',{},'Sound Settings'),el('div',{class:'sf2-grid'},rateControl(layer,'Output Sample Rate'),numberControl(layer,'tuneOffset',-100,100,'Pitch Correction (cents)'),...envelopeControls(layer),el('div',{class:'sf2-size'},el('span',{},'Duration'),el('strong',{},layer.audio.duration.toFixed(1)+' sec')))));return card;
  }
  function buildAudioOutput(){const layer=sf2Editor.audio,name=safeSynthName(sf2Editor.name);if(!layer.audio)throw new Error('Choose an audio file.');if(!layer.pitchConfirmed)throw new Error('Confirm the source pitch.');if(!name)throw new Error('Enter a sound name.');const pcm=resamplePcm(layer.audio.pcm,layer.audio.sampleRate,layer.sampleRate),bytes=encodeKtSynth([{pcm,pcmSourceLayer:0,sampleRate:layer.sampleRate,startFrame:0,endFrameExclusive:pcm.length,loopStartFrame:0,loopEndFrameExclusive:0,loopCrossfadeFrames:0,sustainMode:0,delayMs:layer.delayMs,attackMs:layer.attackMs,holdMs:layer.holdMs,decayMs:layer.decayMs,sustainLevelQ15:percentToQ15(layer.sustainPercent),releaseMs:layer.releaseMs,tuneCents:Math.max(-100,Math.min(100,Math.round(layer.tuneOffset||0))),defaultGainQ8:gainPercentToQ8(layer.volumePercent),rootNote:layer.pitchNote}],{name});parseKtSynth(bytes);sf2Editor.output=bytes;return bytes;}
  function audioPanel(){
    const panel=el('section',{class:'panel sf2-converter'},el('div',{class:'sf2-launcher'},el('h2',{},'WAV / MP3'),el('button',{onclick:()=>chooseSynthMethod(null)},'Back')));if(sf2Editor.error)panel.append(el('p',{class:'error',role:'alert'},sf2Editor.error));if(sf2Editor.busy)panel.append(el('p',{class:'sf2-working'},'Analyzing…'));const layer=sf2Editor.audio;panel.append(audioSourceCard(layer));
    const name=el('input',{type:'text',value:sf2Editor.name,maxlength:80,autocomplete:'off'});name.addEventListener('input',()=>{sf2Editor.name=name.value;invalidateSynth();});if(layer.audio)panel.append(sf2Field('Sound Name',name,'Filename: '+(safeSynthName(sf2Editor.name)||'(not entered)')+'.ktsynth'));
    const estimated=layer.audio?estimateKtSynthBytes(sf2Editor.name||'tone',[{frames:Math.round(layer.audio.pcm.length*layer.sampleRate/layer.audio.sampleRate),looped:false}]):0,tooLarge=estimated>KTSYNTH_MAX_BYTES,disabled=!layer.audio||!layer.pitchConfirmed||!safeSynthName(sf2Editor.name)||sf2Editor.busy||tooLarge;if(tooLarge)panel.append(el('p',{class:'error'},'Over 2 MiB. Use a lower rate or shorter sound.'));if(layer.audio)panel.append(el('p',{class:'sf2-size'},`KTS2 · 1 layer · ${Math.ceil(estimated/1024)} KB`),devicePreviewControl(buildAudioOutput,disabled),el('div',{class:'sf2-save-row'},el('button',{class:'primary',disabled:disabled?'':null,onclick:()=>saveSynthOutput(buildAudioOutput)},sf2Editor.overwrite?'Overwrite on SD':'Save to SD'),el('button',{disabled:disabled?'':null,onclick:()=>downloadSynthOutput(buildAudioOutput)},'Download')));return panel;
  }
  function synthConverterPanel(){
    const builder=sf2Editor.method==='audio'?buildAudioOutput:sf2Editor.method==='ktsynth'?buildImportedKtsOutput:buildSf2Output;
    if(sf2Editor.savedPath)return el('section',{class:'panel sf2-converter','aria-live':'polite'},el('h2',{},'Saved to SD'),el('p',{class:'success'},sf2Editor.savedPath),el('p',{},'Ready for Bass, Melody, and Chord.'),el('div',{class:'actions'},el('button',{onclick:()=>downloadSynthOutput(builder)},'Download'),el('button',{class:'primary',onclick:()=>{sf2Editor=newSf2Editor();sf2Editor.open=true;renderSamples();}},'Make Another')));
    if(!sf2Editor.method)return synthMethodPanel();return sf2Editor.method==='audio'?audioPanel():sf2Editor.method==='ktsynth'?ktsynthPanel():sf2Panel();
  }
  function openAudioBeatDialog(file,name,local=null,destination=activeFolder('loops')) {
    const duration = el('dd',{},'—'), bpm = el('dd',{},'—');
    const trimSupported = PREVIEW || state.autoTrimLoop === true;
    const trim = el('input',{type:'checkbox',checked:'',disabled:''});
    const loop = el('dd',{},'—');
    const seconds = ms => ms ? (ms/1000).toFixed(3)+' sec' : '—';
    let rawMs = 0, loopMs = 0;
    const showLength = () => { loop.textContent = trim.checked ? seconds(loopMs) : seconds(rawMs); };
    const feedback = el('div',{class:'audio-feedback',role:'status'});
    const play = el('button',{type:'button',disabled:''},'Preview on Device');
    const cancel = el('button',{type:'button'},'Cancel');
    const assign = el('button',{type:'button',class:'primary',disabled:''},'Assign');
    let source=null, parts=1, index=0, staged=null, bpm100=0, busy=false;
    const slicing = () => !!local || parts!==1 || !!source && rawMs>20000;
    const choices = [1,2,4].map(n=>el('button',{type:'button',disabled:'',onclick:()=>changeRange(n,0)},'1/'+n));
    const sectionLabel=el('span',{},'Section');
    const sections = el('div',{class:'range-options','aria-label':'Section',role:'group'});
    const rangeBox = el('div',{class:'beat-range'},el('span',{},'Loop Range'),
      el('div',{class:'range-options',role:'group','aria-label':'Loop Range'},choices),sectionLabel,sections);
    const notice=el('p',{},'Assign replaces the current Beat and its recorded loop.');
    const chosenRange=()=>source && (trim.checked ? source.trimmed : source.raw);
    const length=()=>source ? (chosenRange().end-chosenRange().start)/48000 : rawMs/1000;
    function drawRange() {
      const secondsTotal=length();
      if (source) {
        const tempo=source.bpm100 || chosenRange().bpm100;
        bpm.textContent=tempo ? String(tempo/100) : '—';
      }
      const valid=beatRange.fits(secondsTotal,parts);
      choices.forEach((button,i)=>{
        const n=1<<i;
        button.disabled=busy || !beatRange.fits(secondsTotal,n);
        button.setAttribute('aria-pressed',String(n===parts));
      });
      sectionLabel.hidden=sections.hidden=parts===1;
      sections.replaceChildren(...Array.from({length:parts},(_,i)=>el('button',{
        type:'button',disabled:busy?'':null,'aria-pressed':String(i===index),
        'aria-label':'Section '+(i+1)+' of '+parts,onclick:()=>changeRange(parts,i)
      },String(i+1))));
      if (slicing()) loop.textContent=seconds(secondsTotal*1000/parts);
      else showLength();
      notice.textContent=slicing() ? 'Assign saves this section as a new WAV on SD and replaces the current Beat and its recorded loop.'
        : 'Assign replaces the current Beat and its recorded loop.';
      assign.disabled=busy || !valid;
      play.disabled=busy || !valid || !supported;
      trim.disabled=busy;
      if (!valid && !busy) feedback.textContent='Choose a section between 0.5 and 20 seconds.';
    }
    async function readSource(){
      if (source) return;
      loading('Reading audio…');
      if (PREVIEW && !local) {
        const pcm=new Int16Array(Math.round(rawMs*48));
        source={pcm,bpm100,raw:{start:0,end:pcm.length},trimmed:{start:0,end:pcm.length}};
      } else {
        if (!local && files.loops.find(item=>item.name===name)?.size>beatRange.BEAT_TRANSFER_LIMIT) {
          throw new Error('File too large to transfer. Use Upload → Open Beat Settings with the original file.');
        }
        const blob=local || await request('/api/sampler/files/loops/'+encodeURIComponent(file.slice(rootFolder('loops').length+1)),
          {cache:'no-store'}).then(r=>r.blob());
        if (closing) return;
        source=await beatRange.decodeBeatSource(blob,bpm100);
      }
      rawMs=source.pcm.length/48;
      duration.textContent=seconds(rawMs);
      bpm.textContent=source.bpm100 ? String(source.bpm100/100) : '—';
    }
    async function discard(){
      if (!staged) return;
      const entry=staged;
      staged=null;
      if (!PREVIEW) {
        try {await request(entry.url,{method:'DELETE',keepalive:true});}
        catch(err){status('Could not remove '+entry.name+'. Check Manage Files.',true);}
      }
    }
    async function changeRange(n,i) {
      if (busy || applying || closing) return;
      busy=true;
      drawRange();
      try {
        if (token) await stop();
        await discard();
        if (n!==1 || local) await readSource();
        if (closing) return;
        parts=beatRange.fits(length(),n) ? n : beatRange.divisions.find(d=>beatRange.fits(length(),d)) || 4;
        index=parts===n ? i : 0;
        feedback.textContent='';
      } catch(err) { feedback.textContent=err.message; }
      finally { busy=false; if(!closing) drawRange(); }
    }
    async function prepareSection(){
      if (!slicing()) return file;
      if (staged) return staged.file;
      loading('Preparing section…');
      const blob=await beatRange.sectionWav(source,trim.checked,parts,index);
      if (closing) return;
      const folder=destination ? destination+'/' : '';
      const uid=Array.from(crypto.getRandomValues(new Uint8Array(4)),n=>n.toString(16).padStart(2,'0')).join('');
      const suffix='-'+(index+1)+'of'+parts+'-'+uid+'.wav';
      let stem=name.replace(/\.[^.]*$/,'').replace(/[.\\/:*?"<>|]/g,'_');
      const bytes=new TextEncoder();
      while(stem && bytes.encode('/sampler/loops/'+folder+stem+suffix).length>=80)
        stem=Array.from(stem).slice(0,-1).join('');
      if (!stem) throw new Error('Choose a shorter folder path.');
      const savedName=stem+suffix, relative=folder+savedName;
      const url='/api/sampler/files/loops/'+encodeURIComponent(relative);
      if (!PREVIEW) await uploadRequest(url+'?createOnly=1',blob,p=>loading('Sending section · '+Math.round(p)+'%'));
      staged={url,name:savedName,file:'/sampler/loops/'+relative,size:blob.size};
      if (closing) { await discard(); return; }
      return staged.file;
    }
    const dialog = el('dialog',{class:'kit-dialog audio-settings','aria-labelledby':'audio-title'},
      el('h2',{id:'audio-title'},'Audio Beat'),el('strong',{},name),
      el('dl',{},el('dt',{},'Duration'),duration,el('dt',{},'BPM'),bpm,
        trimSupported ? [el('dt',{},'Loop Length'),loop] : null),
      rangeBox,trimSupported ? el('label',{class:'trim-loop'},trim,'Auto Trim Loop') : null,
      feedback,play,notice,
      el('div',{class:'actions'},cancel,assign));
    let token = 0, closing = false, applying = false;
    const supported = PREVIEW || state.audioBeatPreview;
    const loading = label => feedback.replaceChildren(el('span',{class:'upload-spinner','aria-hidden':'true'}),label);
    const send = (action,id,path=file) => request('/api/sampler/command',{method:'POST',keepalive:action==='stopBeatPreview',
      headers:{'Content-Type':'application/json'},body:JSON.stringify({action,previewId:id,file:path,autoTrimLoop:trim.checked && !slicing()})});
    async function stop() {
      const id = token;
      token = 0;
      play.disabled = true;
      play.textContent = 'Preview on Device';
      feedback.textContent = '';
      if (id && !PREVIEW) {
        for (let attempt=0;attempt<4;attempt++) {
          try { await send('stopBeatPreview',id); break; }
          catch(err) {
            if (attempt===3) { feedback.textContent='Connection lost. Preview stops automatically.'; break; }
            await sleep(120);
          }
        }
      }
      if (!closing && !applying && !busy) {
        play.disabled = false;
        trim.disabled = false;
        assign.disabled = false;
      }
    }
    async function start(listen) {
      const id = token = previewId = previewId % 0x3fffffff + 1;
      loading(listen ? 'Buffering…' : 'Loading…');
      busy=true;
      if (listen) drawRange();
      play.disabled=assign.disabled=trim.disabled=true;
      try {
        togglePreview(null,null);
        await previewQueue;
        if (token !== id) return;
        if (!listen && local) {
          await readSource();
          if (closing) return;
          parts=beatRange.divisions.find(n=>beatRange.fits(length(),n)) || 4;
          token=0;
          busy=false;
          feedback.textContent='';
          drawRange();
          return;
        }
        const path=listen ? await prepareSection() : file;
        if(token!==id || closing) return;
        if (!PREVIEW) await send(listen?'previewAudioBeat':'inspectAudioBeat',id,path);
        if (token !== id) return;
        if (listen) { play.textContent='Stop'; busy=false; drawRange(); }
        const deadline = Date.now()+15000;
        let playing = false;
        while (token === id) {
          await sleep(playing ? 1000 : PREVIEW ? 300 : 120);
          if (token !== id) return;
          const result = PREVIEW ? {id,state:listen?'playing':'ready',ms:4000,bpm100:12000,loopMs:4000}
            : await request('/api/sampler/state?beatPreview='+id,{cache:'no-store',signal:AbortSignal.timeout(5000)}).then(r=>r.json());
          if (token !== id) return;
          if (result.id!==id || result.state==='buffering') {
            if (playing || Date.now()>deadline) throw new Error('Preview interrupted.');
            continue;
          }
          if (!slicing()) {
            rawMs = result.ms;
            bpm100 = result.bpm100 || 0;
            duration.textContent = seconds(rawMs);
            if (trim.checked && result.loopMs) loopMs = result.loopMs;
            showLength();
            bpm.textContent = bpm100 ? String(bpm100/100) : '—';
          }
          if (!listen && result.state==='length' && !rawMs) {
            throw new Error('Use Upload → Open Beat Settings with the original file.');
          }
          if (!listen && (result.state==='ready' || (result.state==='length' && rawMs>20000))) {
            if (rawMs>20000) {
              await readSource();
              if (closing) return;
              parts=beatRange.divisions.find(n=>beatRange.fits(length(),n)) || 4;
            }
            token=0;
            busy=false;
            feedback.textContent='';
            drawRange();
            return;
          }
          if (result.state!=='playing') throw new Error(({
            length:'Choose a Beat between 0.5 and 20 seconds.',
            memory:'Not enough memory for preview.',io:'Could not read the Beat from SD.',
            invalid:'Unsupported audio file.',idle:'Preview stopped.'
          })[result.state] || 'Preview unavailable.');
          playing=true;
          feedback.textContent=PREVIEW?'Demo · No device audio':
            !slicing() && trimSupported && trim.checked && !result.loopMs ? 'Playing · Checking loop…' : 'Looping on device';
        }
      } catch(err) {
        if (token!==id) return;
        await stop();
        if (listen) await discard();
        busy=false;
        if (listen) drawRange();
        else play.disabled=assign.disabled=trim.disabled=true;
        feedback.textContent=err.message;
      }
    }
    trim.onchange=()=>changeRange(parts,index);
    play.onclick=async()=>{
      if (busy || closing) return;
      if (!token) return start(true);
      busy=true;
      drawRange();
      await stop();
      busy=false;
      drawRange();
    };
    cancel.onclick=()=>dialog.close();
    assign.onclick=async()=>{
      applying=busy=true;
      drawRange();
      assign.disabled=cancel.disabled=play.disabled=trim.disabled=true;
      // loadBeat releases this preview before allocating the assigned Beat.
      token=0;
      play.textContent='Preview on Device';
      loading('Assigning…');
      try {
        const path=await prepareSection();
        if (closing) return;
        // Once loadBeat is submitted the device may reference the file even
        // if the final response is lost. Never delete a possible assignment.
        if (staged) {
          if (PREVIEW) previewFiles.loops.push({name:staged.name,size:staged.size,folder:destination});
          browseFolders.loops=destination;
          staged=null;
        }
        await applyBeatPattern({action:'loadBeat',file:path,autoTrimLoop:trim.checked && !slicing()});
        dialog.close();
      } catch(err) {
        feedback.textContent=err.message;
        applying=busy=false;
        cancel.disabled=false;
        drawRange();
      }
    };
    const leave=()=>{
      if(closing) return;
      closing=true;
      source=null;
      void stop().then(discard);
    };
    window.addEventListener('pagehide',leave);
    dialog.addEventListener('cancel',event=>{if(applying)event.preventDefault();});
    dialog.addEventListener('close',()=>{
      window.removeEventListener('pagehide',leave);
      leave();
      dialog.remove();
    },{once:true});
    document.body.append(dialog);
    dialog.showModal();
    if (supported || local) start(false);
    else {
      feedback.textContent='Update firmware for loop preview.';
      assign.disabled=false;
    }
  }
  function assignBeatPattern(file, name) {
    const device = file.startsWith('pattern:');
    return el('button',{type:'button',class:'primary',disabled:assigningBeatPattern ? '' : null,onclick:()=>{
      if (assigningBeatPattern) return;
      if (/\.(mid|midi)$/i.test(file)) return openMidiBeatDialog(file,name);
      if (!device) return openAudioBeatDialog(file,name);
      if (!confirm('Assign “' + name + '”? This replaces the current Beat, clears its recorded loop and reloads Beat Pad sounds.')) return;
      applyBeatPattern({action:'loadBeat',file}).catch(err=>status(err.message,true));
    }},device ? 'Assign' : 'Settings');
  }
  async function applyBeatPattern(payload) {
    assigningBeatPattern = true;
    renderBeat();
    try {
      togglePreview(null,null);
      await previewQueue;
      if (state.audioBeatPreview) payload.beatRequest = previewId = previewId % 0x3fffffff + 1;
      await command(payload);
    } finally {
      assigningBeatPattern = false;
      renderBeat();
    }
  }
  function openMidiBeatDialog(file,name,local=null) {
    const relative = file.slice(rootFolder('loops').length + 1);
    const folder = relative.slice(0,relative.length-name.length).replace(/\/$/,'');
    const url = '/api/sampler/files/loops/' + encodeURIComponent(relative);
    const demo = PREVIEW && previewFiles.loops.find(e=>e.name===name && (e.folder||'')===folder);
    const canSave = PREVIEW || state.midiFileSettings === true;
    let source, staged, busy=false, saved=false, finish;
    const result = new Promise(resolve=>{finish=resolve;});
    const supported = PREVIEW || state.midiBeatMapping === true;
    const hasRange = PREVIEW || state.midiBeatRange === true;
    const hasArp = hasRange && (PREVIEW || state.midiArpPattern === true);
    const arpParts = ['melody','chord'].map(key=>({
      key, label:key === 'melody' ? 'Melody' : 'Chord',
      control:el('select',{},el('option',{value:''},'Keep current pattern'))
    }));
    const mapping = el('select',{},
      el('option',{value:'0'},'General MIDI'),
      [24,36,48,60].map(note=>el('option',{value:String(note)},'Chromatic · Note ' + note)));
    const bass = el('select',{},
      el('option',{value:'-1'},'Auto (Bass track name or GM instrument)'),
      el('option',{value:'-2'},'None'),
      Array.from({length:16},(_,channel)=>channel).filter(channel=>channel !== 9)
        .map(channel=>el('option',{value:String(channel)},'Channel ' + (channel + 1))));
    const dialog = el('dialog',{class:'kit-dialog','aria-labelledby':'midi-beat-title'});
    const drum = el('select',{},el('option',{value:'-1:-1'},'Auto'));
    const startBar = el('input',{type:'number',min:1,max:65535,step:1,value:1,required:''});
    const bars = el('select',{},[1,2,4].map(count=>
      el('option',{value:count,selected:count === 4 ? '' : null},String(count))));
    const feedback = el('p',{role:'status','aria-live':'polite'});
    let inspecting = hasRange && Boolean(local || !PREVIEW || demo?.midi);
    async function saveMidi(settings) {
      const bytes = writeMidiBeat(source,settings);
      if (new TextEncoder().encode(file).length>=96) throw new Error('Choose a shorter file or folder name.');
      const blob = new File([bytes],name,{type:'audio/midi'});
      stopPreview();
      await previewQueue;
      if (PREVIEW) {
        if (demo && !confirm('Replace “'+name+'” on SD?')) return false;
        await uploadFile('loops',blob,()=>{},false,folder);
      } else {
        if (local) {
          try { await uploadRequest(url+'?createOnly=1',blob,()=>{}); return true; }
          catch(err) { if (!/already exists/i.test(err.message)) throw err; }
        }
        if (!confirm('Replace “'+name+'” on SD?')) return false;
        await uploadRequest(url,blob,()=>{});
      }
      return true;
    }
    function midiSettings() {
      const options = {file,startNote:supported ? Number(mapping.value) : 0,
        bassChannel:supported ? Number(bass.value) : -2};
      if (hasRange) {
        const [drumTrack,drumChannel] = drum.value.split(':').map(Number);
        options.drumTrack = drumTrack;
        options.drumChannel = drumChannel;
        if (hasArp) for (const {key,control} of arpParts) {
          if (control.value) [options[key+'Track'],options[key+'Channel']] = control.value.split(':').map(Number);
        }
        options.startBar = Number(startBar.value);
        options.bars = Number(bars.value);
        if (bass.value.includes(':')) {
          [options.bassTrack,options.bassChannel] = bass.value.split(':').map(Number);
        }
      }
      return options;
    }
    function selectedPartsAreDistinct() {
      if (!hasRange) return true;
      if (bass.value.includes(':') && drum.value === bass.value) {
        feedback.textContent = 'Choose different tracks or channels for Drum and Bass.';
        return false;
      }
      if (hasArp) for (const {label,control} of arpParts) {
        if (control.value && control.value === drum.value) {
          feedback.textContent = label + ' and Drum need different tracks or channels.';
          return false;
        }
      }
      return true;
    }
    const canPreview = PREVIEW || state.midiBeatPreview === true;
    const previewKey = 'midi-beat:' + file;
    const preview = el('button',{type:'button','data-preview-key':previewKey,
      disabled:canPreview && !inspecting ? null : '',onclick:async()=>{
        if ((hasRange && !startBar.reportValidity()) || !selectedPartsAreDistinct()) return;
        feedback.textContent = '';
        if (local && !PREVIEW && !staged) {
          busy = preview.disabled = apply.disabled = cancel.disabled = true;
          feedback.textContent = 'Preparing preview…';
          try {
            const temp = 'preview-'+crypto.getRandomValues(new Uint32Array(2)).join('-')+'.mid';
            const tempUrl = '/api/sampler/files/loops/'+temp;
            await uploadRequest(tempUrl+'?createOnly=1',local,()=>{});
            staged = {url:tempUrl,file:rootFolder('loops')+'/'+temp};
            feedback.textContent = '';
          } catch(err) { feedback.textContent=err.message; return; }
          finally { busy = preview.disabled = apply.disabled = cancel.disabled = false; }
          if (!selectedPartsAreDistinct() || !startBar.reportValidity()) return;
        }
        togglePreview(previewKey,{action:'previewMidiBeat',...midiSettings(),file:staged?.file || file},2000,err=>{
          feedback.textContent = err.message === 'Preview unavailable'
            ? 'Could not preview this MIDI Beat. Stop device playback and check the mapping and Pad sounds.'
            : err.message;
        });
      }},'Preview on Device',el('small',{class:'preview-status'}));
    const stopPreview = ()=>{
      if (activePreview?.key === previewKey) togglePreview(null,null);
    };
    for (const {control} of arpParts) control.addEventListener('change',stopPreview);
    mapping.addEventListener('change',stopPreview);
    bass.addEventListener('change',stopPreview);
    for (const control of [drum,startBar,bars]) control.addEventListener('change',stopPreview);
    const cancel = el('button',{type:'button',onclick:()=>dialog.close()},'Cancel');
    const apply = el('button',{type:'submit',class:'primary',disabled:inspecting ? '' : null},local ? 'Save to SD' : 'Assign');
    const save = !local && canSave && inspecting ? el('button',{type:'submit',disabled:''},'Save Settings') : null;
    const form = el('form',{onsubmit:async event=>{
      event.preventDefault();
      if (busy || assigningBeatPattern || inspecting || !selectedPartsAreDistinct()) return;
      const saving = local || (save && event.submitter===save);
      busy = true;
      if (save) save.disabled=true;
      const settings = midiSettings();
      for (const {control} of arpParts) control.disabled = true;
      drum.disabled = startBar.disabled = bars.disabled = true;
      apply.disabled = cancel.disabled = mapping.disabled = bass.disabled = true;
      preview.disabled = true;
      feedback.textContent = saving ? 'Saving…' : 'Assigning…';
      try {
        if (saving) {
          saved = await saveMidi(settings);
          if (!saved) { feedback.textContent=''; return; }
        } else await applyBeatPattern({action:'loadBeat',...settings});
        dialog.close();
      } catch (err) {
        feedback.textContent = err.message;
      } finally {
        busy=false;
        if (save) save.disabled=false;
        apply.disabled = cancel.disabled = false;
        mapping.disabled = bass.disabled = !supported;
        preview.disabled = !canPreview;
        for (const {control} of arpParts) control.disabled = false;
        drum.disabled = startBar.disabled = bars.disabled = false;
      }
    }},
    hasRange ? el('label',{class:'kit-name'},'Drum Track',drum) : null,
    el('label',{class:'kit-name'},'Drum note mapping',mapping),
    el('label',{class:'kit-name'},'Bass track',bass),
    hasArp ? arpParts.map(({label,control})=>
      el('label',{class:'kit-name'},label + ' arpeggiator · Track / Channel',control)) : null,
    hasArp ? el('small',{},'Import timing, note length and velocity only. Play the pitches on the pads. Preview plays drums and bass only.') : null,
    hasRange ? [el('label',{class:'kit-name'},'Start Bar',startBar),
      el('label',{class:'kit-name'},'Bars',bars),
      el('small',{},'2 or 4 bars recommended. Choose up to 20 seconds at a constant tempo.')] : null,
    el('p',{},local ? 'Save settings with the MIDI file. The current Beat stays unchanged.'
      : PREVIEW || state.midiBassPattern === true
      ? 'This replaces the current Beat. A selected Bass track becomes the Bass pattern. Recorded performances are kept.'
      : 'This replaces the current Beat and clears the current section’s recorded loop.'),
    feedback,el('div',{class:'actions'},preview,cancel,save,apply));
    if (!supported) {
      mapping.disabled = bass.disabled = true;
      bass.value = '-2';
      feedback.textContent = 'Update the device firmware for chromatic mapping and Bass import. This device uses General MIDI.';
    } else if (!canPreview) {
      feedback.textContent = 'Update the device firmware to preview a MIDI Beat.';
    }
    dialog.append(el('h2',{id:'midi-beat-title'},'MIDI Beat Settings'),el('p',{},name),form);
    dialog.addEventListener('cancel',event=>{if (busy || assigningBeatPattern) event.preventDefault();});
    dialog.addEventListener('close',async()=>{
      stopPreview();
      dialog.remove();
      try {
        if (staged) { await previewQueue; await request(staged.url,{method:'DELETE'}); }
        if (saved && !local) { await refresh(); status('Settings saved'); }
      } catch(err) { status(err.message,true); }
      finally { finish(saved); }
    },{once:true});
    document.body.append(dialog);
    dialog.showModal();
    if (inspecting) {
      feedback.textContent = 'Reading MIDI tracks…';
      const input = local || demo?.midi;
      const data = input ? (input.size>512*1024 ? Promise.reject(new Error('Maximum MIDI size is 512 KB.')) : input.arrayBuffer())
                         : request(url,{cache:'no-store'}).then(response=>response.arrayBuffer());
      data
        .then(buffer=>{
          source = inspectMidiBeat(buffer);
          for (const {track,channel,label} of source.choices) {
            const value = track + ':' + channel;
            drum.append(el('option',{value},label));
            bass.append(el('option',{value},label));
            if (hasArp) for (const {control} of arpParts) control.append(el('option',{value},label));
          }
          const opts = source.settings;
          if (opts) {
            const pair = key=>opts[key+'Track']+':'+opts[key+'Channel'];
            drum.value = pair('drum');
            mapping.value = String(opts.startNote);
            bass.value = opts.bassTrack<0 ? String(opts.bassChannel) : pair('bass');
            for (const {key,control} of arpParts) if (opts[key+'Track']>=0) control.value=pair(key);
            startBar.value = opts.startBar;
            bars.value = String(opts.bars);
          }
          feedback.textContent = canSave ? '' : 'Update firmware to load saved settings on the device.';
          inspecting = false;
          if (save) save.disabled=false;
          apply.disabled = false;
          preview.disabled = !canPreview;
        })
        .catch(err=>{feedback.textContent = err.message;});
    }
    return result;
  }
  function beatFilesPanel() {
    const device = activeFolder('loops') === DEVICE_PRESET;
    const manage = !device && managingFiles.pattern;
    const panel = el('div',{class:'panel beat-files'},
      filesHeading('Beat Files','pattern',device),folderPanel('loops'));
    const entries = device ? state.builtinBeatPatterns || [] : files.loops;
    if (!entries.length) {
      panel.append(el('p',{},'No Beat files here.'));
    } else if (manage) {
      panel.append(filePanel('loops'));
    } else {
      const list = el('ul',{class:'file-list beat-choices'});
      for (const entry of entries) {
        const path = device ? entry.file : browserFilePath('loops',entry.name);
        const audio = !device && /\.(wav|mp3)$/i.test(entry.name);
        const type = device ? 'Device pattern' : audio ? 'Audio' : 'MIDI';
        const icon = kitIcon(audio
          ? 'M2 10v4 M6 6v12 M10 3v18 M14 8v8 M18 5v14 M22 10v4'
          : 'M3 6h7 M14 6h4 M7 12h7 M18 12h3 M3 18h3 M11 18h9');
        const label = el('span',{class:'name'},entry.name);
        list.append(el('li',{},el('span',{class:audio?'audio-icon':'pattern-icon',role:'img',
          'aria-label':type,title:type},icon),label,assignBeatPattern(path,entry.name)));
      }
      panel.append(list);
    }
    return panel;
  }
  function renderBeat() {
    const root = $('#beat-view');
    if (!root) return;
    if (draggedSample?.target === 'beat') clearSampleDrag();
    const supported = Array.isArray(state.beat?.pads);
    const assignable = supported && state.beat.format === 'pattern';
    const pattern = beatFilesPanel();
    const assignment = assignable
      ? [assignmentPanel('beat'), sampleLibrary('beat')]
      : el('p',{class:'panel'}, supported
        ? 'Pad assignment is available in Pattern Beat mode. Switch modes on the device to assign samples.'
        : 'Update the device firmware to use Beat pad assignment.');
    const tabs = [
      ['pattern', 'Beat Pattern', pattern],
      ['assignment', 'Pad Assignment', assignment]
    ].map(([key, title, content]) => {
      const panelId = 'beat-' + key + '-panel';
      const tabId = 'beat-' + key + '-tab';
      const panel = el('div',{id:panelId,class:'beat-section-content',role:'tabpanel',
        'aria-labelledby':tabId},content);
      const button = el('button',{id:tabId,type:'button',role:'tab',
        'aria-controls':panelId,onclick:()=>selectBeatTab(key)},title);
      return {key,button,panel};
    });
    function selectBeatTab(next) {
      beatSection = next;
      for (const {key,button,panel} of tabs) {
        const selected = beatSection === key;
        button.setAttribute('aria-selected',String(selected));
        button.tabIndex = selected ? 0 : -1;
        panel.hidden = !selected;
      }
    }
    const tabList = el('div',{class:'beat-tabs',role:'tablist','aria-label':'Beat'},
      tabs.map(({button})=>button));
    tabList.addEventListener('keydown',event=>{
      const index = tabs.findIndex(({button})=>button === event.target);
      if (index < 0) return;
      const last = tabs.length - 1;
      const next = {ArrowLeft:(index + last) % tabs.length,ArrowRight:(index + 1) % tabs.length,
        Home:0,End:last}[event.key];
      if (typeof next !== 'number') return;
      event.preventDefault();
      selectBeatTab(tabs[next].key);
      tabs[next].button.focus();
    });
    selectBeatTab(beatSection);
    root.replaceChildren(tabList,...tabs.map(({panel})=>panel));
    updatePreviewControls(root);
  }
  function renderKit() {
    const root = $('#kit-view');
    if (!root) return;
    root.innerHTML='';
    const tab = $('[data-view="kit-view"]');
    if (tab) tab.hidden = Boolean(state.kit);
    if (!state.kit) root.append(el('div',{class:'panel'},el('h2',{},'Kit package files'),folderPanel('kits'),filePanel('kits')));
  }
  const kitTitle = target => target === 'beat' ? 'Beat Kit' : 'Sample Kit';
  const currentKitFile = target => state.kit[target + 'File'] || '';
  const kitStem = file => file.split('/').pop().replace(/\.(ktkit|json)$/i,'');
  function kitSnapshot(target) {
    const pads = target === 'beat' ? state.beat.pads : state.pads;
    return JSON.stringify([currentKitFile(target),pads]);
  }
  function kitIcon(path) {
    const svg = document.createElementNS('http://www.w3.org/2000/svg','svg');
    svg.setAttribute('viewBox','0 0 24 24');
    svg.setAttribute('aria-hidden','true');
    const line = document.createElementNS(svg.namespaceURI,'path');
    line.setAttribute('d',path);
    svg.append(line);
    return svg;
  }
  function kitToolbar(target) {
    const path = currentKitFile(target);
    const button = (mode,label,icon) => el('button',{type:'button','data-kit-action':mode,
      onclick:()=>openKitDialog(target,mode)},kitIcon(icon),label);
    return el('div',{class:'kit-toolbar'},
      el('span',{class:'kit-current',title:path},kitTitle(target) + ' · ' + (kitStem(path) || 'Unsaved Kit')),
      button('open','Open Kit','M3 7h7l2 2h9l-3 10H3z'),
      target === 'beat' ? el('button',{type:'button',onclick:openWavKitDialog},'Create Kit from WAV') : null,
      button('save','Save','M4 3h13l3 3v15H4z M8 3v6h8V3 M8 21v-8h8v8'),
      button('copy','Save As…','M4 3h13l3 3v15H4z M12 10v8 M8 14h8'));
  }
  function openWavKitDialog() {
    togglePreview(null,null);
    const player = new PreviewPlayer();
    const folder = activeFolder('kits');
    const dialog = el('dialog',{class:'kit-dialog','aria-labelledby':'wav-kit-title'});
    const help = el('p',{id:'wav-kit-help'},
      'Create a Beat Kit from one WAV file that plays up to 12 samples in sequence. ' +
      'Put the sounds in Pad order, starting at Pad 1. Leave at least 0.5 seconds of silence between samples.');
    const helpButton = el('button',{type:'button',class:'wav-kit-help-button',
      'aria-label':'WAV import help','aria-controls':'wav-kit-help','aria-expanded':'true',
      onclick:()=>{
        help.hidden = !help.hidden;
        helpButton.setAttribute('aria-expanded',String(!help.hidden));
      }},'?');
    const close = el('button',{type:'button',onclick:()=>dialog.close()},'Close');
    const feedback = el('p',{role:'status','aria-live':'polite'});
    const input = el('input',{type:'file',accept:'.wav',class:'upload-input',tabindex:'-1'});
    const drop = el('button',{type:'button',class:'upload-dropzone',onclick:()=>input.click()},
      el('strong',{},'Drop WAV here or choose a file'));
    const name = el('input',{type:'text',maxlength:80,autocomplete:'off'});
    const sensitivity = el('select',{},
      el('option',{value:'-60'},'Standard'),
      el('option',{value:'-72'},'Detect quieter sounds'),
      el('option',{value:'-48'},'Ignore background noise'));
    const list = el('ol',{class:'wav-kit-sounds'});
    const summary = el('p',{},'Choose a WAV to preview the Pad assignments.');
    const save = el('button',{type:'button',class:'primary',disabled:''},'Save & Apply Beat Kit');
    const stop = el('button',{type:'button',onclick:()=>player.stop(true)},'Stop preview');
    let pcm;
    let samples = [];
    const padNames = [];
    let soundCount = 0;
    let busy = false;
    let savedFile = '';

    function updateControls() {
      close.disabled = input.disabled = drop.disabled = name.disabled = sensitivity.disabled = busy;
      save.disabled = busy || !soundCount || soundCount > KIT_PAD_COUNT;
      save.textContent = savedFile ? 'Apply Saved Beat Kit' : 'Save & Apply Beat Kit';
      for (const field of list.querySelectorAll('input')) field.disabled = busy || Boolean(savedFile);
    }
    function showSounds() {
      player.stop(true);
      const split = splitKitWav(pcm, Number(sensitivity.value));
      samples = split.samples;
      soundCount = split.count;
      savedFile = '';
      list.replaceChildren(...samples.map(({pcm,shortened}, index)=>{
        const label = 'Pad ' + (index + 1);
        const field = el('input',{type:'text',value:padNames[index] ?? '',
          placeholder:defaultPadSoundName(index),autocomplete:'off','aria-label':label + ' sound name',
          oninput:event=>{padNames[index] = event.currentTarget.value;}});
        const preview = el('button',{type:'button',onclick:async()=>{
          if (busy) return;
          try {
            await player.play(pcm,{sampleRate:KIT_SAMPLE_RATE,previewNote:60,rootNote:60,
              tuneCents:0,releaseMs:20,gainQ8:256});
            if (busy || !dialog.open) player.stop(true);
          } catch(err) { feedback.textContent = err.message; }
        }},'Preview');
        return el('li',{},el('label',{},el('span',{},label + ' · ' +
          (pcm.length / KIT_SAMPLE_RATE).toFixed(2) + ' s' + (shortened ? ' · Faded to 2 s' : '')),
          field),preview);
      }));
      summary.textContent = soundCount > KIT_PAD_COUNT
        ? soundCount + ' sounds found. Adjust detection or use a WAV with up to 12 sounds.'
        : soundCount === 0 ? 'No sounds found. Try a different detection setting.'
        : soundCount + ' of 12 Pads filled.' + (soundCount < KIT_PAD_COUNT ? ' Remaining Pads will be empty.' : '');
      updateControls();
    }
    async function selectWav(file) {
      if (!file || busy) return;
      player.stop(true);
      busy = true;
      pcm = null;
      samples = [];
      padNames.length = 0;
      soundCount = 0;
      savedFile = '';
      list.replaceChildren();
      summary.textContent = '';
      feedback.textContent = 'Analyzing WAV…';
      updateControls();
      try {
        pcm = await decodeKitWav(file);
        name.value = file.name.replace(/\.wav$/i,'').replace(/[\\/:"*?<>|]/g,'_');
        showSounds();
        feedback.textContent = '';
      } catch(err) {
        feedback.textContent = 'Could not read WAV: ' + err.message;
      } finally {
        busy = false;
        updateControls();
      }
    }
    input.addEventListener('change',()=>{selectWav(input.files[0]);input.value='';});
    drop.addEventListener('dragover',event=>{event.preventDefault();drop.classList.add('dragging');});
    drop.addEventListener('dragleave',()=>drop.classList.remove('dragging'));
    drop.addEventListener('drop',event=>{
      event.preventDefault();
      drop.classList.remove('dragging');
      const dropped = event.dataTransfer?.files;
      if (dropped?.length === 1) selectWav(dropped[0]);
      else if (!busy) feedback.textContent = 'Drop one WAV file.';
    });
    sensitivity.addEventListener('change',()=>{if (pcm) showSounds();});
    name.addEventListener('input',()=>{savedFile='';updateControls();});
    save.addEventListener('click',async()=>{
      if (busy || save.disabled) return;
      const stem = name.value.trim().replace(/\.ktkit$/i,'').trim();
      const filename = stem + '.ktkit';
      const relative = folder ? folder + '/' + filename : filename;
      const path = rootFolder('kits') + '/' + relative;
      if (!stem || stem.startsWith('.') || stem.includes('..') || /[\\/:"*?<>|]/.test(stem)
        || new TextEncoder().encode(path).length >= 96) {
        feedback.textContent = 'Choose a valid kit name and a shorter folder path.';
        return;
      }
      const orderedPads = [...state.beat.pads].sort((a,b)=>a.label-b.label);
      if (state.beat.format !== 'pattern' || orderedPads.length !== KIT_PAD_COUNT) {
        feedback.textContent = 'Switch to Pattern Beat mode first.';
        return;
      }
      if (!confirm('Replace the current Beat Pad sounds with ' + stem + '?' +
        (samples.length < KIT_PAD_COUNT ? ' Unfilled Pads will be cleared.' : ''))) return;
      player.stop(true);
      busy = true;
      updateControls();
      try {
        await previewQueue;
        if (savedFile !== path) {
          feedback.textContent = 'Saving Beat Kit…';
          const namedSamples = samples.map((sample,index)=>({
            ...sample,name:padNames[index]?.trim() || defaultPadSoundName(index),
          }));
          const bytes = encodeBeatKit(namedSamples,orderedPads.map(pad=>pad.pad));
          if (PREVIEW) {
            if (previewFiles.kits.some(file=>file.name.toLowerCase() === filename.toLowerCase()
              && (file.folder || '') === folder)) throw new Error('This filename already exists. Choose a new name.');
            const pads = orderedPads.map((pad,index)=>({
              ...previewPad(pad.pad,namedSamples[index]?.name || ''),
              label:pad.label,frames:samples[index]?.pcm.length || 0,sampleRate:KIT_SAMPLE_RATE,
            }));
            previewFiles.kits.push({name:filename,folder,size:bytes.length,kitType:'beat',pads});
          } else {
            const listing = await listFiles('kits',folder);
            if (listing.files.some(file=>file.name.toLowerCase() === filename.toLowerCase())) {
              throw new Error('This filename already exists. Choose a new name.');
            }
            await uploadRequest('/api/sampler/files/kits/' + encodeURIComponent(relative) + '?createOnly=1',
              new Blob([bytes],{type:'application/vnd.instachord.ktkit'}),()=>{});
          }
          savedFile = path;
        }
        feedback.textContent = 'Applying Beat Kit…';
        await command({action:'loadKit',target:'beat',file:path});
        cleanKitSnapshots.beat = kitSnapshot('beat');
        dialog.close();
        status('Beat Kit saved and applied.');
      } catch(err) {
        feedback.textContent = (savedFile ? 'Saved to SD. Could not confirm application: ' : '') + err.message;
      } finally {
        busy = false;
        updateControls();
      }
    });
    dialog.addEventListener('cancel',event=>{if (busy) event.preventDefault();});
    dialog.addEventListener('close',()=>{player.stop(true);dialog.remove();},{once:true});
    dialog.append(el('div',{class:'wav-kit-heading'},
      el('h2',{id:'wav-kit-title'},'Create Kit from WAV'),helpButton),help,
      input,drop,el('div',{class:'row'},el('label',{},'Silence detection',sensitivity)),
      summary,list,el('div',{class:'row'},el('label',{},'Kit name',name)),
      el('p',{class:'folder-path'},folderLabel('kits',folder)),feedback,
      el('div',{class:'actions'},save,stop,close));
    document.body.append(dialog);
    dialog.showModal();
  }
  function openKitDialog(target, action) {
    togglePreview(null,null);
    const path = currentKitFile(target);
    const mode = action === 'save' && !path ? 'copy' : action;
    const node = el('dialog',{class:'kit-dialog','aria-labelledby':'kit-dialog-title'});
    const dialog = {node,target,action,mode,path,busy:false,error:'',name:''};
    kitDialog = dialog;
    node.addEventListener('cancel',event=>{ if (dialog.busy) event.preventDefault(); });
    node.addEventListener('close',()=>{
      if (kitDialog === dialog) kitDialog = null;
      node.remove();
      const view = $(target === 'beat' ? '#beat-view' : '#sample-view');
      view?.querySelector('[data-kit-action="' + action + '"]')?.focus({preventScroll:true});
    });
    document.body.append(node);
    renderKitDialog();
    node.showModal();
  }
  async function applyKitDialog(dialog, file, load) {
    if (dialog.busy) return;
    const {target,mode} = dialog;
    if (load && cleanKitSnapshots[target] !== kitSnapshot(target)
     && !confirm('Open ' + kitStem(file) + '? Unsaved changes to this kit will be replaced.')) return;
    dialog.busy = true;
    dialog.error = '';
    renderKitDialog();
    try {
      await previewQueue;
      await command({action:load ? 'loadKit' : 'saveKit',target,file,overwrite:mode === 'save'});
      cleanKitSnapshots[target] = kitSnapshot(target);
      dialog.node.close();
      status(load ? 'Kit opened.' : 'Kit saved.');
    } catch (err) {
      dialog.error = err.message;
    } finally {
      dialog.busy = false;
      if (kitDialog === dialog && dialog.node.open) renderKitDialog();
    }
  }
  function renderKitDialog() {
    if (!kitDialog) return;
    const dialog = kitDialog;
    const {node,target,mode,busy} = dialog;
    const title = kitTitle(target);
    const heading = el('h2',{id:'kit-dialog-title'},(mode === 'open' ? 'Open ' : 'Save ') + title + (mode === 'copy' ? ' As' : ''));
    const cancel = el('button',{type:'button',disabled:busy ? '' : null,onclick:()=>node.close()},'Cancel');
    if (busy) {
      node.replaceChildren(heading,el('p',{role:'status'},mode === 'open' ? 'Opening kit…' : 'Saving kit…'));
      return;
    }
    const error = dialog.error ? el('p',{class:'error',role:'alert'},dialog.error) : null;
    if (mode === 'open') {
      const matching = files.kits.filter(file=>file.kitType === target);
      const list = el('ul',{class:'file-list'},matching.map(file=>el('li',{},
        el('button',{type:'button',class:'name kit-open-file',onclick:()=>applyKitDialog(dialog,browserFilePath('kits',file.name),true)},kitStem(file.name)))));
      const manage = el('details',{class:'kit-file-management',open:dialog.manage ? '' : null,
        ontoggle:event=>{ if (event.currentTarget.isConnected) dialog.manage = event.currentTarget.open; }},
      el('summary',{},'Manage Kit Files'),filePanel('kits'));
      node.replaceChildren(heading,error,folderPanel('kits'),matching.length ? list
        : el('p',{},'No ' + title + ' files in this folder.'),manage,el('div',{class:'actions'},cancel));
      return;
    }
    const input = mode === 'copy' ? el('input',{type:'text',required:'',maxlength:80,value:dialog.name,
      autocomplete:'off',oninput:event=>{dialog.name = event.target.value;}}) : null;
    const save = el('button',{class:'primary',type:'submit'},mode === 'save' ? 'Overwrite' : 'Save');
    const form = el('form',{onsubmit:event=>{
      event.preventDefault();
      const name = dialog.name.trim().replace(/\.ktkit$/i,'').trim();
      const file = mode === 'save' ? dialog.path : browserFilePath('kits',name + '.ktkit');
      if (input && (!name || name.startsWith('.') || /[\\/:"*?<>|]/.test(name)
       || name.includes('..') || new TextEncoder().encode(file).length >= 96)) {
        dialog.error = 'Choose a valid kit name and a shorter folder path.';
        renderKitDialog();
        node.querySelector('input')?.focus();
        return;
      }
      applyKitDialog(dialog,file,false);
    }},input ? [folderPanel('kits',null),el('label',{class:'kit-name'},'Kit Name',input)]
      : el('p',{},'Overwrite “' + kitStem(dialog.path) + '”?'),
    el('div',{class:'actions'},cancel,save));
    node.replaceChildren(heading,error,form);
  }
  function cleanJsonName(name, fallback='New_Project') {
    const clean = String(name || fallback).replace(/[\\/]/g,'_').trim();
    return (clean || fallback).replace(/\.json$/i,'') + '.json';
  }
  function cleanKitName(name, legacy=false, fallback='New_Kit') {
    const clean = String(name || fallback).replace(/[\\/]/g,'_').trim();
    return (clean || fallback).replace(/\.(ktkit|json)$/i,'') + (legacy ? '.json' : '.ktkit');
  }
  function renderProject() {
    const root = $('#project-view');
    if (!root) return;
    root.innerHTML='';
    root.append(el('div',{class:'panel'},el('h2',{},'Project files'),folderPanel('projects'),filePanel('projects')));
  }
  function renderMusic() {
    const root = $('#music-view');
    if (!root) return;
    root.innerHTML='';
    root.append(el('div',{class:'panel'},
      el('h2',{},'Music files'),
      folderPanel('music'),
      filePanel('music')));
  }
  function folderRootLabel(kind) {
    return {samples:'Samples',loops:'Beat',kits:'Kits',projects:'Projects',music:'Music'}[kind] || kind;
  }
  function folderLabel(kind, path) {
    return 'SD / ' + folderRootLabel(kind) + (path ? ' / ' + path.split('/').join(' / ') : '');
  }
  function folderPanel(kind, accept = {loops:'.wav,.mp3,.mid,.midi',kits:'.ktkit,.json',projects:'.json',music:'.wav,.mp3'}[kind]) {
    const current = activeFolder(kind);
    const isPreset = current === DEVICE_PRESET;
    const options = [];
    if (kind === 'loops' && state.builtinBeatPatterns?.length) {
      options.push(el('option',{value:DEVICE_PRESET,selected:isPreset?'':null},'Device'));
    }
    if (kind === 'samples') options.push(el('option',{value:DEVICE_PRESET,selected:current===DEVICE_PRESET?'':null},'Device Preset'));
    options.push(el('option',{value:'',selected:current===''?'':null},folderLabel(kind,'')));
    for (const path of [...folders[kind]].sort((a,b) => a.localeCompare(b, undefined, {numeric:true}))) {
      options.push(el('option',{value:path,selected:current===path?'':null},folderLabel(kind,path)));
    }
    const choose = el('select', {'aria-label':'Location'}, options);
    choose.addEventListener('change', async () => {
      if (choose.value === DEVICE_PRESET) {
        if (kind === 'loops') managingFiles.pattern = false;
        if (kind === 'samples') managingFiles.sample = managingFiles.beat = false;
      }
      browseFolders[kind] = choose.value;
      await refresh();
    });
    const create = el('button',{type:'button',onclick:async()=>{const name=prompt('Folder name');if(name) await createFolder(kind,current,name);}},'New folder');
    const upload = accept ? el('button',{type:'button',class:'primary folder-upload','aria-haspopup':'dialog',
      onclick:()=>openUploadDialog(kind,accept,isPreset?'':current,isPreset)},
      el('span',{'aria-hidden':'true'},'⤒'),'Upload') : null;
    return el('div',{class:'folder-panel'},el('div',{class:'row folder-picker'},el('label',{},'Location'),choose,isPreset?null:create,upload));
  }
  function filePanel(kind) {
    const fullLabels = kind === 'loops' || kind === 'samples';
    const list = el('ul',{class:fullLabels ? 'file-list file-management' : 'file-list'});
    for (const file of files[kind]) {
      const isAudio = /\.(wav|mp3)$/i.test(file.name);
      const name = fileDisplayLabel(kind,file);
      const path = browserFilePath(kind,file.name);
      const label = kind === 'samples' && isAudio
        ? previewFileLabel(name,path)
        : el('span',{class:'name'},name);
      const download = el('button',{onclick:()=>downloadFile(kind,file.name)},fullLabels?'Download':'↓');
      const rename = el('button',{onclick:async()=>{
        let next=prompt('New file name',file.name);
        if(kind==='projects'&&next!==null)next=cleanJsonName(next);
        if(kind==='kits'&&next!==null)next=cleanKitName(next,/\.json$/i.test(file.name));
        if(!next||next===file.name)return;
        try { await renameFile(kind,file.name,next); status('Renamed to '+next); }
        catch(err) { status('Rename failed: '+err.message,true); }
      }},'Rename');
      const remove = el('button',{class:'danger',onclick:async()=>{if(confirm('Delete '+file.name+'?')) await deleteFile(kind,file.name);}},fullLabels?'Delete':'×');
      list.append(el('li',{},label,el('small',{},Math.ceil(file.size/1024)+' KB'),download,rename,remove));
    }
    return list;
  }
  function openUploadDialog(kind, accept, uploadFolder, fromPreset) {
    let queuedFiles = [];
    let uploading = false;
    const close = el('button',{type:'button',autofocus:'',onclick:()=>dialog.close()},'Close');
    const feedback = el('p',{class:'upload-feedback',role:'status'});
    const dialog = el('dialog',{class:'upload-dialog','aria-labelledby':'upload-dialog-title','aria-describedby':'upload-destination'},
      el('div',{class:'upload-dialog-heading'},el('h2',{id:'upload-dialog-title'},'Upload to SD'),close),
      el('p',{class:'folder-path',id:'upload-destination'},folderLabel(kind,uploadFolder)));
    dialog.addEventListener('cancel',event=>{if(uploading)event.preventDefault();});
    dialog.addEventListener('close',()=>dialog.remove(),{once:true});
    // Android can filter out WAV files when the picker and storage report different MIME types.
    const pickerAccept = (kind === 'samples' || kind === 'loops') && /Android/i.test(navigator.userAgent) ? null : accept;
    const input = el('input',{type:'file',accept:pickerAccept,multiple:'',class:'upload-input'});
    const dropTitle = el('strong',{},'Drop files here');
    const dropDetail = el('span',{},'or click to choose multiple files');
    const dropZone = el('div',{class:'upload-dropzone',role:'button',tabindex:'0'},dropTitle,dropDetail);
    const progressLabel = el('span',{class:'upload-progress-label'},'Preparing upload…');
    const progressValue = el('span',{class:'upload-progress-value'},'0%');
    const progressFill = el('span',{class:'upload-progress-fill'});
    const progress = el('div',{class:'upload-progress',hidden:''},
      el('div',{class:'upload-progress-head'},
        el('span',{class:'upload-spinner','aria-hidden':'true'}),progressLabel,progressValue),
      el('div',{class:'upload-progress-track'},progressFill));
    const showProgress = (percent, saving=false, label='') => {
      progress.hidden=false;
      progress.classList.toggle('saving',saving);
      progressLabel.textContent=label || (saving?'Saving to sampler…':'Uploading files…');
      progressValue.textContent=Math.max(0,Math.min(100,Math.round(percent)))+'%';
      progressFill.style.width=Math.max(2,Math.min(100,percent))+'%';
    };
    const upload = el('button',{class:'primary'},'Upload files');
    const range = el('button',{type:'button',hidden:'',onclick:()=>{
      if(uploading || queuedFiles.length!==1) return;
      const file=queuedFiles[0];
      dialog.close();
      openAudioBeatDialog(null,file.name,file,uploadFolder);
    }},'Open Beat Settings');
    upload.disabled=true;
    const acceptsFile = file => {
      const name=file.name.toLowerCase();
      return accept.split(',').map(rule=>rule.trim().toLowerCase()).filter(Boolean)
        .some(rule=>rule[0]==='.' ? name.endsWith(rule) : file.type===rule);
    };
    const selectFiles = selected => {
      if(uploading)return;
      const supported=[]; const seen=new Set(); let skipped=0;
      for(const file of Array.from(selected||[])) {
        const key=file.name.toLowerCase();
        if(!acceptsFile(file)||seen.has(key)){skipped++;continue;}
        seen.add(key); supported.push(file);
      }
      queuedFiles=supported;
      const audio = kind==='loops' && queuedFiles.length===1 && /\.(wav|mp3)$/i.test(queuedFiles[0].name);
      range.hidden=!audio;
      const oversized=audio && queuedFiles[0].size>beatRange.BEAT_TRANSFER_LIMIT;
      upload.disabled=queuedFiles.length===0 || oversized;
      upload.textContent=queuedFiles.length ? 'Upload '+queuedFiles.length+(queuedFiles.length===1?' file':' files') : 'Upload files';
      if (kind==='loops' && queuedFiles.length===1 && /\.midi?$/i.test(queuedFiles[0].name)) upload.textContent='MIDI Settings';
      dropZone.classList.toggle('has-files',queuedFiles.length>0);
      dropTitle.textContent=queuedFiles.length ? queuedFiles.length+(queuedFiles.length===1?' file selected':' files selected') : 'Drop files here';
      dropDetail.textContent=queuedFiles.length
        ? queuedFiles.slice(0,3).map(file=>file.name).join(', ')+(queuedFiles.length>3?' +'+(queuedFiles.length-3)+' more':'')
        : 'or click to choose multiple files';
      if (oversized) { feedback.textContent='Open Beat Settings to save a shorter section.'; return; }
      feedback.textContent=skipped ? skipped+' unsupported or duplicate '+(skipped===1?'file was':'files were')+' skipped' : '';
    };
    dropZone.addEventListener('click',()=>{if(!uploading)input.click();});
    dropZone.addEventListener('keydown',event=>{
      if(event.key==='Enter'||event.key===' '){event.preventDefault();if(!uploading)input.click();}
    });
    input.addEventListener('change',()=>selectFiles(input.files));
    for(const eventName of ['dragenter','dragover'])dropZone.addEventListener(eventName,event=>{
      event.preventDefault(); event.stopPropagation(); dropZone.classList.add('dragging');
      if(event.dataTransfer)event.dataTransfer.dropEffect='copy';
    });
    for(const eventName of ['dragleave','drop'])dropZone.addEventListener(eventName,event=>{
      event.preventDefault(); event.stopPropagation(); dropZone.classList.remove('dragging');
    });
    dropZone.addEventListener('drop',event=>selectFiles(event.dataTransfer?.files));
    upload.addEventListener('click',async()=>{
      if(uploading||!queuedFiles.length)return;
      uploading=true;
      close.disabled=true;
      feedback.textContent='';
      const batch=[...queuedFiles];
      const totalBytes=batch.reduce((sum,file)=>sum+Math.max(1,file.size),0);
      let completedBytes=0; let succeeded=0; const failures=[];
      upload.disabled=true; input.disabled=true; dropZone.classList.add('disabled'); showProgress(0);
      for(let index=0;index<batch.length;index++) {
        const file=batch[index]; const prefix=(index+1)+' / '+batch.length+' · ';
        try {
          if (kind==='loops' && /\.midi?$/i.test(file.name)) {
            if (!PREVIEW && !state.midiBeatRange) throw new Error('Update firmware for MIDI settings.');
            const path=rootFolder(kind)+'/'+(uploadFolder ? uploadFolder+'/' : '')+file.name;
            const saved=await openMidiBeatDialog(path,file.name,file);
            if (saved) succeeded++;
            completedBytes+=Math.max(1,file.size);
            continue;
          }
          await uploadFile(kind,file,(percent,saving)=>{
            const overall=(completedBytes+Math.max(1,file.size)*Math.max(0,Math.min(100,percent))/100)*100/totalBytes;
            showProgress(overall,saving,prefix+(saving?'Saving ':'Uploading ')+file.name+'…');
          },false,uploadFolder);
          succeeded++;
        } catch(err) { failures.push(file.name+': '+err.message); }
        completedBytes+=Math.max(1,file.size);
      }
      dialog.close();
      if(fromPreset&&succeeded)browseFolders[kind]=uploadFolder;
      try { await refresh(); }
      finally {
        if(failures.length)status('Uploaded '+succeeded+' of '+batch.length+'. '+failures.join(' | '),true);
        else status('Uploaded '+succeeded+(succeeded===1?' file':' files'));
      }
    });
    dialog.append(el('div',{class:'upload-area'},input,dropZone,upload),progress,feedback);
    if(kind==='loops') dialog.append(el('small',{class:'range-upload-hint'},'For long loops, select one WAV or MP3 and open Beat Settings.'),range);
    document.body.append(dialog);
    dialog.showModal();
  }
  async function renameFile(kind, name, next) {
    const relative = activeFolder(kind);
    const oldPath = rootFolder(kind)+'/'+(relative ? relative+'/' : '')+name;
    const newPath = rootFolder(kind)+'/'+(relative ? relative+'/' : '')+next;
    if (PREVIEW) {
      const file = previewFiles[kind].find(entry => entry.name === name && (entry.folder || '') === activeFolder(kind));
      if (file) file.name = next;
      if(kind==='projects'&&previewState.project.file===oldPath)previewState.project.file=newPath;
      await refresh();
      return;
    }
    const path = relative ? relative + '/' + name : name;
    await request('/api/sampler/files/'+kind+'/'+encodeURIComponent(path)+'?to='+encodeURIComponent(relative ? relative + '/' + next : next),{method:'POST'});
    if(kind==='projects')await command({action:'projectRenamed',old:oldPath,file:newPath});
    else if(kind==='kits')await command({action:'kitRenamed',old:oldPath,file:newPath});
    else await refresh();
  }
  async function deleteFile(kind, name) {
    const relative = activeFolder(kind);
    const fullPath = rootFolder(kind)+'/'+(relative ? relative+'/' : '')+name;
    if (PREVIEW) {
      const index = previewFiles[kind].findIndex(file => file.name === name && (file.folder || '') === activeFolder(kind));
      if (index >= 0) previewFiles[kind].splice(index,1);
      if(kind==='projects'&&previewState.project.file===fullPath)previewState.project.file='';
      await refresh();
      return;
    }
    await request('/api/sampler/files/'+kind+'/'+encodeURIComponent(relative ? relative + '/' + name : name),{method:'DELETE'});
    if(kind==='projects'||kind==='kits')await command({action:'documentDeleted',kind,file:fullPath});
    else await refresh();
  }
  function uploadRequest(path,file,onProgress) {
    return new Promise((resolve,reject)=>{
      const xhr=new XMLHttpRequest();
      xhr.open('PUT',API+path);
      xhr.timeout=120000;
      xhr.upload.onprogress=e=>{
        if(e.lengthComputable)onProgress(e.loaded*100/e.total,false);
        if(e.lengthComputable&&e.loaded>=e.total)onProgress(100,true);
      };
      xhr.onload=()=>{
        if(xhr.status>=200&&xhr.status<300){resolve();return;}
        let message=xhr.statusText||'upload failed';
        try{message=JSON.parse(xhr.responseText).error||message;}catch(_){}
        reject(new Error(message));
      };
      xhr.onerror=()=>reject(new Error('connection lost'));
      xhr.ontimeout=()=>reject(new Error('upload timed out'));
      xhr.onabort=()=>reject(new Error('upload cancelled'));
      xhr.send(file);
    });
  }
  async function uploadFile(kind, file, onProgress=()=>{}, refreshAfter=true, uploadFolder=activeFolder(kind)) {
    if (PREVIEW) {
      onProgress(35,false); await sleep(180); onProgress(78,false); await sleep(180); onProgress(100,true); await sleep(220);
      const existing = previewFiles[kind].findIndex(entry => entry.name === file.name && (entry.folder || '') === uploadFolder);
      const entry = {name:file.name, size:file.size, folder:uploadFolder};
      if (kind==='loops' && /\.midi?$/i.test(file.name)) entry.midi=file;
      if (existing >= 0) previewFiles[kind][existing] = entry;
      else previewFiles[kind].push(entry);
      if(refreshAfter)await refresh();
      return;
    }
    status('Uploading '+file.name+'…');
    const path = uploadFolder;
    await uploadRequest('/api/sampler/files/'+kind+'/'+encodeURIComponent(path ? path + '/' + file.name : file.name),file,onProgress);
    if(refreshAfter)await refresh();
  }
  async function downloadFile(kind,name) {
    if (PREVIEW) {
      const a = el('a',{href:URL.createObjectURL(new Blob(['KANTAN Sampler preview file'], {type:'text/plain'})),download:name});
      a.click(); setTimeout(()=>URL.revokeObjectURL(a.href),1000);
      return;
    }
    const path = activeFolder(kind); const blob=await request('/api/sampler/files/'+kind+'/'+encodeURIComponent(path ? path + '/' + name : name)).then(r=>r.blob()); const a=el('a',{href:URL.createObjectURL(blob),download:name}); a.click(); setTimeout(()=>URL.revokeObjectURL(a.href),1000);
  }
  async function createFolder(kind, current, name) {
    if (PREVIEW) {
      const path = current ? current + '/' + name : name;
      if (!previewFolders[kind].includes(path)) previewFolders[kind].push(path);
      await refresh();
      return;
    }
    const query = '?path=' + encodeURIComponent(current) + '&name=' + encodeURIComponent(name);
    await request('/api/sampler/folders/'+kind+query,{method:'POST'});
    await refresh();
  }
  function render() { if(!state)return; renderSamples();renderBeat();renderKit();renderProject();renderMusic(); renderKitDialog(); }
  function setupTabs() {
    // Device firmware and the browser demo supply slightly different HTML shells.
    const logo = el('img',{class:'editor-logo',alt:'KANTAN Sampler',
      src:new URL('./kantan-sampler.png',import.meta.url),width:3000,height:397});
    $('header h1').replaceChildren(logo,el('span',{class:'editor-title'},'File Editor'));
    $('#status').setAttribute('role','status');
    const root = el('section',{id:'library-view',class:'view'});
    $('.tabs').append(el('button',{class:'tab','data-view':root.id},'Library'));
    $('main').append(root);
    document.head.append(el('link',{rel:'stylesheet',href:new URL('./library/view.css?v=131',import.meta.url)}));
    const demoAssets = new Map();
    const fileUrl = (kind,path)=>'/api/sampler/files/'+kind+'/'+encodeURIComponent(path);
    const storage = {
      async list(kind) {
        if (PREVIEW) return {files:previewFiles[kind].filter(f=>!f.folder)};
        return request('/api/sampler/files/'+kind+'?capacity=1').then(r=>r.json());
      },
      async read(kind,path) {
        if (PREVIEW) return demoAssets.get(path);
        const response = await fetch(API+fileUrl(kind,path),{cache:'no-store'});
        if (response.status === 404) return null;
        if (!response.ok) throw new Error('Could not check ' + path);
        return new Uint8Array(await response.arrayBuffer());
      },
      async mkdir(name) {
        if (PREVIEW) return;
        const response = await fetch(API+'/api/sampler/folders/projects?name='+encodeURIComponent(name),{method:'POST'});
        if (!response.ok && response.status !== 409) throw new Error('Could not create the Project folder.');
      },
      async put(kind,{path,bytes,pads,kitType},onProgress) {
        if (!PREVIEW) return uploadRequest(fileUrl(kind,path)+'?createOnly=1',new Blob([bytes]),onProgress);
        if (path.includes('/')) { demoAssets.set(path,bytes); return; }
        const entry = {name:path,folder:'',size:bytes.length};
        if (kitType) entry.kitType = kitType;
        if (pads) {
          const target = kitType === 'beat' ? previewState.beat.pads : previewState.pads;
          entry.pads = target.map(p=>previewPad(p.pad,pads[p.label-1]?.name));
        }
        previewFiles[kind].push(entry);
      }
    };
    let library;
    async function showLibrary() {
      try {
        if (!library) {
          root.replaceChildren();
          const {libraryView} = await import('./library/view.mjs?v=130');
          if (library) return;
          library = libraryView(root,{el,storage,demo:PREVIEW,state:()=>state,
            refresh:kind=>{browseFolders[kind]='';return refresh();}});
        }
        await library.open();
      } catch {
        root.replaceChildren(el('button',{onclick:showLibrary},'Retry loading Library'));
      }
    }
    for (const tab of document.querySelectorAll('.tab')) tab.addEventListener('click',()=>{
      if (!tab.classList.contains('active')) {
        togglePreview(null,null);
        library?.stop();
        sf2Player.stop(true);
      }
      for (const t of document.querySelectorAll('.tab')) t.classList.toggle('active',t===tab);
      for (const v of document.querySelectorAll('.view')) v.classList.toggle('active',v.id===tab.dataset.view);
      if (tab.dataset.view === root.id) showLibrary();
    });
  }
  document.addEventListener('DOMContentLoaded',()=>{setupTabs();$('#refresh').addEventListener('click',refresh);refresh();});
})();
