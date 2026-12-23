// Atomic, queryable vector terrain staging. Not connected to the engine scene yet. Signed: President.
#pragma once
#include "geometry.hpp"
#include "collision.hpp"
#include <memory>
#include <vector>
namespace ps::vector_terrain {
struct Bounds { double left=0,top=0,right=0,bottom=0; bool empty=true; };
struct PreparedShape { Shape definition; std::string signature; Region region; std::vector<Triangle> triangles; CollisionSource collision; Bounds bounds,collision_bounds,index_bounds; Point collision_offset; };
struct SpatialNode { Bounds bounds; size_t begin=0,end=0,left=0,right=0; bool leaf=true; };
class World {
public:
 explicit World(double tolerance=.25);
 void publish(const Document&);
 // Additions are already prepared runtime shapes; they do not enter the editable document.
 void publish(const Document&,const std::vector<std::shared_ptr<const PreparedShape>>& additions);
 const Document& document()const{return document_;}
 const std::vector<std::shared_ptr<const PreparedShape>>& shapes()const{return shapes_;}
 // Results are indices in document order. Bounds use exclusive right/bottom overlap.
 std::vector<size_t> query(double left,double top,double right,double bottom)const;
 std::vector<size_t> collision_query(double left,double top,double right,double bottom)const;
 std::vector<CollisionChunk> collision_at(int32_t chunk_x,int32_t chunk_y)const;
 double tolerance()const{return tolerance_;}
 uint64_t revision()const{return revision_;}
 size_t built()const{return built_;}
 size_t reused()const{return reused_;}
private:
 double tolerance_;Document document_;std::vector<std::shared_ptr<const PreparedShape>> shapes_;std::vector<SpatialNode> index_;std::vector<size_t> order_;uint64_t revision_=0;size_t built_=0,reused_=0;
};
}
