# Game asset source

Edit `assets/game/` to curate images, fonts, audio, textures, video, character/sprite resources, materials and generated maps between builds. It is authoritative and never an output of a build. Runtime paths stay unchanged: `assets/game/images/background/` becomes `images/background/`.

`assets/asset-set.json` declares the resource directories. Level/database/script/UI definitions remain under `labs/content/`. Builds combine them into the application and its complete test/new-project seed. Historical resource copies under those declared directories in labs/content are retained as inactive compatibility copies and excluded from staging. Edit only assets/game for those resources.

Do not edit generated runtime copies: staging protects manual changes and reports the source folder to use. A removed source file or manually edited output causes staging to refuse reuse: select a fresh output directory. No files are deleted automatically. Source changes require a new build; existing projects remain independent and are never refreshed automatically.

Signed: President.
