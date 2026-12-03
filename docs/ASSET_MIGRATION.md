# Asset migration inventory — initial source snapshot

This inventory is a starting point for the coordinated type-first migration. No assets, project files or references were moved by this step. Counts are a point-in-time scan of `assets/game`; later creator edits take precedence. Signed: President.

| Current root | Files | Current role / migration consideration |
|---|---:|---|
| `images` | 360 | Image assets already grouped by domains, including backgrounds, UI and decorations. Preserve their existing subfolders. |
| `textures` | 600 | Color textures, nested material categories and a catalog. Candidate destination: `images/textures`. Catalog paths and material records need coordinated updates. |
| `walls` | 61 | Wall source images and associated metadata. Candidate destination: `images/walls`; preserve per-image patch sidecars and nested categories. |
| `musics` | 3 | Music clips, including journey cue. Candidate destination: `audio/music`. |
| `samples` | 94 | Effects and presentation clips. Candidate destination: `audio/sounds`; preserve folders. |
| `fonts` | 30 | Font definitions and font image resources. Separate authored font resources from embedded image paths without breaking font loaders. |
| `sprites` | 68 | Primarily `.spr` declarations, not image pixels. Their scanner and references need an explicit definition location before moving. |
| `characters` | 1 | `.chr` definition consumed by legacy character discovery; classify as a definition, not an image. |
| `materials` | 2 | Surface definitions/previous file; classify as records and preserve unknown/previous data. |
| `generated` | 3 | Generated images and recipe outputs can include persistent identity/version links; migrate without losing recipe references. |
| `videos` | 3 | Presentation video clips and configuration references; preserve loading and title behavior. |

## Reference and ownership boundaries

- Literal scanning of the maintained engine, adapter, build, seed and asset text found 6,662 path-like occurrences. These include duplicates, examples and development checks; they are not 6,662 unique live dependencies. The private snapshot contains file/line evidence and is not a complete dependency graph: computed paths, filesystem enumeration, VFS mounts and external projects require separate tracing.
- `asset_exists`, `asset_path` and `asset_foreach_file` use the PhysicsFS virtual filesystem. A path alias for a single-file lookup is insufficient unless recursive enumeration, directory scans and writable authoring paths are also covered.
- Audio validates `musics/` and `samples/` in its backend and preloads by directory. Wall records and sidecars require `walls/`. Background records accept legacy `images/`, `textures/` and `generated/` references; new background authoring currently scans `images/background/`. Sprite/font/character discovery and legacy `.bg` scripts have their own consumers.
- `assets/asset-set.json` controls which roots come from `assets/game` rather than the definition seed in `labs/content`. `cmake/Content.cmake` builds both the runtime and bundled content copy. Project/editor code can read physical paths directly, so changing only the VFS resolver would leave those paths broken.
- The current `build/labs/content` bundled project is editable after a new build. Earlier independent projects retain their own files and identifiers. Migration must preview each project's changes, preserve creator destination files and report skipped updates without silently redirecting references to unrelated content.
- The four candidate root mappings above produced no case-insensitive collisions within this source asset snapshot. This does not cover destination files outside `assets/game`, existing installations/projects, dynamically generated files or case behavior on every host.

## Next implementation slices

1. Define a shared path mapping and compatibility contract covering VFS file lookup, enumeration and explicit physical-path consumers; preserve existing-path behavior when both names exist.
2. Add a preview that reports per-project moves, reference rewrites, missing sources and destination conflicts; creator versions win and skipped changes remain visible.
3. Adapt all resource consumers and data validators before performing the coordinated move. Preserve unknown record fields, IDs, patch metadata and legacy `.bg` resolution.
4. Exercise a migrated bundled project and an unchanged legacy project through asset browsing, authoring, runtime loading, audio, video, walls and packaging at the migration milestone.

Private detailed evidence: `out/private/asset-migration-inventory/`. It is not part of a public source or release package.

## Read-only project preview (in source)

Database → **Preview asset paths** scans the mounted project and lists proposed moves for `textures/`, `walls/`, `musics/` and `samples/`. It reports existing destination paths, multiple sources mapping to one destination, file-blocked parent paths and skipped links. Results are a point-in-time snapshot; rescan after external changes. Matching folds ASCII case only. The preview does not move or rewrite anything; analysis of resource types outside these four roots remains pending. A focused scenario was added to the existing disposable native database check; runtime/UI verification awaits the next requested build. Signed: President.

## Literal reference preview (in source)

The preview now inspects quoted literals in supported project text files and lists source file/line, current path, proposed path and status. It distinguishes absent sources, skipped links, ambiguous ASCII case and destination conflicts; conflicting references are reported as retaining their original paths. It counts unresolved strings and skipped files. Comments and examples can match; unquoted, escaped, constructed or dynamic paths, other asset types, non-ASCII case behavior and engine-side source references are not fully analyzed. Text files over2 MiB, total text beyond64 MiB and linked paths are skipped; the preview refuses over20,000 matching references rather than silently truncating. No files are changed. A focused disposable C++ check passed and equivalent cases were added to the existing native database scenario; full editor UI/runtime verification awaits a requested build. Signed: President.

## Shared mapping and first read adapter (in source)

The migration preview and native code now share the four bidirectional mappings in `src/core/asset_alias.h`. Unsafe relative segments, backslashes, control characters, absolute paths and insufficient output buffers are refused. Mapping by itself performs no I/O.

`asset_read_path` resolves an existing file for read callers: requested exact path, requested case-insensitive match, mapped exact path, then mapped case-insensitive match. Thus, if old and new copies both exist, each explicitly requested path wins. Missing paths return null. The older `asset_path` is unchanged because it is also used for potential writes; do not use the new read resolver to select write destinations. Audio file reads and the startup music existence check use the read resolver, and the audio backend accepts both old and new music/sound prefixes.

This does **not** yet adapt directory enumeration/preloading, general image or physical authoring paths, legacy scripts, all root classifications or migrate any files. Runtime VFS precedence and audio playback still require the next requested build and integrated tests. The shared mapping passed a focused disposable C test and a C++ preview syntax check. Signed: President.

## Alias-aware read enumeration (in source)

`asset_foreach_read_file` is an explicit read-only enumeration API. For a mapped directory it visits the requested layout first and its counterpart second, passes logical paths in the requested layout to the callback, suppresses counterpart duplicates using the same read-precedence rule, supports recursive traversal and honors callback stop. A missing side is allowed. Existing `asset_foreach_file` and write paths remain unchanged. The native audio preloader now opts into the new API for WAV samples; music is loaded explicitly rather than through that preload.

This adapts audio enumeration only. Other VFS enumerators, physical authoring scans, non-ASCII case matching, image consumers and old project references still need their own migration work. VFS/audio and the new disposable native fixture passed syntax checks; the actual mounted VFS journey awaits a requested build. No files have been moved. Signed: President.

## Image read adapters (in source)

Core image loading, terrain material images and samples, lighting maps and material palette thumbnails now use the same read-only alias resolution for individual image files. Explicitly requested existing paths retain precedence. An image case was added to the existing disposable native scenario. This does not move files or redirect writes. Wall images and their patch sidecars use fenced physical paths; wall scans, other physical authoring paths, validators and remaining VFS enumerators still need separate migration work. Image and native-fixture syntax checks passed; actual mounted-project loading and visual verification await a requested build. Signed: President.

## Explicit wall source locations (in source)

Wall records, runtime validation and patch presets accept explicit PNG paths below either `walls/` or `images/walls/`. The wall palette scans both directories, skipping linked roots and descendants. Each path remains a separate identity: patch definitions stay beside the explicitly selected image and conflicting copies are not merged or redirected. Old wall references do not automatically fall back to the new location; coordinated move, reference and sidecar migration remain future work. Source and editor syntax checks passed; the native wall journey awaits a requested build. Signed: President.

## Explicit terrain material locations (in source)

Terrain material color textures and companion maps now accept explicit `images/textures/` paths as well as existing paths. The original component, extension and traversal checks remain in force; rendering asset validation continues to check the selected physical path before saving. The rendering-record scenario includes modern-path and traversal cases. Syntax checks passed; integrated save, loading and visual checks await a requested build. No assets or records were moved. Signed: President.

## Build resource root for audio (in source)

The asset-set catalog now reserves the top-level `audio` resource root in addition to legacy `musics` and `samples`, so assets placed under `assets/game/audio/music` or `assets/game/audio/sounds` can be staged by the existing build assembly. The current seed has no `audio` root, so no existing seed content changes ownership. Existing files are unchanged; no audio assets have been moved. The catalog format, unique names and current resource-root coverage were checked; actual staging and playback remain part of the next requested build verification. Terrain material palettes continue to use registered material definitions; placing a PNG in a directory alone does not register it. Signed: President.

## Bundled source organization (2026-12-03)

The maintained source now stores textures, walls, generated normal maps, bitmap font images and inspection images under `assets/game/images/`, and music and sound effects under `assets/game/audio/`. Shipped database, terrain, script and presentation references, bitmap font definitions and public attribution use the organized paths. Existing independent projects were not rewritten. Read-only aliases cover the corresponding legacy paths; bitmap font aliasing is PNG-only. Physical wall definitions and patch sidecars continue to use their explicitly selected source path. New generated families use `images/generated`; a legacy family keeps its existing owner, and duplicate legacy/modern owners are refused.

The existing material registry referenced 240 absent opaque PNGs. Each was restored from the tracked older seed only after matching the catalog's SHA-256. Sixty current opaque images differ from their import fingerprints; their bytes were kept and the catalog retains the earlier fingerprints alongside updated metadata. One changed translucent variant was preserved under `images/inspection/material_types/non_opaque/curated/`, while its catalog-verified opaque original was restored for the existing material identity. The 1,107 catalog entries now have present, hash-matching assets; the extra preserved variant is listed separately.

The CMake content catalog contains 2,070 staged files and the checked organized literal paths resolve, except a pre-existing legacy `audio/music/boss.ogg` reference with no supplied music file. Relevant C/C++ syntax and a focused alias check passed. The application was not rebuilt; a clean on-demand build and integrated startup, legacy-project, material, wall, audio and generation journeys remain the release gate. The source change is not a migration of existing creator projects. Signed: President.
