"""Summarize RGPad's persistent Xbox session log without requiring USB access."""
import re
import sys
from pathlib import Path

def summarize(path):
    rows = []
    for line in path.read_text(errors="replace").splitlines():
        if " mem_kB " not in line:
            print(line)
            continue
        fields = {k: int(v) for k, v in re.findall(r"(\w+)=(-?\d+)", line)}
        if not set("avail slab ui pad tx rx aio in out setup uV".split()) <= fields.keys():
            print("Incomplete sample skipped")
            continue
        rows.append((float(line.split()[0]), fields))
    if not rows:
        sys.exit("No complete memory samples")
    active = [r for r in rows if r[1]["tx"] > 0 and r[1]["rx"] > 0]
    print(f"{len(rows)} samples over {rows[-1][0]-rows[0][0]:.1f}s, {len(active)} with both endpoints running")
    print("Completed IN, OUT and setup requests:", *(rows[-1][1][k] for k in ("in", "out", "setup")))
    print("Active samples (memory in KiB)")
    print(f"{'metric':12} {'first':>9} {'last':>9} {'min':>9} {'max':>9}")
    for name in ("avail", "slab", "ui", "pad", "tx", "rx", "aio", "uV"):
        values = [s[name] for _, s in active if s[name] >= 0]
        if values:
            print(f"{name:12} {values[0]:9} {values[-1]:9} {min(values):9} {max(values):9}")
        else:
            print(name, "unavailable")

if __name__ == "__main__":
    summarize(Path(sys.argv[1] if len(sys.argv)>1 else "build/rgpad-xid.log"))
