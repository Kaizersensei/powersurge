/* Wall provider uses the shared Surge terrain map; visual pass never implies collision. Signed: President. */
#pragma once
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
struct obstaclemap_t;
bool ps_walls_begin(const char* scene);
const char* ps_walls_error(void);
void ps_walls_end(void);
void ps_walls_discard_gpu(void);
void ps_walls_obstacles(struct obstaclemap_t*);
void ps_walls_render(float camera_x,float camera_y,bool foreground);
void ps_walls_render_one(unsigned index,float camera_x,float camera_y);
float ps_walls_z(unsigned index);
int ps_walls_depth_step(unsigned index);
/* Queue-only side entries follow the original walls. Level IDs stay unchanged. */
unsigned ps_walls_render_count(void);
unsigned ps_walls_count(void);
unsigned long long ps_walls_revision(void);
#ifdef __cplusplus
}
#endif
