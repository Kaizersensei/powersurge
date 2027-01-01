/* Owned bridge from sampled vector cells to a Surge obstacle. Signed: President. */
#ifndef PS_VECTOR_TERRAIN_OBSTACLE_H
#define PS_VECTOR_TERRAIN_OBSTACLE_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
struct PsVectorObstacle;
struct obstaclemap_t;
/* Main thread, outside held bitmap drawing. Each owner represents one shape/chunk/route. */
struct PsVectorObstacle* ps_vector_obstacle_create(const uint8_t* cells,size_t count,int32_t chunk_x,int32_t chunk_y,int route,char* error,size_t capacity);
void ps_vector_obstacle_add(const struct PsVectorObstacle* owner,struct obstaclemap_t* map);
/* Clear every map referencing this owner before destroying it. */
void ps_vector_obstacle_destroy(struct PsVectorObstacle* owner);
struct PsVectorWorld;
struct PsVectorObstacleRegion;
/* Inclusive signed chunk bounds; caller selects a work budget for chunk and shape sampling. */
struct PsVectorObstacleRegion* ps_vector_obstacle_region_create(const struct PsVectorWorld* world,int32_t min_x,int32_t min_y,int32_t max_x,int32_t max_y,size_t max_work,char* error,size_t capacity);
struct PsVectorObstacleRegion* ps_vector_obstacle_region_reuse(const struct PsVectorWorld* world,int32_t min_x,int32_t min_y,int32_t max_x,int32_t max_y,size_t max_work,char* error,size_t capacity,const struct PsVectorObstacleRegion* prior);
size_t ps_vector_obstacle_region_count(const struct PsVectorObstacleRegion* region);
int ps_vector_obstacle_region_bounds(const struct PsVectorObstacleRegion* region,size_t index,int* x,int* y,int* w,int* h);
void ps_vector_obstacle_region_add(const struct PsVectorObstacleRegion* region,struct obstaclemap_t* map);
/* Clear/destroy all maps referring to the region before releasing it. */
void ps_vector_obstacle_region_destroy(struct PsVectorObstacleRegion* region);
int ps_vector_obstacle_check(char* error,unsigned capacity);
#ifdef __cplusplus
}
#endif
#endif
