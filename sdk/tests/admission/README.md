# Admission fixtures

The cases every implementation of the ABI 1.0 admission rule runs (Arclet
`os/abi-1.0.md`): the firmware (`os/kernel/loader/fit.h`, through Arclet's host
tests), `arclet_compat` here (the CLI, the Store and Studio Core use it) and Arclet
Network.

- `consoles.json`: console profiles. `os` is the system version, `abi` the ABI it runs,
  `interfaces` what `query()` answers, then the panel, input and hardware.
- `packages.json`: packages, as the `game.json` a developer writes (`meta`), plus
  `segments` (architecture and ABI of each code segment) and `format` for a
  pre-release package.
- `expected.json`: for each package and console, `fits` or the refusal code.

A new rule or a new interface version adds rows here first.
