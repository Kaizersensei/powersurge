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
/* Stage geometry, materials and the current live region before replacing an active scene.
 * On success the current level map is cleared and marked for rebuilding. */
int ps_vector_scene_replace_textured(const char* json,size_t length,const char* materials,size_t materials_length,size_t max_work,char* error,size_t capacity);
/* Returns success without drawing when no textured scene is active. */
int ps_vector_scene_refresh_textures(const char* materials,size_t materials_length,char* error,size_t capacity);
int ps_vector_scene_render(double camera_x,double camera_y,double width,double height,char* error,size_t capacity);
int ps_vector_scene_render_shape(size_t index,double camera_x,double camera_y,double width,double height,char* error,size_t capacity);
const PsVectorWorld* ps_vector_scene_world(void);
size_t ps_vector_scene_collision_bounds_count(void);
int ps_vector_scene_collision_bounds(size_t index,int* x,int* y,int* w,int* h);
/* Call after clearing the live map; the camera region covers the viewport and half a viewport of border on each side. */
int ps_vector_scene_add_live(struct obstaclemap_t* cleared_map,double camera_x,double camera_y,double width,double height,size_t max_work,char* error,size_t capacity);
/* Destroy/clear all maps containing live scene obstacles before ending the scene. */
void ps_vector_scene_end(void);
#ifdef __cplusplus
}
#endif
#endif
