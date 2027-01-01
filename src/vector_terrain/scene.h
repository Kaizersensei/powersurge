/* Explicitly activated vector level collision. All calls are main-thread only. Signed: President. */
#ifndef PS_VECTOR_TERRAIN_SCENE_H
#define PS_VECTOR_TERRAIN_SCENE_H
#include <stddef.h>
#include "api.h"
#ifdef __cplusplus
extern "C" {
#endif
struct obstaclemap_t;
enum { PS_VECTOR_WORLD_LIMIT = 32000 }; /* 1 km at 32 px per metre */
/* Call only when no scene world is active. Invalid data leaves the scene inactive. */
int ps_vector_scene_begin(const char* json,size_t length,char* error,size_t capacity);
/* Atomically activate a world together with all of its referenced material textures. */
int ps_vector_scene_begin_textured(const char* json,size_t length,const char* materials,size_t materials_length,char* error,size_t capacity);
/* Atomically start a scene with a transient terrain-only linked prefab snapshot. */
int ps_vector_scene_begin_prefabs(const char* json,size_t length,const char* materials,size_t materials_length,const char* prefabs,size_t prefabs_length,char* error,size_t capacity);
/* Stage geometry, materials and the current live region before replacing an active scene.
 * On success the current level map is cleared and marked for rebuilding. */
int ps_vector_scene_replace_textured(const char* json,size_t length,const char* materials,size_t materials_length,size_t max_work,char* error,size_t capacity);
/* Replace the transient terrain-only prefab snapshot along with scene geometry. */
int ps_vector_scene_replace_prefabs(const char* json,size_t length,const char* materials,size_t materials_length,const char* prefabs,size_t prefabs_length,size_t max_work,char* error,size_t capacity);
/* Returns success without drawing when no textured scene is active. */
int ps_vector_scene_refresh_textures(const char* materials,size_t materials_length,char* error,size_t capacity);
int ps_vector_scene_render(double camera_x,double camera_y,double width,double height,char* error,size_t capacity);
/* Collect the visible layer list once before enqueuing terrain for this view. */
int ps_vector_scene_prepare_render(double camera_x,double camera_y,double width,double height,size_t* layers,char* error,size_t capacity);
float ps_vector_scene_render_z(size_t layer);
int ps_vector_scene_render_step(size_t layer);
int ps_vector_scene_render_is_wall(size_t layer);
/* Relative to decoration (0) and actor (2) within the same authored Z. */
static inline int ps_vector_depth_priority(int step){return step>0?-1:step<0?3:1;}
int ps_vector_scene_render_layer(size_t layer,double camera_x,double camera_y,double width,double height,char* error,size_t capacity);
const PsVectorWorld* ps_vector_scene_world(void);
/* Staged prefab decorations participate in the shared level render queue. */
size_t ps_vector_scene_decoration_count(void);
double ps_vector_scene_decoration_z(size_t index);
int ps_vector_scene_decoration_step(size_t index);
/* Borrowed identities remain valid until scene replacement, refresh or end. */
const char* ps_vector_scene_decoration_instance(size_t index);
const char* ps_vector_scene_decoration_member(size_t index);
typedef struct PsDecorationOffset { double x,y; } PsDecorationOffset;
double ps_vector_scene_step_length(void);
PsDecorationOffset ps_vector_scene_extrusion(double pixels,double camera_x,double camera_y);
PsDecorationOffset ps_vector_scene_depth_offset(int step,double camera_x,double camera_y);
int ps_vector_scene_projected_query(double left,double top,double right,double bottom,double camera_x,double camera_y,
                                   size_t* indices,size_t capacity,size_t* count,char* error,size_t error_capacity);
PsDecorationOffset ps_vector_scene_decoration_offset(double z,double camera_x,double camera_y);
int ps_vector_scene_decoration_quad(size_t index,double camera_x,double camera_y,double points[8]);
int ps_vector_scene_decoration_contains(size_t index,double x,double y,double camera_x,double camera_y);
int ps_vector_scene_decoration_visible(size_t index,double left,double top,double right,double bottom,double camera_x,double camera_y);
int ps_vector_scene_render_decoration(size_t index,double camera_x,double camera_y,double width,double height,char* error,size_t capacity);
size_t ps_vector_scene_collision_bounds_count(void);
int ps_vector_scene_collision_bounds(size_t index,int* x,int* y,int* w,int* h);
/* Call after clearing the live map; the camera region covers the viewport and half a viewport of border on each side. */
int ps_vector_scene_add_live(struct obstaclemap_t* cleared_map,double camera_x,double camera_y,double width,double height,size_t max_work,char* error,size_t capacity);
/* Destroy/clear all maps containing live scene obstacles before ending the scene. */
void ps_vector_scene_end(void);
/* Graphite. Release resident meshes before Allegro relinquishes the display. */
void ps_vector_scene_discard_gpu(void);
#ifdef __cplusplus
}
#endif
#endif
