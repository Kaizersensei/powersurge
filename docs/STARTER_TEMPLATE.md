# Maintained starter workspace

Main menu > Editor creates a permanent `projects/Starter` beside the application on first use, using the packaged starter template. It enters spatial editing automatically; no manual level selection is needed. Existing Starter content and its saved entry are reopened, never overwritten. File > New project creates another project from the current template; File > Open project opens work stored elsewhere. If the installation folder is not writable, the existing project dialog provides the alternative.

Templatev2 adds an empty optional wall collection; existing projects are never migrated automatically.

The default template is `levels/editor-base.lev`, with its level/sequence/terrain/background records in the source database. It is deliberately small: a player, safe floor, camera, pause/input integration, and the common runtime setup. Services use the shared setup/registries rather than duplicated laboratory objects. Tests, normal game progress and permanent authoring content retain separate ownership.

When adding a world system:

1. Update the shared runtime setup and supporting definitions/assets.
2. Check the starter entry exposes the service with safe default level properties.
3. Update the template version when its authored contract changes.
4. Run the native main-menu/editor-entry check and the affected service check.
5. Verify existing projects open unchanged; any migration must be explicit.

Game resources are curated under `assets/game/` and copied into builds. Definitions remain under `labs/content/` in this phase. Builds do not write back to either source root. Historical resource copies are excluded from the active build inputs. New source templates affect newly created projects; source projects already created remain independent.

Signed: President.
