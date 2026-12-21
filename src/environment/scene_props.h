/* One depth-tested visual pass per authored Z layer. Signed: Graphite. */
#ifndef PS_SCENE_PROPS_H
#define PS_SCENE_PROPS_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
size_t ps_scene_props_layers(void);
size_t ps_scene_props_count(void);
double ps_scene_props_z(size_t layer);
void ps_scene_props_draw(size_t layer,double camera_x,double camera_y,double width,double height);
void ps_scene_props_release(void);
#ifdef __cplusplus
}
#endif
#endif
