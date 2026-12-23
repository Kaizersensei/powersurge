// C-facing access to staged vector data; no scene or graphics ownership. Signed: President.
#include "api.h"
#include "world.hpp"
#include "visual.hpp"
#include "../authoring/prefab_records.hpp"
#include <algorithm>
#include <cstdio>
#include <exception>
#include <new>
#include <stdexcept>
#include <string>
struct PsVectorWorld { explicit PsVectorWorld(double t):world(t){} ps::vector_terrain::World world; };
const ps::vector_terrain::World& ps::vector_terrain::visual_world(const PsVectorWorld* world){return world->world;}
namespace {
void clear_error(char* error,size_t capacity){if(error&&capacity)error[0]='\0';}
void report(char* error,size_t capacity,const char* message){if(error&&capacity)std::snprintf(error,capacity,"%s",message);}
const ps::vector_terrain::PreparedShape* shape_at(const PsVectorWorld* world,size_t index){return world&&index<world->world.shapes().size()?world->world.shapes()[index].get():nullptr;}
}
extern "C" PsVectorWorld* ps_vector_world_create(double tolerance,char* error,size_t capacity){clear_error(error,capacity);try{return new PsVectorWorld(tolerance);}catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown vector world error");}return nullptr;}
extern "C" PsVectorWorld* ps_vector_world_clone(const PsVectorWorld* world,char* error,size_t capacity){clear_error(error,capacity);try{if(!world)throw std::runtime_error("Missing vector world");return new PsVectorWorld(*world);}catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown vector clone error");}return nullptr;}
extern "C" void ps_vector_world_destroy(PsVectorWorld* world){delete world;}
extern "C" int ps_vector_world_publish(PsVectorWorld* world,const char* json,size_t length,char* error,size_t capacity){clear_error(error,capacity);try{if(!world||!json)throw std::runtime_error("Missing vector world or document");world->world.publish(ps::vector_terrain::decode(std::string(json,length)));return 1;}catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown vector publication error");}return 0;}
extern "C" int ps_vector_world_publish_prefabs(PsVectorWorld* world,const char* json,size_t length,const char* prefabs,size_t prefabs_length,char* error,size_t capacity){
 clear_error(error,capacity);try{
  if(!world||!json||!prefabs)throw std::runtime_error("Missing vector world, terrain or prefab snapshot");
  using namespace ps::authoring;auto instances=Json::parse(std::string(prefabs,prefabs_length));prefab_require(instances.is_array(),"Prefab snapshot must be an array");
  std::set<std::string> identities;PrefabTerrainCache previous;for(const auto& shape:world->world.shapes())previous.emplace(shape->definition.id,shape);std::vector<std::shared_ptr<const ps::vector_terrain::PreparedShape>> additions;
  for(const auto& item:instances){
   prefab_copy_known_fields(item,{"instance_id","definition","transform"});auto id=prefab_text(item,"instance_id");prefab_require(identities.insert(id).second,"Duplicate prefab instance identity");
   prefab_require(item.contains("definition")&&item.at("definition").is_object(),"Prefab definition required");const auto& definition=item.at("definition");prefab_validate_terrain_only(definition);
   auto local=prefab_local_matrix(item);auto prepared=prefab_prepare_world_shapes(definition,id,local,world->world.tolerance(),&previous);additions.insert(additions.end(),prepared.begin(),prepared.end());
  }
  auto document=ps::vector_terrain::decode(std::string(json,length));world->world.publish(document,additions);return 1;
 }catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown prefab terrain publication error");}return 0;
}
extern "C" uint64_t ps_vector_world_revision(const PsVectorWorld* world){return world?world->world.revision():0;}
extern "C" int ps_vector_world_publication_stats(const PsVectorWorld* world,size_t* built,size_t* reused){if(!world||!built||!reused)return 0;*built=world->world.built();*reused=world->world.reused();return 1;}
extern "C" size_t ps_vector_world_shape_count(const PsVectorWorld* world){return world?world->world.shapes().size():0;}
extern "C" int ps_vector_world_query(const PsVectorWorld* world,double left,double top,double right,double bottom,size_t* indices,size_t capacity,size_t* required,char* error,size_t error_capacity){clear_error(error,error_capacity);if(required)*required=0;try{if(!world||!required||(!indices&&capacity))throw std::runtime_error("Invalid vector query output");auto found=world->world.query(left,top,right,bottom);*required=found.size();if(!indices&&capacity==0)return 1;if(capacity<found.size())throw std::runtime_error("Vector query output buffer too small");std::copy(found.begin(),found.end(),indices);return 1;}catch(const std::exception& e){report(error,error_capacity,e.what());}catch(...){report(error,error_capacity,"Unknown vector query error");}return 0;}
extern "C" int ps_vector_world_collision_query(const PsVectorWorld* world,double left,double top,double right,double bottom,size_t* indices,size_t capacity,size_t* required,char* error,size_t error_capacity){
 clear_error(error,error_capacity);
 try{
  if(!world||!required||(!indices&&capacity))throw std::runtime_error("Invalid vector collision query");
  auto found=world->world.collision_query(left,top,right,bottom);
  *required=found.size();
  if(!indices)return 1;
  if(capacity<found.size())throw std::runtime_error("Vector collision query output buffer too small");
  std::copy(found.begin(),found.end(),indices);return 1;
 }catch(const std::exception& e){report(error,error_capacity,e.what());return 0;}
}
extern "C" int ps_vector_world_shape(const PsVectorWorld* world,size_t index,PsVectorShapeInfo* info){auto* s=shape_at(world,index);if(!s||!info)return 0;*info={s->definition.id.c_str(),s->definition.material.c_str(),s->definition.z,s->definition.route,s->definition.collision?1:0,s->triangles.size(),s->definition.brightness,s->definition.depth_step};return 1;}
extern "C" int ps_vector_world_triangle(const PsVectorWorld* world,size_t shape,size_t index,PsVectorTriangle* out){auto* s=shape_at(world,shape);if(!s||!out||index>=s->triangles.size())return 0;for(size_t i=0;i<3;++i){out->xy[i*2]=s->triangles[index][i].x;out->xy[i*2+1]=s->triangles[index][i].y;}return 1;}
extern "C" size_t ps_vector_world_contour_count(const PsVectorWorld* world,size_t shape){auto* s=shape_at(world,shape);return s?s->region.rings.size():0;}
extern "C" size_t ps_vector_world_contour_points(const PsVectorWorld* world,size_t shape,size_t contour){auto* s=shape_at(world,shape);return s&&contour<s->region.rings.size()?s->region.rings[contour].size():0;}
extern "C" int ps_vector_world_contour_point(const PsVectorWorld* world,size_t shape,size_t contour,size_t point,double* x,double* y){auto* s=shape_at(world,shape);if(!s||!x||!y||contour>=s->region.rings.size()||point>=s->region.rings[contour].size())return 0;auto p=s->region.rings[contour][point];*x=p.x;*y=p.y;return 1;}
extern "C" int ps_vector_world_debug_collision(const PsVectorWorld* world,size_t shape,int32_t x,int32_t y,uint8_t* cells,size_t capacity,char* error,size_t error_capacity){clear_error(error,error_capacity);try{auto* s=shape_at(world,shape);if(!s||!cells||capacity<PS_VECTOR_COLLISION_BYTES)throw std::runtime_error("Invalid debug collision output");auto source=s->collision;if(!s->definition.collision){auto definition=s->definition;definition.collision=true;source=ps::vector_terrain::prepare_collision(definition,s->region,s->collision_offset);}auto chunk=ps::vector_terrain::sample_collision(source,x,y);std::copy(chunk.cells.begin(),chunk.cells.end(),cells);return 1;}catch(const std::exception& e){report(error,error_capacity,e.what());}catch(...){report(error,error_capacity,"Unknown debug collision error");}return 0;}
extern "C" int ps_vector_world_collision(const PsVectorWorld* world,size_t shape,int32_t x,int32_t y,uint8_t* cells,size_t capacity,char* error,size_t error_capacity){clear_error(error,error_capacity);try{auto* s=shape_at(world,shape);if(!s||!cells||capacity<PS_VECTOR_COLLISION_BYTES)throw std::runtime_error("Invalid shape or collision output buffer");auto chunk=ps::vector_terrain::sample_collision(s->collision,x,y);std::copy(chunk.cells.begin(),chunk.cells.end(),cells);return 1;}catch(const std::exception& e){report(error,error_capacity,e.what());}catch(...){report(error,error_capacity,"Unknown collision sampling error");}return 0;}
