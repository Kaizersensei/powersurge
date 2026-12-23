// Chunk-queryable collision sampling for independent vector terrain shapes. Signed: President.
#pragma once
#include "geometry.hpp"
#include <array>
#include <cstdint>
namespace ps::vector_terrain {
constexpr int collision_step=2,collision_cells=32,collision_chunk=collision_step*collision_cells;
struct CollisionEdge { Point a,b; };
struct CollisionSource { std::string shape_id; int route=0; bool solid=false; std::vector<CollisionEdge> edges; };
struct CollisionChunk { std::string shape_id; int route=0; int32_t x=0,y=0; std::array<uint8_t,collision_cells*collision_cells> cells{}; };
CollisionSource prepare_collision(const Shape&,double tolerance);
CollisionSource prepare_collision(const Shape&,const Region&,Point offset={});
CollisionChunk sample_collision(const CollisionSource&,int32_t chunk_x,int32_t chunk_y);
}
