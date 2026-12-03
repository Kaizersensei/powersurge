# PowerSurge demonstration content provenance

Signed: President, 2026-11-22. This is a curated reusable-engine preview, not the full Densetsu game.

The host derives from Open Surge (GPL-3.0-or-later), initially pinned at 61975c23e7e877a55dfcab0e10f035907ae4ecb4. See LICENSE and the bundled notices. Selected actor semantics reference OpenBOR 4.0 build 7555, commit prefix b1676f9, including model parsing, update_frame, check_attack, perform_atchain, normal_prepare/normal_attack, common_attack_proc/finish, dograbattack, dothrow and player_jump_check. The original source reference hashes are 127dfa1850a91b06b01b62b0382ec40554293000a5efcd859475b1164646bea5 (openbor.c) and ccc963b6e21525e25ec920c969d58f01d48ec662806fc88fb64cdeb33b9283a2 (openbor.h). Preserve the OpenBOR BSD notice alongside the combined GPL host.

Selected actor art, menu/UI art, terrain textures and original audio were supplied by the project author for redistribution in this engine preview. Local prototype archives, conversion experiments, original project files and machine-specific provenance stay outside public packages. Asset-specific public provenance records retain source labels and hashes without local filesystem paths.

Third-party fonts, dependencies and other assets retain their own notices under fonts/ and licenses/. The weather arrow is Animated UI Arrow by maxwof, CC0; its source/license links remain in images/ui/c2/weather/PROVENANCE.md. No blanket relicensing of third-party assets is implied.

Temporary helper-object icons in images/editor/helper-placeholders.png are original geometric pixel glyphs created for PowerSurge and dedicated to CC0-1.0. The adjacent JSON identifies class aliases and glyphs; existing actor/prop artwork is unchanged. Signed: President,2026-11-26.

### Lighting study calibration images

`images/textures/lighting-study/color.png` and `images/generated/lighting-study/` contain original deterministic checker, axis, flat and rounded-normal calibration images created for PowerSurge. These four images are dedicated to the public domain under CC0-1.0. They contain no prototype artwork. Normal RGB channels are linear data; albedo RGB is sRGB.

### Creator-supplied material collection

`images/textures/material_types/` and `images/inspection/material_types/` contain the project creator's supplied collection, imported at their request. Later creator edits are retained, and the catalog records prior import fingerprints when current image bytes differ. One edited translucent variant is retained under inspection alongside its catalog-verified opaque original. Existing project asset terms apply; this import does not relicense those images as CC0. The relative-path/hash/compatibility manifest is `images/textures/material_types/catalog.json`; machine-local source paths remain private.

The sky study level, procedural sky/cloud shader, palette/profile records and fully transparent32px PNG fixture are original project test content. Signed: President.

Background study hills and RGBA animation marker, templates, composition and course are original procedural test fixtures. Signed: President.

Dedicated background library: images/background/study/{far,near,marker}.png copies the original generated background-study fixtures. Old paths are retained for compatibility. Signed: President.

UI helper atlas: images/ui/helper-icons.png is the original creator-supplied32px RGBA sheet, copied byte-for-byte with permission to integrate. The first30 row-major cells follow the creator's supplied meanings; ui/helper-icons.json provides editable semantic mappings. No generated/replacement art or raster rescaling. Signed: President.

Wall Tool: images/walls/2025-04-21_16-33-15_1188_01_10.png is the creator-supplied64px timber/plaster texture, copied byte-for-byte into runtime/project packs. Existing project asset terms apply. The parametric wall course and native implementation are original project content. Signed: President.

Journey startup music: audio/music/journey_intro.ogg and audio/music/journey_loop.ogg are the creator-supplied files copied byte-for-byte; existing project asset terms apply. The loop starts16 seconds after the intro on the shared mixer clock and mixes with its tail. Signed: President.
