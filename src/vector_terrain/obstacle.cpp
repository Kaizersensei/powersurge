// Converts a 2-pixel sampled vector chunk to an independently owned Surge obstacle. Signed: President.
#include "obstacle.h"
#include "api.h"
#include "tools.hpp"
#include "scene.h"
extern "C" {
#include "../cell_terrain/c_api.h"
}
#include <allegro5/allegro.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <stdexcept>
#include <vector>
extern "C" {
struct checkpoint_terrain_t;
checkpoint_terrain_t* level_checkpoint_terrain_create_vector(v2d_t,const PsVectorWorld*,size_t);
checkpoint_terrain_t* level_checkpoint_terrain_create(v2d_t);
const struct obstaclemap_t* level_checkpoint_terrain_map(const checkpoint_terrain_t*);
void level_checkpoint_terrain_destroy(checkpoint_terrain_t*);
void camera_vector_scene_activated(v2d_t);
v2d_t camera_get_position(void);
void camera_set_position(v2d_t);
void camera_lock(int,int,int,int);
void camera_unlock(void);
bool camera_is_locked(void);
}
struct PsVectorObstacle { struct collisionmask_t* mask=nullptr; struct obstacle_t* obstacle=nullptr; ~PsVectorObstacle(){if(obstacle)obstacle_destroy(obstacle);if(mask)collisionmask_destroy(mask);} };
namespace {
struct Image {image_t* p=nullptr;~Image(){if(p)image_destroy(p);}};
void report(char* error,size_t capacity,const char* text){if(error&&capacity)std::snprintf(error,capacity,"%s",text);}
void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
}
extern "C" PsVectorObstacle* ps_vector_obstacle_create(const uint8_t* cells,size_t count,int32_t chunk_x,int32_t chunk_y,int route,char* error,size_t capacity){
 if(error&&capacity)error[0]=0;try{
  require(cells&&count==PS_VECTOR_COLLISION_BYTES,"Invalid vector collision cells");require(route>=0&&route<=2,"Invalid vector collision route");require(!al_is_bitmap_drawing_held(),"Vector collision creation requires idle drawing");
  int64_t x=int64_t(chunk_x)*PS_VECTOR_CHUNK_PIXELS,y=int64_t(chunk_y)*PS_VECTOR_CHUNK_PIXELS;require(x>=std::numeric_limits<int>::min()&&x<=std::numeric_limits<int>::max()-PS_VECTOR_CHUNK_PIXELS&&y>=std::numeric_limits<int>::min()&&y<=std::numeric_limits<int>::max()-PS_VECTOR_CHUNK_PIXELS,"Vector collision coordinates outside engine range");
  require(std::any_of(cells,cells+count,[](uint8_t v){return v!=0;}),"Empty vector collision chunk");
  int old_flags=al_get_new_bitmap_flags();al_set_new_bitmap_flags(ALLEGRO_MEMORY_BITMAP);Image image;image.p=image_create(PS_VECTOR_CHUNK_PIXELS,PS_VECTOR_CHUNK_PIXELS);al_set_new_bitmap_flags(old_flags);require(image.p,"Vector collision bitmap allocation failed");
  auto* lock=al_lock_bitmap(IMAGE2BITMAP(image.p),ALLEGRO_PIXEL_FORMAT_ABGR_8888_LE,ALLEGRO_LOCK_WRITEONLY);require(lock,"Vector collision bitmap lock failed");
  for(int row=0;row<PS_VECTOR_CHUNK_PIXELS;++row){auto* out=static_cast<uint8_t*>(lock->data)+row*lock->pitch;for(int col=0;col<PS_VECTOR_CHUNK_PIXELS;++col){uint8_t v=cells[(row/2)*PS_VECTOR_COLLISION_CELLS+col/2]?255:0;out[col*4]=v;out[col*4+1]=v;out[col*4+2]=v;out[col*4+3]=v;}}
  al_unlock_bitmap(IMAGE2BITMAP(image.p));auto owner=std::make_unique<PsVectorObstacle>();image_lock(image.p,"r");owner->mask=collisionmask_create(image.p,0,0,PS_VECTOR_CHUNK_PIXELS,PS_VECTOR_CHUNK_PIXELS,0);image_unlock(image.p);require(owner->mask,"Vector collision mask allocation failed");owner->obstacle=bsl_cell_obstacle(owner->mask,int(x),int(y),route);require(owner->obstacle,"Vector obstacle allocation failed");return owner.release();
 }catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown vector obstacle error");}return nullptr;
}
extern "C" void ps_vector_obstacle_add(const PsVectorObstacle* owner,struct obstaclemap_t* map){if(owner&&map)obstaclemap_add(map,owner->obstacle);}
extern "C" void ps_vector_obstacle_destroy(PsVectorObstacle* owner){delete owner;}
struct PsVectorObstacleRegion {std::vector<std::unique_ptr<PsVectorObstacle>> obstacles;};
extern "C" PsVectorObstacleRegion* ps_vector_obstacle_region_create(const PsVectorWorld* world,int32_t min_x,int32_t min_y,int32_t max_x,int32_t max_y,size_t max_work,char* error,size_t capacity){
 if(error&&capacity)error[0]=0;try{
  require(world&&min_x<=max_x&&min_y<=max_y&&max_work>0,"Invalid vector collision region");uint64_t width=uint64_t(int64_t(max_x)-min_x)+1,height=uint64_t(int64_t(max_y)-min_y)+1;require(width<=max_work&&height<=max_work/width,"Vector collision region work budget exceeded");size_t work=size_t(width*height);auto region=std::make_unique<PsVectorObstacleRegion>();std::vector<size_t> indices;std::array<uint8_t,PS_VECTOR_COLLISION_BYTES> cells{};char failure[512]{};
  for(int64_t y=min_y;y<=int64_t(max_y);++y)for(int64_t x=min_x;x<=int64_t(max_x);++x){double left=double(x*PS_VECTOR_CHUNK_PIXELS),top=double(y*PS_VECTOR_CHUNK_PIXELS);size_t count=0;require(ps_vector_world_query(world,left,top,left+PS_VECTOR_CHUNK_PIXELS,top+PS_VECTOR_CHUNK_PIXELS,nullptr,0,&count,failure,sizeof failure),failure);require(count<=max_work-work,"Vector collision region work budget exceeded");work+=count;indices.resize(count);if(count)require(ps_vector_world_query(world,left,top,left+PS_VECTOR_CHUNK_PIXELS,top+PS_VECTOR_CHUNK_PIXELS,indices.data(),indices.size(),&count,failure,sizeof failure),failure);
   for(auto index:indices){PsVectorShapeInfo info{};require(ps_vector_world_shape(world,index,&info),"Vector collision shape no longer exists");if(!info.solid)continue;require(ps_vector_world_collision(world,index,int32_t(x),int32_t(y),cells.data(),cells.size(),failure,sizeof failure),failure);if(std::none_of(cells.begin(),cells.end(),[](uint8_t v){return v!=0;}))continue;auto* owner=ps_vector_obstacle_create(cells.data(),cells.size(),int32_t(x),int32_t(y),info.route,failure,sizeof failure);require(owner,failure);std::unique_ptr<PsVectorObstacle> owned(owner);region->obstacles.push_back(std::move(owned));}
  }return region.release();
 }catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown vector collision region error");}return nullptr;
}
extern "C" size_t ps_vector_obstacle_region_count(const PsVectorObstacleRegion* region){return region?region->obstacles.size():0;}
extern "C" void ps_vector_obstacle_region_add(const PsVectorObstacleRegion* region,struct obstaclemap_t* map){if(region&&map)for(const auto& owner:region->obstacles)ps_vector_obstacle_add(owner.get(),map);}
extern "C" void ps_vector_obstacle_region_destroy(PsVectorObstacleRegion* region){delete region;}
extern "C" int ps_vector_obstacle_check(char* error,unsigned capacity){
 if(error&&capacity)error[0]=0;try{
  std::array<uint8_t,PS_VECTOR_COLLISION_BYTES> cells{};cells[1*PS_VECTOR_COLLISION_CELLS+1]=1;char failure[512]{};auto owner=std::unique_ptr<PsVectorObstacle,decltype(&ps_vector_obstacle_destroy)>(ps_vector_obstacle_create(cells.data(),cells.size(),-500,500,1,failure,sizeof failure),ps_vector_obstacle_destroy);require(bool(owner),failure);
  auto map=std::unique_ptr<struct obstaclemap_t,decltype(&obstaclemap_destroy)>(obstaclemap_create(),obstaclemap_destroy);require(bool(map),"Obstacle map allocation failed");ps_vector_obstacle_add(owner.get(),map.get());obstaclemap_build(map.get());bool inside=bsl_cell_point(map.get(),-31998,32002,1);bool outside=bsl_cell_point(map.get(),-32000,32000,1);obstaclemap_clear(map.get());require(inside&&!outside,"Vector obstacle coverage did not match sampled cells");
  using namespace ps::vector_terrain;auto shape=make_template(Template::Rectangle,"remote","material:stone",32,32);shape.transform.position={-32000,32000};shape.route=1;auto json=encode(Document{{shape}});auto world=std::unique_ptr<PsVectorWorld,decltype(&ps_vector_world_destroy)>(ps_vector_world_create(.25,failure,sizeof failure),ps_vector_world_destroy);require(bool(world)&&ps_vector_world_publish(world.get(),json.data(),json.size(),failure,sizeof failure),failure);
  auto region=std::unique_ptr<PsVectorObstacleRegion,decltype(&ps_vector_obstacle_region_destroy)>(ps_vector_obstacle_region_create(world.get(),-500,500,-500,500,8,failure,sizeof failure),ps_vector_obstacle_region_destroy);require(bool(region)&&ps_vector_obstacle_region_count(region.get())==1,"Remote vector region missing obstacle");ps_vector_obstacle_region_add(region.get(),map.get());obstaclemap_build(map.get());inside=bsl_cell_point(map.get(),-31998,32002,1);obstaclemap_clear(map.get());require(inside,"Remote vector region did not collide");auto limited=std::unique_ptr<PsVectorObstacleRegion,decltype(&ps_vector_obstacle_region_destroy)>(ps_vector_obstacle_region_create(world.get(),-500,500,-500,500,1,failure,sizeof failure),ps_vector_obstacle_region_destroy);require(!limited,"Collision region ignored work budget");
  auto checkpoint=std::unique_ptr<checkpoint_terrain_t,decltype(&level_checkpoint_terrain_destroy)>(level_checkpoint_terrain_create_vector(v2d_t{-32000.f,32000.f},world.get(),1024),level_checkpoint_terrain_destroy);require(bool(checkpoint),"Vector checkpoint query could not be created");require(bsl_cell_point(level_checkpoint_terrain_map(checkpoint.get()),-31998,32002,1),"Off-screen checkpoint query missed vector terrain");checkpoint.reset();require(!ps_vector_scene_world(),"Vector diagnostic requires an inactive scene");const char* missing_materials="{\"version\":1,\"materials\":[]}";require(!ps_vector_scene_begin_textured(json.data(),json.size(),missing_materials,std::strlen(missing_materials),failure,sizeof failure)&&!ps_vector_scene_world(),"Missing material activated vector collision");require(ps_vector_scene_begin(json.data(),json.size(),failure,sizeof failure),failure);struct SceneGuard {~SceneGuard(){ps_vector_scene_end();}} scene_guard;
  int staged=ps_vector_scene_add_live(map.get(),-32000,32000,64,64,1024,failure,sizeof failure);if(!staged)throw std::runtime_error(failure);obstaclemap_build(map.get());inside=bsl_cell_point(map.get(),-31998,32002,1);auto* prior_world=ps_vector_scene_world();bool replaced=ps_vector_scene_replace_textured(json.data(),json.size(),missing_materials,std::strlen(missing_materials),1024,failure,sizeof failure);bool retained=ps_vector_scene_world()==prior_world&&bsl_cell_point(map.get(),-31998,32002,1);obstaclemap_clear(map.get());require(inside,"Activated scene did not populate live collision map");require(!replaced&&retained,"Failed scene edit changed the published world or collision map");auto automatic=std::unique_ptr<checkpoint_terrain_t,decltype(&level_checkpoint_terrain_destroy)>(level_checkpoint_terrain_create(v2d_t{-32000.f,32000.f}),level_checkpoint_terrain_destroy);require(bool(automatic)&&bsl_cell_point(level_checkpoint_terrain_map(automatic.get()),-31998,32002,1),"Active scene was not used by default checkpoint query");require(!camera_is_locked(),"Vector diagnostic requires an unlocked camera");auto previous_camera=camera_get_position();camera_vector_scene_activated(v2d_t{-1000.f,-1000.f});auto free_camera=camera_get_position();require(free_camera.x==-1000.f&&free_camera.y==-1000.f,"Signed vector camera was clipped to positive coordinates");camera_lock(-4000,-4000,2000,2000);camera_set_position(v2d_t{-1000.f,-1000.f});auto locked_camera=camera_get_position();camera_unlock();camera_vector_scene_activated(previous_camera);require(locked_camera.x==-1000.f&&locked_camera.y==-1000.f,"Signed vector camera lock failed");return 13;
 }catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown vector obstacle diagnostic error");}return -1;
}