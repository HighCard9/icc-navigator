"""Package a clean Windows build made by build-windows.cmd."""
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import zipfile

MACHINES = {"ICCNavigator.exe": 0x8664, "ICCInputHost32.exe": 0x14C,
            "ICCInput32.dll": 0x14C, "ExtractWowMaps.exe": 0x8664}


def package(root, sha):
    if not re.fullmatch("[0-9a-f]{40}", sha):
        raise ValueError("Expected a full Git commit SHA")
    header = (root / "src/build_info.h").read_text(encoding="utf-8")
    version = re.search(r'kNavigatorVersion\s*=\s*"([^"]+)"', header)[1]
    paths = [*MACHINES, "README.md", "data/README.md"]
    routes = sorted(p.relative_to(root).as_posix() for p in
                    (root / "data/routes").rglob("*") if p.is_file())
    if "data/routes/sholazar_flying.xml" not in routes:
        raise ValueError("Missing Sholazar route")
    files = {}
    for name in paths + routes:
        data = (root / name).read_bytes()
        if not data:
            raise ValueError(f"Empty file {name}")
        if name in MACHINES:
            offset = struct.unpack_from("<I", data, 60)[0]
            if data[:2] != b"MZ" or data[offset:offset+4] != b"PE\0\0" or (
                    struct.unpack_from("<H", data, offset+4)[0] != MACHINES[name]):
                raise ValueError(f"Wrong Windows binary: {name}")
        files[name] = data
    strings = files["ICCNavigator.exe"].split(b"\0")
    if version.encode() not in strings or not any(
            7 <= len(token) <= 40 and sha.encode().startswith(token)
            for token in strings):
        raise ValueError("Navigator version or commit mismatch")
    digest = {k: hashlib.sha256(v).hexdigest() for k, v in files.items()}
    manifest = {"version": version, "git_sha": sha, "sha256": digest}
    files["manifest.json"] = json.dumps(manifest, sort_keys=True, indent=2).encode()
    dst = root / "dist" / f"ICCNavigator-v{version}-{sha[:7]}.zip"
    dst.parent.mkdir(exist_ok=True)
    tmp = dst.with_suffix(".tmp")
    with zipfile.ZipFile(tmp, "w") as z:
        for name, data in sorted(files.items()):
            entry = zipfile.ZipInfo(name)
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            z.writestr(entry, data, compress_type=zipfile.ZIP_DEFLATED)
    with zipfile.ZipFile(tmp) as z:
        if z.testzip() or any(z.read(k) != v for k, v in files.items()):
            raise ValueError("Archive verification failed")
    tmp.replace(dst)
    return dst


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    commit = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=root, text=True)
    print(package(root, commit.strip()))
