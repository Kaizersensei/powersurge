# On-demand test build

From the PowerSurge repository root, run `powershell -ExecutionPolicy Bypass -File .\Build.ps1`. The script needs the MSYS2 UCRT64 C/C++ toolchain, CMake and Ninja, either on PATH or in the compiler directory recorded by the existing native CMake cache. It reuses `out/native` compiler intermediates.

After compilation succeeds, the script **deletes and recreates the entire `build` folder**, including any project data, saves, settings and distribution archives inside it. Back up anything you want to keep before running it. Close a game running from that folder first. The result is `build/powersurge.exe`; ZIP archives are not created. Historical outputs outside `build` are not touched.

The script stages the current sources through the existing portable content and runtime-dependency checks. A failed stage reports an error and may leave an incomplete `build` folder; rerun after fixing the reported problem. It does not publish or upload anything.

Signed: President.

The staged executable has debug symbols stripped to reduce its size. The unstripped executable in out/native retains debugging information. Signed: President.

Editable bundled assets live in `assets/game`: images are grouped under `images/` (including `textures`, `walls`, `generated`, `fonts` and `inspection`); audio uses `audio/music` and `audio/sounds`. Font, sprite, character and material definitions retain their own directories. Existing independent projects keep their own files and legacy paths; the read compatibility layer does not rewrite them. Add textures to a material library before using them as terrain fills. Signed: President.

The script checks the required content manifest after compilation and before removing `build/`, so a missing required file leaves the existing build in place. Other errors during staging can still leave an incomplete output. The script does not automatically keep a log; to capture one, run `powershell -NoProfile -ExecutionPolicy Bypass -File .\Build.ps1 *> build-output.log` from the repository root. Signed: President.
