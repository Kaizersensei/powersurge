// Converts a 2-pixel sampled vector chunk to an independently owned Surge obstacle. Signed: President.
#include "obstacle.h"
#include "visual.hpp"
#include <cstdlib>
#include "frame_metrics.h"
#include "../labs/portable.h"
#include <tuple>
#include "api.h"
#include "tools.hpp"
#include "scene.h"
#include "../authoring/prefab_records.hpp"
extern "C" {
#include "../cell_terrain/c_api.h"
#include "../core/asset.h"
#include "../physics/collisionmask.h"
}
#include <allegro5/allegro.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <map>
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
struct PsVectorObstacle { struct collisionmask_t* mask=nullptr; struct obstacle_t* obstacle=nullptr; int x=0,y=0,w=0,h=0; ~PsVectorObstacle(){if(obstacle)obstacle_destroy(obstacle);if(mask)collisionmask_destroy(mask);} };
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
  al_unlock_bitmap(IMAGE2BITMAP(image.p));auto owner=std::make_unique<PsVectorObstacle>();image_lock(image.p,"r");owner->mask=collisionmask_create(image.p,0,0,PS_VECTOR_CHUNK_PIXELS,PS_VECTOR_CHUNK_PIXELS,0);image_unlock(image.p);require(owner->mask,"Vector collision mask allocation failed");
   owner->x=int(x);owner->y=int(y);owner->w=64;owner->h=64;owner->obstacle=bsl_cell_obstacle(owner->mask,int(x),int(y),route);require(owner->obstacle,"Vector obstacle allocation failed");return owner.release();
 }catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown vector obstacle error");}return nullptr;
}
extern "C" void ps_vector_obstacle_add(const PsVectorObstacle* owner,struct obstaclemap_t* map){if(owner&&map)obstaclemap_add(map,owner->obstacle);}
extern "C" void ps_vector_obstacle_destroy(PsVectorObstacle* owner){delete owner;}
// Exact active coverage is part of the key so a clipped mask cannot leak into
// a neighbouring viewport. Keep only the current and replacement regions alive.
using MaskKey=std::tuple<const ps::vector_terrain::PreparedShape*,int,int,int,int,int>;
using SampleKey=std::tuple<const ps::vector_terrain::PreparedShape*,int32_t,int32_t>;
using Samples=std::array<uint8_t,PS_VECTOR_COLLISION_BYTES>;
struct PsVectorObstacleRegion {
 std::map<SampleKey,std::shared_ptr<const Samples>> samples;
 std::vector<std::shared_ptr<PsVectorObstacle>> obstacles;
 std::map<MaskKey,std::shared_ptr<PsVectorObstacle>> by_shape;
 std::vector<std::shared_ptr<const ps::vector_terrain::PreparedShape>> sources;
};
struct RegionTiming {
 double start=al_get_time();
 ~RegionTiming(){ps_perf_add(PS_COLLISION,al_get_time()-start);}
};
extern "C" PsVectorObstacleRegion* ps_vector_obstacle_region_create(const PsVectorWorld* world,int32_t min_x,int32_t min_y,int32_t max_x,int32_t max_y,size_t max_work,char* error,size_t capacity){
 return ps_vector_obstacle_region_reuse(world,min_x,min_y,max_x,max_y,max_work,error,capacity,nullptr);
}
extern "C" PsVectorObstacleRegion* ps_vector_obstacle_region_reuse(const PsVectorWorld* world,int32_t min_x,int32_t min_y,int32_t max_x,int32_t max_y,size_t max_work,char* error,size_t capacity,const PsVectorObstacleRegion* prior){
 RegionTiming timing;
 const bool baseline=ps_collision_baseline();
 if(baseline)prior=nullptr;
 if(error&&capacity)error[0]=0;try{
  require(world&&min_x<=max_x&&min_y<=max_y&&max_work>0,"Invalid vector collision region");uint64_t width=uint64_t(int64_t(max_x)-min_x)+1,height=uint64_t(int64_t(max_y)-min_y)+1;require(width<=max_work&&height<=max_work/width,"Vector collision region work budget exceeded");size_t work=size_t(width*height);auto region=std::make_unique<PsVectorObstacleRegion>();std::vector<size_t> indices;std::array<uint8_t,PS_VECTOR_COLLISION_BYTES> cells{};
  static_assert(PS_VECTOR_CHUNK_PIXELS==64 && PS_VECTOR_COLLISION_CELLS==32,
                "Update the sampled collision mask layout for this grid");
  const auto& geometry=ps::vector_terrain::visual_world(world);
  const auto& prepared=geometry.shapes();
  struct Chunk {int32_t x,y;const Samples* cells;};std::map<size_t,std::vector<Chunk>> shapes;
  for(int64_t y=min_y;y<=int64_t(max_y);++y)for(int64_t x=min_x;x<=int64_t(max_x);++x){double left=double(x*PS_VECTOR_CHUNK_PIXELS),top=double(y*PS_VECTOR_CHUNK_PIXELS);
   indices=geometry.collision_query(left,top,left+PS_VECTOR_CHUNK_PIXELS,top+PS_VECTOR_CHUNK_PIXELS);
   require(indices.size()<=max_work-work,"Vector collision region work budget exceeded");
   work+=indices.size();
   for(auto index:indices){
    const auto& source=prepared.at(index);
    if(!source->collision.solid)continue;
    SampleKey key{source.get(),int32_t(x),int32_t(y)};
    auto& sample=region->samples[key];
    if(prior){
     auto old=prior->samples.find(key);
     if(old!=prior->samples.end())sample=old->second;
    }
    if(!sample){
     char failure[512]{};
     if(!ps_vector_world_collision(world,index,int32_t(x),int32_t(y),cells.data(),cells.size(),failure,sizeof failure))
      throw std::runtime_error(failure);
     sample=std::make_shared<Samples>(cells);
    }
    if(std::any_of(sample->begin(),sample->end(),[](uint8_t v){return v!=0;}))
     shapes[index].push_back({int32_t(x),int32_t(y),sample.get()});
   }
  }
  // Retain identities even for empty samples.
  if(!region->samples.empty())region->sources=prepared;
  // Keep internal sampled-cell seams out of the physics solver. A single mask
  // may use at most 32 MiB; oversized shapes are partitioned into 1024px tiles.
  constexpr uint64_t bitmap_budget=32u*1024u*1024u;auto bucket=[](int32_t n){int64_t v=n;return int32_t(v>=0?v/16:-((-v+15)/16));};

  size_t source_index=0;
  auto append=[&](const std::vector<const Chunk*>& chunks,int route){require(!chunks.empty(),"Empty collision mask group");int32_t lx=chunks[0]->x,rx=lx,ty=chunks[0]->y,by=ty;for(auto* c:chunks){lx=std::min(lx,c->x);rx=std::max(rx,c->x);ty=std::min(ty,c->y);by=std::max(by,c->y);}uint64_t cw=uint64_t(int64_t(rx)-lx+1),ch=uint64_t(int64_t(by)-ty+1);require(cw*ch<=bitmap_budget/(64u*64u*4u),"Vector collision bitmap exceeds memory budget");int w=int(cw*64),h=int(ch*64);int64_t px=int64_t(lx)*64,py=int64_t(ty)*64;require(px>=std::numeric_limits<int>::min()&&px<=std::numeric_limits<int>::max()-w&&py>=std::numeric_limits<int>::min()&&py<=std::numeric_limits<int>::max()-h,"Vector collision coordinates outside engine range");
   const auto& source=prepared.at(source_index);
   MaskKey key{source.get(),route,lx,ty,rx,by};
   if(prior){
    auto old=prior->by_shape.find(key);
    if(old!=prior->by_shape.end()){
     region->obstacles.push_back(old->second);
     region->by_shape.emplace(key,old->second);
     ps_perf_count(PS_HITS,1);
     return;
    }
   }
   auto owner=std::make_shared<PsVectorObstacle>();
   if(baseline){
    int flags=al_get_new_bitmap_flags();
    al_set_new_bitmap_flags(ALLEGRO_MEMORY_BITMAP);
    Image bitmap;
    bitmap.p=image_create(w,h);
    al_set_new_bitmap_flags(flags);
    require(bitmap.p,"Vector mask comparison allocation failed");
    auto* lock=al_lock_bitmap(IMAGE2BITMAP(bitmap.p),ALLEGRO_PIXEL_FORMAT_ABGR_8888_LE,ALLEGRO_LOCK_WRITEONLY);
    require(lock,"Vector mask comparison lock failed");
    for(int row=0;row<h;row++)std::memset((uint8_t*)lock->data+row*lock->pitch,0,size_t(w)*4);
    for(auto* c:chunks)for(int y=0;y<64;y++){
     auto* row=(uint8_t*)lock->data+((int64_t(c->y)-ty)*64+y)*lock->pitch+(int64_t(c->x)-lx)*64*4;
     for(int x=0;x<64;x++)std::memset(row+x*4,(*c->cells)[(y/2)*32+x/2]?255:0,4);
    }
    al_unlock_bitmap(IMAGE2BITMAP(bitmap.p));
    image_lock(bitmap.p,"r");
    owner->mask=collisionmask_create(bitmap.p,0,0,w,h,0);
    image_unlock(bitmap.p);
   }else{
    owner->mask=collisionmask_begin_cells(w,h);
    require(owner->mask,"Vector collision mask allocation failed");
    for(auto* c:chunks)
     collisionmask_put_cells(owner->mask,int((int64_t(c->x)-lx)*64),int((int64_t(c->y)-ty)*64),c->cells->data());
    collisionmask_finish_cells(owner->mask);
   }
   require(owner->mask,"Missing vector collision mask");
   ps_perf_count(PS_MASK_PIXELS,double(w)*h);
   region->by_shape.emplace(key,owner);
   owner->x=int(px);owner->y=int(py);owner->w=w;owner->h=h;owner->obstacle=bsl_cell_obstacle(owner->mask,int(px),int(py),route);require(owner->obstacle,"Vector obstacle allocation failed");region->obstacles.push_back(std::move(owner));};
  for(const auto& entry:shapes){source_index=entry.first;PsVectorShapeInfo info{};require(ps_vector_world_shape(world,entry.first,&info),"Vector collision shape no longer exists");const auto& chunks=entry.second;int32_t lx=chunks[0].x,rx=lx,ty=chunks[0].y,by=ty;for(const auto& c:chunks){lx=std::min(lx,c.x);rx=std::max(rx,c.x);ty=std::min(ty,c.y);by=std::max(by,c.y);}uint64_t cw=uint64_t(int64_t(rx)-lx+1),ch=uint64_t(int64_t(by)-ty+1);if(cw*ch<=bitmap_budget/(64u*64u*4u)){std::vector<const Chunk*> group;group.reserve(chunks.size());for(const auto& c:chunks)group.push_back(&c);append(group,info.route);}else{std::map<std::pair<int32_t,int32_t>,std::vector<const Chunk*>> groups;for(const auto& c:chunks)groups[{bucket(c.x),bucket(c.y)}].push_back(&c);for(const auto& group:groups)append(group.second,info.route);}}
  return region.release();
 }catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown vector collision region error");}return nullptr;
}
extern "C" size_t ps_vector_obstacle_region_count(const PsVectorObstacleRegion* region){return region?region->obstacles.size():0;}
extern "C" int ps_vector_obstacle_region_bounds(const PsVectorObstacleRegion* region,size_t index,int* x,int* y,int* w,int* h){if(!region||index>=region->obstacles.size()||!x||!y||!w||!h)return 0;auto& o=*region->obstacles[index];*x=o.x;*y=o.y;*w=o.w;*h=o.h;return 1;}
extern "C" void ps_vector_obstacle_region_add(const PsVectorObstacleRegion* region,struct obstaclemap_t* map){if(region&&map)for(const auto& owner:region->obstacles)ps_vector_obstacle_add(owner.get(),map);}
extern "C" void ps_vector_obstacle_region_destroy(PsVectorObstacleRegion* region){delete region;}
extern "C" int ps_vector_obstacle_check(char* error,unsigned capacity){
 if(error&&capacity)error[0]=0;try{
  std::array<uint8_t,PS_VECTOR_COLLISION_BYTES> cells{};cells[1*PS_VECTOR_COLLISION_CELLS+1]=1;char failure[512]{};auto owner=std::unique_ptr<PsVectorObstacle,decltype(&ps_vector_obstacle_destroy)>(ps_vector_obstacle_create(cells.data(),cells.size(),-500,500,1,failure,sizeof failure),ps_vector_obstacle_destroy);require(bool(owner),failure);
  auto map=std::unique_ptr<struct obstaclemap_t,decltype(&obstaclemap_destroy)>(obstaclemap_create(),obstaclemap_destroy);require(bool(map),"Obstacle map allocation failed");ps_vector_obstacle_add(owner.get(),map.get());obstaclemap_build(map.get());bool inside=bsl_cell_point(map.get(),-31998,32002,1);bool outside=bsl_cell_point(map.get(),-32000,32000,1);obstaclemap_clear(map.get());require(inside&&!outside,"Vector obstacle coverage did not match sampled cells");
  using namespace ps::vector_terrain;auto shape=make_template(Template::Rectangle,"remote","material:stone",32,32);shape.transform.position={-32000,32000};shape.route=1;auto json=encode(Document{{shape}});auto world=std::unique_ptr<PsVectorWorld,decltype(&ps_vector_world_destroy)>(ps_vector_world_create(.25,failure,sizeof failure),ps_vector_world_destroy);require(bool(world)&&ps_vector_world_publish(world.get(),json.data(),json.size(),failure,sizeof failure),failure);
  auto region=std::unique_ptr<PsVectorObstacleRegion,decltype(&ps_vector_obstacle_region_destroy)>(ps_vector_obstacle_region_create(world.get(),-500,500,-500,500,8,failure,sizeof failure),ps_vector_obstacle_region_destroy);require(bool(region)&&ps_vector_obstacle_region_count(region.get())==1,"Remote vector region missing obstacle");ps_vector_obstacle_region_add(region.get(),map.get());obstaclemap_build(map.get());inside=bsl_cell_point(map.get(),-31998,32002,1);obstaclemap_clear(map.get());require(inside,"Remote vector region did not collide");auto limited=std::unique_ptr<PsVectorObstacleRegion,decltype(&ps_vector_obstacle_region_destroy)>(ps_vector_obstacle_region_create(world.get(),-500,500,-500,500,1,failure,sizeof failure),ps_vector_obstacle_region_destroy);require(!limited,"Collision region ignored work budget");
  {using ps::authoring::Json;auto floor=make_template(Template::Rectangle,"prefab-obstacle","material:stone",32,32);floor.route=1;auto shape_json=Json::parse(encode(Document{{floor}}))["shapes"][0];Json identity={{"position",{0,0}},{"rotation",0},{"scale",{1,1}}},placed=identity;placed["position"]={160,32};Json definition={{"version",1},{"kind","prefab"},{"id","prefab:obstacle"},{"name","Obstacle"},{"nodes",Json::array({{{"id","floor"},{"kind","terrain"},{"parent",""},{"transform",identity},{"shape",shape_json}}})}};Json instances=Json::array({{{"instance_id","one"},{"definition",definition},{"transform",placed}}});auto empty=encode(Document{}),snapshot=instances.dump();auto original=std::unique_ptr<PsVectorWorld,decltype(&ps_vector_world_destroy)>(ps_vector_world_create(.25,failure,sizeof failure),ps_vector_world_destroy);require(original&&ps_vector_world_publish_prefabs(original.get(),empty.data(),empty.size(),snapshot.data(),snapshot.size(),failure,sizeof failure),"Prefab obstacle publication failed");struct ClearMap {obstaclemap_t* map;~ClearMap(){obstaclemap_clear(map);}};
   {auto prefab_region=std::unique_ptr<PsVectorObstacleRegion,decltype(&ps_vector_obstacle_region_destroy)>(ps_vector_obstacle_region_create(original.get(),2,0,2,0,32,failure,sizeof failure),ps_vector_obstacle_region_destroy);require(prefab_region&&ps_vector_obstacle_region_count(prefab_region.get())==1,"Prefab obstacle missing at initial location");ClearMap cleanup{map.get()};ps_vector_obstacle_region_add(prefab_region.get(),map.get());obstaclemap_build(map.get());require(bsl_cell_point(map.get(),160,32,1)&&!bsl_cell_point(map.get(),352,32,1),"Initial prefab obstacle location incorrect");}
   auto revision=ps_vector_world_revision(original.get());auto moved=std::unique_ptr<PsVectorWorld,decltype(&ps_vector_world_destroy)>(ps_vector_world_clone(original.get(),failure,sizeof failure),ps_vector_world_destroy);instances[0]["transform"]["position"][0]=352;snapshot=instances.dump();require(moved&&ps_vector_world_publish_prefabs(moved.get(),empty.data(),empty.size(),snapshot.data(),snapshot.size(),failure,sizeof failure)&&ps_vector_world_revision(original.get())==revision,"Moved prefab publication changed original world");
   {auto moved_region=std::unique_ptr<PsVectorObstacleRegion,decltype(&ps_vector_obstacle_region_destroy)>(ps_vector_obstacle_region_create(moved.get(),5,0,5,0,32,failure,sizeof failure),ps_vector_obstacle_region_destroy);require(moved_region&&ps_vector_obstacle_region_count(moved_region.get())==1,"Moved prefab obstacle missing");ClearMap cleanup{map.get()};ps_vector_obstacle_region_add(moved_region.get(),map.get());obstaclemap_build(map.get());require(!bsl_cell_point(map.get(),160,32,1)&&bsl_cell_point(map.get(),352,32,1),"Prefab obstacle did not follow its moved placement");}}
  auto checkpoint=std::unique_ptr<checkpoint_terrain_t,decltype(&level_checkpoint_terrain_destroy)>(level_checkpoint_terrain_create_vector(v2d_t{-32000.f,32000.f},world.get(),1024),level_checkpoint_terrain_destroy);require(bool(checkpoint),"Vector checkpoint query could not be created");require(bsl_cell_point(level_checkpoint_terrain_map(checkpoint.get()),-31998,32002,1),"Off-screen checkpoint query missed vector terrain");checkpoint.reset();require(!ps_vector_scene_world(),"Vector diagnostic requires an inactive scene");const char* missing_materials="{\"version\":1,\"materials\":[]}";require(!ps_vector_scene_begin_textured(json.data(),json.size(),missing_materials,std::strlen(missing_materials),failure,sizeof failure)&&!ps_vector_scene_world(),"Missing material activated vector collision");require(ps_vector_scene_begin(json.data(),json.size(),failure,sizeof failure),failure);struct SceneGuard {~SceneGuard(){ps_vector_scene_end();}} scene_guard;
  int staged=ps_vector_scene_add_live(map.get(),-32000,32000,64,64,1024,failure,sizeof failure);if(!staged)throw std::runtime_error(failure);obstaclemap_build(map.get());inside=bsl_cell_point(map.get(),-31998,32002,1);auto* prior_world=ps_vector_scene_world();const char* bad_prefabs="{}";bool rejected_prefabs=!ps_vector_scene_replace_prefabs(json.data(),json.size(),missing_materials,std::strlen(missing_materials),bad_prefabs,std::strlen(bad_prefabs),1024,failure,sizeof failure);require(rejected_prefabs&&ps_vector_scene_world()==prior_world,"Invalid prefab snapshot changed the active scene");bool replaced=ps_vector_scene_replace_textured(json.data(),json.size(),missing_materials,std::strlen(missing_materials),1024,failure,sizeof failure);bool retained=ps_vector_scene_world()==prior_world&&bsl_cell_point(map.get(),-31998,32002,1);obstaclemap_clear(map.get());require(inside,"Activated scene did not populate live collision map");require(!replaced&&retained,"Failed scene edit changed the published world or collision map");auto automatic=std::unique_ptr<checkpoint_terrain_t,decltype(&level_checkpoint_terrain_destroy)>(level_checkpoint_terrain_create(v2d_t{-32000.f,32000.f}),level_checkpoint_terrain_destroy);require(bool(automatic)&&bsl_cell_point(level_checkpoint_terrain_map(automatic.get()),-31998,32002,1),"Active scene was not used by default checkpoint query");require(!camera_is_locked(),"Vector diagnostic requires an unlocked camera");auto previous_camera=camera_get_position();camera_vector_scene_activated(v2d_t{-1000.f,-1000.f});auto free_camera=camera_get_position();require(free_camera.x==-1000.f&&free_camera.y==-1000.f,"Signed vector camera was clipped to positive coordinates");camera_lock(-4000,-4000,2000,2000);camera_set_position(v2d_t{-1000.f,-1000.f});auto locked_camera=camera_get_position();camera_unlock();camera_vector_scene_activated(previous_camera);require(locked_camera.x==-1000.f&&locked_camera.y==-1000.f,"Signed vector camera lock failed");
  auto broad=make_template(Template::Rectangle,"broad","material:stone",192,192);auto aperture=make_template(Template::Rectangle,"aperture","material:stone",40,40).contours.front();aperture.id="hole";aperture.hole=true;for(size_t i=0;i<aperture.nodes.size();++i)aperture.nodes[i].id="hole-point-"+std::to_string(i);broad.contours.push_back(aperture);broad.route=2;auto broad_json=encode(Document{{broad}});auto broad_world=std::unique_ptr<PsVectorWorld,decltype(&ps_vector_world_destroy)>(ps_vector_world_create(.25,failure,sizeof failure),ps_vector_world_destroy);require(broad_world&&ps_vector_world_publish(broad_world.get(),broad_json.data(),broad_json.size(),failure,sizeof failure),"Multi-chunk hole fixture failed");auto broad_region=std::unique_ptr<PsVectorObstacleRegion,decltype(&ps_vector_obstacle_region_destroy)>(ps_vector_obstacle_region_create(broad_world.get(),-2,-2,1,1,128,failure,sizeof failure),ps_vector_obstacle_region_destroy);require(broad_region&&ps_vector_obstacle_region_count(broad_region.get())==1,"Adjacent chunks were not combined per shape");ps_vector_obstacle_region_add(broad_region.get(),map.get());obstaclemap_build(map.get());bool inside_solid=bsl_cell_point(map.get(),-70,0,2),inside_hole=bsl_cell_point(map.get(),0,0,2),wrong_route=bsl_cell_point(map.get(),-70,0,1);obstaclemap_clear(map.get());require(inside_solid&&!inside_hole&&wrong_route,"Combined mask lost hole, signed coordinates or shared collision");int bx=0,by=0,bw=0,bh=0;require(ps_vector_obstacle_region_bounds(broad_region.get(),0,&bx,&by,&bw,&bh)&&bx==-128&&by==-128&&bw==256&&bh==256,"Combined mask debug bounds do not match collision");
  // The lab owns this scene and its local map. Clear borrowed obstacles before
  // replacement and on every exit; the level map is only dirtied for rebuild.
  ps_vector_scene_end();{struct ClearMap {obstaclemap_t* value;~ClearMap(){obstaclemap_clear(value);}} cleanup{map.get()};using ps::authoring::Json;auto floor=make_template(Template::Rectangle,"scene-prefab-floor","material:stone",32,32);floor.route=1;auto floor_json=Json::parse(encode(Document{{floor}}))["shapes"][0];Json identity={{"position",{0,0}},{"rotation",0},{"scale",{1,1}}},placed=identity;placed["position"]={160,32};Json definition={{"version",1},{"kind","prefab"},{"id","prefab:scene-check"},{"name","Scene check"},{"nodes",Json::array({{{"id","floor"},{"kind","terrain"},{"parent",""},{"transform",identity},{"shape",floor_json}}})}};Json instances=Json::array({{{"instance_id","one"},{"definition",definition},{"transform",placed}}});auto empty=encode(Document{}),snapshot=instances.dump();const char* material_path=asset_read_path("terrain/cell-materials.json");require(material_path,"Prefab scene diagnostic material registry missing");auto material_file=std::unique_ptr<ALLEGRO_FILE,decltype(&al_fclose)>(al_fopen(material_path,"rb"),al_fclose);require(bool(material_file),"Cannot open prefab scene diagnostic material registry");auto material_size=al_fsize(material_file.get());require(material_size>=0&&material_size<=8*1024*1024,"Invalid prefab scene diagnostic material registry size");std::string materials(size_t(material_size),'\0');require(al_fread(material_file.get(),materials.data(),materials.size())==materials.size(),"Cannot read prefab scene diagnostic material registry");require(level_obstaclemap()!=nullptr,"Prefab scene diagnostic needs a level obstacle map");int prefab_status=ps_vector_scene_begin_prefabs(empty.data(),empty.size(),materials.data(),materials.size(),snapshot.data(),snapshot.size(),failure,sizeof failure);require(prefab_status,failure[0]?failure:"Prefab scene initialization failed");prefab_status=ps_vector_scene_add_live(map.get(),160,32,64,64,1024,failure,sizeof failure);require(prefab_status,failure[0]?failure:"Prefab scene live collision failed");obstaclemap_build(map.get());require(bsl_cell_point(map.get(),160,32,1),"Prefab scene collision missing before replacement");obstaclemap_clear(map.get());prefab_status=ps_vector_scene_replace_textured(empty.data(),empty.size(),materials.data(),materials.size(),1024,failure,sizeof failure);require(prefab_status,failure[0]?failure:"Prefab scene replacement failed");size_t built=0,reused=0;require(ps_vector_world_publication_stats(ps_vector_scene_world(),&built,&reused)&&built==0&&reused==1,"Prefab scene replacement did not reuse geometry");prefab_status=ps_vector_scene_add_live(map.get(),160,32,64,64,1024,failure,sizeof failure);require(prefab_status,failure[0]?failure:"Prefab collision not restored after scene replacement");obstaclemap_build(map.get());require(bsl_cell_point(map.get(),160,32,1),"Prefab collision moved or disappeared after scene replacement");auto* current_world=ps_vector_scene_world();const char* invalid_snapshot="{}";require(!ps_vector_scene_replace_prefabs(empty.data(),empty.size(),materials.data(),materials.size(),invalid_snapshot,std::strlen(invalid_snapshot),1024,failure,sizeof failure)&&ps_vector_scene_world()==current_world&&bsl_cell_point(map.get(),160,32,1),"Failed scene replacement changed prefab collision");obstaclemap_clear(map.get());instances[0]["transform"]["position"]={352,32};auto moved_snapshot=instances.dump();prefab_status=ps_vector_scene_replace_prefabs(empty.data(),empty.size(),materials.data(),materials.size(),moved_snapshot.data(),moved_snapshot.size(),1024,failure,sizeof failure);require(prefab_status,failure[0]?failure:"Moved prefab scene replacement failed");prefab_status=ps_vector_scene_add_live(map.get(),256,32,256,64,1024,failure,sizeof failure);require(prefab_status,failure[0]?failure:"Moved prefab collision rebuild failed");obstaclemap_build(map.get());require(!bsl_cell_point(map.get(),160,32,1)&&bsl_cell_point(map.get(),352,32,1),"Moved prefab collision stayed at its previous position");obstaclemap_clear(map.get());instances[0]["definition"]["nodes"][0]["shape"]["collision"]=false;auto nonsolid_snapshot=instances.dump();prefab_status=ps_vector_scene_replace_prefabs(empty.data(),empty.size(),materials.data(),materials.size(),nonsolid_snapshot.data(),nonsolid_snapshot.size(),1024,failure,sizeof failure);require(prefab_status,failure[0]?failure:"Non-solid prefab scene replacement failed");prefab_status=ps_vector_scene_add_live(map.get(),256,32,256,64,1024,failure,sizeof failure);require(prefab_status,failure[0]?failure:"Non-solid prefab collision rebuild failed");obstaclemap_build(map.get());require(!bsl_cell_point(map.get(),160,32,1)&&!bsl_cell_point(map.get(),352,32,1),"Non-solid prefab retained collision after replacement");}
  return 44;
 }catch(const std::exception& e){report(error,capacity,e.what());}catch(...){report(error,capacity,"Unknown vector obstacle diagnostic error");}return -1;
}