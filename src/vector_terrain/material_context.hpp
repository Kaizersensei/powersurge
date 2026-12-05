// 2D terrain material inputs; independent of any renderer or shader program. Signed: President.
#pragma once
#include "geometry.hpp"
#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>
namespace ps::vector_terrain {
struct MaterialBoundaryInput { Point outward_normal; double distance_px=0; };
struct MaterialBoundaryContext { Point outward_normal; double distance_m=0, slope_degrees=0; };
struct MaterialContext { Point world_px, world_m; double altitude_m=0; std::optional<MaterialBoundaryContext> boundary; };
// Coordinates use screen convention (x right, y down); altitude increases upward.
// Boundary information must come from terrain geometry, never a texture normal map.
inline MaterialContext material_context(Point world_px,Point origin_px,double pixels_per_m,const std::optional<MaterialBoundaryInput>& boundary={}) {
 auto finite=[](Point p){return std::isfinite(p.x)&&std::isfinite(p.y);};
 if(!finite(world_px)||!finite(origin_px)||!std::isfinite(pixels_per_m)||pixels_per_m<=0)throw std::runtime_error("Invalid material world coordinates");
 MaterialContext out;out.world_px=world_px;out.world_m={(world_px.x-origin_px.x)/pixels_per_m,(world_px.y-origin_px.y)/pixels_per_m};out.altitude_m=-out.world_m.y;
 if(!finite(out.world_m)||!std::isfinite(out.altitude_m))throw std::runtime_error("Material world coordinates out of range");
 if(boundary){auto n=boundary->outward_normal;double length=std::hypot(n.x,n.y);if(!finite(n)||!std::isfinite(length)||length<=1e-12||!std::isfinite(boundary->distance_px)||boundary->distance_px<0)throw std::runtime_error("Invalid material boundary");n.x/=length;n.y/=length;double distance=boundary->distance_px/pixels_per_m;if(!std::isfinite(distance))throw std::runtime_error("Material boundary distance out of range");out.boundary=MaterialBoundaryContext{n,distance,std::acos(std::clamp(-n.y,-1.,1.))*180./3.14159265358979323846};}
 return out;
}
}
