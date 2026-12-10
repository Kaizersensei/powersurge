/* C boundary for staged vector terrain. Borrowed strings remain valid until publish or destroy. Signed: President. */
#ifndef PS_VECTOR_TERRAIN_API_H
#define PS_VECTOR_TERRAIN_API_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct PsVectorWorld PsVectorWorld;
typedef struct PsVectorShapeInfo { const char *id, *material; double z; int route, solid; size_t triangles; int brightness; } PsVectorShapeInfo;
typedef struct PsVectorTriangle { double xy[6]; } PsVectorTriangle;
enum { PS_VECTOR_COLLISION_CELLS = 32, PS_VECTOR_COLLISION_BYTES = 1024, PS_VECTOR_CHUNK_PIXELS = 64 };
PsVectorWorld* ps_vector_world_create(double tolerance, char* error, size_t capacity);
/* Clone shares immutable prepared shapes until an edit publishes a replacement. */
PsVectorWorld* ps_vector_world_clone(const PsVectorWorld* world, char* error, size_t capacity);
void ps_vector_world_destroy(PsVectorWorld* world);
/* Failure leaves the previous published world intact. JSON is explicitly sized. */
int ps_vector_world_publish(PsVectorWorld* world, const char* json, size_t length, char* error, size_t capacity);
uint64_t ps_vector_world_revision(const PsVectorWorld* world);
size_t ps_vector_world_shape_count(const PsVectorWorld* world);
/* Reports required indices in document order. Pass NULL/0 to count; insufficient capacity writes none. */
int ps_vector_world_query(const PsVectorWorld* world, double left, double top, double right, double bottom, size_t* indices, size_t capacity, size_t* required, char* error, size_t error_capacity);
int ps_vector_world_shape(const PsVectorWorld* world, size_t index, PsVectorShapeInfo* info);
int ps_vector_world_triangle(const PsVectorWorld* world, size_t shape, size_t index, PsVectorTriangle* triangle);
/* Writes 32x32 bytes, one per 2-pixel cell; chunk coordinates are signed. */
int ps_vector_world_collision(const PsVectorWorld* world, size_t shape, int32_t x, int32_t y, uint8_t* cells, size_t capacity, char* error, size_t error_capacity);
/* Non-solid shapes return hypothetical coverage for debug preview only. */
int ps_vector_world_debug_collision(const PsVectorWorld* world,size_t shape,int32_t x,int32_t y,uint8_t* cells,size_t capacity,char* error,size_t error_capacity);
#ifdef __cplusplus
}
#endif
#endif
