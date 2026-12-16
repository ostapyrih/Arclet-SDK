"""Create a canonical, portable SDK ZIP from this exact checkout."""
import argparse
import hashlib
import json
from pathlib import Path
import tempfile
from zipfile import ZIP_STORED, ZipFile, ZipInfo

from . import PAYLOAD_ROOTS, _check, _payload


def export(source, out):
    source = Path(source).resolve()
    pin = json.loads((source / "sdk.json").read_bytes())["version"]
    _check(source, pin)
    out = Path(out).resolve()
    if any(out.is_relative_to(source / item) for item in PAYLOAD_ROOTS):
        raise ValueError("Write distribution files outside the SDK payload directories")
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out, prefix=".sdk-release-") as folder:
        tmp = Path(folder)
        payload = tmp / "payload"
        digest = _payload(source, payload)
        archive = tmp / f"arclet-sdk-{pin}.zip"
        # Store-only ZIPs are repeatable on different Python/zlib versions.
        with ZipFile(archive, "w") as z:
            for f in sorted(payload.rglob("*")):
                if f.is_file():
                    member = ZipInfo(f.relative_to(payload).as_posix())
                    member.create_system = 3
                    member.external_attr = 0o100644 << 16
                    z.writestr(member, f.read_bytes(), compress_type=ZIP_STORED)
        sha = hashlib.sha256(archive.read_bytes()).hexdigest()
        receipt = tmp / (archive.name + ".sha256")
        receipt.write_text(f"{sha}  {archive.name}\n")
        (tmp / "sdk-payload.sha256").write_text(digest + "\n")
        files = [f.replace(out / f.name) for f in (archive, receipt, tmp / "sdk-payload.sha256")]
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Arclet SDK source checkout")
    parser.add_argument("--out", type=Path, default=Path("dist"))
    args = parser.parse_args()
    for f in export(args.source, args.out):
        print(f)


if __name__ == "__main__":
    main()
