// Explicit vector-scene ownership and collision-region preparation. Signed: President.
#include "scene.h"
#include "obstacle.h"
#include "visual.hpp"
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>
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
int32_t bx=0,by=0,ex=0,ey=0;bool live_valid=false;
void report(char* error,size_t capacity,const char* text){if(error&&capacity)std::snprintf(error,capacity,"%s",text);}
int32_t chunk(double coordinate){double value=std::floor(coordinate/PS_VECTOR_CHUNK_PIXELS);if(!std::isfinite(value)||value<std::numeric_limits<int32_t>::min()||value>std::numeric_limits<int32_t>::max())throw std::runtime_error("Vector live region outside supported coordinates");return int32_t(value);}
}
extern "C" int ps_vector_scene_begin(const char* json,size_t length,char* error,size_t capacity){
 if(error&&capacity)error[0]=0;if(world){report(error,capacity,"A vector scene is already active");return 0;}char failure[512]{};WorldPtr next(ps_vector_world_create(.25,failure,sizeof failure),ps_vector_world_destroy);if(!next||!ps_vector_world_publish(next.get(),json,length,failure,sizeof failure)){report(error,capacity,failure);return 0;}world=std::move(next);return 1;
}
extern "C" int ps_vector_scene_begin_textured(const char* json,size_t length,const char* materials,size_t materials_length,char* error,size_t capacity){
 if(error&&capacity)error[0]=0;try{if(world||!materials)throw std::runtime_error("Vector scene already active or material definitions missing");char failure[512]{};WorldPtr next(ps_vector_world_create(.25,failure,sizeof failure),ps_vector_world_destroy);if(!next||!ps_vector_world_publish(next.get(),json,length,failure,sizeof failure))throw std::runtime_error(failure);auto next_visuals=ps::vector_terrain::Visuals::prepare(next.get(),std::string(materials,materials_length));world=std::move(next);visuals=std::move(next_visuals);return 1;}catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown vector scene material error");}return 0;
}
extern "C" int ps_vector_scene_replace_textured(const char* json,size_t length,const char* materials,size_t materials_length,size_t max_work,char* error,size_t capacity){
 if(error&&capacity)error[0]=0;try{if(!world||!materials)throw std::runtime_error("Vector scene or material definitions missing");char failure[512]{};WorldPtr next(ps_vector_world_clone(world.get(),failure,sizeof failure),ps_vector_world_destroy);if(!next||!ps_vector_world_publish(next.get(),json,length,failure,sizeof failure))throw std::runtime_error(failure);auto next_visuals=ps::vector_terrain::Visuals::prepare(next.get(),std::string(materials,materials_length),visuals.get());RegionPtr next_live(nullptr,ps_vector_obstacle_region_destroy);if(live_valid){next_live.reset(ps_vector_obstacle_region_create(next.get(),bx,by,ex,ey,max_work,failure,sizeof failure));if(!next_live)throw std::runtime_error(failure);}
  auto* map=const_cast<struct obstaclemap_t*>(level_obstaclemap());if(!map)throw std::runtime_error("Level collision map unavailable");obstaclemap_clear(map);live.swap(next_live);world.swap(next);visuals.swap(next_visuals);level_set_obstaclemap_dirty();return 1;
 }catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown vector scene update error");}return 0;
}
extern "C" int ps_vector_scene_refresh_textures(const char* materials,size_t length,char* error,size_t capacity){
 if(error&&capacity)error[0]=0;try{if(!world||!materials)throw std::runtime_error("Vector scene or material definitions missing");auto next=ps::vector_terrain::Visuals::prepare(world.get(),std::string(materials,length));visuals.swap(next);return 1;}catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown vector material refresh error");}return 0;
}
extern "C" int ps_vector_scene_render(double x,double y,double width,double height,char* error,size_t capacity){if(error&&capacity)error[0]=0;if(!visuals)return 1;try{visuals->draw(world.get(),x,y,width,height);return 1;}catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown vector drawing error");}return 0;}
extern "C" int ps_vector_scene_render_shape(size_t index,double x,double y,double width,double height,char* error,size_t capacity){if(error&&capacity)error[0]=0;if(!visuals)return 1;try{visuals->draw_shape(world.get(),index,x,y,width,height);return 1;}catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown vector shape drawing error");}return 0;}
extern "C" const PsVectorWorld* ps_vector_scene_world(){return world.get();}
extern "C" size_t ps_vector_scene_collision_bounds_count(){return ps_vector_obstacle_region_count(live.get());}
extern "C" int ps_vector_scene_collision_bounds(size_t index,int* x,int* y,int* w,int* h){return ps_vector_obstacle_region_bounds(live.get(),index,x,y,w,h);}
extern "C" int ps_vector_scene_add_live(struct obstaclemap_t* map,double x,double y,double width,double height,size_t max_work,char* error,size_t capacity){
 if(error&&capacity)error[0]=0;if(!world)return 1;try{
  if(!map||!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0)throw std::runtime_error("Invalid vector live viewport");int32_t l=chunk(x-width),t=chunk(y-height),r=chunk(x+width),b=chunk(y+height);
  if(!live_valid||l!=bx||t!=by||r!=ex||b!=ey){char failure[512]{};RegionPtr next(ps_vector_obstacle_region_create(world.get(),l,t,r,b,max_work,failure,sizeof failure),ps_vector_obstacle_region_destroy);if(!next)throw std::runtime_error(failure);live.swap(next);bx=l;by=t;ex=r;ey=b;live_valid=true;}
  ps_vector_obstacle_region_add(live.get(),map);return 1;
 }catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown vector live-region error");}return 0;
}
extern "C" void ps_vector_scene_end(){live.reset();visuals.reset();world.reset();live_valid=false;}
