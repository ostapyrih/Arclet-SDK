"""Verify one exact build through CLI and Store using a real local Network dispatch.

Generate fixtures in Arclet-Network with:
  ARCLET_ISOLATED_BUILD_CAPABILITY=1 ARCLET_COMPAT_FLOW_OUT=/path/to/fixtures \
    go test ./server -run '^TestDeveloperBuildUploadCompatibility$' -count=1
PostgreSQL binaries initdb and pg_ctl must be on PATH. No production services are used.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def verify_flow(args):
    sys.path[:0] = [str(args.cli), str(args.store / "tools"), str(args.os / "os/tools"),
                    str(ROOT / "sdk/tools")]

    import arccatalog
    import arckeys
    import arcrelease
    import catalog_v1
    import ed25519
    import publish
    import reviewed
    from arclet_cli.developer_upload import upload_report

    policy = json.loads((ROOT / "sdk/compatibility.json").read_bytes())["game_admission"]
    with tempfile.TemporaryDirectory() as work:
        root = Path(work)
        # Unique test-only keys. Exercise the same signing and verification as publication.
        project = root / "project.key"
        leaf = root / "store.key"
        for key in (project, leaf):
            seed = os.urandom(32)
            with os.fdopen(os.open(key, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600), "w") as stream:
                stream.write(seed.hex() + "\n")
            key.with_suffix(".pub").write_text(ed25519.public_key(seed).hex() + "\n")
        cert = root / "store.cert"
        arckeys.cert(str(project), str(leaf.with_suffix(".pub")), "store", str(cert))
        project_public = bytes.fromhex(project.with_suffix(".pub").read_text())
        for sdk in policy["supported_sdks"]:
            record = json.loads((args.fixtures / f"{sdk}-review.json").read_bytes())
            game, digest = record["game"], record["sha512"]
            raw = (args.fixtures / f"{sdk}-valid.arc").read_bytes()
            info = upload_report(raw)
            assert ".".join(map(str, info["sdk"])) == sdk
            assert hashlib.sha512(raw).hexdigest() == digest
            private = root / sdk / "private"
            work = root / sdk / "work"
            work.mkdir(parents=True)
            blob = private / "builds" / game / (digest + ".arc")
            blob.parent.mkdir(parents=True)
            blob.write_bytes(raw)
            assets = private / "assets" / game
            assets.mkdir(parents=True)
            for name in set(record["assets"].values()):
                shutil.copyfile(args.fixtures / name, assets / name)
            (folder, package), _ = reviewed.materialize(record, private, work, leaf, cert)
            assert reviewed.checked_body(package.read_bytes(), game)[3] == record["compatibility"]
            site = root / sdk / "site"
            entry = arccatalog.entry(folder, package, catalog_v1.PUBLIC_BASE, site)
            reviewed.annotate_catalog_game(entry, record)
            publish.write_catalogs(site, {"format": 0, "date": "2026-12-21", "games": [entry]},
                                   str(leaf), cert.read_bytes(), arcrelease.sign, catalog_v1.PUBLIC_BASE)
            row, = catalog_v1.read(site, project_public, ed25519.verify)["games"]
            assert row["id"] == game and row["build_sha512"] == digest
            assert row["compatibility"] == record["compatibility"] and row["min_system"] == "0.2.1"
            print(f"PASS SDK {sdk}: CLI preflight, exact Network upload/review, signed Store package and catalog")

            bad = (args.fixtures / f"{sdk}-wrong-abi.arc").read_bytes()
            for fn in [upload_report, lambda data: reviewed.checked_body(data, game)]:
                try:
                    fn(bad)
                except ValueError as exc:
                    assert "ABI 1.1 is not 1.0" in str(exc), exc
                else:
                    raise AssertionError("ABI mismatch accepted")
            print(f"PASS SDK {sdk}: CLI, Network and Store reject the same wrong-ABI package")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ("cli", "store", "os", "fixtures"):
        cli.add_argument("--"+name, type=lambda s: Path(s).resolve(), required=True)
    verify_flow(cli.parse_args())
