/* Integrated database workspace. Presentation only; documents own drafts. Signed: President. */
#ifndef PS_AUTHORING_HUB_H
#define PS_AUTHORING_HUB_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Synchronous versioned request; strings are borrowed only for this call. */
typedef struct PsHubRequest { int version; const char* project; const char* record; const char* level; const char* placement; const char* object; } PsHubRequest;
enum PsHubStatus { PS_HUB_OPENED=0, PS_HUB_INVALID=1, PS_HUB_PROJECT_MISMATCH=2, PS_HUB_UNAVAILABLE=3, PS_HUB_NOT_FOUND=4, PS_HUB_FAILED=5 };
typedef struct PsHubReply { int status; char message[512]; } PsHubReply;
int ps_hub_request(const PsHubRequest*, PsHubReply*);
bool ps_hub_has_drafts(void);
/* Requested from File, drawn at the editor root so the menu can close. Signed: President. */
void ps_hub_level_files_request(bool create);
void ps_hub_level_files_frame(void);
/* Draw saved/draft prefab placements for the current level in the scene tree. */
void ps_hub_prefab_tree(bool readonly);
/* Prefab placement tool palette and cancellation. */
void ps_hub_prefab_palette(bool readonly);
typedef struct PsPrefabPalettePrefs { char project[32], category[256], filter[256], last[257]; float scroll; bool snap; } PsPrefabPalettePrefs;
void ps_hub_prefab_preferences_restore(const PsPrefabPalettePrefs* prefs);
void ps_hub_prefab_preferences(PsPrefabPalettePrefs* prefs);
void ps_hub_prefab_place_cancel(void);
bool ps_hub_prefab_palette_drag_active(void);
void ps_hub_scene_hierarchy(bool readonly);
/* Draw selected prefab placement properties; false means no prefab is selected. */
bool ps_hub_prefab_inspector(bool readonly);
void ps_hub_prefab_capture_prompt(void);
void ps_hub_prefab_capture_decoration_prompt(void);
void ps_hub_prefab_capture_frame(void);
void ps_hub_prefab_deselect(void);
bool ps_hub_prefab_mixed_group_active(void);
bool ps_hub_prefab_selection_bounds(double* left,double* top,double* right,double* bottom);
/* Consume contextual history commands while a prefab placement is selected. */
bool ps_hub_prefab_history(bool redo,bool readonly);
/* Current level document only: 1 available, 0 absent, -1 unresolved. */
int ps_hub_level_history_info(bool redo,uint64_t* step,uint64_t* applied);
bool ps_hub_level_history_apply(bool redo,bool readonly);
void ps_hub_prefab_outline(void);
void ps_hub_prefab_draft_preview(void);
/* Start a whole-prefab pick/drag at a world point; false leaves normal selection untouched. */
bool ps_hub_prefab_pick_world(double x,double y,int grid,bool competing,double competing_z,int competing_priority,bool competing_later);
/* Captures the level view while a prefab origin is being chosen. */
bool ps_hub_prefab_place_view(bool enabled,bool canvas,bool focus,bool navigation,bool* handled);
bool ps_hub_release_project(void);
/* Save only the open level's authoring record, including prefab placements. */
bool ps_hub_save_level_record(void);
bool ps_hub_level_record_dirty(void);
/* Disposable native editor diagnostic only. */
int ps_hub_native_level_save_fixture(int phase);
bool ps_hub_save_all(void);
void ps_hub_test_prompt(int action);
void ps_hub_resume_authoring(bool editor);
void ps_hub_suspend_for_transition(void);
void ps_hub_toggle(void);
bool ps_hub_open(void);
const char* ps_hub_category(int index);
void ps_hub_open_category(const char* category);
void ps_hub_frame(void);
void ps_hub_refresh_asset_lists(void);
bool ps_hub_wall_display_properties(float* z,double* brightness);
/* Restore and read the last explicitly chosen wall texture; borrowed return. */
void ps_hub_wall_preference_restore(const char* source);
const char* ps_hub_wall_preference(void);
void ps_hub_wall_toggle(void);
void ps_hub_wall_frame(void);
void ps_hub_wall_controls(void);
void ps_hub_wall_tick(void);
void ps_hub_wall_thumbs_collect(void);
void ps_hub_wall_detach(void);
bool ps_hub_wall_open(void);
bool ps_hub_wall_selected(void);
bool ps_hub_wall_history(bool redo);
bool ps_hub_wall_sample(float x,float y);
bool ps_hub_wall_pick_world(float x,float y);
bool ps_hub_wall_view(bool canvas,bool focus,bool navigation,bool* handled);
int ps_hub_wall_check(int phase,char* error,unsigned capacity);
bool ps_hub_wall_test_handle_point(float* x,float* y);
void bsl_shell_wall_test_pointer(int type,float x,float y);
void bsl_shell_wall_test_show(void);
/* Remembered background image picker values; returned pointers are borrowed. */
void ps_hub_background_picker_restore(const char* source,const char* filter);
const char* ps_hub_background_picker_source(void);
const char* ps_hub_background_picker_filter(void);
void ps_hub_background_frame(void);
void ps_hub_background_tick(void);
/* Returns pointer capture; hotkeys_handled prevents editor commands leaking through. */
bool ps_hub_background_view(bool enabled,bool canvas,bool focus,bool navigation,bool* hotkeys_handled);
bool ps_hub_background_arranging(void);
int ps_hub_background_setup_check(int phase,const char* owned_root,char* error,unsigned capacity);
int ps_hub_background_check(int phase,char* error,unsigned capacity);
void ps_hub_shutdown(void);
void bsl_database_snapshot_clear(void);
#ifdef __cplusplus
}
#endif
#endif
