"""Source packages (.arcb): one immutable input for every build target.

An .arcb is a ZIP of stored entries in a single canonical byte form, so equal
sources give an equal digest on every machine. The first entry, arcb.json, pins
the game, its SDK payload and the SHA-256 of each file. Libraries a game needs
are either vendored in the project or part of that SDK payload.
"""
from dataclasses import dataclass
import hashlib
import io
import json
import os
from pathlib import Path
import re
import tempfile
import unicodedata
import zipfile

from . import Project, RELEASES, game_id, metadata, sdk_root, version

FORMAT = 1
RECIPE = "arclet-sdk"  # Project.build() of the pinned SDK
INDEX = "arcb.json"
MAX_FILES = 2048
MAX_BYTES = 32 * 1024 * 1024
# Build output, local test data and local environments are never game sources.
SKIP_TOP = {"build", "dist", "studio"}
SKIP_DIRS = {"__pycache__", "node_modules"}
SKIP_SUFFIXES = {".arc", ".arcb", ".elf", ".o", ".pyc", ".wasm", ".key", ".pem"}


@dataclass(frozen=True)
class Bundle:
    index: dict
    files: dict
    blob: bytes

    @property
    def digest(self):
        """The source_digest: SHA-512 of the exact package bytes."""
        return hashlib.sha512(self.blob).hexdigest()

    def summary(self):
        return dict(id=self.index["id"], version=self.index["version"], sdk=self.index["sdk"]["version"],
                    source_digest=self.digest, files=len(self.files), bytes=len(self.blob))

    def write(self, directory):
        folder = Path(directory).resolve()
        folder.mkdir(parents=True, exist_ok=True)
        target = folder / f"{self.index['id']}-{self.index['version']}.arcb"
        with tempfile.TemporaryDirectory(dir=folder, prefix=".arclet-") as work:
            staged = Path(work) / target.name
            staged.write_bytes(self.blob)
            staged.replace(target)
        return target

    def extract(self, directory):
        """Write the sources into a new directory."""
        root = Path(directory)
        root.mkdir(parents=True)
        for name, data in self.files.items():
            path = root.joinpath(*name.split("/"))
            path.parent.mkdir(parents=True, exist_ok=True)
            with path.open("xb") as out:
                out.write(data)
        return root

    def build(self, output, *, target=None):
        """Build from the package alone, with exactly the SDK payload it pins."""
        pin = self.index["sdk"]
        if _payload_digest(pin["version"]) != pin["sha256"]:
            raise ValueError(f"Installed SDK {pin['version']} is not the payload this package was made with")
        with tempfile.TemporaryDirectory(prefix="arclet-source-") as work:
            return Project.open(self.extract(Path(work) / self.index["id"])).build(output=output, target=target)


def _payload_digest(pin):
    return (sdk_root(pin) / "SHA256").read_text().strip()


def _name(value):
    parts = value.split("/")
    if (not value or len(value.encode()) > 240 or value != unicodedata.normalize("NFC", value)
            or re.search(r'[\x00-\x1f\x7f<>:"|?*\\]', value)
            or any(p in ("", ".", "..") or p[-1] in ". " for p in parts)):
        raise ValueError(f"File name is not portable: {value!r}")
    return value


def _encode(index, files):
    """The only byte form of these sources. Reading re-encodes to enforce it."""
    if len(files) > MAX_FILES or sum(map(len, files.values())) > MAX_BYTES:
        raise ValueError(f"Game sources are limited to {MAX_FILES} files and {MAX_BYTES >> 20} MiB")
    if INDEX in files:
        raise ValueError(f"{INDEX} is reserved")
    names = {}
    for name in files:
        # A file and a folder, or two spellings, must not collide on any system.
        parts = _name(name).split("/")
        for depth in range(1, len(parts) + 1):
            path = "/".join(parts[:depth])
            kind = (path, depth == len(parts))
            if names.setdefault(path.casefold(), kind) != kind:
                raise ValueError(f"File names collide: {name}")
    order = sorted(files, key=str.encode)
    index = dict(index, files={name: hashlib.sha256(files[name]).hexdigest() for name in order})
    head = json.dumps(index, ensure_ascii=False, separators=(",", ":")).encode()
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w", zipfile.ZIP_STORED) as archive:
        for name, data in [(INDEX, head), *((name, files[name]) for name in order)]:
            entry = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0))
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            archive.writestr(entry, data)
    return Bundle(index, {name: files[name] for name in order}, out.getvalue())


def _index(meta, sdk_digest):
    number = meta.get("version")
    if not isinstance(number, str) or not re.fullmatch(r"(0|[1-9]\d{0,4})(\.(0|[1-9]\d{0,4})){2}", number):
        raise ValueError('Set an exact game version in game.json, e.g. "version": "1.0.0"')
    return dict(format=FORMAT, recipe=RECIPE, id=game_id(meta.get("id")), version=number,
                sdk=dict(version=version(meta.get("sdk")), sha256=sdk_digest))


def export(directory):
    """Package the project's own files. The pinned SDK must be installed."""
    root = Path(directory).resolve()
    files, size = {}, 0
    for folder, folders, names in os.walk(root):
        base = Path(folder)
        for name in list(folders):
            skip = name.startswith(".") or name in SKIP_DIRS or (base == root and name in SKIP_TOP)
            if skip:
                folders.remove(name)
            elif (base / name).is_symlink():
                raise ValueError(f"Game sources must not contain links: {(base / name).relative_to(root).as_posix()}")
        for name in names:
            path = base / name
            if name.startswith(".") or path.suffix.lower() in SKIP_SUFFIXES:
                continue
            label = path.relative_to(root).as_posix()
            if path.is_symlink() or not path.is_file():
                raise ValueError(f"Game sources must not contain links: {label}")
            size += path.stat().st_size
            if len(files) >= MAX_FILES or size > MAX_BYTES:
                raise ValueError(f"Game sources are limited to {MAX_FILES} files and {MAX_BYTES >> 20} MiB")
            label = unicodedata.normalize("NFC", label)
            if label in files:
                raise ValueError(f"File names collide: {label}")
            files[label] = path.read_bytes()
    if "game.json" not in files:
        raise ValueError("Expected game.json in the project")
    meta = metadata(root)
    return _encode(_index(meta, _payload_digest(meta.get("sdk"))), files)


def load(source):
    """Read an untrusted .arcb. Accept only the canonical bytes."""
    if isinstance(source, bytes):
        blob = source
    else:
        with Path(source).open("rb") as stream:
            blob = stream.read(2 * MAX_BYTES + 1)
    if len(blob) > 2 * MAX_BYTES:
        raise ValueError("Source package is too large")
    try:
        with zipfile.ZipFile(io.BytesIO(blob)) as archive:
            entries = archive.infolist()
            if len(entries) > MAX_FILES + 1 or any(e.compress_type != zipfile.ZIP_STORED or e.file_size > len(blob)
                                                   for e in entries) or sum(e.file_size for e in entries) > len(blob):
                raise ValueError("Source package exceeds its limits")
            files = {e.filename: archive.read(e) for e in entries}
        head = json.loads(files.pop(INDEX))
        meta = json.loads(files["game.json"])
        digest = head["sdk"]["sha256"]
        if not isinstance(digest, str) or not re.fullmatch("[0-9a-f]{64}", digest):
            raise ValueError("Invalid SDK digest")
        bundle = _encode(_index(meta, digest), files)
    except (zipfile.BadZipFile, KeyError, TypeError, AttributeError, RuntimeError, NotImplementedError,
            RecursionError, UnicodeError, json.JSONDecodeError) as error:
        raise ValueError(f"Invalid source package: {type(error).__name__}") from error
    if bundle.blob != blob:
        raise ValueError("Source package is not in canonical form")
    return bundle


def published(bundle):
    """True when anyone can fetch the SDK payload this package pins."""
    pin = bundle.index["sdk"]
    return pin["version"] in RELEASES and RELEASES[pin["version"]][2] == pin["sha256"]
