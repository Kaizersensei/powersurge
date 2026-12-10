/* Shared native editor shell; commands delegate to existing owners. Signed: President. */
#ifndef BSL_EDITOR_SHELL_H
#define BSL_EDITOR_SHELL_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
union ALLEGRO_EVENT;
typedef struct BslShellState {
 bool editing,terrain,vector_terrain,terrain_dirty,placements_dirty,readonly,presentation,terrain_history;
 int ready_kind,ready_index;
 int tool,grid,paint_action,brightness,selected_shape,preset,mode,blend_cells,material,materials;
 bool blend,bevel_override,bevel_enabled,vector_pending,vector_filled,vector_collision,vector_hole,vector_carve,vector_union,vector_open,vector_sampled,vector_nodes,vector_node_selected,vector_node_curve,vector_node_can_insert,vector_node_can_delete,vector_invalid;
 int vector_template,vector_point_count,vector_route,vector_selection_count;
 bool vector_mixed_material,vector_mixed_fill,vector_mixed_collision,vector_mixed_route,vector_mixed_z,vector_mixed_brightness,vector_affine;
 bool status_z_available,status_brightness_available,status_z_mixed,status_brightness_mixed;
 float status_z;int status_brightness,vector_brightness;
 int bevel_profile,bevel_contact;float bevel_width,bevel_depth,bevel_smoothness;
 float curve,x,y,selected_x,selected_y,zoom,vector_outline_width,vector_path_width,vector_rotation,vector_scale_x,vector_scale_y,vector_z,vector_sample_tolerance,vector_sample_smoothness;
 uint64_t selection;
 char level[512],name[256],message[512],definition[257],vector_name[256];
} BslShellState;
typedef struct BslShellDrop {int kind,index;float x,y;} BslShellDrop;
void bsl_shell_request_drop(int kind,int index,float x,float y);
bool bsl_shell_drop_payload(BslShellDrop*);
typedef struct BslShellField {int index;bool boolean,overridden,live_available;double value,effective,minimum,maximum,step;char name[96];} BslShellField;
void bsl_cell_editor_open(void);
void bsl_shell_event(union ALLEGRO_EVENT*);
void bsl_shell_tick(bool level_scene);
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
void bsl_shell_status(const char* category,const char* text);
void bsl_shell_submit(const char* command,double value);
bool bsl_shell_pop(char* command,int capacity,double* value);
void bsl_shell_snapshot(BslShellState*);
bool bsl_shell_level_update(void);
bool bsl_shell_physics_body(const char* placement);
bool bsl_shell_native_fixture(int phase);
void bsl_shell_level_begin(void);
void bsl_shell_level_end(void);
void bsl_shell_enter(void);
void bsl_shell_wall_focus(void);
int bsl_shell_palette_count(int kind);
const char* bsl_shell_palette_name(int kind,int index);
void* bsl_shell_palette_image(int kind,int index);
bool bsl_shell_field(int index,BslShellField*);
bool bsl_shell_level_preflight(void);
void bsl_shell_terrain_thumbs_collect(void);
bool bsl_shell_terrain_preview_fixture(void);
void bsl_shell_terrain_snapshot(BslShellState*);
void bsl_shell_terrain_tool(bool enabled);
void bsl_shell_terrain_command(const char*,double);
bool bsl_shell_terrain_preflight(void);
bool bsl_shell_terrain_save(void);
bool bsl_shell_terrain_pick(double x,double y);
int bsl_shell_vector_select_rect(double x1,double y1,double x2,double y2);
bool bsl_shell_vector_is_selected(int id);
bool bsl_shell_marquee_preview(double* x1,double* y1,double* x2,double* y2);
void bsl_shell_terrain_deselect(void);
int bsl_shell_vector_insert_at(double x,double y);
int bsl_shell_vector_remove_at(double x,double y,double radius);
int bsl_shell_vector_selected_id(void);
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
int ps_hub_wall_tree_count(void);
bool ps_hub_wall_tree_info(int index,char* label,int capacity,bool* selected);
bool ps_hub_wall_tree_action(int index,int operation,int grid);
void bsl_shell_scene_items_refresh(void);
int bsl_shell_scene_items_count(void);
bool bsl_shell_scene_item_info(int index,int* kind,bool* selected,char* label,int capacity);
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
