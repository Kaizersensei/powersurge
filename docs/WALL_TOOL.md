# Rectangular Wall Tool

Open **Level > Wall Tool** or **Walls** on the editor toolbar. The Walls toolbar button opens the Properties inspector and selects Walls mode. The inspector shares the loaded level record with Database; it is not a second level file or document owner.

Add PNG textures under `assets/game/images/walls/` in the asset source; subfolders are supported. Builds copy them to `images/walls/` and to the complete new-project seed. Existing projects own their `content/images/walls/` copies. Refresh wall textures discovers images already present in that mounted project. Editing the source asset repository requires a new build/copy; an existing project is never overwritten automatically.

A thumbnail of the selected texture appears beside the new-wall selector. Select a texture, then use **Add rectangle** to create and preview it immediately, or choose **Draw rectangle** and drag in the level. **Select / move** selects and moves a wall; **Draw opening** cuts a door or window within the selected wall. Openings have numeric local X/Y/width/height controls. Esc/right click cancels a gesture; Esc again closes Walls. Middle click samples the wall, middle drag pans, Ctrl+wheel zooms the editor only.

The inspector exposes source margins (left/top/right/bottom), plus optional nine independent source cells (X/Y/width/height, row-major). A preview shows the cut guides or cell rectangles. Margins set the fixed destination frame thickness; explicit cells can select other atlas regions. Corners retain their fixed size. Center and edges tile independently by default, with clipped final tiles; either can stretch explicitly.

Each wall has a name, pixel position/size, background/foreground plane, Z-order within that plane, and brightness0..15. Default brightness15 preserves the original colors;0 is black. Collision is optional and OFF for every newly created wall. Enabling it uses Surge's existing terrain collision routes. PNG transparency and display plane never imply solidity. An opening subtracts only its owning wall, both visually and from its optional collision; another wall or existing terrain behind it remains intact.

Valid inspector edits automatically preview after a short coalescing interval. **Preview** also refreshes the current geometry/images/collision on demand; saving remains separate. **Save level** / Ctrl+S saves the shared level record atomically. Undo/redo and recovery use the same shared document. Numeric drafts can remain invalid while correcting values; preview/save refuse invalid shapes and retain the previous active geometry. Hiding the inspector leaves Walls mode active until you switch tools or close Walls. Saved wall geometry reloads from disk when the level restarts, like spatial terrain; other RPG definition snapshots remain session-owned. Source conflicts are reported and preserve both disk changes and drafts.

Collision caches remain active off screen while visual tiles are culled. The map adapts bucket width for distant geometry without dropping providers. Resuming inside solid walls is refused rather than crushing an actor. An invalid saved wall layout prevents level startup with an explicit error. The first slice binds native Surge/BOR collision; Box2D props and material-aware sound/light blocking require separate adapters.

Limits:128 walls/level,16 openings/wall,4096px maximum wall width/height,65536 output quads,16M source atlas pixels and16M solid bounding pixels,4096 derived collision pieces. Image dimensions and source cells are validated before publication. Missing/null wall properties preserve existing levels; new Starter templatev2 contains an empty wall collection.

Second slice: rotations, deformations and irregular shapes; choose fixed texture orientation or mapping along the line angle/surface normal. These are deferred. Foliage remains individual-placement-first; scattering waits for procedural terrain and biome data.

Native checks: `powersurge --lab walls-check`; hands-on course: Test > Laboratories > Wall Tool course (`--lab walls`). Both use isolated disposable content/progress. No external test framework is required.

Signed: President.

The supplied timber/plaster image has a dark frame on source row9: an 8px top cut includes it in the center and repeats that line. A 10px top cut excludes it. Existing explicit cells override automatic cuts; change or disable explicit cells if necessary. Signed: President.

Wall selection shows eight resize handles. Drag a handle to resize; openings keep their world positions and invalid cuts are refused. Enable **Snap walls to grid** for grid-sized move and resize increments (new rectangle corners align to the grid). The grid selector shares the editor grid. Save patch for texture writes a reusable per-texture sidecar in the mounted project; new walls use it, while existing walls change only when Apply saved patch is chosen. Reload patch settings resolves an external-edit conflict. Save level remains separate. Signed: President.
