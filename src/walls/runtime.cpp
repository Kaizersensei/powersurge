// Fully staged visual/collision caches. Runtime never writes authored definitions. Signed: President.
#include "runtime.h"
#include "../vector_terrain/scene.h"
#include "runtime.hpp"
#include "../core/brightness_scope.hpp"
#include "../environment/canvas_effect.h"
#include "../authoring/world_records.hpp"
#include "../authoring/documents.hpp"
#include "../core/owned_png.h"
extern "C" {
#include "../core/asset.h"
#include "../core/video.h"
#include "../core/shader.h"
#include "../core/logfile.h"
#include "../scenes/level.h"
#include "../cell_terrain/c_api.h"
collisionmask_t* collisionmask_create_box(int,int);
}
#include <allegro5/allegro_primitives.h>
#include <map>
#include <memory>
#include <tuple>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace ps::walls {
namespace {
struct Atlas {image_t* image=nullptr;std::pair<uintmax_t,std::filesystem::file_time_type> identity;~Atlas(){if(image)image_destroy(image);}};
struct Solid {std::vector<collisionmask_t*> masks;std::vector<obstacle_t*> obstacles;~Solid(){for(auto* o:obstacles)obstacle_destroy(o);for(auto* m:masks)collisionmask_destroy(m);}};
#include "wall_mesh.inc"
struct Visual {std::shared_ptr<WallMesh> mesh;Wall definition;std::shared_ptr<Atlas> atlas;std::shared_ptr<const std::vector<Quad>> quads;std::shared_ptr<Solid> collision;std::string signature,visual_signature;};
struct State {std::vector<size_t> depth_passes;Layout layout;std::vector<Visual> visuals;unsigned pixels=0;};
std::unique_ptr<State> state;unsigned long long revision=0;std::string root,scene,last_error;
auto stamp(const std::filesystem::path& p){return std::make_pair(std::filesystem::file_size(p),std::filesystem::last_write_time(p));}
std::filesystem::path path(const std::filesystem::path& root,const std::string& name){require(source_path(name),"Wall asset must be a PNG below walls/ or images/walls/");auto at=root;
 for(auto check=root;!check.empty();){require(!std::filesystem::is_symlink(std::filesystem::symlink_status(check)),"Linked wall root refused");
#ifdef _WIN32
 auto attr=GetFileAttributesW(check.c_str());require(attr!=INVALID_FILE_ATTRIBUTES&&!(attr&FILE_ATTRIBUTE_REPARSE_POINT),"Linked/missing wall root refused");
#endif
 auto parent=check.parent_path();if(parent==check)break;check=parent;}
 for(auto& part:std::filesystem::u8path(name)){at/=part;require(!std::filesystem::is_symlink(std::filesystem::symlink_status(at)),"Linked wall asset refused");
#ifdef _WIN32
 auto attr=GetFileAttributesW(at.c_str());require(attr!=INVALID_FILE_ATTRIBUTES&&!(attr&FILE_ATTRIBUTE_REPARSE_POINT),"Linked/missing wall asset refused");
#endif
 }require(std::filesystem::is_regular_file(at),"Missing wall PNG: "+name);return at;}
std::shared_ptr<Atlas> load(const std::filesystem::path& p,unsigned budget,bool memory){auto before=stamp(p);auto* old=al_get_new_file_interface();al_set_standard_file_interface();auto* file=al_fopen(p.u8string().c_str(),"rb");al_set_new_file_interface(old);std::unique_ptr<ALLEGRO_FILE,decltype(&al_fclose)> owned(file,al_fclose);char error[512]="";auto out=std::make_shared<Atlas>();out->image=image_try_load_owned_png_file(file,budget,memory,error,sizeof error);require(out->image!=nullptr,error);require(stamp(p)==before,"Wall PNG changed during loading");out->identity=before;return out;}
std::string signature(const Wall& w){Json j={{"rect",{w.rect.x,w.rect.y,w.rect.w,w.rect.h}},{"solid",w.solid},{"route",w.route},{"holes",Json::array()}};for(auto& h:w.holes)j["holes"].push_back({h.rect.x,h.rect.y,h.rect.w,h.rect.h});return j.dump();}
std::string visual_signature(const Wall& w,int width,int height){
 Json j={{"source",w.source},{"image",{width,height}},{"rect",{w.rect.x,w.rect.y,w.rect.w,w.rect.h}},{"margins",{w.left,w.top,w.right,w.bottom}},{"tile_center",w.tile_center},{"tile_edges",w.tile_edges},{"cells",Json::array()},{"holes",Json::array()}};
 for(const auto& c:w.cells)j["cells"].push_back({c.x,c.y,c.w,c.h});
 for(const auto& h:w.holes)j["holes"].push_back({h.rect.x,h.rect.y,h.rect.w,h.rect.h});
 return j.dump();
}
struct DrawHold {bool held=al_is_bitmap_drawing_held();DrawHold(){if(held)al_hold_bitmap_drawing(false);}~DrawHold(){if(held)al_hold_bitmap_drawing(true);}};
std::unique_ptr<State> stage(const Layout& layout){validate_collision_work(layout);require(!al_is_bitmap_drawing_held(),"Wall staging requires idle update boundary");auto out=std::make_unique<State>();out->layout=layout;std::map<std::string,std::shared_ptr<Atlas>> images;std::map<std::string,std::pair<uintmax_t,std::filesystem::file_time_type>> identities;size_t quads=0,pieces=0;
 for(auto& w:layout.walls){Visual v;v.definition=w;auto found=images.find(w.source);auto file=path(std::filesystem::u8path(root),w.source);identities.emplace(w.source,stamp(file));if(found==images.end()){
  if(state)for(const auto& previous:state->visuals)if(previous.definition.source==w.source&&previous.atlas->identity==identities.at(w.source)){v.atlas=previous.atlas;break;}
  if(!v.atlas){require(out->pixels<16*1024*1024,"Wall atlas budget exceeded");v.atlas=load(file,16*1024*1024-out->pixels,false);}
  out->pixels+=image_width(v.atlas->image)*image_height(v.atlas->image);require(out->pixels<=16*1024*1024,"Wall atlas budget exceeded");images.emplace(w.source,v.atlas);
 }else v.atlas=found->second;
 v.visual_signature=visual_signature(w,image_width(v.atlas->image),image_height(v.atlas->image));
  if(state)for(const auto& previous:state->visuals)if(previous.definition.id==w.id&&previous.visual_signature==v.visual_signature){v.quads=previous.quads;
   if(previous.definition.depth_enabled==w.depth_enabled&&previous.definition.brightness==w.brightness&&previous.definition.opacity==w.opacity)
    v.mesh=previous.mesh;
   break;}
  if(!v.quads)v.quads=std::make_shared<const std::vector<Quad>>(geometry(w,image_width(v.atlas->image),image_height(v.atlas->image)));
  quads+=v.quads->size();require(quads<=65536,"Total wall quad budget exceeded");v.signature=signature(w);if(w.solid){if(state)for(auto& previous:state->visuals)if(previous.definition.id==w.id&&previous.signature==v.signature){v.collision=previous.collision;break;}if(!v.collision){v.collision=std::make_shared<Solid>();for(auto a:ps::walls::pieces(w))for(int y=0;y<a.h;y+=256)for(int x=0;x<a.w;x+=256){require(++pieces<=4096,"Wall collision piece budget exceeded");auto* mask=collisionmask_create_box(std::min(256,a.w-x),std::min(256,a.h-y));require(mask!=nullptr,"Wall collision allocation failed");v.collision->masks.push_back(mask);auto* obstacle=bsl_cell_obstacle(mask,w.rect.x+a.x+x,w.rect.y+a.y+y,w.route);require(obstacle!=nullptr,"Wall obstacle allocation failed");v.collision->obstacles.push_back(obstacle);}}}out->visuals.push_back(std::move(v));}
 std::stable_sort(out->visuals.begin(),out->visuals.end(),[](const auto& a,const auto& b){return a.definition.z<b.definition.z;});
 for(auto& item:identities)require(stamp(path(std::filesystem::u8path(root),item.first))==item.second,"Wall source changed during staging");
 for(size_t i=0;i<out->visuals.size();++i)
  if(out->visuals[i].definition.depth_enabled)out->depth_passes.push_back(i);
 return out;}
}
std::filesystem::path checked_source(const std::filesystem::path& root,const std::string& name){return path(root,name);}
void validate_sources(const std::filesystem::path& root,const Layout& layout){validate_collision_work(layout);std::map<std::string,std::shared_ptr<Atlas>> images;unsigned pixels=0;size_t quads=0;for(auto& w:layout.walls){auto at=images.find(w.source);if(at==images.end()){require(pixels<16*1024*1024,"Wall validation atlas budget exceeded");auto image=load(path(root,w.source),16*1024*1024-pixels,true);pixels+=image_width(image->image)*image_height(image->image);at=images.emplace(w.source,image).first;}quads+=geometry(w,image_width(at->second->image),image_height(at->second->image)).size();require(quads<=65536,"Total wall quad budget exceeded");}}
void preview(const Json& document,unsigned long long expected,const std::function<void()>& before_commit){require(revision==expected,"Wall level/revision changed; request preview again");auto* game=asset_gamedir();require(game&&std::filesystem::canonical(std::filesystem::u8path(game)).u8string()==root&&scene==level_file(),"Wall preview project or level changed");auto layout=decode(document);auto next=stage(layout);if(before_commit)before_commit();auto* map=const_cast<obstaclemap_t*>(level_obstaclemap());if(map)obstaclemap_clear(map);state.swap(next);++revision;level_set_obstaclemap_dirty();}
static std::string loaded;
const std::string& loaded_document(){return loaded;}
const Layout& current(){static const Layout empty;return state?state->layout:empty;}
}
extern "C" unsigned long long ps_walls_revision(){return ps::walls::revision;}
extern "C" unsigned ps_walls_count(){return unsigned(ps::walls::current().walls.size());}
extern "C" bool ps_walls_begin(const char* level){using namespace ps;ps_walls_end();walls::scene=level?level:"";walls::last_error.clear();try{walls::root=std::filesystem::canonical(std::filesystem::u8path(asset_gamedir())).u8string();auto& world=authoring::world_snapshot();auto* found=world.levels.by_scene(level?level:"");if(found){
 // Graphite. Reload the persisted layout and stage visual and collision data together.
 auto saved=authoring::saved_wall_layout(std::filesystem::u8path(walls::root),found->id,found->scene);
 if(!saved.is_null())walls::state=walls::stage(walls::decode(saved));
 else saved=walls::Json{{"version",1},{"instances",walls::Json::array()}};
 walls::loaded=saved.dump();
}}catch(const std::exception& e){walls::last_error=e.what();logfile_message("Wall layout refused; level cannot start: %s",e.what());return false;}return true;}
extern "C" const char* ps_walls_error(){return ps::walls::last_error.c_str();}
extern "C" void ps_walls_end(){ps::walls::state.reset();ps::walls::loaded.clear();ps::walls::root.clear();ps::walls::scene.clear();++ps::walls::revision;}
extern "C" void ps_walls_obstacles(obstaclemap_t* map){if(!ps::walls::state)return;for(auto& v:ps::walls::state->visuals)if(v.collision)for(auto* o:v.collision->obstacles)obstaclemap_add(map,o);}
extern "C" void ps_walls_discard_gpu(){
 if(ps::walls::state)for(auto& visual:ps::walls::state->visuals)visual.mesh.reset();
}
extern "C" unsigned ps_walls_render_count(){
 const auto& s=ps::walls::state;
 return s?unsigned(s->visuals.size()+s->depth_passes.size()):0;
}
static size_t wall_visual_index(unsigned slot){
 const auto& s=*ps::walls::state;
 return slot<s.visuals.size()?slot:s.depth_passes[slot-s.visuals.size()];
}
static void draw_walls(float cx,float cy,bool foreground,int selected,bool sides_only=false){
 using namespace ps::walls;if(!state)return;auto size=video_get_screen_size();float x=cx-size.x*.5f,y=cy-size.y*.5f;
 DrawHold hold;
 const auto unit=ps_vector_scene_depth_offset(1,cx,cy);
 size_t first=selected<0?0:size_t(selected),last=selected<0?state->visuals.size():std::min(first+1,state->visuals.size());
 for(size_t index=first;index<last;++index){
  auto& visual=state->visuals[index];const auto& w=visual.definition;
  if(selected<0&&w.foreground!=foreground)continue;
  const auto shift=ps_vector_scene_depth_offset(w.depth_step,cx,cy);
  const auto rear=!w.depth_enabled?PsDecorationOffset{}:
   w.extrusion.mode==ps::Extrusion::Pixels?ps_vector_scene_extrusion(w.extrusion.value,cx,cy):
   w.extrusion.mode==ps::Extrusion::Steps?PsDecorationOffset{unit.x*w.extrusion.value,unit.y*w.extrusion.value}:unit;
  float left=float(x-shift.x),top=float(y-shift.y);
  if(w.rect.x+w.rect.w+std::max(0.,rear.x)<left||w.rect.y+w.rect.h+std::max(0.,rear.y)<top||
     w.rect.x+std::min(0.,rear.x)>left+size.x||w.rect.y+std::min(0.,rear.y)>top+size.y)continue;
  float light=float(w.brightness);ps::render::CanvasEffect effect("wall",w.id.c_str(),light);ps::render::BrightnessScope brightness(effect?1.f:light);float tint_light=effect?1.f:std::min(light,1.f);
  const double length=w.depth_enabled?w.extrusion.length(ps_vector_scene_step_length()):0.;
  if(!visual.mesh||visual.mesh->length!=length)
   visual.mesh=std::make_shared<WallMesh>(w,*visual.quads,tint_light,length,
                                         image_width(visual.atlas->image),image_height(visual.atlas->image));
  visual.mesh->draw(IMAGE2BITMAP(visual.atlas->image),left,top,float(rear.x),float(rear.y),w.depth_enabled?w.hidden_faces:0,w.rear_cap,selected<0||sides_only,!sides_only);
 }
}

extern "C" void ps_walls_render(float cx,float cy,bool foreground){draw_walls(cx,cy,foreground,-1);}
extern "C" void ps_walls_render_one(unsigned slot,float cx,float cy){
 if(slot>=ps_walls_render_count())return;
 draw_walls(cx,cy,false,int(wall_visual_index(slot)),slot>=ps_walls_count());
}
extern "C" float ps_walls_z(unsigned slot){
 if(slot>=ps_walls_render_count())return 0;
 const auto& w=ps::walls::state->visuals[wall_visual_index(slot)].definition;
 return float(slot>=ps_walls_count()?w.wall_z:w.z);
}
extern "C" int ps_walls_depth_step(unsigned slot){
 if(slot>=ps_walls_render_count())return 0;
 return ps::walls::state->visuals[wall_visual_index(slot)].definition.depth_step;
}
