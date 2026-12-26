"""Exercise the artwork-only install without an RG350M."""
from pathlib import Path
import os
import subprocess
import tempfile

with tempfile.TemporaryDirectory() as d:
    root = Path(d)
    (root / "scripts").mkdir()
    (root / "dist").mkdir()
    apps = root / "apps"
    apps.mkdir()
    (apps / "rgpad.opk").touch()
    src = Path("dist/rgpad.png").read_bytes()
    (root / "dist/rgpad.png").write_bytes(src)
    installer = root / "scripts/adam-install.sh"
    installer.write_text(Path("scripts/adam-install.sh").read_text().replace("/media/data/apps", str(apps)))
    remote = root / "scripts/adam-ssh.sh"
    remote.write_text("""#!/bin/sh
if [ -n "$SHORT" ]; then head -c 64 | sh -c "$1"; else sh -c "$1"; fi
""")
    remote.chmod(0o755)
    cmd = ["sh", str(installer), "artwork"]
    subprocess.run(cmd, check=True)
    dest = apps / ".previews/rgpad.png"
    assert dest.read_bytes() == src
    dest.write_bytes(b"keep previous preview")
    assert subprocess.run(cmd, env=dict(os.environ, SHORT="1"), capture_output=True).returncode != 0
    assert dest.read_bytes() == b"keep previous preview"
    assert list(dest.parent.iterdir()) == [dest]
    subprocess.run(cmd, check=True)
    assert dest.read_bytes() == src
    print("First install, interrupted transfer and replacement passed.")
