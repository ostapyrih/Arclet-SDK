# Arclet SDK

Build one signed game package for ESP32 and ESP32-S3. The SDK owns the public
ABI headers, assets, runtime, native compiler driver and packager, including
[2D helpers](sdk/docs/en/2d.md) and the optional [Jet rasterizer](sdk/jet/README.md).
No OS checkout, desktop window, account or network connection is needed to build.

[Game API (English)](sdk/docs/en/README.md) · [Документація українською](sdk/docs/uk/README.md) ·
[CLI](https://github.com/ostapyrih/Arclet-CLI) · [Studio Core](https://github.com/ostapyrih/Arclet-Studio)

## Install from source

Use Python 3.10+ on Linux or macOS. These source repositories can be cloned anonymously over HTTPS. From their common parent directory:

```sh
git clone https://github.com/ostapyrih/Arclet-SDK.git
git clone https://github.com/ostapyrih/Arclet-CLI.git
python3 -m venv .venv
. .venv/bin/activate
python -m pip install ./Arclet-SDK ./Arclet-CLI
arclet sdk install 0.1.2 --from ./Arclet-SDK
arclet new jumper "Jumper" --sdk 0.1.1
arclet build jumper
```

Before building, install Espressif's unified Xtensa toolchain (tested with
15.2.0+20251204). Both `xtensa-esp32-elf-gcc` and `xtensa-esp32s3-elf-gcc`
and their G++ counterparts are required. The driver uses
`$PLATFORMIO_CORE_DIR/packages/toolchain-xtensa-esp-elf/bin` (default
`~/.platformio/packages/toolchain-xtensa-esp-elf/bin`). For a custom installation,
set `ARCLET_TOOLCHAIN` to the absolute path of the directory containing both
compilers. WASM projects also require clang++ with wasm32; Arduboy uses patch.

The main checkout currently contains the **0.1.2 preview payload**, available
locally with the commands above. The existing public SDK 0.1.0 release and CLI
default remain unchanged. The [Game UI guide](sdk/docs/en/game-ui.md) documents
the new opt-in widgets and image conversion.

## One project, one SDK

The package installed by pip is the small **arclet-sdk-manager** Python API;
the exact SDK payload is installed separately in `$ARCLET_HOME/sdks/<version>`
(default `~/.arclet/sdks`). New projects set `"sdk": "0.1.0"` in game.json.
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

Developer keys are created under `$ARCLET_HOME/keys` with private permissions.
Use your existing trusted development key via `ARCLET_SIGN_KEY` if needed.
Do not commit keys. A developer key is not a production signing authority.

## Source and licensing

Extracted from [Arclet at de28d31](https://github.com/ostapyrih/Arclet/tree/de28d31aa0ac79bb64db90d1bc6cc7ef8fac8d29).
The [MIT SDK](sdk/LICENSE) includes the [MIT ABI contract](engine/include/LICENSE)
and [examples](sdk/examples/LICENSE-MIT). See the upstream notices for
[Jet](third_party/jet/README.md) and [Arduboy2](third_party/arduboy2/LICENSE.txt).
Engine implementations, firmware builds, flashing, OS tests and release signing
stay in Arclet. The upstream checkout remains usable during migration.

Run `python -m unittest discover -s tests` for manager tests. Set
`ARCLET_TOOLCHAIN` to enable the native parallel-build regression.

## Offline distribution

GitHub Actions attaches an `arclet-sdk-install` artifact: the SDK manager
wheel, `arclet-sdk-0.1.0.zip` and checksums. This is a CI artifact, not a
published firmware or game release. Maintainers can produce identical SDK
archives from the same checkout without contacting GitHub:

```sh
python -m arclet_sdk.release . --out dist
```

Install the manager and CLI wheels from a local wheelhouse, then use the
SDK archive with its trusted SHA-256. See the
[CLI offline instructions](https://github.com/ostapyrih/Arclet-CLI#install-offline-without-cloning).
The SDK payload stays version 0.1.0; the manager wheel is versioned separately.

## Published versions

Tool releases use a tag matching the wheel version, currently `v0.1.1`.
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

This release's **SDK manager wheel is 0.1.1**, while the games still pin
**SDK payload 0.1.0** with Arclet ABI **0.1**. The canonical SDK ZIP and its
hash are unchanged from the tested payload. The manager's built-in release
catalog maps each exact game SDK version to the original asset and checksum.
Future manager updates do not replace that asset or move the tag.
