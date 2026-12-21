# Arclet SDK

Build one signed game package for ESP32 and ESP32-S3. The SDK owns the public
ABI headers, assets, runtime, native compiler driver and packager, including
[2D helpers](sdk/docs/en/2d.md), [3D](sdk/docs/en/3d.md) and the software
[3D driver](sdk/drivers/soft3d/README.md).
No OS checkout, desktop window, account or network connection is needed to build.

**[Quickstart](https://ostapyrih.github.io/Arclet-Docs/start/) · [SDK guide](https://ostapyrih.github.io/Arclet-Docs/sdk/) · [API reference](https://ostapyrih.github.io/Arclet-Docs/sdk-reference/)** · [Українською](https://ostapyrih.github.io/Arclet-Docs/uk/sdk/)

Tools: [CLI](https://github.com/ostapyrih/Arclet-CLI) · [Studio Core](https://github.com/ostapyrih/Arclet-Studio)

## Install from source

To install released packages instead, follow the [installation guide](https://ostapyrih.github.io/Arclet-Docs/cli-install/).

Use Python 3.10+ on Linux or macOS. These source repositories can be cloned anonymously over HTTPS. From their common parent directory:

```sh
git clone https://github.com/ostapyrih/Arclet-SDK.git
git clone https://github.com/ostapyrih/Arclet-CLI.git
python3 -m venv .venv
. .venv/bin/activate
python -m pip install ./Arclet-SDK ./Arclet-CLI
arclet sdk install 0.1.8 --from ./Arclet-SDK
arclet new jumper "Jumper" --sdk 0.1.8
arclet build jumper
```

Before building, install Espressif's unified Xtensa toolchain (tested with
15.2.0+20251204). Both `xtensa-esp32-elf-gcc` and `xtensa-esp32s3-elf-gcc`
and their G++ counterparts are required. The driver uses
`$PLATFORMIO_CORE_DIR/packages/toolchain-xtensa-esp-elf/bin` (default
`~/.platformio/packages/toolchain-xtensa-esp-elf/bin`). For a custom installation,
set `ARCLET_TOOLCHAIN` to the absolute path of the directory containing both
compilers. WASM projects also require clang++ with wasm32; Arduboy uses patch.

The payload version is in [sdk.json](sdk.json). The [Game UI guide](https://ostapyrih.github.io/Arclet-Docs/ui/)
covers the opt-in widgets and image conversion.

## Source packages

`arclet_sdk.bundle` writes the project as one `.arcb`: sources, manifest, assets and the
SHA-256 of its pinned SDK. Equal sources give equal bytes and one `source_digest`.
Build output, local test data (`studio/`), hidden files, keys and binaries stay out.

```python
from arclet_sdk import bundle
package = bundle.export("jumper")            # package.digest
package.write("jumper/build")                # jumper-0.1.0.arcb
bundle.load("jumper-0.1.0.arcb").build("out", target="esp32s3")
```

An `.arcb` is for publishing, a console installs the `.arc` built from it. The server side
is in progress (Arclet PLAN, 13.1). Libraries must be vendored inside the project.

## One project, one SDK

The package installed by pip is the small **arclet-sdk-manager** Python API;
the exact SDK payload is installed separately in `$ARCLET_HOME/sdks/<version>`
(default `~/.arclet/sdks`). New projects pin their SDK version in the `"sdk"` field of game.json.
Add that field when migrating older games. Do not substitute the game version,
ABI revision or OS version. The resolver never chooses latest or downloads while
building. Reinstalling different content under an existing version fails. Use a
fresh ARCLET_HOME for SDK development. Optional `--sha256` verifies the payload
digest printed by install, not the Git commit or archive bytes.

CLI and Studio call the same Python API:

```python
from arclet_sdk import Project
package = Project.open("jumper").build()  # jumper/build/jumper.arc
```

Intermediate files are unique to each build. Only completed packages replace
output files. Neither the source manifest nor a remote Store draft is modified.
`arclet inspect build/jumper.arc` reads the signed package's SDK, computed
minimum OS, ABI, and capabilities. Set `min_system` only to raise the
supported floor; do not use the SDK version as the OS version. Older packages
can still run locally but need rebuilding for the strict upload workflow.
See the [compatibility format](sdk/docs/compatibility-wire.md).

### Automatic capabilities (SDK payload 0.1.3 and newer)

Build as usual. The build output lists retained SDK calls per target, optional
additions and policy hints. For example, `arc::pressed(ARC_BTN_X)` and
`arc::note(...)` add X and audio to the signed optional capabilities unless
already declared or required. This does **not** make either mandatory. Set
`requires` explicitly when the game cannot work without a feature. Existing
projects keep their pinned SDK; install 0.1.3 or newer in a separate SDK directory and
change only the project's `sdk` field to opt in. No new fields are required.
[Detection coverage and limits](sdk/docs/compatibility-wire.md#build-time-detection).

Developer keys are created under `$ARCLET_HOME/keys` with private permissions.
Use your existing trusted development key via `ARCLET_SIGN_KEY` if needed.
Do not commit keys. A developer key is not a production signing authority.

## Source and licensing

Extracted from [Arclet at de28d31](https://github.com/ostapyrih/Arclet/tree/de28d31aa0ac79bb64db90d1bc6cc7ef8fac8d29).
The [MIT SDK](sdk/LICENSE) includes the [MIT ABI contract](engine/include/LICENSE)
and [examples](sdk/examples/LICENSE-MIT). See the upstream notices for
[Jet](third_party/jet/README.md) and [Arduboy2](third_party/arduboy2/LICENSE.txt).
Engine implementations, firmware builds, flashing, OS tests and release signing
stay in Arclet.

Run `python -m unittest discover -s tests` for manager tests. Set
`ARCLET_TOOLCHAIN` to enable the native parallel-build regression.

## Offline distribution

Each release contains the SDK manager wheel, the SDK payload ZIP and checksums.
Maintainers can produce identical SDK archives from the same checkout without
contacting GitHub:

```sh
python -m arclet_sdk.release . --out dist
```

See the [offline installation guide](https://ostapyrih.github.io/Arclet-Docs/cli-install/#install-offline).

## Published versions

Tool releases use a tag matching the wheel version. See the
[latest release](https://github.com/ostapyrih/Arclet-SDK/releases/latest) and the [version matrix](https://ostapyrih.github.io/Arclet-Docs/versions/).
Each GitHub Release has `release.json` (version, source commit, compatibility
and asset digests) and `SHA256SUMS` (SHA-256 checksums including the manifest).
When upgrading a fixed dependency, use a new tag rather than replacing an
asset. Arclet OS also pins each required archive digest in its own lockfile.

Maintainers: merge the intended version to main, verify the Release candidate
in CI, then push the matching v-tag or run **Actions → Release** on main with
the exact version and `publish: true`. With `publish: false`, that workflow only
produces downloadable artifacts. Publication uses the workflow's repository
permissions; no personal token or firmware signing key is required. There is
no automatic firmware release, and checksums aren't additional signatures.

To regenerate the archives/wheels from committed HEAD with pinned build tools:

```sh
python3.12 -m venv .venv
. .venv/bin/activate
python -m pip install --require-hashes --only-binary=:all: -r tools/release-requirements.txt
python tools/build_release.py --out dist
```

Use an empty dist directory. Source ZIPs use a canonical layout and fixed
metadata. Wheels use the commit timestamp and pinned packaging tools; compare
when using the same Python/build toolchain.

### Moving a game to SDK payload 0.1.5

The game UI kit is now `arc::game_ui` in `<arclet/game_ui.h>` (was `arc::ui` in
`<arclet/ui.h>`); the widgets did not change. `arc::ui` is the name of the system
screens inside Arclet OS, which games cannot use. `system_app.h` and `java_host.h`
moved to the [Arclet OS repository](https://github.com/ostapyrih/Arclet): they were
never available to games. Projects that pin an older payload build as before.

### Two version numbers

The **release tag and manager wheel** share one version; the **SDK payload** that
games pin in `game.json` has its own. They can differ:

| Release tag, manager wheel | SDK payload | Arclet ABI |
| --- | --- | --- |
| `v0.1.8` | 0.1.8 | 0.1 |
| `v0.1.7` | 0.1.7 | 0.1 |
| `v0.1.6` | 0.1.6 | 0.1 |
| `v0.1.5` | 0.1.5 | 0.1 |
| `v0.1.4` | 0.1.3 | 0.1 |
| `v0.1.3` | 0.1.2 | 0.1 |
| `v0.1.1` | 0.1.0 | 0.1 |

There is no `v0.1.2` tag and no SDK payload 0.1.1 or 0.1.4. The manager's built-in release
catalog maps each payload version to its original asset and checksum. Future
manager updates do not replace that asset or move the tag.


### SDK admission policy for game uploads

Edit the accepted game SDK versions only in `sdk/compatibility.json` under
`game_admission`. Native ABI, base OS and required-interface versions are
read from the same file. Regenerate the build-time copies before changing any
consumer:

```sh
python tools/export_game_admission.py --cli ../Arclet-CLI --network ../Arclet-Network --store ../Arclet-Store
python tools/export_game_admission.py --check --cli ../Arclet-CLI --network ../Arclet-Network --store ../Arclet-Store
```

These files are generated, not independent policies. CLI, Network and Store
read them locally, so admission never depends on a live SDK or GitHub fetch.
For an end-to-end fixture from the real HTTP upload and review through a
signed Store catalog, see `tests/integration_admission.py --help`.
