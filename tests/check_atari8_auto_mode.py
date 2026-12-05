"""Recheck full-duration compatibility rows with the actual selector."""
import argparse
import csv
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("archive",type=Path)
    p.add_argument("--jobs",type=int,default=8)
    p.add_argument("--selector",type=Path,default=Path("build/select_atari8_sap_mode"))
    p.add_argument("--controls",type=int,default=4)
    a=p.parse_args()
    if not 1<=a.jobs<=32 or not 0<=a.controls<=32:
        p.error("invalid jobs or control count")
    if not a.selector.is_file():
        p.error("selector executable missing")
    root=a.archive.resolve()
    rows={}
    controls={}
    for report in sorted(Path("build").glob("*duration*.csv")):
        with report.open(newline="",encoding="utf-8") as f:
            for r in csv.DictReader(f):
                key=(r.get("file"),r.get("song"))
                if not all(x is not None for x in key):
                    continue
                if r.get("result")=="rendered nonzero (frame-restart)":
                    rows[key]="frame-restart"
                elif r.get("result")=="rendered nonzero" and r.get("mode")=="standard":
                    controls[key]="standard"
    if not rows:
        p.error("no compatibility rows in build/*duration*.csv")
    for k in sorted(controls.keys()-rows.keys())[:a.controls]:
        rows[k]="standard"
    def run(item):
        (name,song),expected=item
        path=(root/name).resolve()
        if not path.is_relative_to(root):
            return name,song,expected,"invalid path",False
        try:
            q=subprocess.run([str(a.selector.resolve()),str(path),song],
                             capture_output=True,text=True,timeout=3600)
            actual=q.stdout.strip() if q.returncode==0 else q.stderr.strip()
            return name,song,expected,actual,q.returncode==0 and actual==expected
        except (OSError,subprocess.TimeoutExpired) as e:
            return name,song,expected,str(e),False
    passed=0
    with ThreadPoolExecutor(max_workers=a.jobs) as pool:
        for name,song,expected,actual,ok in pool.map(run,sorted(rows.items())):
            passed+=ok
            print(f"{'PASS' if ok else 'FAIL'} {name} song={song} expected={expected} actual={actual}",flush=True)
    print(f"TOTAL: {passed}/{len(rows)}")
    return 0 if passed==len(rows) else 1

if __name__=="__main__":
    raise SystemExit(main())
