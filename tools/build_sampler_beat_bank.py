"""Generate the sampler's public-domain arrangements. See sampler_beat_sources.md.
Run with --check for reproducibility, --export DIR to write the 32 four-track, two-bar SMFs.
"""
import argparse
import csv
import re
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APP = (ROOT / 'main/sampler/sampler_app.cpp').read_text()
HEADER = ROOT / 'main/sampler/sampler_beat_bank.inc'
GM = [36, 40, 37, 39, 41, 43, 45, 42, 70, 49, 51, 46]
PPQ = 96
BAR = 4 * PPQ
# Scale reductions in semitones, transposed to the device's C2 bass reference.
# B: BWV 846, first half of each bar (repeated twice in the score).
# M: K.545/I, bar 1, left hand. V: op.67/I first two calls.
B1 = (0, 4, 7, 12, 16, 7, 12, 16)
B2 = (0, 2, 9, 14, 17, 9, 14, 17)
B3 = (-1, 2, 7, 14, 17, 7, 14, 17)
M = (0, 7, 4, 7)
V1, V2 = (7, 7, 7, 3), (5, 5, 5, 2)
# Sixteenth indices for the Habanera ostinato (Bizet) and Beethoven pickup.
H = (0, 3, 4, 6)
V = (2, 4, 6, 8)
# Route the attacks of the prelude to kit voices, doubling accented voices.
# K S R C L T U h p X r o = kick/snare/rim/clap/low/mid/high/hat/shaker/crash/ride/open.
# Each string is one bar. The second bar varies orchestration, not the SMF meter.
# Names are the non-Viral slots in the device catalogue.
SPECS = {
# name: bpm, bass source, bass attack mapping, gate %, swing ticks, percussion reductions
    'DEEP HOUSE': (119,'B12','off',78,3,'K---K---K---K--- --o---o---o---o- ----C-------C--- h--ph--ph--ph--p'),
    'TECH HOUSE': (126,'M','hab',43,2,'K---K---K---K--- ----C-------C--- --o---o---o---o- -p-h--pT-p-h--pL'),
    'EUROBEAT': (154,'M','eighth',71,0,'K---K---K---K--- ----S-------S--- h-o-h-o-h-o-h-o- X------T-------U'),
    'TECHNO': (133,'V','calls',54,0,'K---K---K---K--- h-h-h-h-h-h-h-h- ---L--T----L--T- ----R-------C---'),
    'ACID': (130,'B13','sixteenth',65,0,'K---K---K---K--- --o---o---o---o- ----C-------C--- h--hh--hh--hh--h'),
    'TRANCE': (138,'B12','rolling',78,0,'K---K---K---K--- h-o-h-o-h-o-h-o- ----C-------C--- ---p---p---p---p'),
    'BIG ROOM': (128,'V','double',70,0,'K---K---K---K--- ----C-------C--- --o---o---o---o- X-------L-------'),
    'UK GARAGE': (132,'M','broken',55,5,'K------K--K----- ----S-------S--- h-oh-h-ph-oh-h-p ---R-----R-----R'),
    'DRUM & BASS': (174,'B13','half',92,0,'K---------K----K ----S--R----S--- h-h-h-h-h-h-h-h- ---p-----p---p--'),
    'LO-FI': ( 86,'M','half',84,6,'K------K--K----- ----S-------S--- h-h-h-h-h-h-h-h- ---R---------R--'),
    'TRAP': (144,'V','calls',96,0,'K-----K----K--K- --------C------- h-h-h-h-h-h-hhhh ----p-------p---'),
    'DUBSTEP': (140,'V','slow',92,0,'K---------K----- --------S------- h---h---h---h--- ------o-------o-'),
    'JERSEY CLUB': (138,'M','bounce',57,0,'K---K---K-K-K--- ----C-------C--- --h---h---h---h- ---R---R-------R'),
    'PHONK': (150,'V','shift',65,1,'K---K---K---K--- --------S------- h-h-h-h-h-h-h-hh --r-r-r-r-------'),
    'BAILE FUNK': (130,'M','hab',62,0,'K--L--K-K--L--K- --T--U----T--U-- ----C-------C--- h--ph-p-h--ph-p-'),
    'CITY POP': (108,'B12','broken',72,2,'K-----K---K--K-- ----S-------S--- hhhhhohhhhhhohhh ---p-------p----'),
    'SHUFFLE': (116,'M','eighth',64,16,'K-------K------- ----S-------S--- h-h-h-h-h-h-h-h- ------L-------T-'),
    'JAZZ SWING': (148,'B13','walk',92,16,'K-------K------- r---r-r-r---r-r- ----h-------h--- -------R-----R--'),
    'REGGAETON': ( 94,'M','hab',83,0,'K---K---K---K--- ---S--S----S--S- h-h-h-h-h-h-h-h- --p-------p-----'),
    'BOSSA NOVA': (128,'M','bossa',76,0,'K-----K-K-----K- R-----R-----R--- h-h-h-h-h-h-h-h- ----p-------p---'),
    'AMAPIANO': (112,'B12','late',62,4,'K---K---K---K--- ---L--L----T--L- hphphphphphphphp ----R-------R---'),
    'ARABIAN': (104,'V','double',52,0,'L-T---T-L---T--- --R---R-----R--- h-p-h-p-h-p-h-p- K-------K-------'),
    'MATSURI': (124,'M','eighth',45,10,'L-L-L-L-L-L-L-L- K-----K-K-----K- ----T-------T-U- --r---r---r---r-'),
}
assert len(SPECS) == 23

def arrange(name):
    bpm, source, mode, gate, swing, voices = SPECS[name]
    events, bass = [], []
    for bar in range(2):
        def at(i):
            return bar * BAR + i * 24 + (swing if i % 4 == 2 and swing > 8 else
                                       swing if i % 2 and swing <= 8 else 0)
        phrase = {'B12': (B1,B2), 'B13': (B1,B3), 'M': (M,M), 'V': (V1,V2)}[source][bar]
        # Augment, thin, displace or repeat the original attacks.
        starts = {
            'off': (2,6,10,14), 'hab': H + tuple(i+8 for i in H),
            'eighth': range(0,16,2), 'sixteenth':range(16),
            'calls': V, 'double': (1,2,3,4,9,10,11,12),
            'shift': (0,2,4,6),'slow': (0,4,8,12),
            'rolling': [i for i in range(16) if i%4],
            'broken': (0,3,6,7,10,12,14,15), 'half': (0,6,8,14),
            'bounce': (0,4,8,10,12), 'walk': (0,4,8,12),
            'bossa': (0,6,8,14), 'late': (3,6,11,14)
        }[mode]
        for n,i in enumerate(starts):
            j = starts[n+1] if n+1 < len(starts) else 16
            pitch = phrase[n%len(phrase)]
            if mode in ('off','late','walk','half','broken') and len(phrase)==8:
                pitch = phrase[(0,2,3,5)[n%4]]
            if mode=='bossa': pitch = M[n%2]
            if mode=='rolling' and n%3==0: pitch = phrase[0]
            length = (at(j)-at(i))*gate//100
            if source=='V' and n%4==3: length = max(length,(at(j)-at(i))*9//10)
            bass.append((at(i),length,36+pitch,(113,83,97,104)[n%4] - bar*3))
        for line in voices.split():
            assert len(line)==16,(name,line)
            if name=='BOSSA NOVA' and bar and 'R' in line: line='----R-----R-----'
            for i,voice in enumerate(line):
                if voice=='-': continue
                if bar and i>=12 and voice=='T': voice='U'
                if bar and i>=12 and voice=='p' and name not in ('BOSSA NOVA','UK GARAGE'): voice='R'
                if bar and i==0 and voice=='X': voice='r'
                order='KSRCLTUhpXro'.index(voice)
                # Bach's upper voice governs the lighter strokes. Strong beats
                # retain their pulse even when the hats swing.
                accent = (B1,B2)[bar][i%8]
                v = (116,113,83,105,109,97,92,86,72,99,92,93)[order]
                v -= (accent if voice in 'hpr' else (0,14,6,18)[i%4])
                events.append((at(i),order,v))
    return bpm,events,bass

def legacy(key):
    meta = re.search(r'builtin_beat_patterns\[\] = \{(.*?)\n\};', APP, re.S)[1]
    pairs = re.findall(r'\{\s*"([^"]+)",\s*"[^"]+",\s*(\d+)\s*\}', meta)
    index = [n.lower().replace(' ','') for n,_ in pairs].index(key.replace('_',''))
    name, bpm = pairs[index]
    slug = key.replace('_','')
    events = []
    for section in ['pattern','fill']:
        if section=='fill' and index==0: continue
        body = re.search(r'builtin_'+section+'_'+slug+r'\[\] = \{(.*?)\n\};',APP,re.S)[1]
        for order,tick,v in re.findall(r'\{(\d+),(\d+),(\d+)\}',body.replace(' ','')):
            for bar in ([0,1] if section=='pattern' else [1]):
                events.append((bar*BAR+int(tick)*6,int(order),int(v)))
    phrases = re.search(r'builtin_bass_phrases\[\]\[8\] = \{(.*?)\n\};',APP,re.S)[1]
    notes = re.findall(r'\{(\d+),(\d+),(\d+),(\d+)\}',re.findall(r'\{\{.*?\}\}',phrases,re.S)[index])
    bass = [(bar*BAR+int(t)*6,int(g)*6,int(p),int(v)) for bar in range(2) for t,g,p,v in notes]
    return name,(int(bpm),events,bass)

def vlq(n):
    assert n>=0
    out = [n&127]
    while n>127:
        n >>= 7
        out.insert(0,128|(n&127))
    return bytes(out)

# Rhythm-only orchestration of the cited scores. H is the first Habanera
# ostinato in double note values. V keeps Beethoven's three short attacks
# and long destination. Shift each by sixteenths, wrapping within a bar.
# Chords reduce Mozart's LH groups to their first attack (M) or upper
# repeated note (off). "hold" ties neighboring groups for dense presets.
# Each row gives two Melody gestures, Chord reduction and articulation %.
RHYTHMS = {
    'FOUR ON FLOOR': ('H2','V1','M',72),
    'HOUSE':         ('H1','H2','off',44),
    'DEEP HOUSE':    ('V1','H2','hold',84),
    'TECH HOUSE':    ('H3','V1','back',40),
    'DISCO FEVER':   ('H2','H1','off',58),
    'EUROBEAT':      ('V1','V3','M',61),
    'TECHNO':        ('V3','H1','hold',48),
    'ACID':          ('H2','V3','bar',72),
    'TRANCE':        ('H1','V3','hold',82),
    'BIG ROOM':      ('V1','H3','hold',69),
    'UK GARAGE':     ('H3','H1','back',52),
    'BREAKBEATS':    ('V3','H2','back',60),
    'DRUM & BASS':   ('H2','H3','hold',74),
    'BOOM BAP':      ('V1','H1','back',68),
    'LO-FI':         ('H3','V3','hold',91),
    'TRAP':          ('V3','V1','back',54),
    'DUBSTEP':       ('V1','V3','bar',83),
    'JERSEY CLUB':   ('H1','V1','off',47),
    'PHONK':         ('V3','H3','M',50),
    'BAILE FUNK':    ('H2','H3','H',53),
    '8 BEAT':        ('V1','H2','back',75),
    'CITY POP':      ('H3','H2','H',76),
    'FUNK':          ('H1','V3','off',36),
    'SHUFFLE':       ('V0','H2','back',69),
    'JAZZ SWING':    ('H2','V0','off',57),
    'REGGAE':        ('H2','H2','off',32),
    'REGGAETON':     ('H2','H1','H',54),
    'BOSSA NOVA':    ('H2','H3','H',79),
    'AMAPIANO':      ('V1','H3','off',64),
    'ARABIAN':       ('H1','H3','H',67),
    'MATSURI':       ('V0','H2','M',49),
    'POP':           ('H2','V1','hold',78),
}

def arp_tracks(name):
    first, second, chord, articulation = RHYTHMS[name]
    swing = SPECS[name][4] if name in SPECS else 0
    hab = tuple(i*2 for i in H)
    groups = tuple(i*4 for i in range(len(M)))
    comp = {'M':groups, 'off':tuple(i+2 for i in groups), 'hold':groups[::2],
            'back':groups[1::2], 'bar':groups[:1], 'H':hab}[chord]
    melody, chords = [], []
    for bar, gesture in enumerate((first, second)):
        def tick(i):
            delay = swing if (i%4==2 if swing>8 else i%2) else 0
            return bar*BAR + i*24 + delay
        onset = hab if gesture[0]=='H' else V
        attacks = sorted(((step+int(gesture[1]))%16, j) for j,step in enumerate(onset))
        for k,(step,j) in enumerate(attacks):
            start = tick(step)
            limit = tick(attacks[k+1][0] if k+1<len(attacks) else 16)
            # Sustain displaced strong strokes across the following beat.
            accent = j in ((0,3) if gesture[0]=='H' else (3,))
            pct = 94 if accent else min(85,articulation+14)
            velocity = (111 if accent else 79 + 7*j) - 4*bar
            melody.append((start,(limit-start)*pct//100,60,velocity))
        for j,step in enumerate(comp):
            start = tick(step)
            limit = tick(comp[j+1] if j+1<len(comp) else 16)
            chords.append((start,(limit-start)*articulation//100,60,98-10*(j%2)-bar*3))
    return melody,chords

def smf(bpm,drums,bass,melody=(),chords=()):
    assert drums and bass and (len(drums)+2*len(bass))*4 <= 512
    assert len({(t,p) for t,p,_ in drums})==len(drums)
    def track(label,channel,notes):
        raw = bytes([0,255,3,len(label)])+label
        if channel==9: raw+=bytes([0,255,81,3])+round(60000000/bpm).to_bytes(3,'big')
        messages=[]
        for t,g,p,v in notes:
            assert 0<=t<t+g<=2*BAR and 0<v<=127 and 0<=p<128
            messages.extend([(t,144+channel,p,v),(t+g,128+channel,p,0)])
        prev=0
        for t,code,p,v in sorted(messages):
            raw+=vlq(t-prev)+bytes([code,p,v])
            prev=t
        raw+=vlq(2*BAR-prev)+bytes([255,47,0])
        return b'MTrk'+struct.pack('>I',len(raw))+raw
    extra = track(b'Melody',1,melody)+track(b'Chord',2,chords) if melody else b''
    return (struct.pack('>4sIHHH',b'MThd',6,1,4 if extra else 2,PPQ)
            +track(b'Drums',9,[(t,6,GM[p],v) for t,p,v in drums])
            +track(b'Bass',0,bass)+extra)

def main():
    cli=argparse.ArgumentParser()
    cli.add_argument('--check',action='store_true')
    cli.add_argument('--export',type=Path)
    opt=cli.parse_args()
    if opt.export: opt.export.mkdir(parents=True,exist_ok=True)
    slots=re.search(r'beat_catalog\[\] = \{(.*?)\n\};',APP,re.S)[1]
    rows=re.findall(r'\{ "([^"]+)", (\w+) \}',slots)
    assert len(rows)==32 and rows[-1][0]=='POP'
    code=['// Generated by tools/build_sampler_beat_bank.py. See tools/sampler_beat_sources.md.']
    report=[['No','Preset','BPM','Drum hits','Bass notes','Melody','Chord','Events x4','Source','Bass reduction','Melody 1','Melody 2','Chord rhythm']]
    seen=set()
    assert set(RHYTHMS)=={name for name,_ in rows}
    # Store the same attack data once for legacy and embedded MIDI presets.
    gates, ranges = [], []
    for i,(name,key) in enumerate(rows,1):
        if name in SPECS:
            data=arrange(name)
            source,mode=SPECS[name][1:3]
            assert key=='smf_'+re.sub('[^a-z0-9]+','_',name.lower())
        else:
            source,data=legacy(key.removeprefix('beat_preset_'))
            source='Existing '+source
            mode=''
        bpm,drums,bass=data
        raw=smf(*data)
        assert raw not in seen
        seen.add(raw)
        if name in SPECS:
            code.append(f'static constexpr uint8_t {key}[] = {{')
            code.extend('  '+','.join(map(str,raw[k:k+24]))+',' for k in range(0,len(raw),24))
            code.append('};')
        melody,chords=arp_tracks(name)
        total=4*(len(drums)+2*(len(bass)+len(melody)+len(chords)))
        assert total<=512, (name,total)
        ranges.append(f'  {{{len(gates)}, {len(melody)}, {len(chords)}}}, // {name}')
        for notes in (melody,chords):
            for tick,gate,_,velocity in notes:
                assert 0<gate<=BAR and tick+gate<=BAR*2
                gates.append(f'{{{tick},{gate},{velocity}}}')
        report.append([i,name,bpm,len(drums),len(bass),len(melody),len(chords),total,
                       source,mode,*RHYTHMS[name][:3]])
        if opt.export:
            fixed = [(tick,gate,36,v) for tick,gate,_,v in bass]
            (opt.export/f'{i:02}_{name}.mid').write_bytes(smf(bpm,drums,fixed,melody,chords))
    code.append('static constexpr struct { uint16_t tick, gate; uint8_t velocity; } builtin_arp_gates[] = {')
    code.extend('  '+','.join(gates[i:i+6])+',' for i in range(0,len(gates),6))
    code.append('};')
    code.append('static constexpr struct { uint16_t first; uint8_t melody, chord; } builtin_arp_ranges[] = {')
    code.extend(ranges)
    code.append('};')
    code.append(f'static constexpr uint32_t builtin_arp_ticks = {2*BAR};')
    if opt.export:
        with (opt.export/'catalog.csv').open('w',newline='',encoding='utf-8-sig') as f:
            csv.writer(f).writerows(report)
    output='\n'.join(code)+'\n'
    if opt.check: assert HEADER.read_text()==output
    else: HEADER.write_text(output)
    print('32 four-part presets, peak events at x4:',max(row[7] for row in report[1:]))

if __name__=='__main__': main()
