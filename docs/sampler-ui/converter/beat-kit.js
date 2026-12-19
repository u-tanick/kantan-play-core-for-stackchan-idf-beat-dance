import { audioBufferToMonoPcm } from './audio-input.js?v=104-kts2-layer2';
import { crc32IsoHdlc } from './ktsynth.js?v=104-kts2-layer2';

export const KIT_SAMPLE_RATE = 32000;
export const KIT_PAD_COUNT = 12;
const MAX_FRAMES = KIT_SAMPLE_RATE * 2;
const BLOCK_FRAMES = KIT_SAMPLE_RATE / 100;
const MIN_GAP_BLOCKS = 15;

export async function decodeKitWav(file) {
  if (!/\.wav$/i.test(file.name)) throw new Error('Choose a WAV file.');
  if (file.size > 64 * 1024 * 1024) throw new Error('Choose a WAV file under 64 MiB.');
  const bytes = await file.arrayBuffer();
  const header = new Uint8Array(bytes, 0, Math.min(12, bytes.byteLength));
  const tag = start => String.fromCharCode(...header.subarray(start, start + 4));
  if (tag(0) !== 'RIFF' || tag(8) !== 'WAVE') throw new Error('Choose a valid WAV file.');
  const context = new OfflineAudioContext(1, 1, KIT_SAMPLE_RATE);
  const buffer = await context.decodeAudioData(bytes);
  if (buffer.duration > 120) throw new Error('Choose a WAV up to 2 minutes long.');
  return audioBufferToMonoPcm(buffer);
}

export function splitKitWav(pcm, silenceDb = -60) {
  const threshold = 32768 * 10 ** (silenceDb / 20);
  const regions = [];
  let start = -1;
  let lastSound = 0;
  for (let offset = 0; offset < pcm.length; offset += BLOCK_FRAMES) {
    const end = Math.min(offset + BLOCK_FRAMES, pcm.length);
    let audible = false;
    for (let index = offset; index < end; index++) {
      if (Math.abs(pcm[index]) > threshold) {
        audible = true;
        break;
      }
    }
    if (audible) {
      if (start < 0) start = offset;
      lastSound = end;
    } else if (start >= 0 && end - lastSound >= MIN_GAP_BLOCKS * BLOCK_FRAMES) {
      regions.push([start, lastSound]);
      start = -1;
    }
  }
  if (start >= 0) regions.push([start, lastSound]);

  // Only the first 12 sounds can be auditioned. Count excess regions without
  // allocating a second copy of them.
  const detected = regions.filter(([first, last]) => last - first >= 16);
  const samples = detected.slice(0, KIT_PAD_COUNT).map(([first, last]) => {
    const shortened = last - first > MAX_FRAMES;
    const sample = pcm.slice(first, Math.min(last, first + MAX_FRAMES));
    // Keep the attack intact. Smooth the last block on a regular cut, or
    // fade over 80 ms when the two-second Pad limit cuts an audible tail.
    const fade = Math.min(sample.length, KIT_SAMPLE_RATE * (shortened ? 0.08 : 0.005));
    if (shortened || sample.at(-1) !== 0) {
      for (let i = 0; i < fade; i++) {
        const frame = sample.length - fade + i;
        sample[frame] = Math.round(sample[frame] * (fade - 1 - i) / (fade - 1));
      }
    }
    return {pcm: sample, shortened};
  });
  return {samples, count: detected.length};
}

export function defaultPadSoundName(index) {
  return 'Pad' + String(index + 1).padStart(2, '0');
}

export function encodeBeatKit(samples, padIds) {
  return encodePadKit(samples, padIds, 'beat');
}

export function encodePadKit(samples, padIds, kitType) {
  if (!['sample','beat'].includes(kitType)) throw new Error('Unknown Kit type.');
  const beat = kitType === 'beat';
  if (!samples.length || samples.length > KIT_PAD_COUNT || samples.length > padIds.length
      || new Set(padIds).size !== padIds.length
      || padIds.some(id => !Number.isInteger(id) || id < 0 || id >= KIT_PAD_COUNT)
      || samples.some(({pcm}) => pcm.length < 16 || pcm.length > MAX_FRAMES)) {
    throw new Error('The sounds do not fit the Kit.');
  }
  const encoder = new TextEncoder();
  const pads = samples.map((sample,index)=>{
    const name = sample.name?.trim() || defaultPadSoundName(index);
    // The device stores each Pad name in a 96-byte, null-terminated field.
    if (name.includes('\0') || encoder.encode(name).length >= 96) {
      throw new Error('Shorten the sound name for Pad ' + (index + 1) + '.');
    }
    return {internalPad:padIds[index],assetId:index + 1,name};
  });
  const manifest = encoder.encode(JSON.stringify({
    formatVersion: 1,
    kind: beat ? 'beat-kit' : 'sample-kit',
    [beat ? 'pads' : 'samples']: pads,
  }));
  const headerSize = 36;
  const entrySize = 28;
  const tableSize = samples.length * entrySize;
  const payloadStart = headerSize + manifest.length + tableSize;
  const bytes = new Uint8Array(payloadStart + samples.reduce((total, {pcm}) => total + pcm.byteLength, 0));
  const view = new DataView(bytes.buffer);
  bytes.set([75, 84, 75, 73, 84, 13, 10, 26]);
  view.setUint16(8, 1, true);
  view.setUint16(10, headerSize, true);
  bytes[12] = beat ? 2 : 1;
  view.setUint16(14, samples.length, true);
  view.setUint32(16, manifest.length, true);
  view.setUint32(20, tableSize, true);
  view.setUint32(24, payloadStart, true);
  view.setUint32(28, bytes.length, true);
  bytes.set(manifest, headerSize);
  let offset = payloadStart;
  samples.forEach(({pcm}, index) => {
    const entry = headerSize + manifest.length + index * entrySize;
    pcm.forEach((value, frame) => view.setInt16(offset + frame * 2, value, true));
    view.setUint32(entry, index + 1, true);
    view.setUint32(entry + 4, offset, true);
    view.setUint32(entry + 8, pcm.byteLength, true);
    view.setUint32(entry + 12, crc32IsoHdlc(bytes.subarray(offset, offset + pcm.byteLength)), true);
    view.setUint32(entry + 16, KIT_SAMPLE_RATE, true);
    view.setUint32(entry + 20, pcm.length, true);
    view.setUint16(entry + 24, 1, true); // Mono PCM16
    offset += pcm.byteLength;
  });
  view.setUint32(32, crc32IsoHdlc(bytes.subarray(headerSize)), true);
  return bytes;
}
