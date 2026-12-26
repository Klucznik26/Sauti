#!/usr/bin/env python3
"""Compare inferred entries in a local RMT corpus with ASAP's song numbering."""
import argparse
import hashlib
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path
from probe_atari8_rmt_driver_tuning import segments


def reference_entries(sap, module, count):
    """Decode only the two checked INIT wrappers emitted by pinned ASAP.

    This is test evidence from the original player, never a native discovery
    fallback. Reject unknown code instead of guessing its entry mapping.
    """
    if len(module)<22 or module[6:9]!=b'RMT' or module[13]!=1:
        raise ValueError('reference mapping requires a classic v1 module')
    base=int.from_bytes(module[2:4],'little')
    end=int.from_bytes(module[4:6],'little')
    if end<base or len(module)<end-base+7 or not 1<=count<=256:
        raise ValueError('invalid reference module span/count')
    blocks=segments(sap)
    header=sap[:blocks[0][1]].removesuffix(b'\xff\xff')
    if (re.findall(rb'(?m)^TYPE ([^\r\n]+)\r?$',header)!=[b'B'] or
        re.findall(rb'(?m)^INIT ([^\r\n]+)\r?$',header)!=[b'0C80'] or
        re.findall(rb'(?m)^PLAYER ([^\r\n]+)\r?$',header)!=[b'0603']):
        raise ValueError('unrecognized reference player entries')
    images=[sap[start+4:finish] for address,start,finish in blocks if address==base]
    wrappers=[sap[start+4:finish] for address,start,finish in blocks if address==0xc80]
    if len(images)!=1 or images[0]!=module[6:7+end-base] or len(wrappers)!=1:
        raise ValueError('reference module image/wrapper differs')
    wrapper=wrappers[0]
    for address,start,finish in blocks:
        length=finish-start-4
        if address!=base and address<end+1 and address+length>base:
            raise ValueError('overlapping reference module image')
        if address!=0xc80 and address<0xc80+len(wrapper) and address+length>0xc80:
            raise ValueError('overlapping reference INIT wrapper')
    tail=bytes((0xa2,base&255,0xa0,base>>8,0x4c,0,6))
    if count==1 and len(wrapper)==9 and wrapper[0]==0xa9 and wrapper[2:]==tail:
        return [wrapper[1]]
    if (len(wrapper)==11+count and wrapper[:4]==b'\xa8\xb9\x8b\x0c' and
        wrapper[4:11]==tail):
        return list(wrapper[11:])
    raise ValueError('unrecognized reference INIT instructions/map')


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('corpus',type=Path)
    p.add_argument('asapscan',type=Path)
    p.add_argument('registers',type=Path)
    p.add_argument('list_subsongs',type=Path)
    p.add_argument('--frames',type=int,default=1000)
    p.add_argument('--include-single',action='store_true',help='also verify single-song modules')
    p.add_argument('--report-json',type=Path,help='write per-module and per-song evidence')
    p.add_argument('--progress-every',type=int,default=0,help='report progress every N modules')
    p.add_argument('--full-duration',action='store_true',help='compare through each ASAP TIME')
    p.add_argument('--strict-discovery',action='store_true',help='fail on unknown or different entry counts')
    p.add_argument('--recover-discovery',action='store_true',help='use the opt-in complete-sequence recovery map; keep strict inspection separate')
    p.add_argument('--asap-entry-map',action='store_true',
                   help='also compare playback using checked ASAP INIT mappings; discovery failures still fail strict mode')
    p.add_argument('--stepper',type=Path,help='sample every PLAY instead of every video frame')
    p.add_argument('--skctl',action='store_true',help='check SKCTL in stepper comparisons')
    args=p.parse_args()
    if args.skctl and not args.stepper: p.error('--skctl requires --stepper')
    if not args.corpus.is_dir() or not 1<=args.frames<=120000 or args.progress_every<0:
        p.error('corpus must exist and frames must be 1..120000')
    files=sorted(path for path in args.corpus.rglob('*') if path.is_file() and path.suffix.lower()=='.rmt')
    if not files: p.error('corpus contains no RMT files')
    comparator=Path(__file__).with_name('compare_atari8_rmt_registers.py')
    checked=entries=errors=mismatched=unknown=duration_unknown=sampled=mapping_differences=0
    records=[]
    converter=args.asapscan.resolve().with_name('asapconv')
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-subsongs-') as tmp:
        sap=Path(tmp)/'reference.sap'
        for index,path in enumerate(files,1):
            record={'module':str(path.relative_to(args.corpus)),
                    'sha256':hashlib.sha256(path.read_bytes()).hexdigest(),'songs':[]}
            records.append(record)
            if args.progress_every and index%args.progress_every==0:
                print(f'Progress {index}/{len(files)} modules; {entries} entries, {errors} playback failures',flush=True)
            listed=subprocess.run([str(args.list_subsongs.resolve()),str(path)]+(['--recover'] if args.recover_discovery else []),capture_output=True,text=True)
            converted=subprocess.run([str(converter),'-o',str(sap),str(path)],capture_output=True,text=True)
            record['sauti_enumeration_exit']=listed.returncode
            record['asap_conversion_exit']=converted.returncode
            if converted.returncode:
                unknown+=1
                record.update(status='asap-rejected',diagnostic=converted.stderr,
                              sauti_diagnostic=listed.stderr)
                print(f'UNKNOWN {path.relative_to(args.corpus)}: ASAP cannot convert',flush=True)
                continue
            header=sap.read_bytes().split(b'\xff\xff',1)[0]
            matches=re.findall(rb'(?m)^SONGS ([0-9]+)\r?$',header)
            if len(matches)>1: raise RuntimeError(f'duplicate SONGS in reference for {path}')
            count=int(matches[0]) if matches else 1
            record['asap_song_count']=count
            values=None
            if listed.returncode:
                unknown+=1
                record.update(status='sauti-enumeration-failed',diagnostic=listed.stderr)
                print(f'UNKNOWN {path.relative_to(args.corpus)}: Sauti enumeration failed',flush=True)
                if not args.asap_entry_map: continue
            else:
                try:
                    values=[int(value) for value in listed.stdout.split()]
                    if not values or values[0]!=len(values)-1 or not 1<=values[0]<=256 or any(not 0<=value<=255 for value in values[1:]):
                        raise ValueError
                except ValueError:
                    raise RuntimeError(f'invalid enumeration output for {path}') from None
                record['start_lines']=values[1:]
            if values is not None and count!=values[0]:
                record['status']='count-difference'
                mismatched+=1
                print(f'COUNT {path.relative_to(args.corpus)}: Sauti={values[0]} ASAP={count}',flush=True)
                if not args.asap_entry_map: continue
            if args.asap_entry_map:
                try:
                    starts=reference_entries(sap.read_bytes(),path.read_bytes(),count)
                except ValueError as error:
                    if not listed.returncode: unknown+=1
                    record.setdefault('status','reference-mapping-unsupported')
                    record.update(reference_mapping_status='unsupported',reference_mapping_diagnostic=str(error))
                    print(f'UNKNOWN {path.relative_to(args.corpus)}: {error}',flush=True)
                    continue
                record.update(reference_start_lines=starts,playback_basis='checked-asap-init')
                if values is not None and count==values[0] and starts!=values[1:]:
                    mapping_differences+=1
                    record['status']='entry-map-difference'
                    print(f'MAP {path.relative_to(args.corpus)}: Sauti={values[1:]} ASAP={starts}',flush=True)
            else:
                starts=values[1:]
            if count<2 and not args.include_single:
                record.setdefault('status','single-song-skipped')
                continue
            record.setdefault('status','compared')
            durations=re.findall(rb'(?m)^TIME ([0-9]+):([0-9]{2})(?:\.([0-9]{1,3}))?(?: LOOP)?\r?$',header)
            checked+=1
            for song,line in enumerate(starts):
                evidence={'song':song,'start_line':line}
                record['songs'].append(evidence)
                frames=args.frames
                if args.full_duration:
                    if len(durations)!=count:
                        duration_unknown+=1
                        evidence['status']='missing-duration'
                        print(f'UNKNOWN {path.relative_to(args.corpus)} song={song}: missing ASAP TIME',flush=True)
                        continue
                    minutes,seconds,fraction=durations[song]
                    duration_ms=(int(minutes)*60+int(seconds))*1000+int(fraction.ljust(3,b'0') or b'0')
                    ntsc=bool(re.search(rb'(?m)^NTSC\r?$',header))
                    clock,lines=(1789773,262) if ntsc else (1773447,312)
                    # Only the standalone stepper observes intermediate PLAY calls.
                    fastplay=re.findall(rb'(?m)^FASTPLAY(?:[ \t]([^\r\n]*))?\r?$',header)
                    if args.stepper and fastplay:
                        if (len(fastplay)!=1 or not re.fullmatch(rb'[0-9]{1,5}',fastplay[0])
                                or not 1<=int(fastplay[0])<=32767):
                            raise ValueError(f'invalid FASTPLAY in reference for {path}')
                        lines=int(fastplay[0])
                    evidence.update(scanlines_per_row=lines,duration_ms=duration_ms)
                    divisor=114*lines*1000
                    frames=(duration_ms*clock+divisor-1)//divisor
                    frames=max(frames,1)
                    if frames>(120000 if args.stepper else 44874):
                        duration_unknown+=1
                        evidence.update(status='duration-exceeds-reference-limit',rows=frames)
                        print(f'UNKNOWN {path.relative_to(args.corpus)} song={song}: {frames} rows exceed trace limit',flush=True)
                        continue
                command=[sys.executable,str(comparator),str(path),str(args.asapscan),str(args.registers),str(frames),
                         '--logical','--strict','--examples','1','--song',str(song),'--start-line',str(line)]
                if args.stepper: command.extend(["--stepper",str(args.stepper.resolve())])
                if args.skctl: command.append("--skctl")
                run=subprocess.run(command,capture_output=True,text=True)
                entries+=1; sampled+=frames
                evidence.update(status='pass' if run.returncode==0 else 'playback-failed',
                                requested_rows=frames,diagnostic=run.stdout+run.stderr)
                if run.returncode:
                    errors+=1
                    print(f'FAIL {path.relative_to(args.corpus)} song={song} line={line}\n{run.stdout}{run.stderr}',flush=True)
    summary=dict(checked_modules=checked,entries=entries,requested_rows=sampled,
                 playback_failures=errors,count_differences=mismatched,
                 unknown_modules=unknown,unknown_durations=duration_unknown,
                 entry_mapping_differences=mapping_differences)
    if args.report_json:
        def fingerprint(path):
            return {'path':str(path.resolve()),'sha256':hashlib.sha256(path.read_bytes()).hexdigest()}
        report=dict(summary=summary,skctl=args.skctl,full_duration=args.full_duration,include_single=args.include_single,
                    asap_entry_map=args.asap_entry_map,recover_discovery=args.recover_discovery,
                    tools={name:fingerprint(path) for name,path in
                           [('asapscan',args.asapscan),('asapconv',converter),
                            ('registers',args.registers),('list_subsongs',args.list_subsongs),
                            ('comparator',comparator),('probe',Path(__file__))]},modules=records)
        if args.stepper: report["tools"]["stepper"]=fingerprint(args.stepper)
        args.report_json.write_text(json.dumps(report,indent=2)+'\n')
    print(f'Checked {checked} modules, {entries} entries, {sampled} sampled rows; '
          f'{errors} playback failures, {mismatched} count differences, {unknown} unknown modules, {duration_unknown} unknown durations')
    if args.asap_entry_map: print(f'Checked ASAP INIT maps; {mapping_differences} entry mapping differences')
    if not entries or errors or duration_unknown or (args.strict_discovery and (mismatched or unknown or mapping_differences)): raise SystemExit(1)


if __name__=='__main__':
    main()
