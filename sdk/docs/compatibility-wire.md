# Game package compatibility record, ACMP v1

An ordinary ACL0 game has its existing header, 256-byte ARCM, segment
table and aligned segment bodies. New SDK builds put one 60-byte ACMP record
immediately after the aligned last segment, immediately before the existing
optional ARCC certificate and ARSG signature. No header/table offsets for
existing sections, ARCM definitions, header flags, or native ABI change.

Integers are little-endian. Byte offsets within ACMP:

| Offset | Bytes | Value |
| ---: | ---: | --- |
| 0 | 4 | ASCII ACMP |
| 4 | 2 | Schema 1 |
| 6 | 2 | Record length 60 |
| 8 | 6 | Exact SDK payload version (three u16, not all zero) |
| 14 | 6 | Minimum Arclet OS (three u16, each 0–255, not all zero) |
| 20 | 6 | Computed OS floor (same bounds as minimum OS) |
| 26 | 2 | Flags: 0 if minimum equals floor, 1 if minimum is higher |
| 28 | 32 | SHA-256 of bytes starting at ACL0 through byte 27 of ACMP |

Check the ordered native/Xtensa/optional WASM segments and existing ARCM
capability masks before using the metadata. ARCM and segment fields are the
only sources for required/optional buttons, features, axes, display, RAM,
architecture and ABI. ARCM used masks include the required bits. To display
optional buttons/features subtract that required set. Optional axes appears
only when axes used is greater than axes required; it is an available total,
not the difference. SHA-256 is not a developer signature: an authenticated
client can generate a report itself. The existing ARSG trust policy remains
unchanged. Store review signs exactly the validated body including ACMP with
the existing trusted publishing key, replacing only the previous signing
envelope. Per-architecture builds recompute ACMP for each complete package.

The SDK's compatibility matrix pins a verified complete SystemApi interface
and supported format/capability rules to Arclet OS 0.1.36
(`8d05c699`, which locked the exact tested ABI headers). Since a game can
call arbitrary members via SystemApi pointers, the computed value is a
**conservative supported floor**, not a claim that no earlier firmware
can run a particular game. A project's `min_system` may raise but not
lower it. SDK, Game ABI, minimum OS, and game version are independent.
Unknown matrix claims or changed unaudited ABI headers fail the build.
SDK Game UI is bundled code, not a firmware API. 3D (`"3d"`) is: its calls are
`SystemApi::r3d_*`, drawn by a driver module the console loads (OS 0.1.54 and newer).

A legacy package without ACMP still runs through the established offline
compatibility rules; its SDK and computed OS minimum are **unknown**, not
0.0.0. New Developer Console uploads must be rebuilt from the compatible SDK
when the upload rule is enabled. Previously installed/published games are
not retroactively rejected. An older firmware loader does not itself gate
on ACMP when sideloading; the Store uses the verified reported minimum
when filtering new releases. See [SDK quickstart](../../README.md).

## Build-time detection

Starting with game SDK 0.1.3, the ordinary Xtensa build takes the union of
**retained** SDK markers in the final linked ELFs of this particular package.
Markers are local labels, not runtime logging, a C++ text scan or new fields
in the package. Discarded helpers do not contribute. A retained conditional
call is potential use, not proof it will run on every device.

| Source | Result |
| --- | --- |
| Constant masks in `arc::held`, `pressed`, `released`, `repeat` | Add to optional buttons. Dynamic masks get a reminder, not a guess. |
| `arc::note`, `arc::music`, ArduboyTones playback, `arc::rumble` | Add optional audio or rumble. Explicit requirements still take precedence. |
| Network status, local/match wrappers, Sessions, Services, Achievement | Build hints only. Declare access, hosts and policies explicitly. SDK service flags do not enable account permissions. |
| Game/server segments, sessions and world policies | Existing targets, layout, ABI and structural features; known WASM function export names are advisory, not a signature check or provider selection. |
| Display and axes, extra heap, required controls | Existing declarations and defaults. Missing `requires` still means core buttons. Static module allocation is reported separately from dynamic game heap. |

Use `arclet inspect path/to/game.arc` to see the final signed metadata.
The compatibility floor is computed from the merged set. Per-architecture
packages are resolved independently. Detection cannot see raw SystemApi
pointer calls, input snapshots, every indirect call or runtime allocation;
declare these in `game.json` as needed. Absence of markers is not proof of
non-use. Build hints are not trust evidence for the Store.
