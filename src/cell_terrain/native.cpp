#include "../walls/runtime.h"
#include "../vector_terrain/scene.h"
#include "../vector_terrain/obstacle.h"
#include "../vector_terrain/authoring.hpp"
#include "../authoring/brightness.hpp"
#include "../editor_shell/group_move.hpp"
#include "../vector_terrain/storage.hpp"
#include "../labs/lab.h"
extern "C" int bsl_shell_paint_action(void);
extern "C" const char* level_file(void);
extern "C" void bsl_shell_terrain_thumbs_clear();
#include "../editor_shell/shell.h"
// First attached level-editor adapter. Existing Surge/BOR physics stays authoritative. Signed: President.
#include "terrain.hpp"
#include "selection_outline.hpp"
#include "bevel.hpp"
#include <functional>
#include "native.h"
#include "materials.hpp"
#include "material_images.hpp"
#include "../lighting/terrain.hpp"
#include "../lighting/render_util.hpp"
#include "../authoring/render_records.hpp"
#include "../authoring/asset_index.hpp"
#include "../authoring/world_records.hpp"
#include "../foundation/foundation_host.h"
#include <allegro5/allegro.h>
#include <allegro5/allegro_image.h>
#include <allegro5/allegro_primitives.h>
#include <algorithm>
#include <fstream>
#include <filesystem>
#include <iterator>
#include <limits>
#include <memory>
#include <sstream>
#include <set>
#include <cstdio>
#include <cmath>
#include <cstring>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
extern "C" {
#include "../core/image.h"
#include "../core/asset.h"
#include "../core/video.h"

#include "../core/logfile.h"

#include "../scenes/util/editorcmd.h"
#include "../scenes/level.h"
void fatal_error(const char*, ...);
#include "c_api.h"




}
namespace {
constexpr int origin=4096;
struct Resource {std::array<uint8_t,cell::side*cell::side> coverage{};bool coverage_valid=false;image_t* image=nullptr;image_t* normal=nullptr;image_t* properties=nullptr;image_t* bevel=nullptr;std::vector<collisionmask_t*> masks;std::vector<obstacle_t*> obstacles;cell::Key key;};
using Pixel=cell::MaterialPixel;
using Texture=cell::MaterialTexture;
using CellMaterial=cell::Material;std::vector<CellMaterial> cell_materials;
std::shared_ptr<ps::lighting::TerrainMaterials> terrain_lighting;std::string lighting_diagnostic;bool lighting_failed=false;uint64_t lighting_draws=0,lighting_uploads=0;
cell::SelectionOutline selection_contours;int outlined_shape=0,outlined_segments=0;
cell::Field field;std::vector<Resource> resources;std::vector<Texture> textures;
std::unique_ptr<ps::vector_terrain::AuthoringSession> vector_authoring;
std::string vector_material_source;
int vector_selected=0;std::vector<int> vector_multi;uint64_t vector_outline_revision=UINT64_MAX;int vector_outline_selected=0;ps::vector_terrain::Region vector_outline;
int vector_material=0,vector_template=1;bool vector_pending=false,vector_fill=true,vector_collision=true,vector_hole=false,vector_carve=false,vector_union=false;int vector_line_mode=0;double vector_line_curve=.5,vector_path_width=32,vector_sample_tolerance=.75,vector_sample_smoothness=.3;std::vector<ps::vector_terrain::Point> vector_points;double vector_width=32;double vector_anchor_x=0,vector_anchor_y=0,vector_cursor_x=0,vector_cursor_y=0;
struct VectorMove {bool active=false;std::string id;uint64_t revision=0;double x=0,y=0,dx=0,dy=0,anchor_x=0,anchor_y=0;int grid=1;};VectorMove vector_move;
bool vector_affine_enabled=false;struct VectorAffine {bool active=false;int corner=0,grid=1;uint64_t revision=0;double x=0,y=0,dx=0,dy=0;std::array<ps::vector_terrain::Point,4> frame{};std::string id;};VectorAffine vector_affine;
bool vector_nodes_enabled=false;std::string vector_node_shape,vector_node_contour,vector_node_id;
struct VectorNodeDrag {bool active=false;int part=0,grid=1;uint64_t revision=0;double x=0,y=0;ps::vector_terrain::Point start,target;};VectorNodeDrag vector_node_drag;
struct VectorNodeCache {uint64_t revision=UINT64_MAX;int selected=0,part=0;bool dragging=false;std::string contour,node;ps::vector_terrain::Point target;ps::vector_terrain::Shape shape;std::vector<std::vector<ps::vector_terrain::Point>> paths;};VectorNodeCache vector_node_cache;
std::vector<cell::Document> undo_stack,redo_stack;
std::set<cell::Key> visual_dirty,collision_dirty;
double last_visual=0;
struct BakeStats {uint64_t uploads=0,masks=0,blend_calls=0;double seconds=0;} bake_stats;
std::vector<int> shape_materials(65536,-1);
cell::Document before,published;bool active=false,tool=true,dirty=false,drag=false,pending=false;
struct TerrainMove {bool active=false,moved=false;int shape=0,grid=2;double x=0,y=0,dx=0,dy=0,anchor_x=0,anchor_y=0;cell::Document baseline;std::string encoded;};TerrainMove terrain_move;
int selected=1,brush=32,mode=0,visible_chunks=0;double curve=.5,ax=0,ay=0,lastx=0,lasty=0,cursorx=0,cursory=0;
bool terrain_wait_release=false;unsigned previous_buttons=0;std::array<bool,ALLEGRO_KEY_MAX> keys{};
std::string loaded,path,message,terrain_level,terrain_scene,material_path; font_t* label=nullptr;
const CellMaterial* material(const std::string& id){for(const auto& m:cell_materials)if(id==m.id)return &m;return nullptr;}
int material_index(const std::string& id){for(size_t i=0;i<std::size(cell_materials);i++)if(id==cell_materials[i].id)return static_cast<int>(i);return -1;}
// Discover direct texture assets without requiring a database record. IDs depend only on paths.
std::string append_project_textures(const std::string& source){
 auto merged=ps::authoring::Json::parse(source);auto& rows=merged.at("materials");std::map<std::string,std::string> paths,ids;
 auto fold=[](std::string value){std::transform(value.begin(),value.end(),value.begin(),[](unsigned char c){return char(std::tolower(c));});return value;};
 for(const auto& item:rows){auto path=item.at("texture").get<std::string>(),id=item.at("id").get<std::string>();paths.emplace(fold(path),id);ids.emplace(id,fold(path));}
 const char* mounted=asset_gamedir();if(!mounted||!*mounted)return source;auto root=std::filesystem::u8path(mounted);auto found=ps::assets::pngs(root,{"images/textures","textures"});
 std::sort(found.begin(),found.end());for(const auto& path:found){auto key=fold(path);if(paths.count(key))continue;uint64_t hash=UINT64_C(14695981039346656037);for(unsigned char c:key){hash^=c;hash*=UINT64_C(1099511628211);}char buffer[40];std::snprintf(buffer,sizeof buffer,"material:file-%016llx",static_cast<unsigned long long>(hash));std::string id=buffer;auto conflict=ids.find(id);if(conflict!=ids.end()&&conflict->second!=key)throw std::runtime_error("Texture identity collision: "+path);ids[id]=key;paths[key]=id;
  auto label=path.rfind("images/textures/",0)==0?path.substr(16):path.substr(9);
  rows.push_back({{"id",id},{"name",label},{"texture",path},{"tint",{255,255,255}},{"shader",nullptr},{"physical_profile",nullptr},{"acoustic_profile",nullptr},{"feedback",{{"impact",nullptr},{"footstep",nullptr},{"damage",nullptr},{"destruction",nullptr}}},{"reactions",ps::authoring::Json::array()}});
 }
 return merged.dump();
}
std::string read(const std::string& file){if(std::filesystem::file_size(std::filesystem::u8path(file))>4*1024*1024)throw std::runtime_error("Terrain file budget exceeded");std::ifstream i(std::filesystem::u8path(file),std::ios::binary);if(!i)throw std::runtime_error("Cannot read terrain document");return std::string(std::istreambuf_iterator<char>(i),{});}
void release_images(Resource& r){ps::lighting::terrain_reset_shader();for(auto** p:{&r.image,&r.normal,&r.properties,&r.bevel})if(*p){image_destroy(*p);*p=nullptr;}}
void release(std::vector<Resource>& r){for(auto& c:r){for(auto* p:c.obstacles)obstacle_destroy(p);for(auto* p:c.masks)collisionmask_destroy(p);release_images(c);}r.clear();}
void validate_materials(const cell::Document& d){cell::validate(d);for(const auto& s:d.shapes)if(!material(s.material))throw std::runtime_error("Missing material: "+s.material);}
void ensure_material_images(const std::vector<CellMaterial>& records,std::vector<Texture>& images);
Pixel texel(int n,int x,int y){
 if(n<0||n>=int(textures.size())||textures[n].w<=0||textures[n].h<=0)return {255,0,255,255};
 const auto& t=textures[n];int px=x-cell::Field::floor_div(x,t.w)*t.w,py=y-cell::Field::floor_div(y,t.h)*t.h;
 return t.pixels[py*t.w+px];
}
Resource* resource(cell::Key key){for(auto& r:resources)if(r.key==key)return &r;return nullptr;}
bool occupied(cell::Key key){auto i=field.blocks.find(key);return i!=field.blocks.end()&&std::any_of(i->second.cells.begin(),i->second.cells.end(),[](int n){return n!=0;});}
void dirty_chunks(const std::set<cell::Key>& changed){
 selection_contours.invalidate(changed);
 int width=0;for(const auto& s:field.doc.shapes){if(s.blend)width=std::max(width,s.blend_cells*cell::base);auto b=s.bevel.value_or(terrain_lighting?terrain_lighting->bevel(material_index(s.material)):cell::Bevel{});if(b.enabled)width=std::max(width,int(std::ceil(b.width_m*cell::base))+8);}
 int halo=(width+cell::chunk-1)/cell::chunk;
 for(auto key:changed){
  collision_dirty.insert(key);visual_dirty.insert(key);
  for(int y=-halo;y<=halo;y++)for(int x=-halo;x<=halo;x++){cell::Key n{key.first+x,key.second+y};if(field.blocks.count(n)||resource(n))visual_dirty.insert(n);}
 }
}
void upload(image_t* image,const std::array<Pixel,cell::chunk*cell::chunk>& pixels){
 ALLEGRO_LOCKED_REGION* lock=al_lock_bitmap(IMAGE2BITMAP(image),ALLEGRO_PIXEL_FORMAT_ABGR_8888_LE,ALLEGRO_LOCK_WRITEONLY);
 if(!lock)throw std::runtime_error("Terrain upload lock failed");
 for(int y=0;y<cell::chunk;y++)std::memcpy(static_cast<char*>(lock->data)+y*lock->pitch,pixels.data()+y*cell::chunk,cell::chunk*sizeof(Pixel));
 al_unlock_bitmap(IMAGE2BITMAP(image));
}
void rebuild(bool full=true,bool sync_collision=true){
 if(full)selection_contours.clear();
 double started=al_get_time();validate_materials(field.doc);std::map<int,cell::Bevel> bevel_settings;for(const auto& s:field.doc.shapes)bevel_settings[s.id]=s.bevel.value_or(terrain_lighting?terrain_lighting->bevel(material_index(s.material)):cell::Bevel{});cell::validate_bevel_work(field,bevel_settings);ensure_material_images(cell_materials,textures);
 if(full){for(const auto& c:field.blocks){visual_dirty.insert(c.first);collision_dirty.insert(c.first);}for(const auto& r:resources){visual_dirty.insert(r.key);collision_dirty.insert(r.key);}}
 for(const auto& s:field.doc.shapes)shape_materials[s.id]=material_index(s.material);
 bool held=al_is_bitmap_drawing_held();if(held)al_hold_bitmap_drawing(false);
 image_t* scratch=nullptr;
 struct Staged {cell::Key key;std::array<uint8_t,cell::side*cell::side> coverage{};std::vector<collisionmask_t*> masks;std::vector<obstacle_t*> obstacles;};
 std::vector<Staged> staged;
 try{
  if(!visual_dirty.empty()){
   auto blends=field.blends_for(visual_dirty);bake_stats.blend_calls++;
   std::array<Pixel,cell::chunk*cell::chunk> pixels{},normals{},properties{},bevel_pixels{};bevel_pixels.fill({128,128,255,0});size_t bevel_work=0;bool has_bevel=terrain_lighting&&std::any_of(bevel_settings.begin(),bevel_settings.end(),[](const auto& b){return b.second.enabled&&b.second.width_m>0&&b.second.depth_m>0;});
   std::map<cell::Key,std::array<cell::BevelNormal,cell::chunk*cell::chunk>> bevel_data;if(has_bevel)for(auto key:visual_dirty)bevel_data.emplace(key,cell::bevel_chunk(field,key,bevel_settings,bevel_work));
   for(auto key:visual_dirty){
    auto* r=resource(key);
    if(!r&&occupied(key)){Resource n;n.key=key;resources.push_back(n);r=&resources.back();}
    if(!r)continue;
    if(!r->image){r->image=image_create_ex(cell::chunk,cell::chunk,IC_DEFAULT);if(!r->image)throw std::runtime_error("Terrain image allocation failed");}
    auto block=field.blocks.find(key);auto mix=blends.find(key);const auto* bevels=has_bevel?&bevel_data.at(key):nullptr;
    for(int y=0;y<cell::chunk;y++)for(int x=0;x<cell::chunk;x++){
     int index=(y/cell::step)*cell::side+x/cell::step,id=block==field.blocks.end()?0:block->second.cells[index];
     Pixel result{0,0,0,0};
     if(id&&!terrain_lighting){int wx=key.first*cell::chunk+x,wy=key.second*cell::chunk+y;result=texel(shape_materials[id],wx,wy);
      if(mix!=blends.end()){auto m=mix->second[index];if(m.other&&m.weight>0){Pixel other=texel(shape_materials[m.other],wx,wy);double w=m.weight;result={static_cast<uint8_t>(result.r*(1-w)+other.r*w+.5),static_cast<uint8_t>(result.g*(1-w)+other.g*w+.5),static_cast<uint8_t>(result.b*(1-w)+other.b*w+.5),static_cast<uint8_t>(result.a*(1-w)+other.a*w+.5)};}}
     }
     if(terrain_lighting){
      ps::lighting::MaterialSample sample;
      if(id){int wx=key.first*cell::chunk+x,wy=key.second*cell::chunk+y,index=shape_materials[id];sample=terrain_lighting->sample(index,wx,wy,textures[index]);
       if(mix!=blends.end()){auto m=mix->second[(y/cell::step)*cell::side+x/cell::step];if(m.other&&m.weight>0){int other=shape_materials[m.other];sample=ps::lighting::mix_materials(sample,terrain_lighting->sample(other,wx,wy,textures[other]),m.weight);}}
       result=sample.color;
      }
      auto packed=ps::lighting::pack_material(sample);normals[y*cell::chunk+x]=packed.first;properties[y*cell::chunk+x]=packed.second;
     }
     pixels[y*cell::chunk+x]=result;if(bevels){auto bn=(*bevels)[y*cell::chunk+x];bevel_pixels[y*cell::chunk+x]={uint8_t(std::lround((bn.x*.5+.5)*255)),uint8_t(std::lround((bn.y*.5+.5)*255)),uint8_t(std::lround((bn.z*.5+.5)*255)),uint8_t(bn.weight*255)};}
    }
    upload(r->image,pixels);bake_stats.uploads++;
    if(terrain_lighting){for(auto** data:{&r->normal,&r->properties})if(!*data){*data=image_create_ex(cell::chunk,cell::chunk,IC_DEFAULT);if(!*data)throw std::runtime_error("Terrain material-data allocation failed");}upload(r->normal,normals);upload(r->properties,properties);lighting_uploads+=2;if(has_bevel){if(!r->bevel){r->bevel=image_create_ex(cell::chunk,cell::chunk,IC_DEFAULT);if(!r->bevel)throw std::runtime_error("Terrain bevel-data allocation failed");}upload(r->bevel,bevel_pixels);++lighting_uploads;}else if(r->bevel){ps::lighting::terrain_reset_shader();image_destroy(r->bevel);r->bevel=nullptr;}}

   }
   visual_dirty.clear();last_visual=al_get_time();
  }
  if(sync_collision&&!collision_dirty.empty()){
   for(auto key:collision_dirty){
    auto* r=resource(key);if(!r)continue;
    std::array<uint8_t,cell::side*cell::side> coverage{};int routes=0;
    auto block=field.blocks.find(key);
    if(block!=field.blocks.end())for(size_t i=0;i<coverage.size();i++){const auto* shape=field.shape(block->second.cells[i]);if(shape){coverage[i]=shape->route+1;routes|=1<<shape->route;}}
    if(r->coverage_valid&&coverage==r->coverage)continue;
    staged.push_back({});auto& next=staged.back();next.key=key;next.coverage=coverage;
    if(routes&&!scratch){int flags=al_get_new_bitmap_flags();al_set_new_bitmap_flags(ALLEGRO_MEMORY_BITMAP);scratch=image_create(cell::chunk,cell::chunk);al_set_new_bitmap_flags(flags);if(!scratch)throw std::runtime_error("CPU collision buffer allocation failed");}
    for(int route=0;route<3;route++)if(routes&(1<<route)){
     std::array<Pixel,cell::chunk*cell::chunk> pixels{};
     for(int y=0;y<cell::chunk;y++)for(int x=0;x<cell::chunk;x++)if(coverage[(y/cell::step)*cell::side+x/cell::step]==route+1)pixels[y*cell::chunk+x]={255,255,255,255};
     upload(scratch,pixels);image_lock(scratch,"r");
     collisionmask_t* mask=collisionmask_create(scratch,0,0,cell::chunk,cell::chunk,0);image_unlock(scratch);
     if(!mask)throw std::runtime_error("Collision mask allocation failed");
     next.masks.push_back(mask);next.obstacles.push_back(bsl_cell_obstacle(mask,origin+key.first*cell::chunk,origin+key.second*cell::chunk,route));bake_stats.masks++;
    }
   }
   if(!staged.empty()){
    obstaclemap_clear(const_cast<obstaclemap_t*>(level_obstaclemap()));
    for(auto& next:staged){auto* r=resource(next.key);for(auto* p:r->obstacles)obstacle_destroy(p);for(auto* p:r->masks)collisionmask_destroy(p);
     r->obstacles.swap(next.obstacles);r->masks.swap(next.masks);r->coverage=next.coverage;r->coverage_valid=true;
     // Old pointers have already been freed; staged arrays must not own them.
     next.obstacles.clear();next.masks.clear();
    }
   }
   collision_dirty.clear();
   for(auto i=resources.begin();i!=resources.end();)if(i->obstacles.empty()&&!occupied(i->key)){release_images(*i);i=resources.erase(i);}else ++i;
  }
  if(sync_collision)published=field.doc;
  if(scratch)image_destroy(scratch);
  if(held)al_hold_bitmap_drawing(true);
  bake_stats.seconds+=al_get_time()-started;
 }catch(...){
  for(auto& next:staged){for(auto* p:next.obstacles)obstacle_destroy(p);for(auto* p:next.masks)collisionmask_destroy(p);}
  if(scratch)image_destroy(scratch);
  if(held)al_hold_bitmap_drawing(true);
  throw;
 }
}
cell::Shape& chosen(){for(auto& s:field.doc.shapes)if(s.id==selected)return s;throw std::runtime_error("No selected shape");}
void start_edit(){if(!drag){before=field.doc;drag=true;}}
void commit(){if(drag){rebuild(false);if(cell::encode(before)!=cell::encode(field.doc)){undo_stack.push_back(before);if(undo_stack.size()>64)undo_stack.erase(undo_stack.begin());redo_stack.clear();dirty=true;}drag=false;}}
bool stroke(double x,double y,double u,double v,bool erase,int kind){
 cell::Stroke s;s.shape=selected;s.erase=erase;s.x=x;s.y=y;s.u=u;s.v=v;s.size=brush;s.mode=kind;s.curve=curve;
 cell::Field next=field;next.doc.strokes.push_back(s);cell::validate(next.doc);auto changed=next.paint(s);if(changed.empty())return false;field=std::move(next);dirty_chunks(changed);return true;
}
void new_shape(const std::string& id){
 start_edit();int next=1;for(const auto& s:field.doc.shapes)next=std::max(next,s.id+1);auto s=chosen();s.id=next;s.material=id;field.doc.shapes.push_back(s);selected=next;commit();message="New shape: "+id;
}
void install_materials(const std::string&);
void resolve_surface_cache(){auto registered=ps::authoring::render_snapshot().legacy_materials(material_path);install_materials(registered.empty()?read(asset_path(material_path.c_str())):registered);}
void install_document(cell::Field next){
 auto previous=field;auto old_visual=visual_dirty,old_collision=collision_dirty;
 try{field=std::move(next);resolve_surface_cache();rebuild();}
 catch(...){field=std::move(previous);visual_dirty=std::move(old_visual);collision_dirty=std::move(old_collision);resolve_surface_cache();rebuild();throw;}
}
void history(bool backwards){
 commit();auto& from=backwards?undo_stack:redo_stack;auto& to=backwards?redo_stack:undo_stack;
 if(!from.empty()){cell::Field next;next.doc=from.back();next.rebuild();auto next_to=to;next_to.push_back(field.doc);install_document(std::move(next));to.swap(next_to);from.pop_back();if(!field.shape(selected))selected=field.doc.shapes.front().id;dirty=true;pending=false;}
}
void reload_base(){
 commit();cell::Field next;std::string source=read(path);next.doc=cell::decode(source);validate_materials(next.doc);next.rebuild();
 install_document(std::move(next));selected=field.doc.shapes.front().id;loaded=source;undo_stack.clear();redo_stack.clear();dirty=false;pending=false;message="Reloaded saved base";
}
bool save(){
 try{
  commit();validate_materials(field.doc);std::string data=cell::encode(field.doc);
  if(read(path)!=loaded)throw std::runtime_error("File changed externally; save refused. Keep draft, reload to resolve.");
  auto destination=std::filesystem::u8path(path),temporary=std::filesystem::u8path(path+".tmp"),backup=std::filesystem::u8path(path+".bak");
  {std::ofstream o(temporary,std::ios::binary|std::ios::trunc);o<<data;o.flush();if(!o)throw std::runtime_error("Temporary terrain write failed");}
  if(cell::encode(cell::decode(read(path+".tmp")))!=data)throw std::runtime_error("Temporary terrain verification failed");
  if(read(path)!=loaded)throw std::runtime_error("Concurrent external edit; save refused");
  std::filesystem::copy_file(destination,backup,std::filesystem::copy_options::overwrite_existing);
  if(!MoveFileExW(temporary.c_str(),destination.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Atomic terrain replacement failed");
  loaded=data;dirty=false;message="Terrain saved atomically; previous base in .bak";return true;
 }catch(const std::exception& e){message=e.what();return false;}
}
#include "material_runtime.inc"
#include "editor_tools.inc"
void native_checks();
void trace(){
 const char* p=std::getenv("BSL_CELL_TRACE");if(!p)return;static double last=-1;double now=al_get_time();if(last>=0&&now-last<.25)return;last=now;
 std::ofstream out(std::filesystem::u8path(p));out<<"{\"active\":"<<(active?"true":"false")<<",\"chunks\":"<<field.blocks.size()<<",\"visible_chunks\":"<<visible_chunks<<",\"resources\":"<<resources.size()<<",\"shapes\":"<<field.doc.shapes.size()<<",\"strokes\":"<<field.doc.strokes.size()<<",\"selected\":"<<selected<<",\"dirty\":"<<(dirty?"true":"false")<<",\"uploads\":"<<bake_stats.uploads<<",\"mask_builds\":"<<bake_stats.masks<<",\"queued_masks\":"<<collision_dirty.size()<<",\"origin\":[4096,4096],\"step\":2}";
}
#include "native_perf.inc"
#include "native_checks.inc"
#include "level_journey.inc"
#include "lighting_checks.inc"
#include "bevel_checks.inc"
}
#include "../physics_lab/contours.inc"
#include "../physics_lab/live.inc"
namespace {
class NativeSceneMove final:public ps::editor::SceneMoveParticipant {
 std::unique_ptr<BslSceneMovePlan,decltype(&bsl_shell_scene_move_destroy)> plan_;
public:
 explicit NativeSceneMove(BslSceneMovePlan* plan):plan_(plan,bsl_shell_scene_move_destroy){}
 bool valid(std::string& error)const override{
  char text[512]{};bool okay=bsl_shell_scene_move_valid(plan_.get(),text,sizeof text);error=text;return okay;
 }
 int apply(bool forward,std::string& error)override{
  char text[512]{};int result=bsl_shell_scene_move_apply(plan_.get(),forward,text,sizeof text);error=text;return result;
 }
};
void group_move_error(char* error,int capacity,const std::string& message){if(error&&capacity>0)std::snprintf(error,size_t(capacity),"%s",message.c_str());}
}
struct BslGroupMove {std::unique_ptr<ps::editor::GroupMove> transaction;};
extern "C" BslGroupMove* bsl_shell_group_move_prepare(const int* terrain,int terrain_count,const BslSceneSelection* scene,int scene_count,double dx,double dy,char* error,int capacity){
 group_move_error(error,capacity,"");
 try{
  if(terrain_count<0||scene_count<0||(terrain_count&&!terrain)||(scene_count&&!scene)||(!terrain_count&&!scene_count))throw std::runtime_error("Select at least one group member");
  std::vector<std::string> ids;ids.reserve(size_t(terrain_count));
  for(int i=0;i<terrain_count;++i){char id[1024]{};if(!bsl_shell_terrain_shape_identity(terrain[i],id,sizeof id))throw std::runtime_error("A selected terrain shape is unavailable");ids.emplace_back(id);}
  char scene_error[512]{};std::unique_ptr<BslSceneMovePlan,decltype(&bsl_shell_scene_move_destroy)> plan(bsl_shell_scene_move_prepare(scene,scene_count,dx,dy,scene_error,sizeof scene_error),bsl_shell_scene_move_destroy);
  if(!plan)throw std::runtime_error(*scene_error?scene_error:"Cannot prepare scene movement");
  auto participant=std::make_unique<NativeSceneMove>(plan.get());plan.release();
  uint64_t order=bsl_editor_history_next();
  auto transaction=std::make_unique<ps::editor::GroupMove>(vector_authoring.get(),ids,dx,dy,std::move(participant),order);
  return new BslGroupMove{std::move(transaction)};
 }catch(const std::exception& e){group_move_error(error,capacity,e.what());}catch(...){group_move_error(error,capacity,"Cannot prepare group movement");}
 return nullptr;
}
extern "C" int bsl_shell_group_move_apply(BslGroupMove* move,bool forward,char* error,int capacity){
 group_move_error(error,capacity,"");
 if(!move||!move->transaction){group_move_error(error,capacity,"Group move is unavailable");return 0;}
 try{std::string message;auto result=move->transaction->apply(vector_authoring.get(),forward,message);group_move_error(error,capacity,message);return int(result);}catch(const std::exception& e){group_move_error(error,capacity,e.what());}catch(...){group_move_error(error,capacity,"Unexpected group movement error");}
 return -1;
}
extern "C" uint64_t bsl_shell_group_move_order(const BslGroupMove* move){return move&&move->transaction?move->transaction->shared_order():0;}
extern "C" bool bsl_shell_group_move_can_retire(const BslGroupMove* move,char* error,int capacity){
 group_move_error(error,capacity,"");if(!move||!move->transaction){group_move_error(error,capacity,"Group move is unavailable");return false;}
 try{std::string message;bool okay=move->transaction->can_retire_undone(message,vector_authoring.get());group_move_error(error,capacity,message);return okay;}catch(const std::exception& e){group_move_error(error,capacity,e.what());}catch(...){group_move_error(error,capacity,"Unexpected group history preflight failure");}return false;
}
extern "C" bool bsl_shell_group_move_retire(BslGroupMove* move,char* error,int capacity){
 group_move_error(error,capacity,"");if(!move||!move->transaction){group_move_error(error,capacity,"Group move is unavailable");return false;}
 try{std::string message;bool okay=move->transaction->retire_undone(message,vector_authoring.get());group_move_error(error,capacity,message);return okay;}catch(const std::exception& e){group_move_error(error,capacity,e.what());}catch(...){group_move_error(error,capacity,"Unexpected group history retirement failure");}return false;
}
extern "C" bool bsl_shell_group_move_can_release(const BslGroupMove* move,char* error,int capacity){
 group_move_error(error,capacity,"");if(!move||!move->transaction){group_move_error(error,capacity,"Group move is unavailable");return false;}
 try{std::string message;bool okay=move->transaction->can_release_history(message);group_move_error(error,capacity,message);return okay;}catch(const std::exception& e){group_move_error(error,capacity,e.what());}catch(...){group_move_error(error,capacity,"Unexpected group release preflight failure");}return false;
}
extern "C" bool bsl_shell_group_move_release(BslGroupMove* move,char* error,int capacity){
 group_move_error(error,capacity,"");if(!move||!move->transaction){group_move_error(error,capacity,"Group move is unavailable");return false;}
 try{std::string message;bool okay=move->transaction->release_history(message);group_move_error(error,capacity,message);return okay;}catch(const std::exception& e){group_move_error(error,capacity,e.what());}catch(...){group_move_error(error,capacity,"Unexpected group history release failure");}return false;
}
extern "C" void bsl_shell_group_move_destroy(BslGroupMove* move){delete move;}
extern "C" void bsl_cell_end(){vector_authoring.reset();vector_material_source.clear();vector_selected=0;vector_multi.clear();vector_material=0;vector_template=1;vector_pending=false;vector_fill=true;vector_collision=true;vector_hole=false;vector_carve=false;vector_union=false;vector_points.clear();vector_affine_enabled=false;vector_affine={};vector_nodes_enabled=false;vector_node_shape.clear();vector_node_contour.clear();vector_node_id.clear();vector_node_drag={};vector_node_cache={};vector_width=32;vector_line_mode=0;vector_line_curve=.5;vector_path_width=32;vector_sample_tolerance=.75;vector_sample_smoothness=.3;vector_move={};vector_outline={};vector_outline_revision=UINT64_MAX;vector_outline_selected=0;lab_end();release(resources);terrain_lighting.reset();lighting_diagnostic.clear();lighting_failed=false;lighting_draws=lighting_uploads=0;textures.clear();cell_materials.clear();if(label){font_destroy(label);label=nullptr;}active=false;undo_stack.clear();redo_stack.clear();field={};loaded.clear();terrain_level.clear();terrain_scene.clear();material_path.clear();terrain_move={};visual_dirty.clear();collision_dirty.clear();last_visual=0;drag=pending=dirty=false;keys.fill(false);previous_buttons=0;terrain_wait_release=false;preview={};tools_visible=true;pointer_capture=false;bsl_shell_terrain_thumbs_clear();selection_contours={};outlined_shape=outlined_segments=0;}
extern "C" int ps_project_pngs(const char* folder,int (*callback)(const char*,void*),void* data){try{const char* root=asset_gamedir();if(!root||!folder||!callback)return 0;auto files=ps::assets::pngs(std::filesystem::u8path(root),{folder});for(const auto& file:files)if(callback(file.c_str(),data))break;return 1;}catch(const std::exception& e){logfile_message("Asset index: %s",e.what());return 0;}}
extern "C" void bsl_cell_begin(const char* level){
 std::string requested=level?level:"";bsl_cell_end();BslLevelTerrain attachment{};if(requested.empty()||!bsl_host_level_terrain(requested.c_str(),&attachment))return;
 terrain_level=attachment.id;terrain_scene=requested;material_path=attachment.materials;bool vector_source=false;
 try{
  path=asset_path(attachment.document);
  loaded=ps::vector_terrain::read_document(std::filesystem::u8path(path));
  if(loaded.find("powersurge-vector-terrain")!=std::string::npos){auto root=ps::authoring::Json::parse(loaded);if(root.value("format",std::string{})=="powersurge-vector-terrain"){vector_source=true;
   auto registered=ps::authoring::render_snapshot().legacy_materials(material_path);auto materials=registered.empty()?read(asset_path(material_path.c_str())):registered;
   // Vector terrain uses the same registered palette libraries as cell terrain. Keep
   // the merged snapshot for the editor and renderer so saved material IDs resolve.
   auto merged=ps::authoring::Json::parse(materials);std::set<std::string> material_ids;
   for(const auto& item:merged.at("materials"))material_ids.insert(item.at("id").get<std::string>());
   for(const auto& library:ps::authoring::render_snapshot().libraries)if(library.second.palette){auto palette=ps::authoring::Json::parse(library.second.legacy);for(const auto& item:palette.at("materials"))if(material_ids.insert(item.at("id").get<std::string>()).second)merged["materials"].push_back(item);}
   materials=append_project_textures(merged.dump());char error[512]{};
   auto vector_materials=cell::decode_materials(materials);if(vector_materials.empty())throw std::runtime_error("Vector terrain has no registered materials");
   auto session=std::make_unique<ps::vector_terrain::AuthoringSession>(ps::vector_terrain::decode(loaded),[](const ps::vector_terrain::Document& document){auto source=ps::vector_terrain::encode(document);char failure[512]{};if(!ps_vector_scene_replace_textured(source.data(),source.size(),vector_material_source.data(),vector_material_source.size(),65536,failure,sizeof failure))throw std::runtime_error(failure);});
   auto prefabs=ps::authoring::level_prefab_snapshot(ps::authoring::world_snapshot(),terrain_level);
   bool started=false;if(prefabs.empty())started=ps_vector_scene_begin_textured(loaded.data(),loaded.size(),materials.data(),materials.size(),error,sizeof error);else{auto snapshot=prefabs.dump();started=ps_vector_scene_begin_prefabs(loaded.data(),loaded.size(),materials.data(),materials.size(),snapshot.data(),snapshot.size(),error,sizeof error);}
   if(!started)fatal_error("Vector terrain or linked prefab could not be loaded: %s",error);
   cell_materials=std::move(vector_materials);textures.resize(cell_materials.size());vector_material_source=materials;vector_authoring=std::move(session);if(!vector_authoring->draft().current().shapes.empty()){int material=material_index(vector_authoring->draft().current().shapes.front().material);if(material>=0)vector_material=material;}
   logfile_message("Vector terrain loaded for %s",requested.c_str());return;
  }}
  if(loaded.size()>4*1024*1024)throw std::runtime_error("Terrain file budget exceeded");field.doc=cell::decode(loaded);field.rebuild();selection_contours.clear();if(field.doc.shapes.empty())throw std::runtime_error("Terrain requires a shape");selected=field.doc.shapes.front().id;
  auto registered=ps::authoring::render_snapshot().legacy_materials(material_path);
  auto proposed=prepare_materials(registered.empty()?read(asset_path(material_path.c_str())):registered);cell_materials=std::move(proposed.records);textures=std::move(proposed.images);terrain_lighting=std::move(proposed.lighting);lighting_diagnostic=std::move(proposed.diagnostic);if(!lighting_diagnostic.empty())logfile_message("Terrain lighting: %s",lighting_diagnostic.c_str());
  rebuild();active=true;tool=true;label=font_create(ui_font_role);message="F12 edits this level; F6 switches terrain/object tools";if(terrain_lighting)bsl_shell_note("lighting","Static terrain lighting active. F10: Terrain materials, Lights and Lighting; save definitions and start a fresh test. Ctrl+Shift+R refreshes current-session images.",0);if(!lighting_diagnostic.empty()&&terrain_lighting)bsl_shell_note("lighting",lighting_diagnostic.c_str(),1);trace();
 }catch(const std::exception& e){logfile_message("Terrain load failed: %s",e.what());if(vector_source)fatal_error("Vector terrain could not be loaded: %s",e.what());bsl_cell_end();video_showmessage("Cell terrain refused: %s",e.what());}
}
extern "C" void bsl_cell_obstacles(obstaclemap_t* map){if(active)for(const auto& r:resources)for(auto* o:r.obstacles)obstaclemap_add(map,o);}
extern "C" int bsl_cell_world_height(){return active?8192:0;}
extern "C" bool bsl_cell_painting(){return (active||bool(vector_authoring))&&tool;}
extern "C" bool bsl_cell_tool(){return (active||bool(vector_authoring))&&tool;}
extern "C" bool bsl_cell_actors_clear(void);
extern "C" bool bsl_vector_actors_clear(void);
extern "C" bool bsl_vector_test_actor_position(double*,double*,int*);
extern "C" bool bsl_vector_test_slope_walk(const obstaclemap_t*,char*,unsigned);
extern "C" bool bsl_vector_compare_slope(const obstaclemap_t*,double,int*,int*);
extern "C" bool bsl_vector_test_actor_clear(double,double,bool*);
extern "C" bool bsl_vector_test_actor_spawn(double*,double*,bool);
extern "C" bool bsl_cell_leave(){lab_end();if(vector_authoring){vector_pending=false;vector_points.clear();vector_move={};vector_node_drag={};if(!bsl_vector_actors_clear()){bsl_shell_note("terrain","Terrain overlaps an actor or its collision query failed. Move the shape or undo before resuming.",2);return false;}return true;}if(!active){if(!ps_walls_count())return true;bool okay=bsl_cell_actors_clear();if(!okay)bsl_shell_note("walls","Wall overlaps an actor. Move the wall or opening before resuming.",2);return okay;}try{commit();pending=false;rebuild(false);if(!bsl_cell_actors_clear()){message="Terrain overlaps an actor. Undo/erase the enclosing area before resuming.";return false;}return true;}catch(const std::exception& e){message=e.what();return false;}}
extern "C" bool bsl_cell_cancel_line(){
 if(vector_authoring&&vector_pending){vector_pending=false;vector_points.clear();bsl_shell_note("terrain","Shape creation cancelled.",0);return true;}
 if(!active||!pending)return false;
 pending=false;preview.valid=false;message="Line cancelled; terrain unchanged";return true;
}
namespace {
struct TerrainInput {std::array<bool,ALLEGRO_KEY_MAX> down{};unsigned buttons=0;};
TerrainInput poll_terrain_input(){ALLEGRO_KEYBOARD_STATE keyboard;ALLEGRO_MOUSE_STATE mouse;al_get_keyboard_state(&keyboard);al_get_mouse_state(&mouse);TerrainInput sample;sample.buttons=mouse.buttons;for(int k=0;k<ALLEGRO_KEY_MAX;++k)sample.down[k]=al_key_down(&keyboard,k);return sample;}
void reject_terrain_input(const std::string& error){
 std::string failure=error;pending=false;preview.valid=false;drag=false;terrain_wait_release=true;
 try{field.doc=published;field.rebuild();selection_contours.clear();visual_dirty.clear();collision_dirty.clear();if(!field.shape(selected))selected=field.doc.shapes.front().id;resolve_surface_cache();rebuild();}catch(const std::exception& rollback){failure+="; restore: ";failure+=rollback.what();}
 message="Terrain edit refused: "+failure+". Release the button, then start again.";bsl_shell_note("terrain",message.c_str(),2);
}
void observe_terrain_input(const TerrainInput& input){
 previous_buttons=input.buttons;keys=input.down;if(!(input.buttons&3)){terrain_wait_release=false;if(drag)try{commit();}catch(const std::exception& e){reject_terrain_input(e.what());terrain_wait_release=false;}}
}
void vector_primitive_bounds(double x,double y,double& center_x,double& center_y,double& width,double& height){
 double dx=x-vector_anchor_x,dy=y-vector_anchor_y;width=std::abs(dx);height=std::abs(dy);if(vector_template==3){double side=std::max(width,height);dx=std::copysign(side,dx==0?1:dx);dy=std::copysign(side,dy==0?1:dy);width=height=side;}center_x=vector_anchor_x+dx*.5;center_y=vector_anchor_y+dy*.5;
}
std::string vector_new_shape_id(){unsigned long long n=1;std::string id;do{id="shape-"+std::to_string(n++);if(n==0)throw std::runtime_error("Shape identity space exhausted");}while(vector_authoring->token(id));return id;}
bool vector_finish_polygon(){
 try{if(!vector_authoring||vector_points.size()<3)throw std::runtime_error("A closed shape needs at least three points");if(vector_hole){auto parent=vector_authoring->identity(vector_selected);if(parent.empty())throw std::runtime_error("Pick a parent shape before adding a hole");if(vector_union){if(!vector_authoring->union_polygon(parent,vector_points))throw std::runtime_error("Addition does not extend the selected shape");}else if(vector_carve){if(!vector_authoring->carve_polygon(parent,vector_points))throw std::runtime_error("Carve does not intersect the selected shape");}else if(!vector_authoring->add_polygon_hole(parent,vector_points))return false;}else{if(vector_material<0||vector_material>=int(cell_materials.size()))throw std::runtime_error("Choose a material first");auto id=vector_new_shape_id();if(!vector_authoring->add_polygon(id,cell_materials[vector_material].id,vector_points,vector_fill,vector_width,vector_collision))return false;vector_selected=vector_authoring->token(id);}vector_pending=false;vector_points.clear();bsl_shell_note("terrain",vector_hole?(vector_union?"Area added. Undo restores the original curves.":vector_carve?"Shape carved. Undo restores its original curves.":"Hole added. Undo is available."):"Closed shape created. Undo is available.",0);return true;}catch(const std::exception& e){bsl_shell_note("terrain",e.what(),2);return false;}
}
bool vector_finish_freehand(){
 // Graphite. A rejected wide stroke must not join the next drag.
 std::vector<ps::vector_terrain::Point> stroke;
 stroke.swap(vector_points);
 vector_pending=false;
 try{
  if(!vector_authoring||stroke.size()<2)throw std::runtime_error("A freehand path needs at least two distinct points");
  if(vector_material<0||vector_material>=int(cell_materials.size()))throw std::runtime_error("Choose a material first");
  auto id=vector_new_shape_id();
  if(!vector_authoring->add_closed_freehand(id,cell_materials[vector_material].id,stroke,vector_path_width,.75,.3,vector_collision))
   throw std::runtime_error("Freehand stroke produced no change. Draw a new stroke.");
  vector_selected=vector_authoring->token(id);
  bsl_shell_note("terrain","Closed freehand shape created. Undo is available.",0);
  return true;
 }catch(const std::exception& e){
  bsl_shell_note("terrain",e.what(),2);
  return false;
 }
}
void vector_primitive_input(float px,float py,int grid,const TerrainInput& input){
 try{
  if(!std::isfinite(px)||!std::isfinite(py))throw std::runtime_error("Invalid vector cursor position");double spacing=std::max(1,grid);double x=std::round(double(px)/spacing)*spacing,y=std::round(double(py)/spacing)*spacing;vector_cursor_x=vector_template==6?double(px):x;vector_cursor_y=vector_template==6?double(py):y;bool left=input.buttons&1,right=input.buttons&2;bool press=left&&!(previous_buttons&1);bool escape=input.down[ALLEGRO_KEY_ESCAPE]&&!keys[ALLEGRO_KEY_ESCAPE];bool enter=input.down[ALLEGRO_KEY_ENTER]&&!keys[ALLEGRO_KEY_ENTER];
  if(vector_pending&&(right||escape)){vector_pending=false;vector_points.clear();bsl_shell_note("terrain","Shape creation cancelled.",0);}
  else if(vector_template==4){if(enter&&vector_pending)vector_finish_polygon();else if(press){if(vector_points.size()>=3&&std::hypot(x-vector_points.front().x,y-vector_points.front().y)<=std::max(4.,spacing*.25))vector_finish_polygon();else{if(!vector_points.empty()&&x==vector_points.back().x&&y==vector_points.back().y)throw std::runtime_error("Choose a different point");vector_points.push_back({x,y});vector_pending=true;bsl_shell_note("terrain","Add points; Enter or the first point closes the shape.",0);}}}
  else if(vector_template==6){if(press){if(!vector_pending)vector_points.clear();auto point=ps::vector_terrain::Point{double(px),double(py)};if(vector_points.empty()||std::hypot(point.x-vector_points.back().x,point.y-vector_points.back().y)>=1.)vector_points.push_back(point);vector_pending=true;}else if(left&&vector_pending){auto last=vector_points.back();if(std::hypot(double(px)-last.x,double(py)-last.y)>=1.)vector_points.push_back({double(px),double(py)});}else if(!left&&(previous_buttons&1)&&vector_pending)vector_finish_freehand();}
  else if(vector_template==5&&press){if(!vector_pending){vector_anchor_x=x;vector_anchor_y=y;vector_pending=true;bsl_shell_note("terrain","Choose the line endpoint; Esc cancels.",0);}else{if(vector_material<0||vector_material>=int(cell_materials.size()))throw std::runtime_error("Choose a material first");auto id=vector_new_shape_id();if(vector_authoring->add_closed_line(id,cell_materials[vector_material].id,{vector_anchor_x,vector_anchor_y},{x,y},1.0,vector_line_mode,vector_line_curve,vector_collision)){vector_selected=vector_authoring->token(id);vector_pending=false;bsl_shell_note("terrain","Closed line shape created. Undo is available.",0);}}}
  else if(vector_template<4){
   // A closed primitive owns one press through release. Signed: President.
   if(press){
    vector_anchor_x=x;
    vector_anchor_y=y;
    vector_pending=true;
   }
   if(vector_pending&&!left&&(previous_buttons&1)){
    vector_pending=false;
    double cx,cy,width,height;
    vector_primitive_bounds(x,y,cx,cy,width,height);
    if(width<1||height<1){
     bsl_shell_note("terrain","Drag across the grid to give the shape width and height.",0);
    }
    else if(vector_hole){auto parent=vector_authoring->identity(vector_selected);if(parent.empty())throw std::runtime_error("Pick a parent shape before adding a hole");bool changed=vector_union?vector_authoring->union_template(parent,static_cast<ps::vector_terrain::Template>(vector_template),cx,cy,width,height):vector_carve?vector_authoring->carve_template(parent,static_cast<ps::vector_terrain::Template>(vector_template),cx,cy,width,height):vector_authoring->add_hole(parent,static_cast<ps::vector_terrain::Template>(vector_template),cx,cy,width,height);if(!changed)throw std::runtime_error("Cut does not intersect the selected shape");vector_pending=false;bsl_shell_note("terrain",vector_union?"Area added. Undo restores the original curves.":vector_carve?"Shape carved. Undo restores its original curves.":"Hole added to shape. Undo is available.",0);}else{if(vector_material<0||vector_material>=int(cell_materials.size()))throw std::runtime_error("Choose a material first");auto id=vector_new_shape_id();if(vector_authoring->add(static_cast<ps::vector_terrain::Template>(vector_template),id,cell_materials[vector_material].id,cx,cy,width,height,vector_fill,vector_width,vector_collision)){vector_selected=vector_authoring->token(id);vector_pending=false;bsl_shell_note("terrain","Vector shape created. Undo is available.",0);}}
   }
  }
 }catch(const std::exception& e){bsl_shell_note("terrain",e.what(),2);}previous_buttons=input.buttons;keys=input.down;
}
void terrain_input(float px,float py,int grid,float screen_x,float screen_y,const TerrainInput& input){
 if(!active)return;
 if(terrain_wait_release){observe_terrain_input(input);return;}
 try{
  if(!std::isfinite(px)||!std::isfinite(py)||!std::isfinite(screen_x)||!std::isfinite(screen_y))throw std::runtime_error("Non-finite terrain input");
  auto edge=[&](int k){return input.down[k]&&!keys[k];};
  bool ctrl=input.down[ALLEGRO_KEY_LCTRL]||input.down[ALLEGRO_KEY_RCTRL],shift=input.down[ALLEGRO_KEY_LSHIFT]||input.down[ALLEGRO_KEY_RSHIFT];
  double x=std::clamp(double(px-origin),-double(cell::limit),double(cell::limit)),y=std::clamp(double(py-origin),-double(cell::limit),double(cell::limit));
  cursorx=px-origin;cursory=py-origin;
  int spacing=std::clamp(grid,8,128);brush=spacing; x=std::floor(x/spacing)*spacing+spacing*.5;y=std::floor(y/spacing)*spacing+spacing*.5;
  bool left=input.buttons&1,right=(input.buttons&2)||(bsl_shell_paint_action()==1&&(input.buttons&1));shift=shift||bsl_shell_paint_action()==2;bool press=left&&!(previous_buttons&1);
  /* F1 is owned by the shared Help command. */
  bool over_tools=false;pointer_x=screen_x;pointer_y=screen_y;
  if(edge(ALLEGRO_KEY_ESCAPE)){pending=false;commit();}
  else if(edge(ALLEGRO_KEY_N))new_shape(chosen().material);
  else if(edge(ALLEGRO_KEY_M)){int n=material_index(chosen().material);new_shape(cell_materials[(n+1)%std::size(cell_materials)].id);}
  else if(edge(ALLEGRO_KEY_P))editor_command("preset");
  else if(edge(ALLEGRO_KEY_B))editor_command("blend");
  else if(edge(ALLEGRO_KEY_OPENBRACE)||edge(ALLEGRO_KEY_CLOSEBRACE))editor_command(edge(ALLEGRO_KEY_OPENBRACE)?"blend_less":"blend_more");
  else if(edge(ALLEGRO_KEY_C))mode=(mode+1)%3;
  else if(edge(ALLEGRO_KEY_EQUALS)||edge(ALLEGRO_KEY_MINUS))curve=std::clamp(curve+(edge(ALLEGRO_KEY_EQUALS)?.1:-.1),0.,1.);
  else if(over_tools){}
  else if(right&&pending){bsl_cell_cancel_line();}
  else if(!ctrl&&shift&&press){
   commit();if(!pending){ax=x;ay=y;pending=true;message="Click line endpoint; Esc cancels";}
   else {start_edit();bool changed=stroke(ax,ay,x,y,false,mode);commit();pending=false;rebuild(false);message=changed?(mode?"Curved line committed":"Straight line committed"):"Line already covered by the selected shape; no cells changed";}
  }
  else if(!ctrl&&!shift&&(left||right)){
   bool first=!drag;if(first||x!=lastx||y!=lasty){start_edit();stroke(first?x:lastx,first?y:lasty,x,y,right,0);lastx=x;lasty=y;
   // Show the new geometry immediately; the same generated mask serves play mode.
   if(al_get_time()-last_visual>=1./30)rebuild(false,false);}
  }
  if(drag&&!left&&!right)commit();
  if(!over_tools)update_preview(x,y);
  else if(pending&&preview.valid)update_preview(preview.stroke.u,preview.stroke.v);
  trace();
 }catch(const std::exception& e){reject_terrain_input(e.what());}
 previous_buttons=input.buttons;keys=input.down;
}
}
extern "C" void bsl_cell_input_observe(){if(active||vector_authoring){auto input=poll_terrain_input();if(vector_authoring&&vector_pending&&!(input.buttons&1)&&(previous_buttons&1)){
  if(vector_template<4)vector_pending=false;
  else if(vector_template==6)vector_finish_freehand();
 }observe_terrain_input(input);}}
extern "C" void bsl_cell_input(float px,float py,int grid,float screen_x,float screen_y){if(std::getenv("BSL_CELL_UI_CAPTURE"))return;if(vector_authoring){vector_primitive_input(px,py,grid,poll_terrain_input());return;}if(active)terrain_input(px,py,grid,screen_x,screen_y,poll_terrain_input());}
namespace { bool vector_debug_solids=false,vector_debug_nonsolids=false; }
extern "C" bool bsl_shape_collision_debug_get(bool non_solid){return non_solid?vector_debug_nonsolids:vector_debug_solids;}
extern "C" void bsl_shape_collision_debug_set(bool non_solid,bool enabled){if(non_solid)vector_debug_nonsolids=enabled;else vector_debug_solids=enabled;}
extern "C" void bsl_shape_collision_debug_render(float cx,float cy){
 if(!vector_debug_solids&&!vector_debug_nonsolids)return;auto* world=ps_vector_scene_world();if(!world)return;auto size=video_get_screen_size();double left=cx-size.x*.5,top=cy-size.y*.5,right=left+size.x,bottom=top+size.y;int x0=int(std::floor(left/64)),x1=int(std::floor(right/64)),y0=int(std::floor(top/64)),y1=int(std::floor(bottom/64));size_t count=0;char error[512]{};if(!ps_vector_world_query(world,left,top,right,bottom,nullptr,0,&count,error,sizeof error))return;std::vector<size_t> indices(count);if(count&&!ps_vector_world_query(world,left,top,right,bottom,indices.data(),indices.size(),&count,error,sizeof error))return;size_t collision_count=0;if(!ps_vector_world_collision_query(world,left,top,right,bottom,nullptr,0,&collision_count,error,sizeof error))return;std::vector<size_t> collision_indices(collision_count);if(collision_count&&!ps_vector_world_collision_query(world,left,top,right,bottom,collision_indices.data(),collision_indices.size(),&collision_count,error,sizeof error))return;indices.insert(indices.end(),collision_indices.begin(),collision_indices.end());std::sort(indices.begin(),indices.end());indices.erase(std::unique(indices.begin(),indices.end()),indices.end());bool held=al_is_bitmap_drawing_held();if(held)al_hold_bitmap_drawing(false);size_t work=0;std::array<uint8_t,PS_VECTOR_COLLISION_BYTES> cells{};for(auto index:indices){PsVectorShapeInfo info{};if(!ps_vector_world_shape(world,index,&info)||(!info.solid&&!vector_debug_nonsolids)||(info.solid&&!vector_debug_solids))continue;auto fill=info.solid?al_map_rgba(30,235,255,110):al_map_rgba(255,155,40,100);for(int y=y0;y<=y1&&work<4096;++y)for(int x=x0;x<=x1&&work<4096;++x){++work;if(!ps_vector_world_debug_collision(world,index,x,y,cells.data(),cells.size(),error,sizeof error))continue;for(int row=0;row<32;++row){int col=0;while(col<32){while(col<32&&!cells[row*32+col])++col;int start=col;while(col<32&&cells[row*32+col])++col;if(start<col){float px=float(x*64+start*2-left),py=float(y*64+row*2-top);al_draw_filled_rectangle(px,py,float(x*64+col*2-left),py+2,fill);}}}}}
 if(vector_debug_solids){auto edge=al_map_rgba(0,255,255,210);size_t n=ps_vector_scene_collision_bounds_count();for(size_t i=0;i<n;++i){int x,y,w,h;if(ps_vector_scene_collision_bounds(i,&x,&y,&w,&h))al_draw_rectangle(float(x-left),float(y-top),float(x+w-left),float(y+h-top),edge,1);}}if(work>=4096)bsl_shell_status("collision","Shape collision overlay reached its work limit; zoom in to inspect remaining chunks.");if(held)al_hold_bitmap_drawing(true);
}
extern "C" void bsl_cell_render(float cx,float cy,bool editing){
 level_journey_tick();
 if(!active)return;
 native_checks();tool_capture();editing=editing||bsl_cell_editor_active();
 if(editing&&drag&&!visual_dirty.empty()&&al_get_time()-last_visual>=1./30){
  try{rebuild(false,false);}catch(const std::exception& e){reject_terrain_input(e.what());}
 }
 visible_chunks=0;
 float dx=cx-video_get_screen_size().x*.5f,dy=cy-video_get_screen_size().y*.5f;
 std::unique_ptr<ps::lighting::TerrainPass> lighting;
 if(terrain_lighting&&!lighting_failed)try{lighting=std::make_unique<ps::lighting::TerrainPass>(terrain_lighting->light);}catch(const std::exception& e){lighting_diagnostic=e.what();lighting_failed=true;bsl_shell_note("lighting",e.what(),2);}
 for(const auto& r:resources){int x=origin+r.key.first*cell::chunk-static_cast<int>(dx),y=origin+r.key.second*cell::chunk-static_cast<int>(dy);if(x+cell::chunk<0||y+cell::chunk<0||x>video_get_screen_size().x||y>video_get_screen_size().y)continue;visible_chunks++;
  bool drawn=false;if(lighting&&r.normal&&r.properties)try{lighting->draw(r.image,r.normal,r.properties,x,y,r.bevel);++lighting_draws;drawn=true;}catch(const std::exception& e){lighting.reset();lighting_failed=true;lighting_diagnostic=e.what();bsl_shell_note("lighting",e.what(),2);}
  if(!drawn)image_draw(r.image,x,y,IF_NONE);
 }
 lighting.reset();

 static int captures=0;const char* capture=std::getenv("BSL_CELL_SCREENSHOT");
 if(capture&&++captures==90){image_t* shot=video_take_snapshot();if(shot){const ALLEGRO_FILE_INTERFACE* previous=al_get_new_file_interface();al_set_standard_file_interface();al_save_bitmap(capture,IMAGE2BITMAP(shot));al_set_new_file_interface(previous);image_destroy(shot);}}
 if(capture&&captures%30==0)trace();
}



namespace {
void draw_shape_selection(float dx,float dy){
 outlined_shape=outlined_segments=0;BslShellState state{};bsl_shell_snapshot(&state);
 if(state.tool!=1&&(state.tool!=0||state.selection||state.selected_shape==0))return;
 outlined_shape=selected;auto view=video_get_screen_size();auto* target=al_get_target_bitmap();if(!target)return;
 float pixel=view.x/std::max(1,al_get_bitmap_width(target));
 // Match the integer camera origin used by terrain chunk images at fractional zoom/pan.
 float ox=origin-static_cast<int>(dx)+(terrain_move.active?terrain_move.dx:0),oy=origin-static_cast<int>(dy)+(terrain_move.active?terrain_move.dy:0),padding=ui_selection_halo*pixel*.5f;
 bool held=al_is_bitmap_drawing_held();if(held)al_hold_bitmap_drawing(false);
 for(int pass=0;pass<2;pass++){
  auto color=tool_color(pass?ui_selection:ui_selection_shadow);float width=(pass?ui_selection_width:ui_selection_halo)*pixel;
  for(auto& block:field.blocks){float x=ox+block.first.first*cell::chunk,y=oy+block.first.second*cell::chunk;if(x+cell::chunk< -padding||y+cell::chunk< -padding||x>view.x+padding||y>view.y+padding)continue;
   for(auto& e:selection_contours.lines(field,block.first)){if(e.shape!=selected)continue;al_draw_line(ox+e.x+pixel*.5f,oy+e.y+pixel*.5f,ox+e.u+pixel*.5f,oy+e.v+pixel*.5f,color._color,width);if(pass)outlined_segments++;}
  }
 }
 if(bsl_shell_terrain_guides()){
  int count=0;for(const auto& stroke:field.doc.strokes){if(stroke.shape!=selected)continue;if(count++>=256)break;double sx=stroke.x,sy=stroke.y,ex=stroke.u,ey=stroke.v;double vx=ex-sx,vy=ey-sy,len=std::hypot(vx,vy),offset=(stroke.mode==1?1:stroke.mode==2?-1:0)*stroke.curve*len*.5;double cx=(sx+ex)*.5+(len>0?-vy/len*offset:0),cy=(sy+ey)*.5+(len>0?vx/len*offset:0);auto line=stroke.erase?al_map_rgb(255,135,100):al_map_rgb(255,220,85);auto handle=al_map_rgb(110,235,255);float lx=ox+sx,ly=oy+sy;for(int n=1;n<=16;++n){double t=n/16.0,u=1-t;float x=ox+u*u*sx+2*u*t*cx+t*t*ex,y=oy+u*u*sy+2*u*t*cy+t*t*ey;al_draw_line(lx,ly,x,y,line,1.5f*pixel);lx=x;ly=y;}al_draw_filled_circle(ox+sx,oy+sy,2.5f*pixel,handle);al_draw_filled_circle(ox+ex,oy+ey,2.5f*pixel,handle);if(stroke.mode){al_draw_line(ox+sx,oy+sy,ox+cx,oy+cy,handle,pixel);al_draw_line(ox+cx,oy+cy,ox+ex,oy+ey,handle,pixel);al_draw_filled_circle(ox+cx,oy+cy,2.5f*pixel,line);}}
 }
 if(held)al_hold_bitmap_drawing(true);
}
}
extern "C" int bsl_cell_selection_check(char* error,unsigned capacity){
 if(!ps_lab_automatic())return -1;try{int checks=cell::selection_outline_checks();if(!active||outlined_shape!=selected||outlined_segments<=0)throw std::runtime_error("Selected terrain outline was not rendered");auto document=cell::encode(field.doc);auto masks=bake_stats.masks,uploads=bake_stats.uploads;for(auto& block:field.blocks)selection_contours.lines(field,block.first);auto built=selection_contours.builds;for(auto& block:field.blocks)selection_contours.lines(field,block.first);if(built!=selection_contours.builds||cell::encode(field.doc)!=document||masks!=bake_stats.masks||uploads!=bake_stats.uploads)throw std::runtime_error("Selection contour query rebuilt idle geometry or changed terrain");return checks+2;}catch(const std::exception& e){if(error&&capacity)snprintf(error,capacity,"%s",e.what());return -1;}
}
namespace {
bool vector_point_in_triangle(const PsVectorTriangle& t,double x,double y){
 auto side=[&](int a,int b){return (t.xy[b*2]-t.xy[a*2])*(y-t.xy[a*2+1])-(t.xy[b*2+1]-t.xy[a*2+1])*(x-t.xy[a*2]);};double a=side(0,1),b=side(1,2),c=side(2,0);return !((a< -1e-8||b< -1e-8||c< -1e-8)&&(a>1e-8||b>1e-8||c>1e-8));
}
ps::vector_terrain::Point vector_editor_camera(){
 BgEditorView view{};
 if(level_background_editor_view(&view))return {view.camera.x,view.camera.y};
 return {};
}
ps::vector_terrain::Point vector_projected_offset(const ps::vector_terrain::Shape& shape){
 auto camera=vector_editor_camera();
 auto offset=ps_vector_scene_depth_offset(shape.depth_step,camera.x,camera.y);
 return {offset.x,offset.y};
}
bool vector_probe(double x,double y,int& selected_token,double& best,int* priority=nullptr){
 selected_token=0;best=0;
 if(priority)*priority=0;
 if(!vector_authoring||!std::isfinite(x)||!std::isfinite(y))return false;
 const auto* world=ps_vector_scene_world();if(!world)return false;
 auto camera=vector_editor_camera();
 size_t count=0;char error[512]{};
 if(!ps_vector_scene_projected_query(x-.001,y-.001,x+.001,y+.001,camera.x,camera.y,nullptr,0,&count,error,sizeof error)){
  bsl_shell_note("terrain",error,2);return false;
 }
 std::vector<size_t> indices(count);
 if(count&&!ps_vector_scene_projected_query(x-.001,y-.001,x+.001,y+.001,camera.x,camera.y,indices.data(),indices.size(),&count,error,sizeof error)){
  bsl_shell_note("terrain",error,2);return false;
 }
 bool found=false;int best_priority=0,best_step=0;
 for(size_t i:indices){
  PsVectorShapeInfo info{};if(!ps_vector_world_shape(world,i,&info))continue;
  int token=vector_authoring->token(info.id);if(token<=0)continue;
  auto offset=ps_vector_scene_depth_offset(info.depth_step,camera.x,camera.y);
  int candidate_priority=ps_vector_depth_priority(info.depth_step);
  for(size_t n=0;n<info.triangles;++n){
   PsVectorTriangle triangle{};
   if(!ps_vector_world_triangle(world,i,n,&triangle)||!vector_point_in_triangle(triangle,x-offset.x,y-offset.y))continue;
   const float z=float(info.z),prior=float(best);
   const bool tied=std::fabs(z-prior)*10.f<.000001f;
   if(!found||ps::authoring::prefab_pick_above(info.z,candidate_priority,best,best_priority,
      !tied||info.depth_step<=best_step)){
    found=true;best=info.z;best_priority=candidate_priority;best_step=info.depth_step;selected_token=token;
   }
   break;
  }
 }
 if(priority)*priority=best_priority;
 return found&&selected_token>0;
}
bool vector_pick(double x,double y){int token=0;double z=0;if(!vector_probe(x,y,token,z))return false;vector_selected=token;return true;}
// Snap the visible anchor once per gesture and translate every member equally. Signed: President.
bool vector_shape_bounds(const ps::vector_terrain::Shape&,double&,double&,double&,double&);
double terrain_drag_delta(double anchor,double distance,int grid){
 if(grid<=1)return std::round(distance);
 return std::round((anchor+distance)/grid)*grid-anchor;
}
void vector_move_begin(double x,double y,int grid){
 vector_move={};if(!vector_authoring||!std::isfinite(x)||!std::isfinite(y))return;auto id=vector_authoring->identity(vector_selected);for(const auto& shape:vector_authoring->draft().current().shapes)if(shape.id==id){double left=0,top=0,right=0,bottom=0;
 if(vector_multi.size()>1&&std::find(vector_multi.begin(),vector_multi.end(),vector_selected)!=vector_multi.end()){
  if(!bsl_shell_vector_selection_bounds(&left,&top,&right,&bottom))return;
 }else{
  if(!vector_shape_bounds(shape,left,top,right,bottom))return;
  auto offset=vector_projected_offset(shape);
  left+=offset.x;top+=offset.y;
 }
 vector_move.anchor_x=left;vector_move.anchor_y=top;
 vector_move.active=true;vector_move.id=id;vector_move.revision=vector_authoring->revision();vector_move.x=x;vector_move.y=y;vector_move.grid=std::max(1,grid);return;}
}
int vector_move_update(double x,double y,bool held){
 if(!vector_move.active)return 0;try{if(!vector_authoring||!std::isfinite(x)||!std::isfinite(y)||vector_authoring->revision()!=vector_move.revision)throw std::runtime_error("Vector terrain changed during drag; move cancelled");double dx=x-vector_move.x,dy=y-vector_move.y;
 if(std::abs(dx)<.5&&std::abs(dy)<.5){vector_move.dx=vector_move.dy=0;}
 else{
  vector_move.dx=terrain_drag_delta(vector_move.anchor_x,dx,vector_move.grid);
  vector_move.dy=terrain_drag_delta(vector_move.anchor_y,dy,vector_move.grid);
 }
 if(held)return 0;auto move=vector_move;vector_move={};if(move.dx==0&&move.dy==0)return 0;if(vector_multi.size()>1&&std::find(vector_multi.begin(),vector_multi.end(),vector_authoring->token(move.id))!=vector_multi.end()){auto document=vector_authoring->draft().current();for(auto& shape:document.shapes)if(std::find(vector_multi.begin(),vector_multi.end(),vector_authoring->token(shape.id))!=vector_multi.end()){shape.transform.position.x+=move.dx;shape.transform.position.y+=move.dy;}if(!vector_authoring->replace(std::move(document)))return 0;}else if(!vector_authoring->move(move.id,move.dx,move.dy))return 0;bsl_shell_note("terrain","Vector shape moved. Undo is available.",0);return 1;}catch(const std::exception& e){vector_move={};bsl_shell_note("terrain",e.what(),2);return -1;}
}
ps::vector_terrain::Point vector_to_world(const ps::vector_terrain::Transform& t,ps::vector_terrain::Point p){double a=t.rotation*3.14159265358979323846/180.,cs=std::cos(a),sn=std::sin(a),x=p.x*t.scale_x,y=p.y*t.scale_y;return {t.position.x+x*cs-y*sn,t.position.y+x*sn+y*cs};}
ps::vector_terrain::Point vector_to_local(const ps::vector_terrain::Transform& t,ps::vector_terrain::Point p){double a=t.rotation*3.14159265358979323846/180.,cs=std::cos(a),sn=std::sin(a),x=p.x-t.position.x,y=p.y-t.position.y;return {(x*cs+y*sn)/t.scale_x,(-x*sn+y*cs)/t.scale_y};}
const ps::vector_terrain::Shape* vector_selected_shape(){if(!vector_authoring)return nullptr;auto id=vector_authoring->identity(vector_selected);for(const auto& shape:vector_authoring->draft().current().shapes)if(shape.id==id)return &shape;return nullptr;}
bool vector_shape_bounds(const ps::vector_terrain::Shape& shape,double& l,double& t,double& r,double& b){try{auto region=ps::vector_terrain::coverage(shape,.25);bool found=false;for(const auto& ring:region.rings)for(auto p:ring){if(!found){l=r=p.x;t=b=p.y;found=true;}else{l=std::min(l,p.x);r=std::max(r,p.x);t=std::min(t,p.y);b=std::max(b,p.y);}}return found&&r-l>1e-6&&b-t>1e-6;}catch(...){return false;}}
extern "C" bool bsl_shell_vector_selection_bounds(double* left,double* top,double* right,double* bottom){
 if(!left||!top||!right||!bottom||!vector_authoring)return false;bool found=false;
 for(int token:vector_multi){auto id=vector_authoring->identity(token);const auto& shapes=vector_authoring->draft().current().shapes;auto shape=std::find_if(shapes.begin(),shapes.end(),[&](const auto& value){return value.id==id;});if(shape==shapes.end())continue;double l,t,r,b;if(!vector_shape_bounds(*shape,l,t,r,b))continue;auto offset=vector_projected_offset(*shape);l+=offset.x;r+=offset.x;t+=offset.y;b+=offset.y;if(!found){*left=l;*top=t;*right=r;*bottom=b;found=true;}else{*left=std::min(*left,l);*top=std::min(*top,t);*right=std::max(*right,r);*bottom=std::max(*bottom,b);}}
 return found;
}
bool vector_shape_frame(const ps::vector_terrain::Shape& shape,std::array<ps::vector_terrain::Point,4>& frame){if(shape.frame.size()==4){for(int i=0;i<4;i++)frame[i]=vector_to_world(shape.transform,shape.frame[i]);return true;}double l=0,t=0,r=0,b=0;if(!vector_shape_bounds(shape,l,t,r,b))return false;frame={ps::vector_terrain::Point{l,t},{r,t},{r,b},{l,b}};return true;}
ps::vector_terrain::Point vector_quad_point(const std::array<ps::vector_terrain::Point,4>& q,double u,double v){return {(1-u)*(1-v)*q[0].x+u*(1-v)*q[1].x+u*v*q[2].x+(1-u)*v*q[3].x,(1-u)*(1-v)*q[0].y+u*(1-v)*q[1].y+u*v*q[2].y+(1-u)*v*q[3].y};}
bool vector_quad_uv(const std::array<ps::vector_terrain::Point,4>& q,ps::vector_terrain::Point p,double& u,double& v){u=v=.5;for(int n=0;n<24;n++){auto p0=vector_quad_point(q,u,v);double ex=p0.x-p.x,ey=p0.y-p.y;if(std::hypot(ex,ey)<1e-5)return true;double ux=(1-v)*(q[1].x-q[0].x)+v*(q[2].x-q[3].x),uy=(1-v)*(q[1].y-q[0].y)+v*(q[2].y-q[3].y),vx=(1-u)*(q[3].x-q[0].x)+u*(q[2].x-q[1].x),vy=(1-u)*(q[3].y-q[0].y)+u*(q[2].y-q[1].y),det=ux*vy-uy*vx;if(std::abs(det)<1e-8)return false;u-=(ex*vy-ey*vx)/det;v-=(ux*ey-uy*ex)/det;if(!std::isfinite(u)||!std::isfinite(v))return false;}return false;}
bool vector_quad_valid(const std::array<ps::vector_terrain::Point,4>& q){double sign=0;for(int i=0;i<4;i++){auto a=q[i],b=q[(i+1)%4],c=q[(i+2)%4];double cross=(b.x-a.x)*(c.y-b.y)-(b.y-a.y)*(c.x-b.x);if(std::abs(cross)<1e-5||sign*cross<0)return false;sign=cross;}return true;}
/* Snap the visible handle, then remove the display-only depth offset. Grid-off retains pixel-delta behavior. Signed: Snap. */
ps::vector_terrain::Point vector_drag_target(ps::vector_terrain::Point start,double dx,double dy,ps::vector_terrain::Point shift,int grid){
 if(std::abs(dx)<1e-8&&std::abs(dy)<1e-8)return start;
 if(grid<=1)return {start.x+std::round(dx),start.y+std::round(dy)};
 return {std::round((start.x+dx+shift.x)/grid)*grid-shift.x,std::round((start.y+dy+shift.y)/grid)*grid-shift.y};
}
bool vector_node_begin(double x,double y,double radius,int grid){
 vector_node_drag={};auto* shape=vector_selected_shape();if(!vector_nodes_enabled||!shape||!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(radius)||radius<=0)return false;auto shift=vector_projected_offset(*shape);x-=shift.x;y-=shift.y;double best=radius*radius;bool found=false;int part=0;std::string contour_id,node_id;ps::vector_terrain::Point start;
 auto consider=[&](const auto& contour,const auto& node,int candidate,ps::vector_terrain::Point local){auto world=vector_to_world(shape->transform,local);double dx=x-world.x,dy=y-world.y,d=dx*dx+dy*dy;if(d<=best){found=true;best=d;part=candidate;contour_id=contour.id;node_id=node.id;start=world;}};
 for(const auto& contour:shape->contours)for(const auto& node:contour.nodes){if(node.curve){consider(contour,node,1,{node.position.x+node.in.x,node.position.y+node.in.y});consider(contour,node,2,{node.position.x+node.out.x,node.position.y+node.out.y});}consider(contour,node,0,node.position);}
 if(!found)return false;vector_node_shape=shape->id;vector_node_contour=contour_id;vector_node_id=node_id;vector_node_drag.active=true;vector_node_drag.part=part;vector_node_drag.grid=std::max(1,grid);vector_node_drag.revision=vector_authoring->revision();vector_node_drag.x=x;vector_node_drag.y=y;vector_node_drag.start=vector_node_drag.target=start;return true;
}
int vector_node_update(double x,double y,bool held){
 if(!vector_node_drag.active)return 0;auto* selected=vector_selected_shape();if(!selected)return 0;auto shift=vector_projected_offset(*selected);x-=shift.x;y-=shift.y;try{if(!vector_authoring||!std::isfinite(x)||!std::isfinite(y)||vector_node_drag.revision!=vector_authoring->revision())throw std::runtime_error("Vector terrain changed during point drag; edit cancelled");vector_node_drag.target=vector_drag_target(vector_node_drag.start,x-vector_node_drag.x,y-vector_node_drag.y,shift,vector_node_drag.grid);if(held)return 0;auto edit=vector_node_drag;vector_node_drag={};if(edit.target.x==edit.start.x&&edit.target.y==edit.start.y)return 0;bool changed=edit.part==0?vector_authoring->move_node(vector_node_shape,vector_node_contour,vector_node_id,edit.target):vector_authoring->move_handle(vector_node_shape,vector_node_contour,vector_node_id,edit.part==1,edit.target);if(changed)bsl_shell_note("terrain",vector_authoring->draft().valid()?"Point updated. Undo is available.":"Invalid contour retained as a draft; fix it or undo before saving.",vector_authoring->draft().valid()?0:1);return changed?1:0;}catch(const std::exception& e){vector_node_drag={};bsl_shell_note("terrain",e.what(),2);return -1;}
}
void draw_vector_nodes(float cx,float cy){
 auto* source=vector_selected_shape();if(!source||!vector_nodes_enabled)return;auto shift=vector_projected_offset(*source);try{
  bool changed=vector_node_cache.revision!=vector_authoring->revision()||vector_node_cache.selected!=vector_selected||vector_node_cache.dragging!=vector_node_drag.active;
  if(vector_node_drag.active)changed=changed||vector_node_cache.part!=vector_node_drag.part||vector_node_cache.contour!=vector_node_contour||vector_node_cache.node!=vector_node_id||vector_node_cache.target.x!=vector_node_drag.target.x||vector_node_cache.target.y!=vector_node_drag.target.y;
  if(changed){VectorNodeCache next;next.revision=vector_authoring->revision();next.selected=vector_selected;next.dragging=vector_node_drag.active;next.part=vector_node_drag.part;next.contour=vector_node_contour;next.node=vector_node_id;next.target=vector_node_drag.target;next.shape=*source;if(vector_node_drag.active&&next.shape.id==vector_node_shape)for(auto& contour:next.shape.contours)if(contour.id==vector_node_contour)for(auto& node:contour.nodes)if(node.id==vector_node_id){auto local=vector_to_local(next.shape.transform,vector_node_drag.target);if(vector_node_drag.part==0)node.position=local;else{ps::vector_terrain::Point relative{local.x-node.position.x,local.y-node.position.y};if(vector_node_drag.part==1)node.in=relative;else node.out=relative;}}for(const auto& contour:next.shape.contours)next.paths.push_back(ps::vector_terrain::flatten(contour,next.shape.transform,.25));vector_node_cache=std::move(next);}
  const auto& shape=vector_node_cache.shape;auto size=video_get_screen_size();float dx=cx-size.x*.5f-float(shift.x),dy=cy-size.y*.5f-float(shift.y);struct RestoreHold {bool held=al_is_bitmap_drawing_held();RestoreHold(){if(held)al_hold_bitmap_drawing(false);}~RestoreHold(){if(held)al_hold_bitmap_drawing(true);}} restore_hold;auto outline=vector_authoring->draft().valid()?al_map_rgb(80,230,240):al_map_rgb(255,100,100),point=al_map_rgb(255,215,80),handle=al_map_rgb(170,200,255);for(size_t ci=0;ci<shape.contours.size();++ci){const auto& contour=shape.contours[ci];const auto& path=vector_node_cache.paths[ci];for(size_t i=1;i<path.size();++i)al_draw_line(float(path[i-1].x-dx),float(path[i-1].y-dy),float(path[i].x-dx),float(path[i].y-dy),outline,2.f);if(contour.closed&&path.size()>1)al_draw_line(float(path.back().x-dx),float(path.back().y-dy),float(path.front().x-dx),float(path.front().y-dy),outline,2.f);for(const auto& node:contour.nodes){auto a=vector_to_world(shape.transform,node.position);if(node.curve)for(auto offset:{node.in,node.out}){auto b=vector_to_world(shape.transform,{node.position.x+offset.x,node.position.y+offset.y});al_draw_line(float(a.x-dx),float(a.y-dy),float(b.x-dx),float(b.y-dy),handle,1.f);al_draw_filled_circle(float(b.x-dx),float(b.y-dy),3.f,handle);}auto point_color=(shape.id==vector_node_shape&&contour.id==vector_node_contour&&node.id==vector_node_id)?al_map_rgb(255,255,255):point;al_draw_filled_circle(float(a.x-dx),float(a.y-dy),4.f,point_color);}}
 }catch(const std::exception& e){bsl_shell_note("terrain",e.what(),2);}
}
void draw_vector_preview(float cx,float cy){
 if(!vector_authoring||!vector_pending||!tool)return;
 if(vector_template==6){if(vector_points.empty())return;auto size=video_get_screen_size();float dx=cx-size.x*.5f,dy=cy-size.y*.5f;bool held=al_is_bitmap_drawing_held();if(held)al_hold_bitmap_drawing(false);auto color=al_map_rgba(255,215,80,180);for(size_t i=1;i<vector_points.size();++i){auto a=vector_points[i-1],b=vector_points[i];al_draw_line(float(a.x-dx),float(a.y-dy),float(b.x-dx),float(b.y-dy),color,float(vector_path_width));}if(held)al_hold_bitmap_drawing(true);return;}
 if(vector_template==5){double ex=vector_cursor_x-vector_anchor_x,ey=vector_cursor_y-vector_anchor_y;if(std::hypot(ex,ey)<1e-9)return;try{auto contour=ps::vector_terrain::line_path("preview",{ex,ey},1.0,vector_line_mode,vector_line_curve);ps::vector_terrain::Transform transform;transform.position={vector_anchor_x,vector_anchor_y};auto points=ps::vector_terrain::flatten(contour,transform,.25);auto size=video_get_screen_size();float dx=cx-size.x*.5f,dy=cy-size.y*.5f;bool held=al_is_bitmap_drawing_held();if(held)al_hold_bitmap_drawing(false);auto color=al_map_rgba(255,215,80,180);for(size_t i=1;i<points.size();++i){auto a=points[i-1],b=points[i];al_draw_line(float(a.x-dx),float(a.y-dy),float(b.x-dx),float(b.y-dy),color,1.f);}if(held)al_hold_bitmap_drawing(true);}catch(const std::exception& e){bsl_shell_note("terrain",e.what(),2);}return;}
 if(vector_template==4){if(vector_points.empty())return;auto size=video_get_screen_size();float dx=cx-size.x*.5f,dy=cy-size.y*.5f;bool held=al_is_bitmap_drawing_held();if(held)al_hold_bitmap_drawing(false);auto color=vector_hole?al_map_rgb(255,120,100):al_map_rgb(255,215,80);for(size_t i=0;i<vector_points.size();++i){auto a=vector_points[i];al_draw_filled_circle(float(a.x-dx),float(a.y-dy),3.f,color);if(i){auto b=vector_points[i-1];al_draw_line(float(a.x-dx),float(a.y-dy),float(b.x-dx),float(b.y-dy),color,2.f);}}auto last=vector_points.back(),first=vector_points.front();al_draw_line(float(last.x-dx),float(last.y-dy),float(vector_cursor_x-dx),float(vector_cursor_y-dy),color,2.f);if(vector_points.size()>=2)al_draw_line(float(vector_cursor_x-dx),float(vector_cursor_y-dy),float(first.x-dx),float(first.y-dy),color,1.f);if(held)al_hold_bitmap_drawing(true);return;}
 double x,y,width,height;vector_primitive_bounds(vector_cursor_x,vector_cursor_y,x,y,width,height);if(width<1||height<1)return;try{auto shape=ps::vector_terrain::make_template(static_cast<ps::vector_terrain::Template>(vector_template),"preview","preview",width,height);shape.transform.position={x,y};auto points=ps::vector_terrain::flatten(shape.contours.front(),shape.transform,.25);auto size=video_get_screen_size();float dx=cx-size.x*.5f,dy=cy-size.y*.5f;bool held=al_is_bitmap_drawing_held();if(held)al_hold_bitmap_drawing(false);auto color=vector_hole?al_map_rgb(255,120,100):al_map_rgb(255,215,80);for(size_t i=0;i<points.size();++i){auto a=points[i],b=points[(i+1)%points.size()];al_draw_line(float(a.x-dx),float(a.y-dy),float(b.x-dx),float(b.y-dy),color,2.f);}if(held)al_hold_bitmap_drawing(true);}catch(const std::exception& e){bsl_shell_note("terrain",e.what(),2);}
}
void draw_vector_selection(float cx,float cy){
 if(!vector_authoring||!vector_selected)return;BslShellState state{};bsl_shell_snapshot(&state);if(state.selection||state.selected_shape!=vector_selected||state.tool!=0)return;auto id=vector_authoring->identity(vector_selected);const auto& shapes=vector_authoring->draft().published().shapes;auto shape=std::find_if(shapes.begin(),shapes.end(),[&](const auto& s){return s.id==id;});if(shape==shapes.end())return;
 if(vector_outline_revision!=vector_authoring->revision()||vector_outline_selected!=vector_selected){try{vector_outline=ps::vector_terrain::coverage(*shape,.25);vector_outline_revision=vector_authoring->revision();vector_outline_selected=vector_selected;}catch(const std::exception& e){bsl_shell_note("terrain",e.what(),2);return;}}
 auto size=video_get_screen_size();auto shift=vector_projected_offset(*shape);float dx=cx-size.x*.5f-float(shift.x),dy=cy-size.y*.5f-float(shift.y);double ox=vector_move.active?vector_move.dx:0,oy=vector_move.active?vector_move.dy:0;double group_x=0,group_y=0;if(bsl_shell_group_drag_preview(&group_x,&group_y)){ox=group_x;oy=group_y;}bool held=al_is_bitmap_drawing_held();if(held)al_hold_bitmap_drawing(false);auto color=al_map_rgb(80,230,240);for(const auto& ring:vector_outline.rings)for(size_t i=0;i<ring.size();++i){auto a=ring[i],b=ring[(i+1)%ring.size()];al_draw_line(float(a.x+ox-dx),float(a.y+oy-dy),float(b.x+ox-dx),float(b.y+oy-dy),color,2.f);}if(vector_multi.size()>1)for(int token:vector_multi){if(token==vector_selected)continue;auto other=vector_authoring->identity(token);for(const auto& item:shapes)if(item.id==other){try{auto outline=ps::vector_terrain::coverage(item,.25);auto other_shift=vector_projected_offset(item);double adjust_x=other_shift.x-shift.x,adjust_y=other_shift.y-shift.y;for(const auto& ring:outline.rings)for(size_t i=0;i<ring.size();++i){auto a=ring[i],b=ring[(i+1)%ring.size()];al_draw_line(float(a.x+ox+adjust_x-dx),float(a.y+oy+adjust_y-dy),float(b.x+ox+adjust_x-dx),float(b.y+oy+adjust_y-dy),color,2.f);}}catch(...){}break;}}if(held)al_hold_bitmap_drawing(true);
}
}
extern "C" void bsl_cell_overlay(float cx,float cy){
 if(vector_authoring){if(vector_nodes_enabled)draw_vector_nodes(cx,cy);else draw_vector_selection(cx,cy);if(vector_affine_enabled&&!vector_nodes_enabled&&vector_multi.size()<=1){auto shape=vector_selected_shape();std::array<ps::vector_terrain::Point,4> frame;if(shape&&vector_shape_frame(*shape,frame)){auto shift=vector_projected_offset(*shape);if(vector_affine.active){frame=vector_affine.frame;frame[vector_affine.corner].x+=vector_affine.dx;frame[vector_affine.corner].y+=vector_affine.dy;}auto size=video_get_screen_size();float dx=cx-size.x*.5f,dy=cy-size.y*.5f;bool held=al_is_bitmap_drawing_held();if(held)al_hold_bitmap_drawing(false);auto color=al_map_rgb(255,215,80);for(auto& point:frame){point.x+=shift.x;point.y+=shift.y;}for(int i=0;i<4;i++){auto a=frame[i],b=frame[(i+1)%4];al_draw_line(float(a.x-dx),float(a.y-dy),float(b.x-dx),float(b.y-dy),color,1);al_draw_filled_rectangle(float(a.x-dx)-3,float(a.y-dy)-3,float(a.x-dx)+3,float(a.y-dy)+3,color);}if(held)al_hold_bitmap_drawing(true);}}draw_vector_preview(cx,cy);return;}
 if(!active)return;
 float dx=cx-video_get_screen_size().x*.5f,dy=cy-video_get_screen_size().y*.5f;

  image_line(origin-static_cast<int>(dx),0,origin-static_cast<int>(dx),video_get_screen_size().y,color_rgb(100,100,170));
  image_line(0,origin-static_cast<int>(dy),video_get_screen_size().x,origin-static_cast<int>(dy),color_rgb(100,100,170));
  draw_shape_selection(dx,dy);
  draw_preview(dx,dy);
  if(tool&&!bsl_shell_block_editor()){int x=origin+static_cast<int>(std::floor(cursorx/brush))*brush-static_cast<int>(dx),y=origin+static_cast<int>(std::floor(cursory/brush))*brush-static_cast<int>(dy);image_rect(x,y,x+brush,y+brush,color_rgb(255,205,90));}
  /* Unified shell owns controls and status. */
}

#include "../editor_shell/terrain_adapter.inc"

extern "C" int ps_vector_depth_authoring_check(char* error,unsigned capacity){
 if(!ps_lab_automatic()||!vector_authoring)return -1;
 int checks=0;
 const auto before=vector_authoring->saveable();
 const int prior_selection=vector_selected;
 int edits=0;
 auto check=[&](bool condition,const char* why){if(!condition)throw std::runtime_error(why);++checks;};
 auto restore=[&]{while(edits>0){if(!vector_authoring->undo())throw std::runtime_error("Could not undo the depth fixture");--edits;}};
 auto apply=[&](const char* command,double value){
  auto revision=vector_authoring->revision();
  bsl_shell_terrain_command(command,value);
  if(vector_authoring->revision()!=revision)++edits;
 };
 try{
  BslTerrainDepthState probe{};
  check(bsl_shell_terrain_depth_state(&probe)&&probe.pixels==54,"Level depth did not reach the inspector");
  apply("depth.pixels",72);
  apply("depth.parallax_x",.3);
  apply("depth.angle",-142);
  const auto& authored=vector_authoring->draft().current();
  check(authored.shared_depth&&authored.shared_depth->pixels==72&&authored.shared_depth->angle_degrees==-142&&
        authored.shared_depth->parallax.x==.3,"Inspector edits did not update shared projection values");
  auto saved=ps::vector_terrain::decode(vector_authoring->saveable());
  check(saved.shared_depth&&saved.shared_depth->pixels==72&&saved.shapes.front().visual_depth.pixels==0,
        "Level projection did not round-trip without per-shape definitions");
  vector_selected=vector_authoring->token(saved.shapes.front().id);
  apply("depth.participates",0);
  check(bsl_shell_terrain_depth_state(&probe)&&probe.selected,"Selected shape did not reach the depth inspector");
  check(!probe.participating&&!vector_authoring->draft().current().shapes.front().depth_enabled&&
        vector_authoring->draft().current().shapes[1].depth_enabled,"Depth participation did not isolate the selected shape");
  int preset=0;
  while(const char* label=bsl_shell_depth_preset_name(preset)){
   if(std::strstr(label,"Lab depth preset"))break;
   ++preset;
  }
  check(bsl_shell_depth_preset_name(preset)!=nullptr,"Optional database depth preset unavailable");
  apply("depth.preset",preset);
  check(bsl_shell_terrain_depth_state(&probe)&&probe.pixels==42&&probe.angle==-120&&probe.parallax_x==.25&&
        probe.origin_x==4096&&!probe.participating,"Preset did not copy settings while preserving local placement state");
  restore();
  check(vector_authoring->saveable()==before,"Depth commands did not undo to the starting document");
  vector_selected=prior_selection;
  return checks;
 }catch(const std::exception& e){
  vector_selected=prior_selection;
  try{restore();}catch(...){}
  if(error&&capacity)std::snprintf(error,capacity,"%s",e.what());
  return -1;
 }
}

extern "C" int ps_vector_editor_check(char* error,unsigned capacity){
 int checks=0;try{
  auto check=[&](bool ok,const char* why){if(!ok)throw std::runtime_error(why);++checks;};check(ps_lab_automatic()&&bool(vector_authoring)&&bool(ps_vector_scene_world()),"Vector course was not loaded in a disposable lab");check(editorcmd_vector_point_check(),"Modifier-aware editor click routing failed");auto original_count=vector_authoring->draft().current().shapes.size();previous_buttons=0;keys.fill(false);vector_pending=false;vector_points.clear();vector_template=1;vector_hole=false;vector_fill=true;vector_collision=true;vector_width=8;
  auto tick=[&](float x,float y,unsigned buttons){TerrainInput input;input.buttons=buttons;vector_primitive_input(x,y,1,input);};auto click=[&](float x,float y){tick(x,y,1);tick(x,y,0);};
  auto drag=[&](float x,float y,float end_x,float end_y){tick(x,y,1);tick(end_x,end_y,1);tick(end_x,end_y,0);};
  click(4200,4000);check(!vector_pending&&vector_authoring->draft().current().shapes.size()==original_count,"Click left a pending rectangle");
  tick(4200,4000,1);check(vector_pending,"Rectangle start was not recorded");
  tick(4264,4064,1);check(vector_authoring->draft().current().shapes.size()==original_count,"Preview committed before release");
  tick(4264,4064,0);check(!vector_pending&&vector_authoring->draft().current().shapes.size()==original_count+1&&vector_authoring->dirty(),"Rectangle creation failed");auto created=vector_authoring->identity(vector_selected);check(!created.empty()&&vector_pick(4204,4004),"Created shape could not be picked");int prior_selection=vector_selected;double probed_z=0;int probed_priority=0;check(bsl_shell_terrain_probe(4204,4004,&probed_z,&probed_priority)&&vector_selected==prior_selection&&std::isfinite(probed_z),"Terrain layer probe changed selection or missed the shape");
  auto selection_baseline=vector_authoring->saveable();check(vector_authoring->add(ps::vector_terrain::Template::Rectangle,"multi-fixture","material:stone",4320,4032,32,32,true,8,false),"Selection fixture failed");check(bsl_shell_vector_select_rect(4190,3990,4340,4070)==2&&vector_multi.size()==2,"Marquee did not select both shapes");BslShellState mixed{};mixed.tool=0;bsl_shell_terrain_snapshot(&mixed);check(mixed.vector_selection_count==2&&mixed.vector_mixed_collision,"Mixed collision was not reported");auto group_before=vector_authoring->saveable();vector_move_begin(4320,4032,1);check(vector_move_update(4328,4040,false)==1&&vector_authoring->saveable()!=group_before,"Multi-shape drag failed");bsl_shell_terrain_command("undo",0);check(vector_authoring->saveable()==group_before,"Multi-shape drag did not undo atomically");bsl_shell_terrain_command("vector.group.collision",0);mixed={};mixed.tool=0;bsl_shell_terrain_snapshot(&mixed);check(!mixed.vector_mixed_collision&&!mixed.vector_collision,"Group collision change failed");bsl_shell_terrain_command("undo",0);check(vector_authoring->saveable()==group_before,"Group edit did not undo atomically");bsl_shell_terrain_command("undo",0);check(vector_authoring->saveable()==selection_baseline,"Selection fixture cleanup failed");check(bsl_shell_terrain_select(vector_authoring->token(created)),"Could not reselect fixture");bsl_shell_terrain_command("vector.affine",1);check(bsl_shell_vector_affine_begin(4200,4000,5,1),"Affine handle hit test failed");check(bsl_shell_vector_affine_update(4208,4004,false)==1&&vector_authoring->saveable()!=selection_baseline,"Deformation failed");{const auto& shape=vector_authoring->draft().current().shapes.back();check(shape.frame.size()==4,"Deformation frame was not retained");auto a=vector_to_world(shape.transform,shape.frame[0]),b=vector_to_world(shape.transform,shape.frame[1]),c=vector_to_world(shape.transform,shape.frame[2]),d=vector_to_world(shape.transform,shape.frame[3]);check(std::hypot(a.x-4208,a.y-4004)<.001&&std::hypot(b.x-4264,b.y-4000)<.001&&std::hypot(c.x-4264,c.y-4064)<.001&&std::hypot(d.x-4200,d.y-4064)<.001,"Deformation moved an undragged frame corner");auto decoded=ps::vector_terrain::decode(vector_authoring->saveable());check(decoded.shapes.back().frame.size()==4,"Deformation frame did not survive serialization");}auto first_deformation=vector_authoring->saveable();check(bsl_shell_vector_affine_begin(4264,4000,5,1)&&bsl_shell_vector_affine_update(4270,4003,false)==1,"Second frame deformation failed");{const auto& shape=vector_authoring->draft().current().shapes.back();auto a=vector_to_world(shape.transform,shape.frame[0]);check(std::hypot(a.x-4208,a.y-4004)<.001,"Second deformation reset the previous frame");}bsl_shell_terrain_command("undo",0);check(vector_authoring->saveable()==first_deformation,"Second deformation undo failed");bsl_shell_terrain_command("undo",0);check(vector_authoring->saveable()==selection_baseline,"Affine undo did not restore geometry");bsl_shell_terrain_command("vector.affine",0);
  auto point_before=vector_authoring->saveable();check(bsl_shell_vector_insert_at(4232,3996)==2&&vector_authoring->draft().current().shapes.back().contours.front().nodes.size()==5,"Cursor point insertion failed");check(bsl_shell_vector_remove_at(4232,3996,5)==2&&vector_authoring->saveable()==point_before,"Cursor point removal failed");bsl_shell_terrain_command("undo",0);bsl_shell_terrain_command("undo",0);check(vector_authoring->saveable()==point_before,"Point gestures did not undo atomically");
  int property_token=vector_selected;auto property_original=vector_authoring->draft().current().shapes.back();check(bsl_shell_vector_rename(property_token,"Test floor")&&vector_authoring->draft().current().shapes.back().name=="Test floor","Vector inspector rename failed");bsl_shell_terrain_command("vector.rotation",15);bsl_shell_terrain_command("vector.scale_x",1.25);check(vector_authoring->draft().current().shapes.back().transform.rotation==15&&vector_authoring->draft().current().shapes.back().transform.scale_x==1.25,"Vector inspector transform failed");bsl_shell_terrain_command("undo",0);bsl_shell_terrain_command("undo",0);bsl_shell_terrain_command("undo",0);check(vector_authoring->draft().current().shapes.back().name==property_original.name&&vector_authoring->draft().current().shapes.back().transform.rotation==property_original.transform.rotation&&vector_authoring->draft().current().shapes.back().transform.scale_x==property_original.transform.scale_x,"Vector inspector property undo failed");
  bsl_shell_terrain_command("vector.route",2);bsl_shell_terrain_command("vector.z",.75);check(vector_authoring->draft().current().shapes.back().route==2&&vector_authoring->draft().current().shapes.back().z==.75,"Vector route/order inspector failed");bsl_shell_terrain_command("undo",0);bsl_shell_terrain_command("undo",0);check(vector_authoring->draft().current().shapes.back().route==property_original.route&&vector_authoring->draft().current().shapes.back().z==property_original.z,"Vector route/order undo failed");
  vector_hole=true;vector_template=3;drag(4216,4016,4248,4048);auto shaped=vector_authoring->draft().current().shapes.back();check(!vector_pending&&shaped.contours.size()==2&&shaped.contours.back().hole,"Hole placement failed");
  auto before_cut=vector_authoring->saveable();bsl_shell_terrain_command("vector.hole",2);bsl_shell_terrain_command("vector.template",1);drag(4192,4010,4208,4030);check(!vector_pending&&vector_authoring->saveable()!=before_cut,"Boundary carve through editor tools failed");bsl_shell_terrain_command("undo",0);check(vector_authoring->saveable()==before_cut,"Boundary carve did not restore original shape");bsl_shell_terrain_command("vector.hole",3);drag(4250,4000,4280,4020);check(!vector_pending&&vector_authoring->saveable()!=before_cut,"Shape area addition through editor tools failed");bsl_shell_terrain_command("undo",0);check(vector_authoring->saveable()==before_cut,"Shape area addition undo failed");bsl_shell_terrain_command("vector.hole",0);
  auto knife_before=vector_authoring->saveable();auto knife_count=vector_authoring->draft().current().shapes.size();int knife_id=vector_selected;auto knife_revision=vector_authoring->revision();check(bsl_shell_vector_knife(knife_id,knife_revision,4190,4032,4274,4032)&&vector_authoring->draft().current().shapes.size()==knife_count+1,"Knife did not split holed shape");bsl_shell_terrain_command("undo",0);check(vector_authoring->saveable()==knife_before,"Knife undo did not restore original shape");
  vector_move_begin(4204,4004,1);check(vector_move.active&&vector_move_update(4212,4004,true)==0&&vector_move_update(4212,4004,false)==1,"Shape drag failed");double moved=vector_authoring->draft().current().shapes.back().transform.position.x;bsl_shell_terrain_command("undo",0);check(vector_authoring->draft().current().shapes.back().transform.position.x==moved-8,"Shape drag undo failed");bsl_shell_terrain_command("redo",0);check(vector_authoring->draft().current().shapes.back().transform.position.x==moved,"Shape drag redo failed");
  vector_hole=false;vector_template=4;click(4400,3900);click(4450,3900);click(4425,3940);check(vector_points.size()==3&&vector_finish_polygon(),"Multipoint shape failed");check(vector_authoring->draft().current().shapes.back().contours.front().closed,"Multipoint contour was not closed");
  vector_template=5;vector_line_mode=1;vector_line_curve=.5;click(4400,3800);click(4480,3800);check(vector_authoring->draft().current().shapes.back().contours.front().closed,"Line shape is not closed");
  vector_template=6;tick(4400,3700,1);tick(4420,3710,1);tick(4440,3700,1);tick(4440,3700,0);check(!vector_pending&&vector_authoring->draft().current().shapes.back().contours.front().closed,"Freehand shape was not closed");
  auto sampled_id=vector_authoring->identity(vector_selected);auto pre_copy_count=vector_authoring->draft().current().shapes.size();bsl_shell_terrain_command("vector.duplicate",16);auto copy_id=vector_authoring->identity(vector_selected);check(!copy_id.empty()&&copy_id!=sampled_id&&vector_authoring->draft().current().shapes.size()==pre_copy_count+1&&vector_authoring->draft().current().shapes.back().contours.front().closed,"Freehand shape duplicate failed");bsl_shell_terrain_command("undo",0);check(vector_authoring->draft().current().shapes.size()==pre_copy_count,"Freehand duplicate undo failed");vector_selected=vector_authoring->token(sampled_id);
  auto delete_id=vector_authoring->identity(vector_selected);auto delete_count=vector_authoring->draft().current().shapes.size();bsl_shell_terrain_command("vector.delete",0);check(!vector_selected&&vector_authoring->draft().current().shapes.size()+1==delete_count,"Vector shape deletion failed");bsl_shell_terrain_command("undo",0);check(vector_authoring->draft().current().shapes.size()==delete_count&&vector_authoring->token(delete_id)>0,"Vector deletion undo failed");
  double old_x=0,old_y=0,new_x=0,new_y=0;int old_hp=0,new_hp=0;check(bsl_vector_test_actor_position(&old_x,&old_y,&old_hp),"Relocation test actor unavailable");check(vector_authoring->add(ps::vector_terrain::Template::Rectangle,"blocked-relocation","material:stone",old_x,old_y,2048,2048),"Blocked relocation fixture failed");check(!bsl_vector_actors_clear()&&bsl_vector_test_actor_position(&new_x,&new_y,&new_hp)&&new_x==old_x&&new_y==old_y&&new_hp==old_hp,"Blocked relocation changed the actor");check(vector_authoring->undo(),"Blocked relocation fixture cleanup failed");
  double spawn_x=0,spawn_y=0;check(bsl_vector_test_actor_spawn(&spawn_x,&spawn_y,false),"Original actor spawn unavailable");double fallback_x=old_x+1400,fallback_y=old_y;check(bsl_vector_test_actor_spawn(&fallback_x,&fallback_y,true),"Cannot set disposable spawn fixture");check(vector_authoring->add(ps::vector_terrain::Template::Rectangle,"fallback-relocation","material:stone",old_x,old_y,800,800),"Fallback relocation fixture failed");bool fallback_ok=bsl_vector_actors_clear()&&bsl_vector_test_actor_position(&new_x,&new_y,&new_hp)&&new_hp==old_hp&&std::abs(new_x-old_x)>600;check(bsl_vector_test_actor_spawn(&spawn_x,&spawn_y,true),"Cannot restore disposable spawn fixture");check(fallback_ok,"Actor spawn fallback did not relocate safely");check(vector_authoring->undo(),"Fallback relocation fixture cleanup failed");old_x=new_x;old_y=new_y;
  check(vector_authoring->add(ps::vector_terrain::Template::Rectangle,"relocation-fixture","material:stone",old_x,old_y,160,160),"Relocation terrain fixture failed");check(bsl_vector_actors_clear()&&bsl_vector_test_actor_position(&new_x,&new_y,&new_hp)&&new_hp==old_hp&&(new_x!=old_x||new_y!=old_y),"Actor was not relocated safely");check(vector_authoring->undo(),"Relocation fixture cleanup failed");
  check(vector_authoring->add(ps::vector_terrain::Template::Rectangle,"save-collision-probe","material:stone",6000,6000,64,64,true,8,true)&&vector_authoring->move("save-collision-probe",80,16)&&vector_authoring->set_collision("save-collision-probe",false),"Save/collision setup failed");check(bsl_shell_terrain_save(),"Save disabled collision failed");auto probe_document=ps::vector_terrain::read_document(std::filesystem::u8path(path));char probe_error[512]{};auto* probe_world=ps_vector_world_create(.25,probe_error,sizeof probe_error);check(probe_world&&ps_vector_world_publish(probe_world,probe_document.data(),probe_document.size(),probe_error,sizeof probe_error),"Reload disabled collision failed");size_t probe_index=0;PsVectorShapeInfo probe_info{};for(;probe_index<ps_vector_world_shape_count(probe_world);++probe_index){ps_vector_world_shape(probe_world,probe_index,&probe_info);if(std::string(probe_info.id)=="save-collision-probe")break;}check(probe_index<ps_vector_world_shape_count(probe_world)&&!probe_info.solid,"Reloaded collision switch was enabled");uint8_t probe_cells[PS_VECTOR_COLLISION_BYTES]{};check(ps_vector_world_collision(probe_world,probe_index,95,94,probe_cells,sizeof probe_cells,probe_error,sizeof probe_error)&&!probe_cells[0],"Disabled terrain produced collision after reload");uint8_t preview_cells[PS_VECTOR_COLLISION_BYTES]{};check(ps_vector_world_debug_collision(probe_world,probe_index,95,94,preview_cells,sizeof preview_cells,probe_error,sizeof probe_error)&&preview_cells[0]&&!probe_cells[0],"Non-solid debug preview changed or failed to show coverage");bool old_solid=bsl_shape_collision_debug_get(false),old_preview=bsl_shape_collision_debug_get(true);bsl_shape_collision_debug_set(false,true);bsl_shape_collision_debug_set(true,false);check(bsl_shape_collision_debug_get(false)&&!bsl_shape_collision_debug_get(true),"Collider toggles are not independent");bsl_shape_collision_debug_set(false,old_solid);bsl_shape_collision_debug_set(true,old_preview);ps_vector_world_destroy(probe_world);check(ps_vector_scene_replace_textured(probe_document.data(),probe_document.size(),vector_material_source.data(),vector_material_source.size(),65536,probe_error,sizeof probe_error),"Disabled terrain scene reload failed");bool actor_clear=false;check(bsl_vector_test_actor_clear(6080,6020,&actor_clear)&&actor_clear,"Actor was blocked by disabled terrain after reload");check(vector_authoring->set_collision("save-collision-probe",true)&&bsl_shell_terrain_save(),"Save enabled collision failed");probe_document=ps::vector_terrain::read_document(std::filesystem::u8path(path));probe_world=ps_vector_world_create(.25,probe_error,sizeof probe_error);check(probe_world&&ps_vector_world_publish(probe_world,probe_document.data(),probe_document.size(),probe_error,sizeof probe_error),"Reload enabled collision failed");check(ps_vector_world_collision(probe_world,probe_index,95,94,probe_cells,sizeof probe_cells,probe_error,sizeof probe_error)&&probe_cells[0],"Moved terrain collision missing after reload");ps_vector_world_destroy(probe_world);check(ps_vector_scene_replace_textured(probe_document.data(),probe_document.size(),vector_material_source.data(),vector_material_source.size(),65536,probe_error,sizeof probe_error),"Enabled terrain scene reload failed");check(bsl_vector_test_actor_clear(6080,6020,&actor_clear)&&!actor_clear,"Actor passed through enabled terrain after reload");
  auto* before_refresh=ps_vector_scene_world();char refresh_error[512]{};check(ps_vector_scene_refresh_textures(vector_material_source.data(),vector_material_source.size(),refresh_error,sizeof refresh_error)&&ps_vector_scene_world()==before_refresh,"Vector texture refresh changed geometry or failed");check(bsl_shell_terrain_preflight()&&bsl_shell_terrain_save()&&!vector_authoring->dirty(),"Vector editor save failed");auto saved=ps::vector_terrain::read_document(std::filesystem::u8path(path));check(ps::vector_terrain::decode(saved).shapes.size()==vector_authoring->draft().current().shapes.size()&&std::filesystem::exists(std::filesystem::u8path(path+".bak")),"Saved vector document or backup missing");
  check(vector_authoring->move(created,1,0),"Conflict fixture could not be edited");{std::ofstream external(std::filesystem::u8path(path),std::ios::binary|std::ios::app);external<<' ';if(!external)throw std::runtime_error("Conflict fixture write failed");}bool refused=!bsl_shell_terrain_preflight();{std::ofstream restore(std::filesystem::u8path(path),std::ios::binary|std::ios::trunc);restore<<saved;if(!restore)throw std::runtime_error("Conflict fixture restore failed");}check(refused&&vector_authoring->dirty(),"External edit did not block save");check(bsl_shell_terrain_save()&&!vector_authoring->dirty(),"Vector save did not recover after conflict");{ps::vector_terrain::AuthoringSession fixture(ps::vector_terrain::Document{},[](const auto&){});check(fixture.add_polygon("slope","material:stone",{{-368,-60},{256,52},{256,116},{-256,116}},true,8,true),"Slope fixture creation failed");auto source=fixture.saveable();char failure[512]{};auto* world=ps_vector_world_create(.25,failure,sizeof failure);check(world&&ps_vector_world_publish(world,source.data(),source.size(),failure,sizeof failure),"Slope fixture world failed");auto* region=ps_vector_obstacle_region_create(world,-6,-2,4,2,4096,failure,sizeof failure);check(region,"Slope fixture obstacles failed");auto* map=obstaclemap_create();ps_vector_obstacle_region_add(region,map);obstaclemap_build(map);char slope_report[512]{};int chunk_down=0,chunk_up=0,single_down=0,single_up=0,shift_down=0,shift_up=0;check(bsl_vector_compare_slope(map,0,&chunk_down,&chunk_up),"Chunk comparison did not land");{int old_flags=al_get_new_bitmap_flags();al_set_new_bitmap_flags(ALLEGRO_MEMORY_BITMAP);auto* image=image_create(704,320);al_set_new_bitmap_flags(old_flags);check(image,"Continuous slope image failed");auto* lock=al_lock_bitmap(IMAGE2BITMAP(image),ALLEGRO_PIXEL_FORMAT_ABGR_8888_LE,ALLEGRO_LOCK_WRITEONLY);check(lock,"Continuous slope image lock failed");std::array<uint8_t,PS_VECTOR_COLLISION_BYTES> cells{};for(int cy=-2;cy<=2;cy++)for(int cx=-6;cx<=4;cx++){check(ps_vector_world_collision(world,0,cx,cy,cells.data(),cells.size(),failure,sizeof failure),"Continuous slope sampling failed");for(int y=0;y<64;y++){auto* out=(uint8_t*)lock->data+(cy+2)*64*lock->pitch+y*lock->pitch+(cx+6)*64*4;for(int x=0;x<64;x++){uint8_t v=cells[(y/2)*32+x/2]?255:0;out[x*4]=v;out[x*4+1]=v;out[x*4+2]=v;out[x*4+3]=v;}}}al_unlock_bitmap(IMAGE2BITMAP(image));image_lock(image,"r");auto* mask=collisionmask_create(image,0,0,704,320,0);image_unlock(image);check(mask,"Continuous slope mask failed");auto* obstacle=bsl_cell_obstacle(mask,-384,-128,0);check(obstacle,"Continuous slope obstacle failed");auto* single=obstaclemap_create();obstaclemap_add(single,obstacle);obstaclemap_build(single);bool compared=bsl_vector_compare_slope(single,0,&single_down,&single_up);obstaclemap_destroy(single);obstacle_destroy(obstacle);collisionmask_destroy(mask);image_destroy(image);check(compared,"Continuous comparison did not land");}check(fixture.move("slope",32,0),"Shifted slope creation failed");auto shifted=fixture.saveable();check(ps_vector_world_publish(world,shifted.data(),shifted.size(),failure,sizeof failure),"Shifted slope publication failed");auto* shifted_region=ps_vector_obstacle_region_create(world,-6,-2,5,2,4096,failure,sizeof failure);check(shifted_region,"Shifted slope obstacles failed");auto* shifted_map=obstaclemap_create();ps_vector_obstacle_region_add(shifted_region,shifted_map);obstaclemap_build(shifted_map);bool compared=bsl_vector_compare_slope(shifted_map,32,&shift_down,&shift_up);obstaclemap_destroy(shifted_map);ps_vector_obstacle_region_destroy(shifted_region);check(compared,"Shifted slope comparison did not land");logfile_message("VECTOR SEAM COMPARISON chunked=%d/%d continuous=%d/%d shifted=%d/%d",chunk_down,chunk_up,single_down,single_up,shift_down,shift_up);bool stable=bsl_vector_test_slope_walk(map,slope_report,sizeof slope_report);logfile_message("VECTOR SLOPE: %s",slope_report);obstaclemap_destroy(map);ps_vector_obstacle_region_destroy(region);ps_vector_world_destroy(world);if(!stable)throw std::runtime_error(std::string("Vector slope walk unstable: ")+slope_report);++checks;}char group_error[512]{};check(bsl_shell_mixed_move_fixture(vector_authoring->token(created),group_error,sizeof group_error),*group_error?group_error:"Mixed terrain and object history failed");return checks;
 }catch(const std::exception& e){if(error&&capacity)snprintf(error,capacity,"%s",e.what());return -1;}
}
extern "C" bool bsl_shell_physics_body(const char* placement){uint64_t id=0;return lab.factory&&bsl_object_factory_lookup(lab.factory,placement,&id);}

extern "C" void ps_terrain_material_probe(const char* id,int x,int y,PsTerrainMaterialProbe* out){
 if(!out)return;*out={};if(!active||!id)return;int index=material_index(id);if(index<0)return;
 try{Texture temporary;const Texture* t=&textures[index];if(t->w==0){auto image=cell::load_material_images({cell_materials[index]},[](const std::string& path){auto* resolved=asset_read_path(path.c_str());return resolved?al_fopen(resolved,"rb"):nullptr;});temporary=std::move(image.front());t=&temporary;}int px=x-cell::Field::floor_div(x,t->w)*t->w,py=y-cell::Field::floor_div(y,t->h)*t->h;auto color=t->pixels[py*t->w+px];out->present=true;for(int i=0;i<3;++i)out->tint[i]=cell_materials[index].tint[i];out->rgba[0]=color.r;out->rgba[1]=color.g;out->rgba[2]=color.b;out->rgba[3]=color.a;}catch(...){*out={};}
}

extern "C" int ps_terrain_bevel_check(char* error,unsigned capacity){return ps_lab_automatic()?bevel_checks(error,capacity):-1;}
extern "C" int ps_terrain_lighting_check(char* error,unsigned capacity){return ps_lab_automatic()?terrain_lighting_checks(error,capacity):-1;}

namespace {
#include "catalog_checks.inc"
}
extern "C" int ps_material_catalog_check(char* error,unsigned capacity){return ps_lab_automatic()?catalog_checks(error,capacity):-1;}

namespace {
#include "line_checks.inc"
}
extern "C" int ps_terrain_line_check(char* error,unsigned capacity){return ps_lab_automatic()?line_checks(error,capacity):-1;}
