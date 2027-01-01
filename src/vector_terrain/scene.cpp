// Explicit vector-scene ownership and collision-region preparation. Signed: President.
#include "scene.h"
#include "../walls/runtime.h"
#include "obstacle.h"
#include "visual.hpp"
#include "../authoring/prefab_decoration_visuals.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
extern "C" {
const struct obstaclemap_t* level_obstaclemap(void);
void obstaclemap_clear(struct obstaclemap_t*);
void level_set_obstaclemap_dirty(void);
}
namespace {
using WorldPtr=std::unique_ptr<PsVectorWorld,decltype(&ps_vector_world_destroy)>;
using RegionPtr=std::unique_ptr<PsVectorObstacleRegion,decltype(&ps_vector_obstacle_region_destroy)>;
WorldPtr world(nullptr,ps_vector_world_destroy);RegionPtr live(nullptr,ps_vector_obstacle_region_destroy);
std::unique_ptr<ps::vector_terrain::Visuals> visuals;
std::vector<ps::vector_terrain::RenderLayer> render_layers;
std::unique_ptr<ps::authoring::PrefabDecorationVisuals> prefab_decorations;
int32_t bx=0,by=0,ex=0,ey=0;bool live_valid=false;
std::string prefab_snapshot;bool prefab_snapshot_active=false;
void report(char* error,size_t capacity,const char* text){if(error&&capacity)std::snprintf(error,capacity,"%s",text);}
int32_t chunk(double coordinate){double value=std::floor(coordinate/PS_VECTOR_CHUNK_PIXELS);if(!std::isfinite(value)||value<std::numeric_limits<int32_t>::min()||value>std::numeric_limits<int32_t>::max())throw std::runtime_error("Vector live region outside supported coordinates");return int32_t(value);}
}
extern "C" int ps_vector_scene_begin(const char* json,size_t length,char* error,size_t capacity){
 if(error&&capacity)error[0]=0;if(world){report(error,capacity,"A vector scene is already active");return 0;}char failure[512]{};WorldPtr next(ps_vector_world_create(.25,failure,sizeof failure),ps_vector_world_destroy);if(!next||!ps_vector_world_publish(next.get(),json,length,failure,sizeof failure)){report(error,capacity,failure);return 0;}world=std::move(next);return 1;
}
extern "C" int ps_vector_scene_begin_textured(const char* json,size_t length,const char* materials,size_t materials_length,char* error,size_t capacity){
 if(error&&capacity)error[0]=0;try{if(world||!materials)throw std::runtime_error("Vector scene already active or material definitions missing");char failure[512]{};WorldPtr next(ps_vector_world_create(.25,failure,sizeof failure),ps_vector_world_destroy);if(!next||!ps_vector_world_publish(next.get(),json,length,failure,sizeof failure))throw std::runtime_error(failure);auto next_visuals=ps::vector_terrain::Visuals::prepare(next.get(),std::string(materials,materials_length));world=std::move(next);visuals=std::move(next_visuals);return 1;}catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown vector scene material error");}return 0;
}
extern "C" int ps_vector_scene_begin_prefabs(const char* json,size_t length,const char* materials,size_t materials_length,const char* prefabs,size_t prefabs_length,char* error,size_t capacity){
 if(error&&capacity)error[0]=0;try{
  if(world||!materials||!prefabs)throw std::runtime_error("Vector scene already active or prefab/material definitions missing");
  std::string next_snapshot(prefabs,prefabs_length);auto next_decorations=ps::authoring::PrefabDecorationVisuals::prepare(ps::authoring::Json::parse(next_snapshot));const auto& terrain=next_decorations->terrain_snapshot();char failure[512]{};WorldPtr next(ps_vector_world_create(.25,failure,sizeof failure),ps_vector_world_destroy);
  if(!next||!ps_vector_world_publish_prefabs(next.get(),json,length,terrain.data(),terrain.size(),failure,sizeof failure))throw std::runtime_error(failure);
  auto next_visuals=ps::vector_terrain::Visuals::prepare(next.get(),std::string(materials,materials_length));world.swap(next);visuals.swap(next_visuals);prefab_decorations.swap(next_decorations);prefab_snapshot.swap(next_snapshot);prefab_snapshot_active=true;return 1;
 }catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown prefab scene initialization error");}return 0;
}
static int replace_scene(const char* json,size_t length,const char* materials,size_t materials_length,const char* prefabs,size_t prefabs_length,bool use_prefabs,size_t max_work,char* error,size_t capacity){
 if(error&&capacity)error[0]=0;try{
  if(!world||!materials||(use_prefabs&&!prefabs))throw std::runtime_error("Vector scene, material definitions or prefab snapshot missing");
  std::string next_snapshot;if(use_prefabs)next_snapshot.assign(prefabs,prefabs_length);
  char failure[512]{};WorldPtr next(ps_vector_world_clone(world.get(),failure,sizeof failure),ps_vector_world_destroy);
  if(!next)throw std::runtime_error(failure);
  std::unique_ptr<ps::authoring::PrefabDecorationVisuals> next_decorations;bool published=false;
  if(use_prefabs){next_decorations=ps::authoring::PrefabDecorationVisuals::prepare(ps::authoring::Json::parse(next_snapshot),prefab_decorations.get());const auto& terrain=next_decorations->terrain_snapshot();published=ps_vector_world_publish_prefabs(next.get(),json,length,terrain.data(),terrain.size(),failure,sizeof failure);}else published=ps_vector_world_publish(next.get(),json,length,failure,sizeof failure);
  if(!published)throw std::runtime_error(failure);
  auto next_visuals=ps::vector_terrain::Visuals::prepare(next.get(),std::string(materials,materials_length),visuals.get());RegionPtr next_live(nullptr,ps_vector_obstacle_region_destroy);if(live_valid){next_live.reset(ps_vector_obstacle_region_reuse(next.get(),bx,by,ex,ey,max_work,failure,sizeof failure,live.get()));if(!next_live)throw std::runtime_error(failure);}
  auto* map=const_cast<struct obstaclemap_t*>(level_obstaclemap());if(!map)throw std::runtime_error("Level collision map unavailable");obstaclemap_clear(map);live.swap(next_live);world.swap(next);visuals.swap(next_visuals);prefab_decorations.swap(next_decorations);prefab_snapshot.swap(next_snapshot);prefab_snapshot_active=use_prefabs;level_set_obstaclemap_dirty();return 1;
 }catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown vector scene update error");}return 0;
}
extern "C" int ps_vector_scene_replace_textured(const char* json,size_t length,const char* materials,size_t materials_length,size_t max_work,char* error,size_t capacity){return replace_scene(json,length,materials,materials_length,prefab_snapshot.data(),prefab_snapshot.size(),prefab_snapshot_active,max_work,error,capacity);}
extern "C" int ps_vector_scene_replace_prefabs(const char* json,size_t length,const char* materials,size_t materials_length,const char* prefabs,size_t prefabs_length,size_t max_work,char* error,size_t capacity){return replace_scene(json,length,materials,materials_length,prefabs,prefabs_length,true,max_work,error,capacity);}
extern "C" int ps_vector_scene_refresh_textures(const char* materials,size_t length,char* error,size_t capacity){
 if(error&&capacity)error[0]=0;try{if(!world||!materials)throw std::runtime_error("Vector scene or material definitions missing");auto next=ps::vector_terrain::Visuals::prepare(world.get(),std::string(materials,length));std::unique_ptr<ps::authoring::PrefabDecorationVisuals> next_decorations;if(prefab_snapshot_active)next_decorations=ps::authoring::PrefabDecorationVisuals::prepare(ps::authoring::Json::parse(prefab_snapshot));visuals.swap(next);prefab_decorations.swap(next_decorations);return 1;}catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown vector material refresh error");}return 0;
}
extern "C" int ps_vector_scene_render(double x,double y,double width,double height,char* error,size_t capacity){if(error&&capacity)error[0]=0;if(!visuals)return 1;try{visuals->draw(world.get(),x,y,width,height);return 1;}catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown vector drawing error");}return 0;}
extern "C" int ps_vector_scene_prepare_render(double x,double y,double width,double height,size_t* count,char* error,size_t capacity){
 if(error&&capacity)error[0]=0;
 render_layers.clear();
 if(!count){report(error,capacity,"Missing terrain render layer count");return 0;}
 *count=0;
 if(!visuals)return 1;
 try{
  render_layers=visuals->visible_layers(world.get(),x,y,width,height);
  *count=render_layers.size();
  return 1;
 }catch(const std::exception& e){report(error,capacity,e.what());return 0;}
}
extern "C" float ps_vector_scene_render_z(size_t layer){
 return layer<render_layers.size()?render_layers[layer].z:0;
}
extern "C" int ps_vector_scene_render_step(size_t layer){
 return layer<render_layers.size()?render_layers[layer].depth_step:0;
}
extern "C" int ps_vector_scene_render_is_wall(size_t layer){
 return layer<render_layers.size()&&render_layers[layer].walls;
}
extern "C" int ps_vector_scene_render_layer(size_t layer,double x,double y,double width,double height,char* error,size_t capacity){
 if(error&&capacity)error[0]=0;
 if(!visuals)return 1;
 try{
  visuals->draw_layer(world.get(),render_layers.at(layer),x,y,width,height);
  return 1;
 }catch(const std::exception& e){report(error,capacity,e.what());return 0;}
}
extern "C" size_t ps_vector_scene_decoration_count(){return prefab_decorations?prefab_decorations->count():0;}
extern "C" double ps_vector_scene_decoration_z(size_t index){try{return prefab_decorations?prefab_decorations->z(index):0;}catch(...){return 0;}}
extern "C" int ps_vector_scene_decoration_step(size_t index){try{return prefab_decorations?prefab_decorations->step(index):0;}catch(...){return 0;}}
extern "C" const char* ps_vector_scene_decoration_instance(size_t index){try{return prefab_decorations?prefab_decorations->instance_id(index).c_str():nullptr;}catch(...){return nullptr;}}
extern "C" const char* ps_vector_scene_decoration_member(size_t index){try{return prefab_decorations?prefab_decorations->member_id(index).c_str():nullptr;}catch(...){return nullptr;}}
extern "C" double ps_vector_scene_step_length(){return visuals?visuals->step_length():0.;}
extern "C" PsDecorationOffset ps_vector_scene_extrusion(double pixels,double x,double y){
 if(!visuals)return {};
 const auto point=visuals->extrusion_offset(pixels,{x,y});
 return {point.x,point.y};
}
extern "C" PsDecorationOffset ps_vector_scene_depth_offset(int step,double camera_x,double camera_y){
 if(!visuals)return {};
 const auto point=visuals->depth_offset(step,{camera_x,camera_y});
 return {point.x,point.y};
}
extern "C" int ps_vector_scene_projected_query(double left,double top,double right,double bottom,double x,double y,
 size_t* indices,size_t capacity,size_t* count,char* error,size_t error_capacity){
 if(!visuals)return ps_vector_world_query(world.get(),left,top,right,bottom,indices,capacity,count,error,error_capacity);
 if(error&&error_capacity)error[0]=0;
 if(!count){report(error,error_capacity,"Missing projected terrain result count");return 0;}
 *count=0;
 try{
  auto visible=visuals->projected_fronts(world.get(),left,top,right,bottom,{x,y});
  *count=visible.size();
  if(!indices)return 1;
  if(capacity<visible.size()){report(error,error_capacity,"Projected terrain result buffer is too small");return 0;}
  std::copy(visible.begin(),visible.end(),indices);
  return 1;
 }catch(const std::exception& e){report(error,error_capacity,e.what());return 0;}
}
extern "C" PsDecorationOffset ps_vector_scene_decoration_offset(double z,double camera_x,double camera_y){
 if(!visuals)return {};
 const auto point=visuals->decoration_offset(z,{camera_x,camera_y});
 return {point.x,point.y};
}
static PsDecorationOffset prefab_depth_offset(size_t index,double x,double y){auto offset=ps_vector_scene_decoration_offset(prefab_decorations->z(index),x,y);auto depth=ps_vector_scene_depth_offset(prefab_decorations->step(index),x,y);return {offset.x+depth.x,offset.y+depth.y};}
extern "C" int ps_vector_scene_decoration_quad(size_t index,double camera_x,double camera_y,double points[8]){
 try{
  if(!prefab_decorations||!points)return 0;
  auto offset=prefab_depth_offset(index,camera_x,camera_y);
  if(prefab_decorations->depth_card(index)){
   auto unit=ps_vector_scene_depth_offset(1,camera_x,camera_y);
   auto quad=prefab_decorations->projected(index,unit.x,unit.y);
   for(int j=0;j<4;++j){points[2*j]=quad[j].position.x;points[2*j+1]=quad[j].position.y;}
  }else prefab_decorations->quad(index,points);
  for(int j=0;j<4;++j){points[j*2]+=offset.x;points[j*2+1]+=offset.y;}
  return 1;
 }catch(...){return 0;}
}
extern "C" int ps_vector_scene_decoration_contains(size_t index,double x,double y,double camera_x,double camera_y){
 try{
  if(!prefab_decorations)return 0;
  auto offset=prefab_depth_offset(index,camera_x,camera_y);
  if(prefab_decorations->depth_card(index)){
   auto unit=ps_vector_scene_depth_offset(1,camera_x,camera_y);
   return ps::authoring::prefab_decoration_quad_contains(prefab_decorations->projected(index,unit.x,unit.y),x-offset.x,y-offset.y);
  }
  return prefab_decorations->contains(index,x-offset.x,y-offset.y);
 }catch(...){return 0;}
}
extern "C" int ps_vector_scene_decoration_visible(size_t index,double left,double top,double right,double bottom,double camera_x,double camera_y){
 try{
  if(!prefab_decorations)return 0;
  auto offset=prefab_depth_offset(index,camera_x,camera_y);
  if(prefab_decorations->depth_card(index)){
   double xy[8];
   if(!ps_vector_scene_decoration_quad(index,camera_x,camera_y,xy))return 0;
   double l=xy[0],r=l,t=xy[1],b=t;
   for(int j=1;j<4;++j){
    l=std::min(l,xy[j*2]);r=std::max(r,xy[j*2]);
    t=std::min(t,xy[j*2+1]);b=std::max(b,xy[j*2+1]);
   }
   return l<right&&r>left&&t<bottom&&b>top;
  }
  return prefab_decorations->visible(index,left-offset.x,top-offset.y,right-offset.x,bottom-offset.y);
 }catch(...){return 0;}
}
extern "C" int ps_vector_scene_render_decoration(size_t index,double x,double y,double width,double height,char* error,size_t capacity){
 if(error&&capacity)error[0]=0;
 try{
  if(!prefab_decorations)throw std::runtime_error("Prefab decorations unavailable");
  auto offset=prefab_depth_offset(index,x,y);
  auto unit=ps_vector_scene_depth_offset(1,x,y);
  prefab_decorations->draw(index,x-offset.x,y-offset.y,width,height,unit.x,unit.y);
  return 1;
 }catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown prefab decoration drawing error");}
 return 0;
}
extern "C" const PsVectorWorld* ps_vector_scene_world(){return world.get();}
extern "C" size_t ps_vector_scene_collision_bounds_count(){return ps_vector_obstacle_region_count(live.get());}
extern "C" int ps_vector_scene_collision_bounds(size_t index,int* x,int* y,int* w,int* h){return ps_vector_obstacle_region_bounds(live.get(),index,x,y,w,h);}
extern "C" int ps_vector_scene_add_live(struct obstaclemap_t* map,double x,double y,double width,double height,size_t max_work,char* error,size_t capacity){
 if(error&&capacity)error[0]=0;if(!world)return 1;try{
  if(!map||!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0)throw std::runtime_error("Invalid vector live viewport");int32_t l=chunk(x-width),t=chunk(y-height),r=chunk(x+width),b=chunk(y+height);
  if(!live_valid||l!=bx||t!=by||r!=ex||b!=ey){char failure[512]{};RegionPtr next(ps_vector_obstacle_region_reuse(world.get(),l,t,r,b,max_work,failure,sizeof failure,live.get()),ps_vector_obstacle_region_destroy);if(!next)throw std::runtime_error(failure);live.swap(next);bx=l;by=t;ex=r;ey=b;live_valid=true;}
  ps_vector_obstacle_region_add(live.get(),map);return 1;
 }catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown vector live-region error");}return 0;
}
extern "C" void ps_vector_scene_discard_gpu(){ps_walls_discard_gpu();if(visuals)visuals->discard_gpu();}
extern "C" void ps_vector_scene_end(){live.reset();render_layers.clear();visuals.reset();prefab_decorations.reset();world.reset();live_valid=false;prefab_snapshot.clear();prefab_snapshot_active=false;}
