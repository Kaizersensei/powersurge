/* Shared native editor shell; commands delegate to existing owners. Signed: President. */
#ifndef BSL_EDITOR_SHELL_H
#define BSL_EDITOR_SHELL_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
union ALLEGRO_EVENT;
typedef enum BslPickCategory { BSL_PICK_TERRAIN, BSL_PICK_DECORATION, BSL_PICK_OBJECT, BSL_PICK_WALL, BSL_PICK_PREFAB, BSL_PICK_CATEGORY_COUNT } BslPickCategory;
bool bsl_shell_pick_locked(BslPickCategory category);
bool bsl_shell_pick_lock_test_set(BslPickCategory category,bool locked);
typedef enum BslShellSelectionKind { BSL_SELECTION_NONE, BSL_SELECTION_OBJECT, BSL_SELECTION_DECORATION, BSL_SELECTION_LEGACY_TERRAIN } BslShellSelectionKind;
typedef struct BslShellState {
 bool editing,terrain,vector_terrain,terrain_dirty,placements_dirty,readonly,presentation,terrain_history;
 int ready_kind,ready_index;
 BslShellSelectionKind selection_kind;
 int tool,grid,paint_action,selected_shape,preset,mode,blend_cells,material,materials;double brightness,opacity;
 int decoration_orientation;bool decoration_random_flip_h,decoration_random_flip_v,decoration_random_rotation;
 // Drawing defaults are independent of inspector values. Signed: President.
 int vector_default_material;
 bool vector_default_fill,vector_default_collision;
 float vector_default_width,vector_default_path_width;
 bool blend,bevel_override,bevel_enabled,vector_pending,vector_filled,vector_collision,vector_hole,vector_carve,vector_union,vector_open,vector_sampled,vector_nodes,vector_node_selected,vector_node_curve,vector_node_can_insert,vector_node_can_delete,vector_invalid;
 int vector_template,vector_point_count,vector_route,vector_selection_count,mixed_scene_count;
 bool vector_mixed_material,vector_mixed_fill,vector_mixed_collision,vector_mixed_route,vector_mixed_z,vector_mixed_brightness,vector_mixed_opacity,vector_affine,vector_has_depth_shift;
 bool status_z_available,status_brightness_available,status_z_mixed,status_brightness_mixed;
 float status_z,status_brightness,vector_brightness,vector_opacity;
 int decoration_depth_step;
 int bevel_profile,bevel_contact;float bevel_width,bevel_depth,bevel_smoothness;
 float curve,x,y,selected_x,selected_y,zoom,vector_outline_width,vector_path_width,vector_rotation,vector_scale_x,vector_scale_y,vector_z,vector_sample_tolerance,vector_sample_smoothness;
 uint64_t selection;
 char level[512],name[256],display_name[256],placement_label[128],message[512],definition[257],vector_name[256];
} BslShellState;
typedef struct BslShellDrop {int kind,index;float x,y;} BslShellDrop;
typedef struct BslSceneSelection {int kind;uint64_t identity;} BslSceneSelection;
/* Read-only preparation; validate again immediately before any future commit. */
typedef struct BslSceneMovePlan BslSceneMovePlan;
typedef struct BslSceneMoveItem {
 BslSceneSelection selection;
 double spawn_x,spawn_y,world_x,world_y;
 double target_spawn_x,target_spawn_y,target_world_x,target_world_y;
} BslSceneMoveItem;
BslSceneMovePlan* bsl_shell_scene_move_prepare(const BslSceneSelection* scene,int count,double dx,double dy,char* error,int capacity);
bool bsl_shell_scene_move_valid(const BslSceneMovePlan* plan,char* error,int capacity);
bool bsl_shell_scene_move_item(const BslSceneMovePlan* plan,int index,BslSceneMoveItem* item);
/* 1: applied, 0: refused/restored, -1: rollback failed; never discard an error. */
int bsl_shell_scene_move_apply(BslSceneMovePlan* plan,bool forward,char* error,int capacity);
void bsl_shell_scene_move_destroy(BslSceneMovePlan* plan);
/* The caller owns this transaction and must retain it for coordinated undo/redo. */
typedef struct BslGroupMove BslGroupMove;
BslGroupMove* bsl_shell_group_move_prepare(const int* terrain,int terrain_count,const BslSceneSelection* scene,int scene_count,double dx,double dy,char* error,int capacity);
int bsl_shell_group_move_apply(BslGroupMove* move,bool forward,char* error,int capacity);
uint64_t bsl_shell_group_move_order(const BslGroupMove* move);
bool bsl_shell_group_move_can_retire(const BslGroupMove* move,char* error,int capacity);
bool bsl_shell_group_move_retire(BslGroupMove* move,char* error,int capacity);
bool bsl_shell_group_move_can_release(const BslGroupMove* move,char* error,int capacity);
bool bsl_shell_group_move_release(BslGroupMove* move,char* error,int capacity);
void bsl_shell_group_move_destroy(BslGroupMove* move);
/* Discards terrain undo/redo only when it contains coordinated group moves. */
bool bsl_shell_terrain_clear_coordinated_history(void);
/* 0: empty, 1: ordinary terrain edit, 2: coordinated group edit. */
int bsl_shell_terrain_history_top(bool redo);
bool bsl_shell_vector_history_available(void);
uint64_t bsl_shell_vector_history_step(bool redo);
uint64_t bsl_shell_vector_history_applied(void);
/* Prepare, apply and retain one move in native editor history; 1 success, 0 refused, -1 incomplete rollback. */
int bsl_shell_group_move_record(const int* terrain,int terrain_count,const BslSceneSelection* scene,int scene_count,double dx,double dy,char* error,int capacity);
bool bsl_shell_scene_selection_replace(const int* terrain,int terrain_count,const BslSceneSelection* scene,int scene_count);
bool bsl_shell_vector_selection_replace(const int* tokens,int count);
typedef struct BslPrefabDecorationCapture {char source[257],name[257];double z,brightness,opacity;bool flip_x,flip_y;int quarter_turns,image_width,image_height,depth_step;double x,y;bool depth_card;} BslPrefabDecorationCapture;
bool bsl_shell_capture_decoration(BslPrefabDecorationCapture* out);
bool bsl_shell_capture_decoration_id(uint64_t id,BslPrefabDecorationCapture* out);
typedef struct BslPrefabEntityCapture {uint64_t source_id;char script_class[128],name[128],event[257];double x,y;int fields;} BslPrefabEntityCapture;
typedef struct BslPrefabEntityField {char key[64];bool boolean,known;double value;} BslPrefabEntityField;
/* Returns field count, or -1 if invalid/changed/capacity insufficient. A null fields pointer with capacity zero only queries size. */
int bsl_shell_capture_entity(uint64_t id,BslPrefabEntityCapture* out,BslPrefabEntityField* fields,int capacity);
/* Read-only checks for the currently open editor scene; none reserve IDs or spawn objects. */
bool bsl_shell_prefab_class_available(const char* script_class);
bool bsl_shell_prefab_parameter_allowed(const char* script_class,const char* key,bool boolean,double value);
bool bsl_shell_prefab_event_allowed(const char* script_class,const char* event);
bool bsl_shell_prefab_identity_available(uint64_t identity);


const char* bsl_shell_vector_capture_one(int token);
void bsl_shell_request_drop(int kind,int index,float x,float y);
bool bsl_shell_drop_payload(BslShellDrop*);
typedef struct BslShellField {int index;bool boolean,overridden,live_available;double value,effective,minimum,maximum,step;char name[96];} BslShellField;
void bsl_cell_editor_open(void);
void bsl_shell_event(union ALLEGRO_EVENT*);
void bsl_shell_tick(bool level_scene);
void bsl_shell_show_inspector(void);
bool bsl_shell_mode_is_prefab(void);
void bsl_shell_render(void);
void bsl_shell_detach(void);
uint64_t bsl_shell_command_target(void);
void bsl_shell_shutdown(void);
bool bsl_shell_present(void);
bool bsl_shell_block_editor(void);
bool bsl_shell_navigation_keyboard(void);
bool bsl_shell_view_fixture(void);
bool bsl_shell_keyboard(void);
void bsl_shell_note(const char* category,const char* message,int severity);
void bsl_shell_save_completed(bool success);
void bsl_shell_status(const char* category,const char* text);
void bsl_shell_submit(const char* command,double value);
bool bsl_shell_pop(char* command,int capacity,double* value);
void bsl_shell_snapshot(BslShellState*);
bool bsl_shell_rename_placement(uint64_t id,int kind,const char* name);
bool bsl_shell_decoration_position(uint64_t id,double x,double y);
bool bsl_shell_decoration_drag_active(void);
bool bsl_shell_level_update(void);
bool bsl_shell_physics_body(const char* placement);
bool bsl_shell_native_fixture(int phase);
void bsl_shell_level_begin(void);
void bsl_shell_level_end(void);
void bsl_shell_enter(void);
void bsl_shell_wall_focus(void);
/* Clear other level selections when the prefab tree selects a composite. */
void bsl_shell_prefab_focus(void);
int bsl_shell_palette_count(int kind);
const char* bsl_shell_palette_name(int kind,int index);
void* bsl_shell_palette_image(int kind,int index);
bool bsl_shell_field(int index,BslShellField*);
bool bsl_shell_level_preflight(void);
void bsl_shell_terrain_thumbs_collect(void);
bool bsl_shell_terrain_preview_fixture(void);
void bsl_shell_terrain_snapshot(BslShellState*);
typedef struct BslTerrainDepthState {
 double pixels, angle, parallax_x, parallax_y, origin_x, origin_y;
 int side_material;
 bool rear_cap, selected, participating;
 uint8_t hidden_faces;
 int depth_step;
 double front_z,wall_z;
 bool wall_z_override;
 double action_plane_pixels;
 int extrusion_mode;
 double extrusion_value;
} BslTerrainDepthState;
bool bsl_shell_terrain_depth_state(BslTerrainDepthState*);
const char* bsl_shell_depth_preset_name(int index);
void bsl_shell_terrain_tool(bool enabled);
void bsl_shell_terrain_command(const char*,double);
bool bsl_shell_terrain_preflight(void);
bool bsl_shell_terrain_save(void);
/* Non-mutating vector terrain hit test used for layer-aware selection. */
bool bsl_shell_terrain_probe(double x,double y,double* z,int* priority);
bool bsl_shell_terrain_pick(double x,double y);
int bsl_shell_vector_select_rect(double x1,double y1,double x2,double y2);
bool bsl_shell_vector_is_selected(int id);
bool bsl_shell_marquee_preview(double* x1,double* y1,double* x2,double* y2);
void bsl_shell_terrain_deselect(void);
int bsl_shell_vector_insert_at(double x,double y);
int bsl_shell_vector_remove_at(double x,double y,double radius);
int bsl_shell_vector_selected_id(void);
/* Snapshot of current selected vector shapes; valid until the next call. */
const char* bsl_shell_vector_capture(void);
uint64_t bsl_shell_vector_revision(void);
bool bsl_shell_vector_knife(int id,uint64_t revision,double x1,double y1,double x2,double y2);
bool bsl_shell_knife_active(void);
bool bsl_shell_knife_cancel(void);
bool bsl_shell_knife_preview(double* x1,double* y1,double* x2,double* y2);
bool bsl_shell_vector_node_begin(double x,double y,double radius,int grid);
int bsl_shell_vector_node_update(double x,double y,bool held);
bool bsl_shell_vector_nodes_enabled(void);
bool bsl_shell_vector_affine_begin(double x,double y,double radius,int grid);
int bsl_shell_vector_affine_update(double x,double y,bool held);
int bsl_shell_terrain_shape_count(void);
bool bsl_shell_terrain_shape_info(int index,int* id,char* label,int capacity);
/* Resolve a live vector token to its persistent shape identity. */
bool bsl_shell_terrain_shape_identity(int token,char* identity,int capacity);
typedef struct BslGroupGesture BslGroupGesture;
/* Snapshot the current selection; finish records at most one move. Caller destroys the gesture. */
BslGroupGesture* bsl_shell_group_gesture_begin(double x,double y,int grid,char* error,int capacity);
int bsl_shell_group_gesture_finish(BslGroupGesture* gesture,double x,double y,char* error,int capacity);
void bsl_shell_group_gesture_destroy(BslGroupGesture* gesture);
bool bsl_shell_group_drag_active(void);
bool bsl_shell_group_drag_cancel(void);
bool bsl_shell_group_drag_preview(double* x,double* y);
bool bsl_shell_vector_selection_hit(double x,double y);
bool bsl_shell_vector_selection_token(int index,int* token);
bool bsl_shell_vector_shape_position(int token,double* x,double* y);
bool bsl_shell_mixed_move_fixture(int token,char* error,int capacity);
int bsl_shell_vector_selection_count(void);
bool bsl_shell_vector_selection_bounds(double* left,double* top,double* right,double* bottom);
bool bsl_shell_vector_selection_identity(int index,char* identity,int capacity);
int ps_hub_wall_tree_count(void);
bool ps_hub_wall_tree_info(int index,char* label,int capacity,bool* selected);
bool ps_hub_wall_tree_action(int index,int operation,int grid);
void bsl_shell_scene_items_refresh(void);
int bsl_shell_scene_items_count(void);
bool bsl_shell_scene_item_info(int index,int* kind,bool* selected,char* label,int capacity);
/* Resolve a refreshed scene row to a persistent object/decoration identity. */
bool bsl_shell_scene_item_identity(int index,int* kind,uint64_t* identity);
int bsl_shell_mixed_selection_count(void);
bool bsl_shell_mixed_selection_identity(int index,int* kind,uint64_t* identity);
bool bsl_shell_terrain_select(int id);
bool bsl_shell_vector_rename(int id,const char* name);
void bsl_shell_terrain_move_begin(double x,double y,int grid);
int bsl_shell_terrain_move_update(double x,double y,bool held);
void bsl_shell_terrain_move_cancel(void);
bool bsl_shell_terrain_move_active(void);
bool bsl_shell_terrain_guides(void);
bool bsl_shell_file_capture(const char* path);
bool bsl_shell_file_unchanged(const char* path);
bool bsl_shape_collision_debug_get(bool non_solid);
void bsl_shape_collision_debug_set(bool non_solid,bool enabled);
unsigned bsl_shell_debug_get(void);
void bsl_shell_debug_set(unsigned value);
void bsl_shell_settings_save(void);
#ifdef __cplusplus
}
#endif
#endif
