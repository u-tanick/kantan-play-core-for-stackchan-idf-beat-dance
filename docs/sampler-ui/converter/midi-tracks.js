// Read the note-bearing track/channel pairs used by the firmware SMF importer.
export function midiTrackChoices(buffer, info = {}) {
  const view = new DataView(buffer);
  const size = view.byteLength;
  const fail = () => { throw new Error('Could not read MIDI tracks. Choose a valid MIDI file.'); };
  if (size < 14 || view.getUint32(0) !== 0x4d546864) fail();
  const header = view.getUint32(4);
  if (header < 6 || header > size - 8) fail();
  const division = view.getUint16(12);
  if (view.getUint16(8)>1 || !division || division>=32768) fail();
  Object.assign(info,{division,tempos:[],meters:[],hits:[]});
  const choices = [];
  const decoder = new TextDecoder();
  let track = 0;
  for (let cursor = 8 + header; cursor + 8 <= size;) {
    const type = view.getUint32(cursor);
    let pos = cursor + 8;
    const end = pos + view.getUint32(cursor + 4);
    if (end > size) fail();
    cursor = end;
    if (type !== 0x4d54726b) continue;
    if (!track) info.first = {pos,end};
    let tick = 0;
    let name = '';
    let running = 0;
    const channels = new Set();
    const read = () => {
      if (pos >= end) fail();
      return view.getUint8(pos++);
    };
    const vlq = () => {
      let value = 0;
      for (let i = 0; i < 4; i++) {
        const byte = read();
        value = value * 128 + (byte & 127);
        if (byte < 128) return value;
      }
      fail();
    };
    while (pos < end) {
      tick += vlq();
      if (tick > 0xffffffff) fail();
      let status = read();
      if (status < 128) {
        if (!running) fail();
        status = running;
        pos--;
      }
      if (status === 255 || status === 240 || status === 247) {
        const meta = status === 255 ? read() : -1;
        const length = vlq();
        if (length > end - pos) fail();
        if (meta === 81 && length === 3) {
          const tempo = view.getUint16(pos)*256 + view.getUint8(pos+2);
          if (tempo) info.tempos.push({tick,tempo});
        }
        if (meta === 88 && length === 4 && view.getUint8(pos+1)<=7) {
          const ticks = Math.floor(division*4*view.getUint8(pos)/2**view.getUint8(pos+1));
          if (ticks) info.meters.push({tick,ticks});
        }
        if (meta === 3) name = decoder.decode(new Uint8Array(buffer,pos,Math.min(length,96))).trim();
        pos += length;
        running = 0;
        continue;
      }
      if (status >= 240) fail();
      running = status;
      const command = status >> 4;
      const first = read();
      const second = command === 12 || command === 13 ? 0 : read();
      if (first >= 128 || second >= 128) fail();
      if (command === 9 && second) {
        channels.add(status & 15);
        info.hits.push({tick,track,channel:status & 15,note:first});
      }
    }
    for (const channel of [...channels].sort((a,b)=>a-b)) {
      choices.push({track,channel,label:'Track ' + (track + 1) + (name ? ' · ' + name : '') + ' · Ch ' + (channel + 1)});
    }
    track++;
  }
  if (!track || track !== view.getUint16(10)) fail();
  return choices;
}

// First MTrk, delta 0, FF 7F, length 22, private ID, KTBT, version 1.
// Big-endian fields. Track + 1 and channel + 2 reserve Auto and None.
const beatTag = [0,255,127,22,125,75,84,66,84,1];
const parts = ['drum','bass','melody','chord'];
function validateSettings(settings,choices) {
  const fail = ()=>{throw new Error('Invalid MIDI Beat settings.');};
  if (![0,24,36,48,60].includes(settings.startNote) || ![1,2,4].includes(settings.bars)
    || !Number.isInteger(settings.startBar) || settings.startBar<1 || settings.startBar>65535) fail();
  for (const key of parts) {
    const track = settings[key+'Track'] ?? -1, channel = settings[key+'Channel'] ?? -1;
    if (track === -1) {
      if (key === 'bass' ? !Number.isInteger(channel) || channel < -2 || channel > 15 || channel === 9 : channel !== -1) fail();
    } else if (!choices.some(c=>c.track===track && c.channel===channel)
      || (key!=='drum' && track===settings.drumTrack && channel===settings.drumChannel)) fail();
  }
}

export function inspectMidiBeat(buffer) {
  if (buffer.byteLength > 512*1024) throw new Error('Choose a MIDI file under 512 KB.');
  const info = {};
  const choices = midiTrackChoices(buffer,info);
  const {pos,end} = info.first;
  const bytes = new Uint8Array(buffer,pos,end-pos);
  const result = {buffer,choices,info,settings:null};
  if (!beatTag.every((value,i)=>i===3 || i===9 || bytes[i]===value)) return result;
  if (bytes.length<26 || bytes[3]!==22 || bytes[9]!==1) throw new Error('Unsupported MIDI Beat settings.');
  const view = new DataView(buffer,pos);
  const settings = {startNote:bytes[10],bars:bytes[11],startBar:view.getUint16(12)};
  parts.forEach((key,i)=>{
    settings[key+'Track'] = view.getUint16(14+i*3)-1;
    settings[key+'Channel'] = bytes[16+i*3]-2;
  });
  validateSettings(settings,choices);
  return {...result,settings};
}

// Follow the same meter boundaries and tempo rules as parse_midi_beat_data.
function validateWindow({division,meters,tempos,hits},settings) {
  meters.sort((a,b)=>a.tick-b.tick);
  tempos.sort((a,b)=>a.tick-b.tick);
  let start=0, end=0, ticks=division*4, index=0, tempo=500000;
  for (let bar=1;bar<settings.startBar+settings.bars;bar++) {
    while (meters[index]?.tick<=end) ticks=meters[index++].ticks;
    if (bar===settings.startBar) start=end;
    end=Math.min(end+ticks,meters[index]?.tick ?? Infinity);
  }
  for (const change of tempos) {
    if (change.tick<=start) tempo=change.tempo;
    else if (change.tick<end && tempo!==change.tempo) throw new Error('Choose bars with a constant tempo.');
  }
  if ((end-start)*tempo>20000000*division) throw new Error('Choose fewer bars. Maximum 20 seconds.');
  const active = hits.filter(h=>h.tick>=start && h.tick<end);
  if (!active.length || end>0xffffffff) throw new Error('No notes here. Check Start Bar and Bars.');
  for (const key of ['melody','chord']) {
    if (settings[key+'Track']>=0 && !active.some(h=>h.track===settings[key+'Track'] && h.channel===settings[key+'Channel']))
      throw new Error('No '+key+' notes in these bars.');
  }
}

export function writeMidiBeat(source,settings) {
  validateSettings(settings,source.choices);
  validateWindow(source.info,settings);
  const {pos,end} = source.info.first;
  const original = new Uint8Array(source.buffer);
  const added = source.settings ? 0 : 26;
  if (original.length+added>512*1024) throw new Error('MIDI with settings exceeds 512 KB.');
  const output = new Uint8Array(original.length+added);
  output.set(original.subarray(0,pos));
  output.set(original.subarray(pos+26-added),pos+26);
  const view = new DataView(output.buffer);
  view.setUint32(pos-4,end-pos+added);
  output.set([...beatTag,settings.startNote,settings.bars],pos);
  view.setUint16(pos+12,settings.startBar);
  parts.forEach((key,i)=>{
    view.setUint16(pos+14+i*3,(settings[key+'Track'] ?? -1)+1);
    output[pos+16+i*3]=(settings[key+'Channel'] ?? -1)+2;
  });
  return output;
}
