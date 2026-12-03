# Editor revision: small-step implementation ledger

Signed: President. This is a task ledger, not a claim that planned systems are complete. Preserve user source changes and the public/private split.

## Agreed workflow

- A single editable bundled project is the working base. The creator supplies backups; there is no protected reset template. Existing independent projects remain supported.
- One current build lives at `build/`; `Build.ps1` recreates the entire output on request, including project data and saves. Compiler intermediates are reused. Do not generate full builds after each implementation step. ZIP packaging is separate.
- Use focused checks and cross-review during individual changes; broader integration and hands-on checks belong at milestones.

## Ordered work

| Step | Goal | Status / next evidence |
|---|---|---|
| 01 | On-demand single-folder build | Script and documentation added; syntax/tool discovery checked; user-invoked full rebuild remains to be verified. |
| 02 | Editable bundled-project ownership | Implemented in source: Editor opens `build/labs/content` directly; existing independent projects remain openable. Full rebuilt entry journey remains to be verified. |
| 03 | Complete asset and reference inventory | Source inventory and read-only project move/conflict and literal-reference preview are available. Dynamic/unquoted references still require review; preview UI verification remains open. |
| 04 | Coordinated type-first asset migration | Bundled images and audio organized in source; definitions, catalog, attribution, read compatibility and generation ownership adapted. CMake inventory, paths and syntax checked; integrated build and old/new project journeys remain pending. |
| 05 | Engine/content update merge | Pending. Preserve creator-edited bundled content and report conflicts; no hidden protected reset template. |
| 06 | Scene tree and mode palettes | Pending. Left tree uses categories and organizational groups without transform parenting; right surface follows selection/mode, with subfolders as category filters. |
| 07 | Selection and terrain properties | Pending. Pick must reach overlapping instances; add empty-space deselection and controls. Terrain collision is per shape, enabled by default; disabling collision keeps its visual shape/material. |
| 08 | Family registry and inheritance | Pending. Multiple ordered families; later family defaults win, then definition overrides, then placement overrides. Unoverridden values inherit edits live. |
| 09 | Family interactions | Pending. Demonstrate registered projectile/enemy interaction rules and preserve object/runtime state ownership. |
| 10 | Soundboards and audio editor | Pending. Material plus action chooses footsteps and combat impacts; actor/action then project fallback, otherwise silence and diagnostics. Playback and hearing/noise emission are independent. Include pitch and variance, current supported ambient/stealth parameters, per-level music and editor playback option. |
| 11 | BOR actor and animation editor | Pending. Use OpenBORStats workflows and BOR-style definitions for supported runtime features; flag unsupported commands. Frames, timing, origins, boxes and shared runtime test arena. |
| 12 | EasyRPG-inspired database surfaces | Ongoing. Bind existing services and preserve authoritative files/shared drafts; do not imply unimplemented features are bound. |
| 13 | Background editor | Ongoing foundation; polish a separate editor surface using Open Surge Studio as reference. |
| 14 | Prefab editor | Pending. Separate visually distinct context using level-editor interactions; categories/groups do not imply prefab behavior until explicit save. |

Later studies: Godot DTK biome terrain, MakeHuman/sprite generation, tree and rock generators, object-derived heightmaps, glTF prefab import, foliage, water and material reactions. Browser export is optional; macOS/Safari are not targets.

## Current migration facts

The bundled source stores textures, wall images, generated maps, bitmap font images and inspection art under `assets/game/images/`; music and sound clips live under `assets/game/audio/`. Definitions remain in their own type folders. Existing projects keep their own files; supported legacy runtime reads retain compatibility. Physical wall images and sidecars remain bound to their explicit path. A full integrated build and old/new project journeys still need verification.

The terrain material form can scan both texture folders and select a PNG for an existing material draft. It does not create material records or automatically register every image; save validation still checks the chosen asset. Syntax checked only; runtime/editor verification remains pending an on-demand build. Signed: President.

Terrain material libraries now allow append-only creation in source: the form copies an existing material into a uniquely keyed new draft entry. Existing material IDs and order remain protected; deletion/reordering require migration. Save validates registry-wide identities and assets; undo uses the existing shared document. Current sessions need a reload to consume saved registry changes. Syntax checks passed; the added native save/compile and safety cases and the interactive flow await a requested build. Signed: President.
