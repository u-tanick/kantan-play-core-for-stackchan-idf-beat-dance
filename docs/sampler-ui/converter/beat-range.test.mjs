import {test} from 'node:test';
import assert from 'node:assert/strict';
import {bounds,divisions,fits,sectionWav,trimRange} from './beat-range.js';

test('Default to the longest section within device limits',()=>{
  for (const [seconds,expected] of [[0.49,undefined],[0.5,1],[20,1],[20.01,2],[40,2],[40.01,4],[80,4],[80.01,undefined]]) {
    assert.equal(divisions.find(d=>fits(seconds,d)),expected);
  }
  const range={start:10,end:240015};
  const cuts=divisions.map((_,i)=>bounds(range,4,i));
  assert.equal(cuts[0].start,10);
  assert.equal(cuts[0].end,cuts[1].start);
  assert.equal(bounds(range,4,3).end,range.end);
  assert.throws(()=>bounds(range,4,4));
});

test('Trim before dividing, retain original PCM and write only the selected mono section',async()=>{
  const pcm=new Int16Array(32*48000+1920);
  let seed=448;
  for(let i=0;i<16*48000;i++){
    seed=(seed*1664525+1013904223)>>>0;
    pcm[480+i]=pcm[480+i+16*48000]=(seed>>>16)-32768;
  }
  const raw={start:0,end:pcm.length};
  const trimmed=trimRange(pcm,12000);
  assert.equal(trimmed.end-trimmed.start,32*48000);
  assert.deepEqual(trimRange(pcm,11700),raw);
  const original=pcm.slice();
  const src={pcm,raw,trimmed,bpm100:12000};
  const wav=await sectionWav(src,true,4,3);
  const dv=new DataView(await wav.arrayBuffer());
  assert.equal(dv.getUint32(24,true),48000);
  assert.equal(dv.getUint32(72,true),8*48000*2);
  assert.equal(dv.getFloat32(64,true),120);
  assert.equal(dv.getInt16(76,true),pcm[trimmed.start+24*48000]);
  assert.equal(dv.getInt16(wav.size-2,true),dv.getInt16(76,true));
  assert.deepEqual(pcm,original);
  const full=await sectionWav(src,false,2,1);
  assert.equal(full.size,76+pcm.length);
  assert.equal(new DataView(await full.arrayBuffer()).getInt16(76,true),pcm[pcm.length/2]);
});

test('Quiet edges and beat correlation recover a changing arrangement before splitting',async()=>{
  const pcm=new Int16Array(384000+3000);
  let seed=16;
  for(let i=0;i<384000;i++){
    seed=(1664525*seed+1013904223)>>>0;
    pcm[1800+i]=((seed>>>16)-32768)/8+(i%24000<2400?16000:0);
  }
  const raw={start:0,end:pcm.length}, trimmed=trimRange(pcm);
  assert.deepEqual(trimmed,{start:1788,end:385788,bpm100:12000});
  assert.deepEqual(bounds(trimmed,2,1),{start:193788,end:385788});
  assert.deepEqual(trimRange(pcm,12700),raw);
  const src={pcm,trimmed,raw,bpm100:0};
  const wav=await sectionWav(src,true,2,1);
  assert.equal(new DataView(await wav.arrayBuffer()).getFloat32(64,true),120);
  for(let i=0;i<384000;i++){
    seed=(1664525*seed+1013904223)>>>0;
    pcm[1800+i]=seed>>>16;
  }
  assert.deepEqual(trimRange(pcm),raw);
});
