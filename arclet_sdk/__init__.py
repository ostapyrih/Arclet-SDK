"""Small common SDK manager API for editors, CI and the Arclet CLI.

An SDK payload is data plus the canonical compiler driver. It lives outside
site-packages, so projects using different SDK releases can build concurrently.
"""
from dataclasses import dataclass
import errno
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

DEFAULT_VERSION = "0.1.0"
PAYLOAD_ROOTS = ("sdk.json", "LICENSE", "sdk", "engine/include", "third_party")
REPOSITORY = "git@github.com:ostapyrih/Arclet-SDK.git"
# Published game payloads are immutable; the wheel and its tag are versioned separately.
# pin -> (GitHub release version, ZIP SHA-256, normalized payload SHA-256)
RELEASES = {
    "0.2.12": ("0.2.12", "82c289ac0902de840ea024c0d0fc62619194607d5c74cbea402a4d7b2e86f4d1", "1cf07a812932a7c4c6590b81ee0af80b9f7278e27daff48c2ec47f03a6a51190"),
    "0.2.11": ("0.2.11", "fe8733ae436003995cba8f748b545e548ad1981c0e138e02c58d676b5ea3946b", "cfeb33f99e14e20b27b386cc630583d6b1928f794cdfb7e7e225c306e7e6a62a"),
    "0.2.10": ("0.2.10", "b68d81d74722f019925cc0a08f1e04da9ccea5308e8f38a56cee1b9a233237a4", "7170960a8f4192ab9be723c2da66534b0259027e45f4bed1f39e843a3ad9f462"),
    "0.1.12": ("0.1.12", "81e700b01e7bef1c57dcac41eaa26b370d8e76421f7befc1bf5afc81b463cc54", "fb244b9aff630d6be38df32262098f69bc599503b97e42b274aea22672d6d0c1"),
    "0.2.8": ("0.2.8", "bcf1d80e468e893dd771d9c1d9648290537ae5376c228ec4e185340708f27cf7", "c9a7d547bca88bd9c615563d4c486095e3d687a7a4f822c5df5ab5860cabcecc"),
    "0.2.9": ("0.2.9", "f58529cb453e1dcfead0da1eef826f8b35784905efd7c7e42376918de20a2716", "9523bf734c055de76cd8b6a60a72d64981405718fb08b141737d3f11fe7a5efd"),
    "0.2.7": ("0.2.7", "08f3740b447d2dca7e9bcbfa616aa0cb55a9dd14cb4900a9513d64639140d784", "d79d875fdac4e90440b4f8b8742f483c19c5b04cee0f2320ead85c6bf02352a2"),
    "0.2.6": ("0.2.6", "e1f56ee74ab8752aa2885cdbdc07788da86dce9aa8a0dc8b8d64c9770be4a01a", "5e4947771ab375c864ddf8e158f91829ff4b016a6e62e08279985215d3d3b9cf"),
    "0.2.5": ("0.2.5", "991b2004e4509099eb5783525e5c89729b6d8bd2238bc05960cc62144fad8d0f", "5f9ae3e83335c0bd120699949a05754f3177eb95c9b9b67f1b924399af432eb2"),
    "0.2.4": ("0.2.4", "c6f9beb497ace1a1472da2742d0fe54316a20e00f0c93f76c81171d230df3252", "1b75a78eeee3741f1caef16eb05c53ab97fdc25c5416c7de030c653e6fb1aaf4"),
    "0.2.3": ("0.2.3", "0258ebc61d1b1782d8d91377dc835946e75965f09933a5c11d9a84a38f48ec6e", "c04bf6d2dede12a7f3cc14956dc4dfc55cb21c0f425114dca83b39568831e227"),
    "0.2.2": ("0.2.2", "f41e0d4e346f51f5ee5497804d4928cd261a9c6d22b7eb50f1f613040737bc5c", "4ae01af381f242eda58cc12186437a50e94ec759a9cff0b6c60807bf3b7ed779"),
    "0.2.1": ("0.2.1", "efa4a7ce07ba9e8496c49240966b67c05eea3be009f6bddada56abe432ba0252", "84c852d7d7f162692b683bbefc560786926734eedb16a49aad322cec6d855c8e"),
    "0.2.0": ("0.2.0", "572dc3c0101c1ced6ee52df75a0520e67b7d3bbc663757d4c338cec882689cae", "db81dccff1e61b1b1baba83534f5bf68a85d107427a1a4481f68900c19b1299a"),
    "0.1.11": ("0.1.11", "dcc620b5cb125a2b7c1aeb97cdd0337673de925d443f9286694c2cb14085b113", "4563f0270f1f9a7958c39dba6b2a7a3f77b0958365321a91d40dad8c0fa28d8a"),
    "0.1.10": ("0.1.10", "24e4071653e581be72a5a283db542453680f10b52219e8dbe7eb9303d6f43c38", "54f78fb29e9991f8a5f185bedc70214c017183b09d683cfb820bf564f0179f92"),
    "0.1.9": ("0.1.9", "ca57060ff951815cfaf12db4192442c34af966cd9395ad064833093cbd813ca4", "15f92ece6b5226a9f5fd62636cc49468fad9add810a2f40dcbc56b07fa4db963"),
    "0.1.8": ("0.1.8", "cfeebe3969d71825322f8bda063209be473da5ecf8629798c5f39103aa1a49c5", "73271c0d145ea737858793d8588aa92b21e6e60993bc74f363a95f69fa950164"),
    "0.1.7": ("0.1.7", "9686a4a06328a166ddd72c908e211def6e61ea9805bbb6371c05dff492596f27", "87e67e1b282a9c8b5dc9a8428892b75ebbabbe677a7f859b329805cffe123f29"),
    "0.1.6": (
        "0.1.6",
        "8c12d0d3e6f7f4555db8433bff4d1e799c58032edb7dc73d94dc6412eb72d4ad",
        "1256eccd87fa77d3a546c88f8b380149c80853ee5bac9a895810b3d245504178",
    ),
    "0.1.5": (
        "0.1.5",
        "15684c9c8bd8c360cdc8f15f717ca46dd14e7108e359c0e76d1821177d1cd813",
        "e311d6bb1f474edc0b81976bd03091957da4fa9390a7a37756080d500ffa0fb5",
    ),
    "0.1.3": (
        "0.1.4",
        "45076f753889521013a3126c531a1d2e134844e8a09ab8cbbfb849d1d862eb0c",
        "47e0cc88fd53762a4679e535c09aa560507c2a8dd0cec23f772069c45382afd1",
    ),
    "0.1.0": (
        "0.1.1",
        "2a36b2de56c4d5afdd4973f1810704afd3597f33889a7ef0422f9949851b9cbb",
        "9fcb396712d2fba3f942d6a685675654f901d4920b0e219596070b2f0c5fcd28",
    ),
    "0.1.2": (
        "0.1.3",
        "c5e2218dfdc47319675020da40d8d702ddaa1140bc636c7def8be24db6e645f6",
        "7ed3fb5f24c55bbd3ebb0047a4a84d4e52c15522b0084c8fed9e59f120329934",
    ),
}


def home():
    return Path(os.environ.get("ARCLET_HOME", Path.home() / ".arclet")).expanduser().resolve()


def version(value):
    if not isinstance(value, str) or not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", value):
        raise ValueError('Specify an exact SDK version in game.json, e.g. "sdk": "0.1.0"')
    return value


def game_id(value):
    if not isinstance(value, str) or not re.fullmatch(r"[a-z0-9][a-z0-9_-]{0,26}", value):
        raise ValueError("Invalid game ID; use 1–27 lowercase letters, digits, _ or -")
    return value


def metadata(directory):
    data = json.loads((Path(directory) / "game.json").read_bytes())
    if not isinstance(data, dict):
        raise ValueError("Expected a JSON object in game.json")
    return data


def _check(root, expected):
    info = json.loads((root / "sdk.json").read_bytes())
    if info.get("format") != 1 or info.get("version") != version(expected):
        raise ValueError(f"Expected SDK {expected} in {root}")
    for path in ("sdk/tools/build_game.py", "sdk/tools/arcpack.py", "sdk/template/game.json",
                 "sdk/include/arclet/arclet.h", "engine/include/arclet/system_api.h",
                 "third_party/jet/LICENSE", "third_party/arduboy2/LICENSE.txt"):
        if not (root / path).is_file():
            raise ValueError(f"Incomplete SDK: missing {path}")
    return root


def sdk_root(pin):
    root = home() / "sdks" / version(pin)
    if not root.is_dir():
        raise ValueError(f"SDK {pin} is not installed. Run arclet sdk install --help for available sources.")
    return _check(root, pin)


def _payload(source, staging):
    """Copy only SDK inputs from a trusted checkout, not .git, keys or build output."""
    digest = hashlib.sha256()
    for item in PAYLOAD_ROOTS:
        entry = source / item
        if entry.is_symlink() or source not in entry.resolve().parents:
            raise ValueError(f"Invalid SDK path: {item}")
        # Windows paths compare without case, so sort by the names themselves: the digest is the same everywhere.
        found = sorted(entry.rglob("*"), key=lambda path: path.relative_to(source).parts) if entry.is_dir() else [entry]
        for path in found:
            name = path.relative_to(source)
            if set(name.parts) & {"build", "__pycache__", ".git", ".venv", "dist"}:
                continue
            if path.is_symlink():
                raise ValueError(f"SDK must not contain links: {name}")
            if path.is_dir() or path.suffix in (".pyc", ".key") or path.name == ".DS_Store":
                continue
            if not path.is_file():
                raise ValueError(f"Invalid SDK file: {name}")
            target = staging / name
            target.parent.mkdir(parents=True, exist_ok=True)
            data = path.read_bytes()
            target.write_bytes(data)
            digest.update(name.as_posix().encode() + b"\0" + hashlib.sha256(data).digest())
    return digest.hexdigest()


def _unzip(archive, digest, scratch):
    """Accept only a verified, bounded, regular-file SDK archive. Never extractall()."""
    if not isinstance(digest, str) or not re.fullmatch("[0-9a-f]{64}", digest):
        raise ValueError("--archive requires --archive-sha256 with a trusted 64-character SHA-256")
    archive = Path(archive)
    with archive.open("rb") as source:
        blob = source.read(16 * 1024 * 1024 + 1)
    if len(blob) > 16 * 1024 * 1024:
        raise ValueError("SDK archive exceeds 16 MiB")
    if hashlib.sha256(blob).hexdigest() != digest:
        raise ValueError("SDK archive SHA-256 mismatch")
    import io
    try:
        with zipfile.ZipFile(io.BytesIO(blob)) as contents:
            entries = contents.infolist()
            if len(entries) > 2048 or sum(entry.file_size for entry in entries) > 64 * 1024 * 1024:
                raise ValueError("SDK archive exceeds its declared size limits")
            seen = set()
            for entry in entries:
                name = entry.filename
                parts = name.split("/")
                mode = (entry.external_attr >> 16) & 0o170000
                if (not all(parts) or any(part in (".", "..") for part in parts)
                        or "\\" in name or ":" in name or "\x00" in entry.orig_filename
                        or mode not in (0, 0o100000)
                        or not any(name == root or name.startswith(root + "/") for root in PAYLOAD_ROOTS)
                        or name.casefold() in seen):
                    raise ValueError(f"Invalid SDK archive path: {name!r}")
                seen.add(name.casefold())
                dst = scratch.joinpath(*parts)
                dst.parent.mkdir(parents=True, exist_ok=True)
                with dst.open("xb") as out:
                    out.write(contents.read(entry))
    except (zipfile.BadZipFile, RuntimeError) as e:
        raise ValueError(f"Invalid SDK archive: {e}") from e


def _installed(target, pin, digest):
    if target.is_symlink() or (target / "SHA256").read_text().strip() != digest:
        raise ValueError(f"Different content already installed for SDK {pin}; refusing to replace it")
    return sdk_root(pin)


def install(pin, *, source=None, commit=None, archive=None, archive_sha256=None, sha256=None):
    """Install a trusted checkout, checksum-verified archive or exact GitHub commit."""
    version(pin)
    if sum(x is not None for x in (source, commit, archive)) != 1:
        raise ValueError("Specify exactly one of source, commit or archive")
    if archive is None and archive_sha256 is not None:
        raise ValueError("--archive-sha256 requires --archive")
    parent = home() / "sdks"
    parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=parent) as tmp:
        if archive is not None:
            source = Path(tmp) / "archive"
            _unzip(archive, archive_sha256, source)
        if commit is not None:
            if not re.fullmatch("[0-9a-f]{40}", commit):
                raise ValueError("Specify the full 40-character SDK commit ID")
            source = Path(tmp) / "checkout"
            subprocess.run(["git", "init", "-q", source], check=True)
            subprocess.run(["git", "fetch", "--depth=1", REPOSITORY, commit], cwd=source, check=True)
            subprocess.run(["git", "checkout", "-q", "--detach", commit], cwd=source, check=True)
        stage = Path(tmp) / "sdk-stage"
        digest = _payload(Path(source).resolve(), stage)
        _check(stage, pin)
        if sha256 is not None and digest != sha256:
            raise ValueError("SDK payload checksum mismatch")
        (stage / "SHA256").write_text(digest + "\n")
        target = parent / pin
        if target.exists():
            return _installed(target, pin, digest)
        try:
            stage.rename(target)
        except OSError as e:
            if e.errno not in (errno.ENOTEMPTY, errno.EEXIST):
                raise
            return _installed(target, pin, digest)
    return target


def remove(pin):
    """Delete one installed SDK. Games pinned to it need it installed again."""
    parent = home() / "sdks"
    target = parent / version(pin)
    if target.is_symlink() or not target.is_dir():
        raise ValueError(f"SDK {pin} is not installed")
    # Moved aside first: an interrupted removal must not leave half of an SDK under its version.
    with tempfile.TemporaryDirectory(dir=parent, prefix=".removed-", ignore_cleanup_errors=True) as aside:
        try:
            target.rename(Path(aside) / pin)
        except PermissionError as e:
            raise ValueError(f"SDK {pin} is in use. Close what is building with it and try again") from e


def install_published(pin, *, sha256=None):
    """Download only a known versioned release; never follow a latest pointer."""
    from urllib import error, request
    version(pin)
    entry = RELEASES.get(pin)
    if not entry:
        raise ValueError(f"SDK {pin} is not in this manager's release catalog; upgrade the manager or use --archive")
    release, archive_hash, payload_hash = entry
    if sha256 and sha256 != payload_hash:
        raise ValueError("SDK payload SHA-256 does not match the published version")
    dest = home() / "sdks" / pin
    if dest.exists():
        return _installed(dest, pin, payload_hash)
    url = f"https://github.com/ostapyrih/Arclet-SDK/releases/download/v{release}/arclet-sdk-{pin}.zip"
    with tempfile.TemporaryDirectory(prefix="arclet-sdk-download-") as folder:
        archive = Path(folder) / f"arclet-sdk-{pin}.zip"
        try:
            with request.urlopen(url, timeout=30) as response:
                data = response.read(16 * 1024 * 1024 + 1)
        except error.URLError as exc:
            raise ValueError(f"SDK {pin} could not be downloaded: {exc.reason}; use --archive to install offline") from exc
        if len(data) > 16 * 1024 * 1024:
            raise ValueError("SDK archive exceeds 16 MiB")
        archive.write_bytes(data)
        return install(pin, archive=archive, archive_sha256=archive_hash, sha256=payload_hash)


@dataclass(frozen=True)
class Project:
    path: Path
    id: str
    sdk: Path

    @classmethod
    def open(cls, directory):
        root = Path(directory).resolve()
        data = metadata(root)
        return cls(root, game_id(data.get("id")), sdk_root(data.get("sdk")))

    @classmethod
    def create(cls, directory, title=None, *, pin=DEFAULT_VERSION, starter="template"):
        root = Path(directory).absolute()
        gid = game_id(root.name)
        template = {"template": "template", "sessions": "examples/session-lab"}[starter]
        if root.exists():
            raise FileExistsError(root)
        title = title or gid.replace("-", " ").title()
        src = sdk_root(pin) / "sdk" / template
        data = metadata(src)
        data.update(id=gid, sdk=pin, name={lang: title for lang in data["name"]},
                    author="", version="0.1.0")
        shutil.copytree(src, root)
        (root / "game.json").write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        return cls.open(root)

    def build(self, *, output=None, report=False, target=None):
        """One process and scratch directory per run. Publish only successful packages.

        Without target the package holds every console architecture. Server code is
        built once into <id>.server.wasm next to it: consoles never receive it."""
        dest = Path(output).resolve() if output else self.path / "build"
        dest.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=dest, prefix=".arclet-") as tmp:
            args = [sys.executable, "-X", "utf8", "-IB", self.sdk / "sdk/tools/build_game.py", self.path]
            if report:
                args.append("--memory-report")
            if target:
                args += ["--target", target]
            subprocess.run(args, env=dict(os.environ, ARCLET_BUILD_DIR=tmp, PYTHONUTF8="1"), check=True)
            package = self.id + ".arc"
            products = Path(tmp) / "games"
            if not (products / package).is_file():
                raise ValueError("No matching package produced; did the project ID change?")
            server = self.id + ".server.wasm"
            (dest / server).unlink(missing_ok=True)
            for item in [*products.glob("*.arc"), *products.glob(server)]:
                item.replace(dest / item.name)
        return dest / package
