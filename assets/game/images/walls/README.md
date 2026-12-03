# Wall textures

Add prepared PNG nine-patch textures here; subfolders are supported. This is the authoritative source folder copied into builds as images/walls/. Refresh the Wall Tool image list after adding files to a project. Existing projects own their copied assets independently.

The rectangular Wall Tool uses editable left/top/right/bottom source margins. Corners retain native size; edge and center areas tile by default with clipped final tiles. PNG alpha is supported. Magenta-key fallback remains a separate deferred feature. Images never imply collision: select decorative background/foreground or explicit solid geometry separately. Door/window openings are authored on the wall instance.

Rotation, deformation and irregular geometry are deferred. Signed: President.
