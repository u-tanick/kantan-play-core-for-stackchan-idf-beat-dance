import * as beatRange from '../docs/sampler-ui/converter/beat-range.js';
import {readFileSync} from 'node:fs';
import {runInNewContext} from 'node:vm';
import assert from 'node:assert/strict';
import {test} from 'node:test';

const js = readFileSync(new URL('../docs/sampler-ui/app.js',import.meta.url),'utf8');
const source = js.slice(js.indexOf('  function openAudioBeatDialog('),js.indexOf('  function assignBeatPattern('));
for (const finish of ['Stop','Cancel','Assign','pagehide','Trim off']) {
  test('Audio Beat Settings · '+finish,async()=>{
    const nodes=[],actions=[];
    const el=(tag,attrs,...contents)=>{
      const node={tag,setAttribute(){},checked:attrs.checked!==undefined,textContent:contents[0],replaceChildren(){},showModal(){},remove(){},
        addEventListener(key,fn){this[key+'Handler']=fn;},close(){this.closeHandler();}};
      nodes.push(node);
      return node;
    };
    const window={addEventListener(key,fn){this[key]=fn;},removeEventListener(){}};
    let current, polls=0;
    const request=async (path,options)=>{
      if(options.method==='POST'){
        current=JSON.parse(options.body);
        actions.push(current.action);
        return;
      }
      assert.equal(path,'/api/sampler/state?beatPreview='+current.previewId);
      const state=current.action==='inspectAudioBeat'?'ready':++polls===1?'buffering':'playing';
      return {json:()=>({id:current.previewId,state,ms:8500,bpm100:12050,loopMs:state==="playing"?8480:0})};
    };
    runInNewContext(source+'\nopenAudioBeatDialog("/sampler/loops/test.wav","test.wav")',{
      beatRange,activeFolder:()=>'',el,window,document:{body:{append(){}}},state:{audioBeatPreview:true,autoTrimLoop:true},request,
      AbortSignal,previewId:10,PREVIEW:false,togglePreview(){},previewQueue:Promise.resolve(),
      sleep:ms=>ms===1000?new Promise(()=>{}):Promise.resolve(),
      applyBeatPattern:async command=>{current=command;actions.push(command.action);}
    });
    const tick=()=>new Promise(resolve=>setImmediate(resolve));
    await tick();
    const [play,cancel,assign]=nodes.filter(n=>n.tag==='button');
    assert.equal(play.disabled,false);
    assert.deepEqual(nodes.filter(n=>n.tag==='dd').map(n=>n.textContent),['8.500 sec','120.5','—']);
    const trim=nodes.find(n=>n.tag==='input');
    assert.equal(trim.checked,true);
    play.onclick();await tick();
    assert.equal(current.autoTrimLoop,true);
    assert.equal(nodes.filter(n=>n.tag==='dd')[2].textContent,'8.480 sec');
    if(finish==='Trim off'){
      trim.checked=false;
      await trim.onchange();
      assert.equal(nodes.filter(n=>n.tag==='dd')[2].textContent,'8.500 sec');
      assert.equal(actions.at(-1),'stopBeatPreview');
      await assign.onclick();
      assert.equal(current.autoTrimLoop,false);
      return;
    }
    assert.equal(play.textContent,'Stop');
    assert.equal(polls,2);
    if(finish==='pagehide')window.pagehide();
    else ({Stop:play,Cancel:cancel,Assign:assign})[finish].onclick();
    await tick();
    assert.deepEqual(actions,['inspectAudioBeat','previewAudioBeat',finish==='Assign'?'loadBeat':'stopBeatPreview']);
  });
}

for (const finish of ['Cancel','Assign','Select another section']) {
  test('SD excerpt · '+finish,async()=>{
    const nodes=[],removed=[],uploads=[],sent=[];
    const el=(tag,attrs,...items)=>{
      const node={tag,attrs,items,checked:attrs.checked!==undefined,textContent:items[0],
        replaceChildren(...children){this.items=children;},setAttribute(k,v){attrs[k]=v;},
        addEventListener(key,fn){this[key+'Handler']=fn;},showModal(){},remove(){},close(){this.closeHandler();}};
      nodes.push(node);
      return node;
    };
    const request=async (url,options)=>{
      if(options.method==='DELETE') return removed.push(url);
      if(options.method==='POST') return sent.push(JSON.parse(options.body));
      if(url.startsWith('/api/sampler/files/loops/'))return {blob:()=>new Blob()};
      const current=sent.at(-1);
      const inspecting=current.action==='inspectAudioBeat';
      return {json:()=>({id:current.previewId,state:inspecting?'length':'playing',ms:inspecting?32000:16000,bpm100:0})};
    };
    const range={start:0,end:32*48000};
    const pcm=new Int16Array(range.end);
    pcm[16*48000]=1000;
    const ctx={
      beatRange:{...beatRange,decodeBeatSource:async()=>({pcm,raw:range,trimmed:range,bpm100:0})},
      files:{loops:[]},rootFolder:()=>'/sampler/loops',activeFolder:()=>'Drums',browseFolders:{},el,TextEncoder,crypto,
      window:{addEventListener(){},removeEventListener(){}},document:{body:{append(){}}},
      state:{audioBeatPreview:true,autoTrimLoop:true},request,AbortSignal,previewId:20,
      PREVIEW:false,togglePreview(){},previewQueue:Promise.resolve(),
      sleep:ms=>ms===1000?new Promise(()=>{}):Promise.resolve(),
      uploadRequest:async(url,blob)=>uploads.push({url,blob}),
      applyBeatPattern:async command=>sent.push(command)
    };
    runInNewContext(source+'\nopenAudioBeatDialog("/sampler/loops/Drums/test.mp3","test.mp3")',ctx);
    const tick=()=>new Promise(resolve=>setImmediate(resolve));
    await tick();
    const [play,cancel,assign]=nodes.filter(n=>n.tag==='button');
    const button=label=>nodes.find(n=>n.tag==='button' && n.textContent===label);
    assert.equal(button('1/1').disabled,true);
    assert.equal(button('1/2').attrs['aria-pressed'],'true');
    await nodes.find(n=>n.attrs['aria-label']==='Section').items[1].attrs.onclick();
    play.onclick();await tick();
    const preview=sent.at(-1);
    assert.equal(preview.action,'previewAudioBeat');
    assert.equal(preview.autoTrimLoop,false);
    assert.match(preview.file,/Drums\/test-2of2-.*\.wav$/);
    assert.match(uploads[0].url,/createOnly=1$/);
    assert.equal(new DataView(await uploads[0].blob.arrayBuffer()).getInt16(44,true),1000);
    if(finish==='Assign'){
      await assign.onclick();
      assert.equal(sent.at(-1).file,preview.file);
      assert.equal(sent.at(-1).action,'loadBeat');
      assert.equal(sent.at(-1).autoTrimLoop,false);
      assert.equal(removed.length,0);
    } else {
      if(finish==='Cancel') cancel.onclick();
      else await button('1/4').attrs.onclick();
      await tick();
      assert.deepEqual(removed,[uploads[0].url.split('?')[0]]);
    }
    assert.equal(uploads.length,1);
  });
}
