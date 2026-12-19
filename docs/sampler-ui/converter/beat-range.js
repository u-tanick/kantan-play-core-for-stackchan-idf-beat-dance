// Audio Beat excerpts are ordinary SD WAVs, readable by existing firmware.
export const BEAT_TRANSFER_LIMIT = 1600 * 1024;
export const divisions = [1,2,4];
const rate = 48000;

export function fits(seconds, parts) {
  return divisions.includes(parts) && seconds/parts >= 0.5 && seconds/parts <= 20;
}

export function bounds(range, parts, index) {
  if (!Number.isInteger(index) || index<0 || index>=parts ||
      !fits((range.end-range.start)/rate,parts)) throw new Error('Choose a section between 0.5 and 20 seconds.');
  const edge = i => range.start + Math.round((range.end-range.start)*i/parts);
  return {start:edge(index), end:edge(index+1)};
}

// Same repeated-phrase and quiet-edge checks as sampler_beat_trim.hpp.
// Run once on the complete source, never on individual sections.
export function trimRange(pcm,bpm100=0) {
  const n=pcm.length, original={start:0,end:n};
  if(n<rate/2) return original;
  const budget=Math.min(Math.floor(n/100),rate/10);
  const low=Math.ceil((n-budget)/2), high=Math.floor(n/2);
  const margin=budget+rate/500, span=low-2*margin;
  function score(lag,probes,begin=margin,count=span) {
    const step=Math.max(1,Math.floor(count/probes));
    let dot=0,energy=0;
    for(let i=begin;i<begin+count;i+=step) {
      const a=Math.trunc(pcm[i]/8),b=Math.trunc(pcm[i+lag]/8);
      dot+=a*b;
      energy+=a*a+b*b;
    }
    return energy>probes*512 ? 2*dot/energy : 0;
  }
  const grid=gridRange(pcm,bpm100,score);
  if(grid.end-grid.start!==n) return grid;
  let best=0,lag=high;
  for(let d=high;d>=low;d-=4) {
    const s=score(d,160);
    if(s>best){best=s;lag=d;}
  }
  const center=lag;
  best=0;
  for(let d=Math.max(low,center-5);d<=Math.min(high,center+5);d++) {
    const s=score(d,2048);
    if(s>best){best=s;lag=d;}
  }
  if(best<0.78 || best-score(high,2048)<0.08) return original;
  for(let q=0;q<4;q++) {
    if(score(lag,384,margin+Math.floor(span*q/4),Math.floor(span/4))<0.60) return original;
  }
  let length=2*lag;
  if(bpm100) {
    const unit=rate*6000;
    const tagged=Math.round(Math.round(length*bpm100/unit)*unit/bpm100);
    if(Math.abs(tagged-length)>rate/500) return original;
    length=tagged;
  }
  const excess=n-length;
  if(length<rate/2 || excess<rate/500 || excess>budget) return original;
  let head=0,tail=0;
  while(head<excess && Math.abs(pcm[head])<512) head++;
  while(tail<excess && Math.abs(pcm[n-1-tail])<512) tail++;
  if(head+tail+rate/1000<excess) return original;
  const start=Math.max(0,head-rate/4000);
  return {start,end:start+length};
}

// Keep this detector in sync with beat_trim::grid_range. Silence alone is
// insufficient evidence: the decoded signal must support the proposed grid.
function gridRange(pcm,tag,score) {
  const n=pcm.length, original={start:0,end:n};
  const budget=Math.min(Math.floor(n/100),rate/10);
  let head=0,tail=0;
  while(head<=budget && Math.abs(pcm[head])<512) head++;
  while(tail<=budget && Math.abs(pcm[n-1-tail])<512) tail++;
  if(head+tail<rate/500 || head+tail>budget+rate/250) return original;
  const active=n-head-tail, bar=rate*24000;
  let bars=1,bpm=tag;
  if(tag) {
    bars=Math.round(active*tag/bar);
    if(!bars) return original;
  } else {
    while(bars<64 && bar*bars<active*8000) bars*=2;
    bpm=Math.round(bar*bars/(100*active))*100;
    if(bpm<8000 || bpm>16000) return original;
  }
  const length=Math.round(bar*bars/bpm);
  if(length<rate/2 || length>n-rate/500 || length<n-budget ||
     length+rate/2000<active || length>active+rate/250) return original;
  const start=Math.min(n-length,Math.max(0,head-rate/4000));
  if(n-start-length>tail+rate/2000) return original;
  const delta=rate*3/100;
  for(let beats=1;beats<=bars*2;beats*=2) {
    const lag=Math.round(rate*6000*beats/bpm);
    const corr=d=>score(d,4096,head+delta,active-lag-delta*2);
    const peak=corr(lag);
    if(peak>=0.32 && peak>Math.max(corr(lag-delta),corr(lag+delta))+0.18)
      return {start,end:start+length,bpm100:bpm};
  }
  return original;
}

function tempoTag(bytes) {
  const view=new DataView(bytes);
  const text=(offset,n)=>String.fromCharCode(...new Uint8Array(bytes,offset,n));
  const valid=v=>v>=20 && v<=480 ? Math.round(v*100) : 0;
  if(bytes.byteLength<12) return 0;
  if(text(0,4)==='RIFF') {
    for(let i=12;i+8<=bytes.byteLength;) {
      const size=view.getUint32(i+4,true);
      if(i+8+size>bytes.byteLength) break;
      if(text(i,4)==='acid' && size>=24) return valid(view.getFloat32(i+28,true));
      i+=8+size+(size%2);
    }
  } else if(text(0,3)==='ID3' && [3,4].includes(view.getUint8(3))) {
    const sync=i=>[0,1,2,3].reduce((v,k)=>v*128+(view.getUint8(i+k)&127),0);
    const end=Math.min(10+sync(6),bytes.byteLength);
    for(let i=10;i+10<=end;) {
      const size=view.getUint8(3)===4 ? sync(i+4) : view.getUint32(i+4);
      if(!size || i+10+size>end) break;
      if(text(i,4)==='TBPM' && size<=64) return valid(parseFloat(text(i+11,size-1).replace(/[\0ÿþ]/g,'')));
      i+=10+size;
    }
  }
  return 0;
}

export async function decodeBeatSource(blob,bpm100=0) {
  if(blob.size>64*1024*1024) throw new Error('Choose a file under 64 MB.');
  const bytes=await blob.arrayBuffer();
  bpm100 ||= tempoTag(bytes);
  const buffer=await new OfflineAudioContext(1,1,rate).decodeAudioData(bytes);
  if(buffer.duration<0.5 || buffer.duration>80.1) throw new Error('Choose a loop between 0.5 and 80 seconds.');
  const pcm=new Int16Array(buffer.length);
  const l=buffer.getChannelData(0), r=buffer.numberOfChannels>1 ? buffer.getChannelData(1) : l;
  for(let i=0;i<pcm.length;i++) pcm[i]=Math.max(-32768,Math.min(32767,Math.round((l[i]+r[i])*16384)));
  return {pcm,bpm100,raw:{start:0,end:pcm.length},trimmed:trimRange(pcm,bpm100)};
}

export async function sectionWav(source,trim,parts,index) {
  const {pcm}=source;
  const range=trim ? source.trimmed : source.raw;
  const bpm100=source.bpm100 || range.bpm100 || 0;
  const {start,end}=bounds(range,parts,index);
  let samples=pcm.slice(start,end);
  if(trim && (parts>1 || range.end-range.start!==pcm.length)) {
    // Blend into the pre-roll without shortening the selected beat.
    const fade=rate/500;
    for(let i=0;i<fade;i++){
      const at=samples.length-fade+i;
      samples[at]=Math.trunc((samples[at]*(fade-i-1)+pcm[Math.max(0,start-fade+1+i)]*(i+1))/fade);
    }
  }
  // The device accepts up to 1600 KiB per Beat. Downsample only when needed.
  const header=bpm100 ? 76 : 44;
  let hz=rate;
  if(header+samples.byteLength>BEAT_TRANSFER_LIMIT) {
    hz=32000;
    const ctx=new OfflineAudioContext(1,Math.round(samples.length*hz/rate),hz);
    const src=ctx.createBufferSource();
    src.buffer=ctx.createBuffer(1,samples.length,rate);
    const channel=src.buffer.getChannelData(0);
    for(let i=0;i<samples.length;i++) channel[i]=samples[i]/32768;
    src.connect(ctx.destination);
    src.start();
    const rendered=await ctx.startRendering();
    samples=Int16Array.from(rendered.getChannelData(0),x=>Math.max(-32768,Math.min(32767,Math.round(x*32768))));
  }
  const data=new ArrayBuffer(header+samples.byteLength), v=new DataView(data);
  const tag=(at,s)=>new Uint8Array(data,at,4).set(new TextEncoder().encode(s));
  const u32=(at,x)=>v.setUint32(at,x,true), u16=(at,x)=>v.setUint16(at,x,true);
  tag(0,'RIFF'); u32(4,data.byteLength-8); tag(8,'WAVE'); tag(12,'fmt ');
  u32(16,16);u16(20,1);u16(22,1);u32(24,hz);u32(28,hz*2);u16(32,2);u16(34,16);
  if(bpm100){tag(36,'acid');u32(40,24);v.setFloat32(64,bpm100/100,true);}
  tag(header-8,'data');u32(header-4,samples.byteLength);
  for(let i=0;i<samples.length;i++)v.setInt16(header+i*2,samples[i],true);
  return new Blob([data],{type:'audio/wav'});
}
