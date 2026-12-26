#!/usr/bin/env python3
"""Locally measure a supplied SAP driver's tuning and compare its RMT.

No reference binaries, music, generated tables or output are stored in the
repository. This is a behavioral probe, not a driver extractor or proof
that arbitrary RMT players can be represented by these tables.
"""
import argparse
import json
import re
import subprocess
import tempfile
from pathlib import Path


def tuning_options(tables, linked, linked_mask, dispatch, silent8, silent16, silent_mask, fast_mask=0,
                   odd_tables=None, odd_mask=0, audctl=None, overflow=None, overflow_mask=0):
    """Convert measured driver data to MaktabaSauti option strings."""
    if (len(tables)!=8 or any(len(table)!=61 for table in tables) or
        len(linked)!=8 or any(len(table)!=61 for table in linked) or
        len(dispatch)!=8 or len(silent8)!=8 or len(silent16)!=8 or
        not 0<=linked_mask<=255 or not 0<=silent_mask<=255 or not 0<=fast_mask<=255 or
        not 0<=odd_mask<=255 or (odd_mask and odd_tables is None) or
        (odd_tables is not None and (len(odd_tables)!=8 or any(len(t)!=61 for t in odd_tables))) or
        (audctl is not None and (len(audctl)!=2 or any(len(t)!=8 for t in audctl))) or
        not 0<=overflow_mask<=255 or (overflow_mask and overflow is None) or
        (overflow is not None and (len(overflow)!=8 or any(len(t)!=195 for t in overflow)))):
        raise ValueError("invalid measured tuning dimensions")
    result={"rmt.tuning.dispatch":bytes(dispatch).hex(),
            "rmt.tuning.fastclock":bytes((fast_mask,)).hex(),
            "rmt.tuning.silent8":bytes(silent8).hex(),
            "rmt.tuning.silent16":(bytes((silent_mask,))+
                b''.join(value.to_bytes(2,'little') for value in silent16)).hex()}
    for index in range(8):
        suffix=f'{index*2:x}'
        result['rmt.tuning.dist'+suffix]=bytes(tables[index]).hex()
        if odd_tables is not None and odd_mask & (1<<index):
            result['rmt.tuning.odd'+suffix]=bytes(odd_tables[index]).hex()
        if overflow is not None and overflow_mask & (1<<index):
            result['rmt.tuning.overflow'+suffix]=bytes(overflow[index]).hex()
        if linked_mask & (1<<index):
            result['rmt.tuning.dist16_'+suffix]=b''.join(
                value.to_bytes(2,'little') for value in linked[index]).hex()
    if audctl is not None:
        result['rmt.tuning.audctl0']=bytes(audctl[0]).hex()
        result['rmt.tuning.audctl2']=bytes(audctl[1]).hex()
    return result


def driver_map(module, options):
    """The measured dump starts on line zero. Never infer additional songs."""
    if (len(module)<22 or module[:2]!=b'\xff\xff' or
        module[6:10] not in (b'RMT4',b'RMT8') or module[13] not in (0,1)):
        raise ValueError("driver map requires a v0/v1 RMT module")
    first = int.from_bytes(module[2:4], 'little')
    last = int.from_bytes(module[4:6], 'little')
    if last-first<15 or last-first+7>len(module):
        raise ValueError("invalid music segment")
    header = ''.join(f'{key}={value}\n' for key,value in sorted(options.items()))
    if len(header)>10240:
        raise ValueError("driver options exceed map capacity")
    return header+f'{first:04X}-{last:04X}:0:0\n'


def segments(data):
    pos = data.index(b"\xff\xff")
    found = []
    while pos < len(data):
        if data[pos:pos+2] == b"\xff\xff":
            pos += 2
        if pos + 4 > len(data):
            raise ValueError("truncated segment header")
        start = int.from_bytes(data[pos:pos+2], "little")
        end = int.from_bytes(data[pos+2:pos+4], "little")
        finish = pos + 4 + end - start + 1
        if end < start or finish > len(data):
            raise ValueError("invalid segment")
        found.append((start, pos, finish))
        pos = finish
    return found


def read_reference(executable, path, count, song=None):
    args=[str(executable),"-d"]
    if song is not None:
        args.extend(("-s",str(song)))
    args.append(str(path))
    proc = subprocess.Popen(args, stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, text=True)
    rows = [proc.stdout.readline() for _ in range(count)]
    proc.stdout.close()
    error = proc.stderr.read()
    proc.stderr.close()
    proc.wait()
    result = []
    for row in rows:
        match = re.match(r"\s*[0-9.]+:\s*(.*)", row)
        if not match:
            raise RuntimeError(f"reference trace ended: {row!r} {error}")
        result.append([int(x, 16) for x in match.group(1).replace("|", " ").split()])
    return result


def probe_module(fixture, channels, note, distortion, channel, offset):
    """Set one probe voice without overwriting the following sequence jump."""
    if channels not in (4,8) or not 0<=channel<channels:
        raise ValueError("invalid probe channel")
    module=bytearray(fixture)
    module[6+0x27]=0xc0|note
    module[6+0x22]=module[6+0x25]=distortion
    module[6+0x23]=module[6+0x26]=offset
    module[6+0x2b:6+0x2b+channels]=bytes([255]*channels)
    module[6+0x2b+channel]=0
    return module


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("fixture", type=Path, help="mono or stereo fixture from test_atari8_rmt_player")
    parser.add_argument("reference_sap", type=Path, help="local SAP using the driver being measured")
    parser.add_argument("target_rmt", type=Path, help="local RMT corresponding to reference SAP")
    parser.add_argument("asapscan", type=Path)
    parser.add_argument("sauti_dump", type=Path)
    parser.add_argument("--frames", type=int, default=300)
    parser.add_argument("--examples", type=int, default=0)
    parser.add_argument("--strict", action="store_true", help="fail if the measured profile differs from the reference")
    parser.add_argument("--inspect", type=int, help="show Sauti voice state near a video frame")
    parser.add_argument("--command7-audctl",action="store_true",help="use the alternate command-7 interpretation")
    parser.add_argument("--hold-linked-voice",action="store_true",help="hold the borrowed voice's instrument state")
    parser.add_argument("--mute-linked-dac",action="store_true",help="mute a borrowed volume-only channel")
    parser.add_argument("--linked-filter-priority",action="store_true",help="give joined bass priority over conflicting filters")
    parser.add_argument("--preserve-filter-voice",action="store_true",help="retain the borrowed filter channel's AUDC")
    parser.add_argument("--map-check",type=Path,help="compare whole player PCM with SDK options using probe_rmt_driver_map")
    parser.add_argument("--map-output",type=Path,help="write a new v0/v1 .rmtmap for line 0 after strict comparison")
    parser.add_argument("--options-json",type=Path,help="write measured MaktabaSauti options to this JSON file")
    parser.add_argument("--profile-output",type=Path,help="save the temporary diagnostic tuning profile")
    parser.add_argument("--measure-overflow",action="store_true",help="measure out-of-range frequency-table portamento targets")
    parser.add_argument("--fastplay",type=int,help="reference player interval in scanlines")
    args = parser.parse_args()
    if args.map_check and not args.map_output:
        parser.error("--map-check requires --map-output")
    if args.map_output:
        args.strict=True
        if any(path and path.resolve()==args.map_output.resolve()
               for path in (args.profile_output,args.options_json)):
            parser.error("map output must have its own path")
        if args.map_output.exists():
            parser.error("map output already exists")
        target=args.target_rmt.read_bytes()
        driver_map(target,{})
    if not 1 <= args.frames <= 15000:
        parser.error("frames must be 1..15000")
    if args.fastplay is not None and not 1 <= args.fastplay <= 32767:
        parser.error("fastplay must be 1..32767")
    fixture = args.fixture.read_bytes()
    if (len(fixture),fixture[6:10]) not in ((6+0x33,b"RMT4"),(6+0x37,b"RMT8")):
        parser.error("expected mono or stereo fixture from test_atari8_rmt_player")
    channels=8 if fixture[9]==ord('8') else 4
    register_count=18 if channels==8 else 9
    sap = args.reference_sap.read_bytes()
    load = int.from_bytes(fixture[2:4], "little")
    matches = [segment for segment in segments(sap) if segment[0] == load]
    if len(matches) != 1:
        parser.error("SAP must contain exactly one segment at the fixture load address")
    _, start, end = matches[0]
    probe_prefix=sap[:start]
    if args.measure_overflow:
        marker=probe_prefix.find(b'\xff\xff')
        if marker<0: raise RuntimeError("reference SAP has no binary segments")
        header=probe_prefix[:marker]
        interval=b'262' if re.search(rb'(?m)^NTSC\r?$',header) else b'312'
        header,count=re.subn(rb'(?m)^FASTPLAY [^\r\n]*',b'FASTPLAY '+interval,header)
        if not count:
            header,count=re.subn(rb'(?m)^(TYPE [^\r\n]*)(\r?\n)',rb'\1\2FASTPLAY '+interval+rb'\2',header,count=1)
        if count!=1: raise RuntimeError("cannot set one-call synthetic SAP timing")
        probe_prefix=header+probe_prefix[marker:]
    tables = [bytearray() for _ in range(8)]
    odd_tables = [bytearray() for _ in range(8)]
    odd_mask = 0
    audctl = [bytearray(),bytearray()]
    overflow=[bytearray(195) for _ in range(8)]
    overflow_mask=0
    linked = [[0]*61 for _ in range(8)]
    linked_mask = 0
    fast_mask = 0
    low_unmodulated_mask = 0
    low_invalid_mask = 0
    low_invalid_direct = bytearray(8)
    filter_odd_mask = 0
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-driver-tuning-") as tmp:
        tmpdir = Path(tmp)
        synthetic = tmpdir / "probe.sap"
        def probe(note, distortion, channel, offset=0):
            module=probe_module(fixture,channels,note,distortion,channel,offset)
            synthetic.write_bytes(sap[:start]+module[2:]+sap[end:])
            row = read_reference(args.asapscan.resolve(), synthetic, 1)[0]
            if len(row) != register_count:
                raise RuntimeError("reference SAP channel count differs from fixture")
            return row
        def probe_invalid_direct(distortion, note, offset):
            module=probe_module(fixture,channels,note,distortion,0,offset)
            module[6+0x25]=0x10|distortion
            module[6+0x26]=17
            synthetic.write_bytes(sap[:start]+module[2:]+sap[end:])
            rows=read_reference(args.asapscan.resolve(),synthetic,8)
            audible=[row for row in rows if row[1]&15]
            if not audible or any(len(row)!=register_count or row[0]!=audible[0][0] or row[8]!=audible[0][8] for row in audible):
                return None
            return audible[0][0],audible[0][8]
        dispatch = bytearray()
        silent8 = bytearray()
        silent16 = []
        silent_mask = 0
        for index in range(8):
            low = probe(24,index*2,0)
            high = probe(24,index*2,1)
            low2 = probe(24,index*2,2)
            filtered = probe(24,(index*2)|0x80,0)
            kind = 3 if high[8]&0x10 else 0
            if high[8] not in (0,0x50) or (low[1]>>4)!=(high[3]>>4):
                raise RuntimeError(f"cannot represent distortion {index*2}")
            if low[8]==0x40 and low2[8]==0x20:
                fast_mask|=1<<index
                audctl[0].append(0); audctl[1].append(0)
            else:
                audctl[0].append(low[8]); audctl[1].append(low2[8])
            # Some drivers use a fast 8-bit clock instead of enabling a
            # joined pair while retaining the same unmodulated low voice.
            if low[8]&0x10 or fast_mask&(1<<index):
                tests=[probe(24,(command<<4)|(index*2),0,17) for command in (1,2,4)]
                if all(row==low for row in tests):
                    low_unmodulated_mask|=1<<index
                    invalid_a=probe_invalid_direct(index*2,60,1)
                    invalid_b=probe_invalid_direct(index*2,0,128)
                    if invalid_a is not None and invalid_a==invalid_b and invalid_a[1]==low[8]:
                        low_invalid_mask|=1<<index
                        low_invalid_direct[index]=invalid_a[0]
                if filtered[8]==4 and filtered[0]==high[2] and filtered[4]==(high[2]+1)&255:
                    filter_odd_mask|=1<<index
            dispatch.append((kind<<4)|(low[1]>>4))
            if kind:
                linked_mask |= 1<<index
            quiet_low=probe(60,index*2,0,1)
            quiet_high=probe(60,index*2,1,1)
            silent8.append(quiet_low[0])
            if quiet_high[8]==0x50:
                silent_mask |= 1<<index
                silent16.append(quiet_high[0] | (quiet_high[2]<<8))
            elif quiet_high[8]==0:
                silent16.append(0)
            else:
                raise RuntimeError(f"unsupported silent AUDCTL for distortion {index*2}")
            for note in range(61):
                row=probe(note,index*2,0)
                if row[8]!=low[8]:
                    raise RuntimeError(f"note-dependent AUDCTL at distortion {index*2}, note {note}")
                tables[index].append(row[0])
                if kind:
                    row=probe(note,index*2,1)
                    if row[8]!=0x50:
                        raise RuntimeError(f"inconsistent linked mode at distortion {index*2}, note {note}")
                    linked[index][note]=row[0] | (row[2]<<8)
                    odd_tables[index].append(0)
                else:
                    row=probe(note,index*2,1)
                    if row[8]!=high[8]:
                        raise RuntimeError(f"note-dependent odd-channel AUDCTL at distortion {index*2}, note {note}")
                    odd_tables[index].append(row[2])
            if not kind and odd_tables[index]!=tables[index]:
                odd_mask|=1<<index
        if args.measure_overflow:
            for index in range(8):
                for note in range(61,256):
                    module=probe_module(fixture,channels,0,0x30|(index*2),0,note)
                    module[6+0x18]=0x80; module[6+0x20]=0
                    module[6+0x25]=0x51|(index*2); module[6+0x26]=0
                    synthetic.write_bytes(probe_prefix+module[2:]+sap[end:])
                    rows=read_reference(args.asapscan.resolve(),synthetic,2)
                    if any(len(row)!=register_count or (row[1]&15) for row in rows):
                        raise RuntimeError(f"cannot measure overflow distortion {index*2}, note {note}")
                    overflow[index][note-61]=rows[1][0]
                overflow_mask|=1<<index
        raw = bytearray(b"RMTT5" if args.measure_overflow else b"RMTT4") + bytes((255 if linked_mask&8 else 247,255))
        raw += tables[5] + tables[6] + tables[7]
        for value in linked[3]:
            raw += value.to_bytes(2,"little")
        for table in tables:
            raw += table
        raw += dispatch
        raw += silent8 + bytes((silent_mask,))
        for value in silent16:
            raw += value.to_bytes(2,"little")
        raw += bytes((linked_mask,))
        for table in linked:
            for value in table:
                raw += value.to_bytes(2,"little")
        raw += bytes((odd_mask,)) + b''.join(odd_tables) + audctl[0] + audctl[1]
        if args.measure_overflow: raw += bytes((overflow_mask,)) + b''.join(overflow)
        tuning = tmpdir / "tuning.bin"
        tuning.write_bytes(raw)
        reference = read_reference(args.asapscan.resolve(),args.reference_sap,args.frames)
        for label, extra in (("default",[]),("measured",["--tuning",str(tuning)])):
            if args.command7_audctl:
                extra=extra+["--command7-audctl"]
            if args.hold_linked_voice:
                extra=extra+["--hold-linked-voice"]
            if args.mute_linked_dac:
                extra=extra+["--mute-linked-dac"]
            if args.linked_filter_priority:
                extra=extra+["--linked-filter-priority"]
            if args.preserve_filter_voice:
                extra=extra+["--preserve-filter-voice"]
            if args.fastplay is not None:
                extra=extra+["--fastplay",str(args.fastplay)]
            if label=="measured":
                extra=extra+["--fast-distortions",str(fast_mask),"--low-unmodulated",str(low_unmodulated_mask),"--filter-odd",str(filter_odd_mask),
                             "--low-invalid-direct",(bytes((low_invalid_mask,))+low_invalid_direct).hex()]
            debug = ["d"] if label=="measured" and args.inspect is not None else []
            proc = subprocess.run([str(args.sauti_dump.resolve()),str(args.target_rmt),str(args.frames)]+extra+debug,
                                  capture_output=True,text=True)
            lines = proc.stdout.splitlines()
            if proc.returncode or len(lines)!=args.frames:
                raise RuntimeError(f"Sauti failed: {proc.stderr}")
            counts = [0]*register_count
            examples = [[] for _ in range(register_count)]
            for tick, (row, ref) in enumerate(zip(lines,reference)):
                values=[int(x,16) for x in row.split()[1:]]
                if len(values)!=register_count or len(ref)!=register_count:
                    raise RuntimeError("reference and target channel counts differ")
                counts=[count+(a==b) for count,a,b in zip(counts,values,ref)]
                for i,(a,b) in enumerate(zip(values,ref)):
                    if a!=b and len(examples[i])<args.examples:
                        examples[i].append((tick,f"{a:02X}",f"{b:02X}"))
            print(f"{label}: " + " ".join(f"r{i}={count}/{args.frames}" for i,count in enumerate(counts)))
            if label=="measured" and args.strict and any(count!=args.frames for count in counts):
                raise RuntimeError("measured tuning profile differs from reference")
            for i,items in enumerate(examples):
                if items:
                    print(f"  r{i} (tick, Sauti, reference): {items}")
            if debug:
                for line in proc.stderr.splitlines():
                    match=re.match(r"(?:event )?tick=(\d+) ",line)
                    if match and abs(int(match.group(1))-args.inspect)<=1:
                        print("  "+line)
        if args.profile_output:
            args.profile_output.write_bytes(raw)
            print(f"wrote diagnostic profile to {args.profile_output}")
        if args.options_json or args.map_output:
            options=tuning_options(tables,linked,linked_mask,dispatch,silent8,silent16,silent_mask,fast_mask,odd_tables,odd_mask,audctl,overflow,overflow_mask)
            if low_unmodulated_mask: options['rmt.tuning.low_unmodulated']=bytes((low_unmodulated_mask,)).hex()
            if low_invalid_mask: options['rmt.tuning.low_invalid_direct']=(bytes((low_invalid_mask,))+low_invalid_direct).hex()
            if filter_odd_mask: options['rmt.tuning.filter_odd']=bytes((filter_odd_mask,)).hex()
            if args.command7_audctl: options['rmt.command7']='audctl'
            if args.hold_linked_voice: options['rmt.linked_voice']='hold'
            if args.mute_linked_dac: options['rmt.linked_dac']='mute'
            if args.linked_filter_priority: options['rmt.linked_filter']='linked'
            if args.preserve_filter_voice: options['rmt.filter_voice']='preserve'
            if args.fastplay is not None: options['rmt.fastplay']=str(args.fastplay)
            if args.map_output:
                if target!=args.target_rmt.read_bytes():
                    raise RuntimeError("target module changed during measurement")
                content=driver_map(target,options)
                if args.map_check:
                    candidate=tmpdir/"measured.rmtmap"
                    candidate.write_bytes(content.encode("ascii"))
                    subprocess.run([args.map_check.resolve(),args.target_rmt,candidate,
                                    *(f"{k}={v}" for k,v in sorted(options.items()))],check=True)
                with args.map_output.open("x", encoding="ascii", newline="\n") as out:
                    out.write(content)
                print(f"wrote measured player map to {args.map_output}")
            if args.options_json:
                args.options_json.write_text(json.dumps(options,indent=2,sort_keys=True)+'\n',encoding='utf-8')
                print(f"wrote measured options to {args.options_json}")


if __name__ == "__main__":
    main()
