import assert from 'node:assert/strict';
import { test } from 'node:test';
import { splitKitWav, encodeBeatKit, defaultPadSoundName, KIT_SAMPLE_RATE as rate } from './beat-kit.js';
import { crc32IsoHdlc } from './ktsynth.js';

test('splits at silence, keeps quiet hits in order, and fades a long sound to zero', () => {
  const pcm = new Int16Array(rate * 5);
  pcm.fill(5000, rate / 2, rate * 3);
  pcm.fill(-100, rate * 3.5, rate * 3.6);
  pcm.fill(8000, rate * 4.1, rate * 4.2);
  const {samples,count} = splitKitWav(pcm);
  assert.equal(count, 3);
  assert.deepEqual(samples.map(({pcm}) => pcm[0]), [5000, -100, 8000]);
  assert.equal(samples[0].shortened, true);
  assert.equal(samples[0].pcm.length, rate * 2);
  assert.equal(samples[0].pcm.at(-2560), 5000);
  assert.ok(samples[0].pcm.at(-1280) > 2000 && samples[0].pcm.at(-1280) < 3000);
  assert.equal(samples[0].pcm.at(-1), 0);
  assert.equal(samples[1].shortened, false);
});

test('reports extra sounds and silent input without enabling an invalid kit', () => {
  const pcm = new Int16Array(rate * 8);
  assert.equal(splitKitWav(pcm).count, 0);
  for (let index = 0; index < 13; index++) pcm[index * rate / 2] = 500;
  const split = splitKitWav(pcm);
  assert.equal(split.count, 13);
  assert.equal(split.samples.length, 12);
  assert.throws(() => encodeBeatKit([], []));
  assert.throws(() => encodeBeatKit(split.samples, Array(12).fill(0)));
});

test('encodes a Beat Kit v1 with Pad IDs, little-endian PCM and valid CRCs', () => {
  const samples = [new Int16Array(16).fill(-300), new Int16Array(32).fill(650)];
  const bytes = encodeBeatKit([
    {pcm:samples[0],name:' キック '}, {pcm:samples[1],name:'  '},
  ], [8,9]);
  const view = new DataView(bytes.buffer);
  const u32 = offset => view.getUint32(offset,true);
  const end = 36 + u32(16);
  assert.deepEqual([...bytes.subarray(0,8)], [75,84,75,73,84,13,10,26]);
  assert.equal(bytes[12], 2);
  assert.equal(u32(20), 56);
  assert.equal(u32(24), end + 56);
  assert.equal(u32(28), bytes.length);
  assert.equal(u32(32), crc32IsoHdlc(bytes.subarray(36)));
  const manifest = JSON.parse(new TextDecoder().decode(bytes.subarray(36,end)));
  assert.equal(manifest.kind, 'beat-kit');
  assert.deepEqual(manifest.pads.map(pad=>pad.internalPad), [8,9]);
  assert.deepEqual(manifest.pads.map(pad=>pad.name), ['キック','Pad02']);
  samples.forEach((pcm,index)=>{
    const entry = end + 28 * index;
    const offset = u32(entry + 4);
    assert.equal(u32(entry + 8), pcm.byteLength);
    assert.equal(u32(entry + 16), rate);
    assert.equal(view.getInt16(offset,true), pcm[0]);
    assert.equal(u32(entry + 12), crc32IsoHdlc(bytes.subarray(offset,offset + pcm.byteLength)));
  });
});

test('default names use the visible Pad order from Pad01 through Pad12', () => {
  assert.equal(defaultPadSoundName(0), 'Pad01');
  assert.equal(defaultPadSoundName(8), 'Pad09');
  assert.equal(defaultPadSoundName(9), 'Pad10');
  assert.equal(defaultPadSoundName(11), 'Pad12');
});

test('rejects names that exceed the device field after UTF-8 encoding', () => {
  const pcm = new Int16Array(16);
  assert.doesNotThrow(()=>encodeBeatKit([{pcm,name:'音'.repeat(31)}],[8]));
  assert.throws(()=>encodeBeatKit([{pcm,name:'音'.repeat(32)}],[8]), /Pad 1/);
});
