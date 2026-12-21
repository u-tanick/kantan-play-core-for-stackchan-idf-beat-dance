import {readFileSync} from 'node:fs';
import {runInNewContext} from 'node:vm';
import {test} from 'node:test';
import assert from 'node:assert/strict';

const ui = file => readFileSync(new URL('../docs/sampler-ui/'+file, import.meta.url),'utf8');
const app = ui('app.js');
const dialogSource = app.slice(app.indexOf('  function openMidiBeatDialog('),app.indexOf('  function renderBeat()'));
const tracks = ui('converter/midi-tracks.js').replaceAll('export function','function');

async function dialog(enabled) {
  const nodes = [], sent = [];
  const el = (tag,attrs,...children) => {
    const items = children.flat().filter(Boolean);
    const node = {tag,attrs,items,value:String(attrs.value ?? items[0]?.value ?? ''),
      append(...more){items.push(...more);}, addEventListener(){},showModal(){},close(){},reportValidity:()=>true};
    nodes.push(node);
    return node;
  };
  // Equal track names must still identify two distinct track/channel pairs.
  const chunk = [77,84,114,107,0,0,0,13,0,255,3,1,65,0,145,60,90,0,255,47,0];
  const buffer = Uint8Array.from([77,84,104,100,0,0,0,6,0,1,0,2,0,96,...chunk,...chunk]).buffer;
  runInNewContext(tracks+'\n'+dialogSource+'\nopenMidiBeatDialog("/sampler/loops/a.mid","a.mid");',{
    el,TextDecoder,PREVIEW:false,assigningBeatPattern:false,activePreview:null,
    state:{midiBeatRange:true,midiBeatMapping:true,midiBeatPreview:true,midiArpPattern:enabled},
    document:{body:{append(){}}},rootFolder:()=>'/sampler/loops',request:async()=>({arrayBuffer:()=>buffer}),
    togglePreview:(_,payload)=>sent.push(payload),applyBeatPattern:async payload=>sent.push(payload)
  });
  await new Promise(resolve=>setImmediate(resolve));
  return {sent,labels:nodes.filter(n=>n.tag==='label'),
    preview:nodes.find(n=>n.attrs['data-preview-key']).attrs.onclick,
    apply:()=>nodes.find(n=>n.tag==='form').attrs.onsubmit({preventDefault(){}})};
}

test('Melody and Chord track/channel choices match in Preview and Assign',async()=>{
  const {sent,labels,preview,apply} = await dialog(true);
  const [melody,chord]=labels.filter(n=>n.items[0].includes('arpeggiator')).map(n=>n.items[1]);
  assert.deepEqual(melody.items.map(n=>n.items[0]),['Keep current pattern','Track 1 · A · Ch 2','Track 2 · A · Ch 2']);
  preview();
  assert(!('melodyTrack' in sent[0]) && !('chordChannel' in sent[0]));
  melody.value='0:1';
  chord.value='1:1';
  const drum=labels[0].items[1];
  drum.value='1:1';
  preview();
  assert.equal(sent.length,1);
  drum.value='-1:-1';
  preview();
  await apply();
  assert.equal(sent.length,3);
  for(const part of sent.slice(1)){
    assert.deepEqual([part.melodyTrack,part.melodyChannel,part.chordTrack,part.chordChannel],[0,1,1,1]);
  }
  assert.deepEqual({...sent[1],action:'loadBeat'},{...sent[2]});
});

test('Older device receives no arpeggiator fields',async()=>{
  const {sent,labels,apply}=await dialog(false);
  assert(!labels.some(n=>n.items[0].includes('arpeggiator')));
  await apply();
  assert(!Object.keys(sent[0]).some(key=>/^(melody|chord)/.test(key)));
});

test('Local MIDI preview uses temporary storage and cleans up on save or cancel',async()=>{
  for (const save of [false,true]) {
    const nodes=[],requests=[];
    const el=(tag,attrs,...children)=>{
      const items=children.flat().filter(Boolean);
      const node={tag,attrs,items,value:String(attrs.value ?? items[0]?.value ?? ''),
        append(...more){items.push(...more);},addEventListener(key,fn){this[key+'Handler']=fn;},
        showModal(){},close(){this.closeHandler();},remove(){},reportValidity:()=>true};
      nodes.push(node);
      return node;
    };
    const file=new File([Uint8Array.from([77,84,104,100,0,0,0,6,0,0,0,1,0,96,
      77,84,114,107,0,0,0,8,0,153,36,90,0,255,47,0])],'a.mid');
    const result=runInNewContext(tracks+'\n'+dialogSource+'\nopenMidiBeatDialog("/sampler/loops/set/a.mid","a.mid",file);',{
      el,file,File,crypto,TextDecoder,TextEncoder,PREVIEW:false,assigningBeatPattern:false,activePreview:null,
      state:{midiBeatRange:true,midiBeatMapping:true,midiBeatPreview:true,midiArpPattern:true,midiFileSettings:true},
      document:{body:{append(){}}},rootFolder:()=>'/sampler/loops',previewQueue:Promise.resolve(),
      request:async(url,opts)=>requests.push([opts.method,url]),
      uploadRequest:async(url,body)=>requests.push(['PUT',url,body.size]),
      togglePreview:(_,payload)=>requests.push(['preview',payload.file])
    });
    await new Promise(resolve=>setImmediate(resolve));
    await nodes.find(n=>n.attrs['data-preview-key']).attrs.onclick();
    if (save) await nodes.find(n=>n.tag==='form').attrs.onsubmit({preventDefault(){}});
    else nodes.find(n=>n.tag==='dialog').close();
    assert.equal(await result,save);
    const temp=requests[0][1].split('?')[0];
    assert.match(temp,/\/preview-\d+-\d+\.mid$/);
    assert.deepEqual(requests[0],['PUT',temp+'?createOnly=1',file.size]);
    assert.deepEqual(requests[1],['preview',temp.slice(4).replace('/files','')]);
    if (save) assert.deepEqual(requests[2],['PUT','/api/sampler/files/loops/set%2Fa.mid?createOnly=1',file.size+26]);
    assert.deepEqual(requests.at(-1),['DELETE',temp]);
    assert.equal(requests.length,save ? 4 : 3);
  }
});
