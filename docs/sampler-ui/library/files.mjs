import {crc32IsoHdlc} from '../converter/ktsynth.js?v=104-kts2-layer2';
import {encodePadKit, KIT_SAMPLE_RATE} from '../converter/beat-kit.js?v=130-kit-types';
import {resamplePcm} from '../converter/audio.js?v=104-kts2-layer2';

export const types = {samples:'Sample', loops:'Beat', sampleKit:'Sample Kit', beatKit:'Beat Kit', projects:'Project'};
const formats = {samples:/\.(wav|mp3|ktsynth)$/i, loops:/\.(wav|mp3|mid|midi)$/i,
  kits:/\.ktkit$/i, projects:/\.json$/i};
const limits = {samples:3200*1024, loops:1600*1024, kits:7*1024*1024, projects:128*1024};
const padOrder = [8,9,10,11,4,5,6,7,0,1,2,3];

export function catalog(entries) {
  const byName = new Map();
  for (const entry of entries) {
    const key = entry.file.toLowerCase();
    const kind = entry.kind || 'samples';
    if (!Object.hasOwn(formats,kind) || !formats[kind].test(key) ||
        !/^[a-z0-9][a-z0-9 _-]{0,56}\.[a-z0-9]+$/i.test(entry.file) ||
        byName.has(key) || !entry.title || !entry.tag) throw new Error('Invalid library entry.');
    if (kind === 'kits' && !['sample','beat'].includes(entry.kitType)) {
      throw new Error('Missing Kit type.');
    }
    const category = kind === 'kits' ? entry.kitType+'Kit' : kind;
    byName.set(key,{...entry,kind,category});
  }
  return Array.from(byName.values(),item=>{
    if (item.kind === 'projects' && item.assets) {
      if (!Array.isArray(item.assets) || item.assets.length > 32 || item.sounds ||
          !Number.isInteger(item.size) || item.size <= 0 || item.size > limits.projects ||
          !Number.isInteger(item.crc)) throw new Error('Invalid Project.');
      const names = new Set();
      let total = item.size;
      for (const asset of item.assets) {
        const key = asset.file.toLowerCase();
        if (!/^[a-z0-9][a-z0-9 _-]{0,42}\.(wav|ktsynth)$/i.test(asset.file) ||
            names.has(key) || !Number.isInteger(asset.size) || asset.size <= 0 ||
            asset.size > (key.endsWith('.wav') ? limits.samples : 2*1024*1024) ||
            !Number.isInteger(asset.crc)) throw new Error('Invalid Project asset.');
        names.add(key);
        total += asset.size;
      }
      if (total > 16*1024*1024) throw new Error('Project too large.');
      return {...item,total};
    }
    if (!item.sounds) {
      if (!Number.isInteger(item.size) || item.size <= 0 || item.size > limits[item.kind] ||
          !Number.isInteger(item.crc) || item.kind === 'projects') throw new Error('Invalid file details.');
      return item;
    }
    const sounds = item.sounds.map(file=>byName.get(file.toLowerCase()));
    if (!['kits','projects'].includes(item.kind) || !sounds.length || sounds.length > 12 ||
        sounds.some(sound=>sound?.kind !== 'samples' || !/\.wav$/i.test(sound.file) ||
          !sound.frames || !sound.rate || sound.frames > sound.rate*2)) throw new Error('Invalid Pad sources.');
    return {...item,sounds,size:sounds.reduce((sum,s)=>sum+s.size,0)};
  });
}

export function sourceUrl(sound) {
  return new URL('../../Sample_Sound/' + sound.file.split('/').map(encodeURIComponent).join('/'),import.meta.url);
}

async function readSource(sound) {
  const response = await fetch(sourceUrl(sound),{signal:AbortSignal.timeout(30000)});
  if (!response.ok) throw new Error('Download failed: ' + sound.file);
  const bytes = new Uint8Array(await response.arrayBuffer());
  if (bytes.length !== sound.size || crc32IsoHdlc(bytes) !== sound.crc) {
    throw new Error('File verification failed: ' + sound.file);
  }
  return bytes;
}

// The starter packs use the same mono PCM16 WAVs as the individual effects.
function readPcm(sound, bytes) {
  const view = new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength);
  if (bytes.length === 44 + 2*sound.frames && view.getUint16(20,true) === 1 &&
      view.getUint16(22,true) === 1 && view.getUint16(34,true) === 16 &&
      view.getUint32(24,true) === sound.rate && view.getUint32(36,false) === 0x64617461) {
    return new Int16Array(bytes.buffer,bytes.byteOffset+44,sound.frames);
  }
  throw new Error('Unsupported pack source: ' + sound.file);
}

async function prepareProject(item,read) {
  const doc = JSON.parse(new TextDecoder('utf-8',{fatal:true}).decode(await read(item)));
  if (doc.kind !== 'project' || doc.version !== 11 || doc.resume || doc.music?.file) {
    throw new Error('Use a version 11 Project without external Music.');
  }
  const directory = item.file.slice(0,-5)+'_assets';
  const root = '/sampler/projects/'+directory;
  const expected = new Set(item.assets.map(a=>a.file));
  const populated = [...(doc.samples || []),...(doc.beat?.pads || [])];
  if (populated.some(p=>!p.file) || (doc.beat?.format === 'audio' && !doc.loop?.background?.file)) {
    throw new Error('Missing Project audio.');
  }
  const parts = [...populated,doc.loop?.background,
    doc.synth?.melody,doc.synth?.bass,doc.synth?.chord];
  const used = new Set();
  for (const part of parts) {
    if (!part?.file || part.file.startsWith('builtin:')) continue;
    const filename = part.file.split('/').pop();
    if (!expected.has(filename) || !doc.assets || part.file !== doc.assets+'/'+filename ||
        new TextEncoder().encode(root+'/'+filename).length >= 96) {
      throw new Error('Invalid Project reference: '+filename);
    }
    used.add(filename);
    part.file = root+'/'+filename;
  }
  if (used.size !== expected.size) throw new Error('Unreferenced Project audio.');
  if (used.size) doc.assets = root;
  else delete doc.assets;
  const bytes = new TextEncoder().encode(JSON.stringify(doc));
  if (bytes.length > limits.projects) throw new Error('Project metadata too large.');
  const files = [];
  for (const asset of item.assets) {
    const path = directory+'/'+asset.file;
    files.push({path,bytes:await read({...asset,file:path})});
  }
  files.push({path:item.file,bytes});
  return files;
}

export async function prepare(item, read = readSource) {
  if (item.assets) return prepareProject(item,read);
  if (!item.sounds) {
    const bytes = await read(item);
    if (item.kind === 'kits' && bytes[12] !== (item.kitType === 'beat' ? 2 : 1)) {
      throw new Error('Kit type does not match the catalog.');
    }
    return [{path:item.file,bytes,kitType:item.kitType}];
  }
  const assets = [];
  const pads = [];
  const directory = item.file.slice(0,-5) + '_assets';
  const root = '/sampler/projects/' + directory;
  for (const [i,sound] of item.sounds.entries()) {
    const bytes = await read(sound);
    const pcm = readPcm(sound,bytes);
    if (item.kind === 'kits') {
      pads.push({name:sound.title,pcm:resamplePcm(pcm,sound.rate,KIT_SAMPLE_RATE)});
    } else {
      const file = 'pad' + (i+1) + '.wav';
      assets.push({path:directory+'/'+file,bytes});
      pads.push({internalPad:padOrder[i],name:sound.title,file:root+'/'+file});
    }
  }
  if (item.kind === 'kits') {
    const bytes = encodePadKit(pads,padOrder.slice(0,pads.length),item.kitType);
    return [{path:item.file,bytes,pads,kitType:item.kitType}];
  }
  const project = {kind:'project',version:11,resume:false,assets:root,samples:pads,
    beat:{format:'none'},loop:{lengthMs:4000,events:[]}};
  assets.push({path:item.file,bytes:new TextEncoder().encode(JSON.stringify(project))});
  return assets;
}

export async function install(item, files, storage, progress) {
  const listing = await storage.list(item.kind);
  if (listing.files.some(f=>f.name.toLowerCase() === item.file.toLowerCase())) {
    throw new Error(item.file + ' already exists. Rename it on SD to keep both.');
  }
  const pending = [];
  for (const file of files) {
    if (file.path.includes('/')) {
      const existing = await storage.read(item.kind,file.path);
      if (existing) {
        if (existing.length !== file.bytes.length || !existing.every((v,i)=>v === file.bytes[i])) {
          throw new Error('Different audio already exists: ' + file.path);
        }
        continue;
      }
    }
    pending.push(file);
  }
  const total = pending.reduce((sum,file)=>sum+file.bytes.length,0);
  if (listing.freeBytes >= 0 && listing.freeBytes < total) throw new Error('Not enough space on SD.');
  if (pending.some(file=>file.path.includes('/'))) await storage.mkdir(files[0].path.split('/')[0]);
  let done = 0;
  // Commit the visible Project JSON last. Retries reuse only byte-identical assets.
  for (const file of pending) {
    await storage.put(item.kind,file,percent=>progress((done+file.bytes.length*percent/100)/total));
    done += file.bytes.length;
    progress(done/total);
  }
}
