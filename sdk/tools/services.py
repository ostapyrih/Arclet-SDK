"""Offline service header generation. Never contacts Arclet Network."""
from pathlib import Path

KEYS = ("matches", "runtime", "awards")


def flags(value):
    # Old local manifests may contain a cloud hint. Leave it on disk only.
    if isinstance(value, dict):
        if "storage" in value:
            raise ValueError("services.storage was retired; remove it from game.json and use Cloud Database if needed")
        value = {k:v for k,v in value.items() if k != 'cloud'}
    if not isinstance(value, dict) or any(k not in KEYS or type(v) is not bool for k, v in value.items()):
        raise ValueError("services must contain only boolean flags: " + ", ".join(KEYS))
    return value


def inferred(meta):
    defaults = {}
    if (meta.get('sessions') or meta.get('server') or
            any('match' in meta.get(group, {}).get('features', []) for group in ('uses', 'requires'))):
        defaults['matches'] = True
    if meta.get('server'):
        defaults['runtime'] = True
    if meta.get('achievements'):
        defaults['awards'] = True
    return defaults


def header(meta, directory):
    selected = {**inferred(meta), **flags(meta.get("services", {}))}
    with (Path(directory) / "arclet_services.h").open("w") as out:
        print("#pragma once", file=out)
        for key in KEYS:
            print(f"#define ARCLET_SERVICE_{key.upper()} {int(selected.get(key, False))}", file=out)


