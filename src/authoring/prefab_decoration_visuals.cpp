// Prepare every prefab decoration image and quad before a scene may use them. Signed: President.
#include "prefab_decoration_visuals.hpp"
#include "../core/brightness_scope.hpp"
#include "../environment/canvas_effect.h"
#include "prefab_records.hpp"
extern "C" {
#include "../core/asset.h"
#include "../core/owned_png.h"
}
#include <allegro5/allegro.h>
#include <allegro5/allegro_primitives.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>
#include <vector>
namespace ps::authoring {
namespace {
using Image=std::shared_ptr<image_t>;
struct DecorationVisualEntry {PrefabDecorationMember member;std::array<PrefabDecorationVertex,4> quad;Image image;double left,top,right,bottom;};
struct DrawHold {bool held=al_is_bitmap_drawing_held();DrawHold(){if(held)al_hold_bitmap_drawing(false);}~DrawHold(){if(held)al_hold_bitmap_drawing(true);}};
}
struct PrefabDecorationVisuals::Data {std::string terrain;std::map<std::string,Image> images;std::vector<DecorationVisualEntry> entries;};
PrefabDecorationVisuals::PrefabDecorationVisuals():data_(std::make_unique<Data>()){}
PrefabDecorationVisuals::~PrefabDecorationVisuals()=default;
std::unique_ptr<PrefabDecorationVisuals> PrefabDecorationVisuals::prepare(const Json& instances,const PrefabDecorationVisuals* previous){
 prefab_require(instances.is_array(),"Prefab snapshot must be an array");auto result=std::unique_ptr<PrefabDecorationVisuals>(new PrefabDecorationVisuals());Json terrain=Json::array();std::set<std::string> identities;
 for(const auto& item:instances){
  prefab_copy_known_fields(item,{"instance_id","definition","transform"});auto id=prefab_text(item,"instance_id");prefab_require(identities.insert(id).second,"Duplicate prefab instance identity");prefab_require(item.contains("definition")&&item.at("definition").is_object(),"Prefab definition required");prefab_copy_known_fields(item.at("transform"),{"position","rotation","scale"});auto matrix=prefab_local_matrix(item);
  const auto& definition=item.at("definition");prefab_validate_visual_scene(definition);
  for(auto& member:prefab_prepare_decoration_members(definition,id,matrix)){
   Image image;auto cached=result->data_->images.find(member.source);if(cached!=result->data_->images.end())image=cached->second;
   else if(previous){auto old=previous->data_->images.find(member.source);if(old!=previous->data_->images.end())image=old->second;}
   if(!image){const char* path=asset_read_path(member.source.c_str());auto* raw=path?al_fopen(path,"rb"):nullptr;if(!raw)throw std::runtime_error("Missing prefab decoration image: "+member.source);std::unique_ptr<ALLEGRO_FILE,decltype(&al_fclose)> file(raw,al_fclose);char error[512]{};auto* decoded=image_try_load_owned_png_file(raw,16*1024*1024,false,error,sizeof error);if(!decoded)throw std::runtime_error("Invalid prefab decoration image "+member.source+": "+error);image=Image(decoded,image_destroy);}
   result->data_->images.emplace(member.source,image);auto quad=prefab_decoration_quad(member,image_width(image.get()),image_height(image.get()));double l=quad[0].position.x,r=l,t=quad[0].position.y,b=t;for(const auto& vertex:quad){l=std::min(l,vertex.position.x);r=std::max(r,vertex.position.x);t=std::min(t,vertex.position.y);b=std::max(b,vertex.position.y);}result->data_->entries.push_back({std::move(member),quad,std::move(image),l,t,r,b});
  }
  Json projection=item;Json nodes=Json::array();for(const auto& node:definition.at("nodes"))if(prefab_text(node,"kind")!="decoration")nodes.push_back(node);projection["definition"]["nodes"]=std::move(nodes);terrain.push_back(std::move(projection));
 }
 result->data_->terrain=terrain.dump();return result;
}
const std::string& PrefabDecorationVisuals::terrain_snapshot()const{return data_->terrain;}
size_t PrefabDecorationVisuals::count()const{return data_->entries.size();}
double PrefabDecorationVisuals::z(size_t index)const{return data_->entries.at(index).member.z;}
int PrefabDecorationVisuals::step(size_t index)const{return data_->entries.at(index).member.depth_step;}
void PrefabDecorationVisuals::quad(size_t index,double points[8])const{prefab_require(points,"Decoration quad output required");const auto& entry=data_->entries.at(index);for(size_t i=0;i<4;i++){points[i*2]=entry.quad[i].position.x;points[i*2+1]=entry.quad[i].position.y;}}
const std::string& PrefabDecorationVisuals::instance_id(size_t index)const{return data_->entries.at(index).member.instance_id;}
const std::string& PrefabDecorationVisuals::member_id(size_t index)const{return data_->entries.at(index).member.member_id;}
bool PrefabDecorationVisuals::contains(size_t index,double x,double y)const{return prefab_decoration_quad_contains(data_->entries.at(index).quad,x,y);}
bool PrefabDecorationVisuals::visible(size_t index,double l,double t,double r,double b)const{const auto& e=data_->entries.at(index);return e.right>l&&e.left<r&&e.bottom>t&&e.top<b;}
// Graphite. Apply group transforms and stamp rotation first. All consumers
// use the same projected quad so selection follows the rendered depth plane.
bool PrefabDecorationVisuals::depth_card(size_t index)const{return data_->entries.at(index).member.depth_card;}
std::array<PrefabDecorationVertex,4> PrefabDecorationVisuals::projected(size_t index,double dx,double dy)const{
 auto quad=data_->entries.at(index).quad;
 if(depth_card(index)&&(dx||dy)){
  double anchor=quad.front().position.x;
  for(const auto& v:quad)anchor=std::min(anchor,v.position.x);
  for(auto& v:quad){
   const auto distance=(v.position.x-anchor)/32.;
   v.position.x=anchor+distance*dx;
   v.position.y+=distance*dy;
  }
 }
 return quad;
}
void PrefabDecorationVisuals::draw(size_t index,double camera_x,double camera_y,double width,double height,double dx,double dy)const{
 prefab_require(std::isfinite(camera_x)&&std::isfinite(camera_y)&&std::isfinite(width)&&std::isfinite(height)&&width>0&&height>0,"Invalid prefab decoration viewport");const auto& e=data_->entries.at(index);double left=camera_x-width*.5,top=camera_y-height*.5;DrawHold hold;const auto identity=e.member.instance_id+"/"+e.member.member_id;float light=float(e.member.brightness);ps::render::CanvasEffect effect("prefab_decoration",identity.c_str(),light);float tint_light=effect?1.f:std::min(light,1.f);float opacity=float(e.member.opacity);tint_light*=opacity;auto tint=al_map_rgba_f(tint_light,tint_light,tint_light,opacity);ALLEGRO_VERTEX vertices[4]{};
 const auto points=projected(index,dx,dy);
 for(size_t i=0;i<4;i++){const auto& v=points[i];vertices[i]={float(v.position.x-left),float(v.position.y-top),0,float(v.u),float(v.v),tint};}ps::render::BrightnessScope brightness(effect?1.f:light);al_draw_prim(vertices,nullptr,IMAGE2BITMAP(e.image.get()),0,4,ALLEGRO_PRIM_TRIANGLE_FAN);
}
}
