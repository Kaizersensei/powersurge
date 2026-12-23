// Samples each vector shape independently; no engine objects or persistent cache. Signed: President.
#include "collision.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace ps::vector_terrain {
CollisionSource prepare_collision(const Shape& shape,const Region& region,Point offset){
 validate(Document{{shape}});CollisionSource source;source.shape_id=shape.id;source.route=shape.route;source.solid=shape.collision;if(!source.solid)return source;
 for(const auto& ring:region.rings){if(ring.size()<3)throw std::runtime_error("Invalid collision contour");for(size_t i=0;i<ring.size();++i){auto a=ring[i],b=ring[(i+1)%ring.size()];a.x+=offset.x;a.y+=offset.y;b.x+=offset.x;b.y+=offset.y;if(!std::isfinite(a.x)||!std::isfinite(a.y)||!std::isfinite(b.x)||!std::isfinite(b.y))throw std::runtime_error("Invalid collision coordinate");if(a.y!=b.y)source.edges.push_back({a,b});}}return source;
}
CollisionSource prepare_collision(const Shape& shape,double tolerance){return prepare_collision(shape,coverage(shape,tolerance));}

CollisionChunk sample_collision(const CollisionSource& source,int32_t chunk_x,int32_t chunk_y){
 CollisionChunk out;out.shape_id=source.shape_id;out.route=source.route;out.x=chunk_x;out.y=chunk_y;if(!source.solid)return out;
 const double left=double(int64_t(chunk_x)*collision_chunk),top=double(int64_t(chunk_y)*collision_chunk);std::vector<double> crossings;crossings.reserve(source.edges.size());
 for(int row=0;row<collision_cells;++row){double y=top+row*collision_step+collision_step*.5;crossings.clear();for(const auto& edge:source.edges){auto a=edge.a,b=edge.b;if((a.y<=y&&b.y>y)||(b.y<=y&&a.y>y)){double x=a.x+(y-a.y)*(b.x-a.x)/(b.y-a.y);if(!std::isfinite(x))throw std::runtime_error("Invalid collision intersection");crossings.push_back(x);}}std::sort(crossings.begin(),crossings.end());if(crossings.size()%2)throw std::runtime_error("Invalid collision contour parity");for(size_t i=0;i<crossings.size();i+=2){auto begin=std::clamp(std::ceil((crossings[i]-left-collision_step*.5)/collision_step),0.,double(collision_cells));auto end=std::clamp(std::ceil((crossings[i+1]-left-collision_step*.5)/collision_step),0.,double(collision_cells));for(int x=int(begin);x<int(end);++x)out.cells[size_t(row)*collision_cells+x]=1;}}
 return out;
}
}
