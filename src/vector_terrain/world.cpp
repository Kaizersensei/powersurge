// Stage all derived shape data and its index before replacing the published world. Signed: President.
#include "world.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>
namespace ps::vector_terrain {
namespace {
bool overlaps(const Bounds& b,double l,double t,double r,double bottom){return !b.empty&&b.right>l&&b.left<r&&b.bottom>t&&b.top<bottom;}
void extend(Bounds& dst,const Bounds& b){if(b.empty)return;if(dst.empty){dst=b;return;}dst.left=std::min(dst.left,b.left);dst.top=std::min(dst.top,b.top);dst.right=std::max(dst.right,b.right);dst.bottom=std::max(dst.bottom,b.bottom);}
size_t build_index(std::vector<SpatialNode>& nodes,std::vector<size_t>& order,const std::vector<std::shared_ptr<const PreparedShape>>& shapes,size_t begin,size_t end){
 size_t current=nodes.size();nodes.push_back({});Bounds bounds;for(size_t i=begin;i<end;++i)extend(bounds,shapes[order[i]]->index_bounds);nodes[current].bounds=bounds;nodes[current].begin=begin;nodes[current].end=end;
 if(end-begin>8){bool x=(bounds.right-bounds.left)>=(bounds.bottom-bounds.top);size_t mid=begin+(end-begin)/2;std::nth_element(order.begin()+begin,order.begin()+mid,order.begin()+end,[&](size_t a,size_t b){const auto& aa=shapes[a]->index_bounds;const auto& bb=shapes[b]->index_bounds;double ca=x?(aa.left+aa.right):(aa.top+aa.bottom),cb=x?(bb.left+bb.right):(bb.top+bb.bottom);return ca==cb?a<b:ca<cb;});size_t left=build_index(nodes,order,shapes,begin,mid),right=build_index(nodes,order,shapes,mid,end);nodes[current].leaf=false;nodes[current].left=left;nodes[current].right=right;}
 return current;
}
}
World::World(double tolerance):tolerance_(tolerance){if(!std::isfinite(tolerance)||tolerance<=0)throw std::runtime_error("Invalid vector world tolerance");}
void World::publish(const Document& document){publish(document,{});}
void World::publish(const Document& document,const std::vector<std::shared_ptr<const PreparedShape>>& additions){
 validate(document);std::map<std::string,std::shared_ptr<const PreparedShape>> previous;for(auto& shape:shapes_)previous.emplace(shape->definition.id,shape);std::vector<std::shared_ptr<const PreparedShape>> staged;staged.reserve(document.shapes.size());size_t built=0,reused=0;
 for(const auto& definition:document.shapes){auto signature=encode(Document{{definition}});auto old=previous.find(definition.id);if(old!=previous.end()&&old->second->signature==signature){staged.push_back(old->second);++reused;continue;}auto next=std::make_shared<PreparedShape>();next->definition=definition;next->signature=std::move(signature);next->region=coverage(definition,tolerance_);next->triangles=triangulate(next->region);next->collision=prepare_collision(definition,next->region);for(const auto& ring:next->region.rings)for(auto p:ring){auto& b=next->bounds;if(b.empty){b={p.x,p.y,p.x,p.y,false};}else{b.left=std::min(b.left,p.x);b.top=std::min(b.top,p.y);b.right=std::max(b.right,p.x);b.bottom=std::max(b.bottom,p.y);}}staged.push_back(std::move(next));++built;}
 std::set<std::string> identities;for(const auto& shape:staged)identities.insert(shape->definition.id);
 for(const auto& extra:additions){
  if(!extra)throw std::runtime_error("Missing prepared terrain addition");validate(Document{{extra->definition}});
  if(!identities.insert(extra->definition.id).second)throw std::runtime_error("Duplicate vector terrain identity");
  if(extra->collision.shape_id!=extra->definition.id||extra->collision.route!=extra->definition.route||extra->collision.solid!=extra->definition.collision)throw std::runtime_error("Prepared terrain collision identity or properties do not match");
  auto old=previous.find(extra->definition.id);if(old!=previous.end()&&old->second==extra){staged.push_back(extra);++reused;continue;}
  auto copy=std::make_shared<PreparedShape>(*extra);copy->bounds={};copy->index_bounds={};
  for(const auto& ring:copy->region.rings){if(ring.size()<3)throw std::runtime_error("Invalid prepared terrain contour");for(auto p:ring){if(!std::isfinite(p.x)||!std::isfinite(p.y)||std::abs(p.x)>1e9||std::abs(p.y)>1e9)throw std::runtime_error("Invalid prepared terrain coordinate");auto& b=copy->bounds;if(b.empty)b={p.x,p.y,p.x,p.y,false};else{b.left=std::min(b.left,p.x);b.top=std::min(b.top,p.y);b.right=std::max(b.right,p.x);b.bottom=std::max(b.bottom,p.y);}}}
  if(copy->bounds.empty||copy->triangles.empty())throw std::runtime_error("Prepared terrain has no coverage");
  for(const auto& triangle:copy->triangles)for(auto point:triangle)if(!std::isfinite(point.x)||!std::isfinite(point.y)||std::abs(point.x)>1e9||std::abs(point.y)>1e9)throw std::runtime_error("Invalid prepared terrain triangle");
  staged.push_back(std::move(copy));++built;
 }
 // Collision offsets are level-owned. Stage them with the same geometry publication
 // so physics and checkpoint queries observe one coherent snapshot.
 for(auto& shape:staged){
  const auto offset=action_plane_offset(document,shape->definition);
  if(shape->index_bounds.empty||shape->collision_offset.x!=offset.x||shape->collision_offset.y!=offset.y){
   auto copy=std::make_shared<PreparedShape>(*shape);
   copy->collision=prepare_collision(copy->definition,copy->region,offset);
   copy->collision_offset=offset;
   copy->collision_bounds=copy->bounds;
   copy->collision_bounds.left+=offset.x;copy->collision_bounds.right+=offset.x;
   copy->collision_bounds.top+=offset.y;copy->collision_bounds.bottom+=offset.y;
   copy->index_bounds=copy->bounds;
   if(copy->definition.collision)extend(copy->index_bounds,copy->collision_bounds);
   shape=std::move(copy);
  }
 }
 std::vector<size_t> order;order.reserve(staged.size());for(size_t i=0;i<staged.size();++i)if(!staged[i]->bounds.empty)order.push_back(i);std::vector<SpatialNode> index;if(!order.empty())build_index(index,order,staged,0,order.size());
 Document snapshot=document;document_=std::move(snapshot);shapes_.swap(staged);index_.swap(index);order_.swap(order);built_=built;reused_=reused;++revision_;
}
std::vector<size_t> World::query(double left,double top,double right,double bottom)const{
 if(!std::isfinite(left)||!std::isfinite(top)||!std::isfinite(right)||!std::isfinite(bottom)||left>right||top>bottom)throw std::runtime_error("Invalid vector query bounds");std::vector<size_t> result;if(index_.empty()||left==right||top==bottom)return result;std::vector<size_t> todo{0};while(!todo.empty()){size_t i=todo.back();todo.pop_back();const auto& node=index_[i];if(!overlaps(node.bounds,left,top,right,bottom))continue;if(node.leaf){for(size_t n=node.begin;n<node.end;++n){size_t shape=order_[n];if(overlaps(shapes_[shape]->bounds,left,top,right,bottom))result.push_back(shape);}}else{todo.push_back(node.left);todo.push_back(node.right);}}std::sort(result.begin(),result.end());return result;
}
std::vector<size_t> World::collision_query(double left,double top,double right,double bottom)const{
 if(!std::isfinite(left)||!std::isfinite(top)||!std::isfinite(right)||!std::isfinite(bottom)||left>right||top>bottom)
  throw std::runtime_error("Invalid vector collision query bounds");
 std::vector<size_t> result;
 if(index_.empty()||left==right||top==bottom)return result;
 std::vector<size_t> todo{0};
 while(!todo.empty()){
  auto i=todo.back();todo.pop_back();const auto& node=index_[i];
  if(!overlaps(node.bounds,left,top,right,bottom))continue;
  if(node.leaf){for(size_t n=node.begin;n<node.end;++n){size_t shape=order_[n];if(shapes_[shape]->collision.solid&&overlaps(shapes_[shape]->collision_bounds,left,top,right,bottom))result.push_back(shape);}}
  else{todo.push_back(node.left);todo.push_back(node.right);}
 }
 std::sort(result.begin(),result.end());return result;
}
std::vector<CollisionChunk> World::collision_at(int32_t x,int32_t y)const{
 std::vector<CollisionChunk> result;double left=double(int64_t(x)*collision_chunk),top=double(int64_t(y)*collision_chunk);for(size_t i:collision_query(left,top,left+collision_chunk,top+collision_chunk)){const auto& shape=shapes_[i];if(!shape->collision.solid)continue;auto chunk=sample_collision(shape->collision,x,y);if(std::any_of(chunk.cells.begin(),chunk.cells.end(),[](auto value){return value!=0;}))result.push_back(std::move(chunk));}return result;
}
}
