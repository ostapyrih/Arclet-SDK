"""Small common SDK manager API for editors, CI and the Arclet CLI.

An SDK payload is data plus the canonical compiler driver. It lives outside
site-packages, so projects using different SDK releases can build concurrently.
"""
from dataclasses import dataclass
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

DEFAULT_VERSION = "0.1.0"
REPOSITORY = "git@github.com:ostapyrih/Arclet-SDK.git"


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
        raise ValueError(f"SDK {pin} is not installed. Run arclet sdk install {pin} --from <checkout>")
    return _check(root, pin)


def _payload(source, staging):
    """Copy only SDK inputs from a trusted checkout, not .git, keys or build output."""
    digest = hashlib.sha256()
    for item in ("sdk.json", "LICENSE", "sdk", "engine/include", "third_party"):
        entry = source / item
        if entry.is_symlink() or source not in entry.resolve().parents:
            raise ValueError(f"Invalid SDK path: {item}")
        for path in sorted(entry.rglob("*")) if entry.is_dir() else [entry]:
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


def install(pin, *, source=None, commit=None, sha256=None):
    """An explicit local checkout or a full commit from the official SSH remote."""
    version(pin)
    if (source is None) == (commit is None):
        raise ValueError("Specify a trusted checkout or an exact Git commit")
    parent = home() / "sdks"
    parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=parent) as tmp:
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
            if (target / "SHA256").read_text().strip() != digest:
                raise ValueError(f"Different content already installed for SDK {pin}; refusing to replace it")
            return sdk_root(pin)
        stage.rename(target)
    return target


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
        template = {"template": "template", "sessions": "examples/session-lab",
                    "world": "examples/pixel-yard"}[starter]
        if root.exists():
            raise FileExistsError(root)
        title = title or gid.replace("-", " ").title()
        src = sdk_root(pin) / "sdk" / template
        data = metadata(src)
        data.update(id=gid, sdk=pin, name={lang: title for lang in data["name"]},
                    author="", version="0.1.0")
        if starter == "world":
            data["world"]["player_servers"] = False
        shutil.copytree(src, root)
        (root / "game.json").write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        return cls.open(root)

    def build(self, *, output=None, report=False):
        """One process and scratch directory per run. Publish only successful packages."""
        dest = Path(output).resolve() if output else self.path / "build"
        dest.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=dest, prefix=".arclet-") as tmp:
            args = [sys.executable, "-IB", self.sdk / "sdk/tools/build_game.py", self.path]
            if report:
                args.append("--memory-report")
            subprocess.run(args, env=dict(os.environ, ARCLET_BUILD_DIR=tmp), check=True)
            package = self.id + ".arc"
            products = Path(tmp) / "games"
            if not (products / package).is_file():
                raise ValueError("No matching package produced; did the project ID change?")
            for item in products.glob("*.arc"):
                item.replace(dest / item.name)
        return dest / package
