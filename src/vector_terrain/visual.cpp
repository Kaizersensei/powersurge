// Draws authored vector triangles with world-aligned repeating material textures. Signed: President.
#define ALLEGRO_UNSTABLE
#include "visual.hpp"
#include "../cell_terrain/material_images.hpp"
extern "C" {
#include "../core/asset.h"
}
#include <allegro5/allegro.h>
#include <allegro5/allegro_primitives.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <vector>
namespace ps::vector_terrain {
namespace {
using Bitmap=std::unique_ptr<ALLEGRO_BITMAP,decltype(&al_destroy_bitmap)>;
void require(bool ok,const std::string& reason){if(!ok)throw std::runtime_error(reason);}
struct BitmapState {int flags=al_get_new_bitmap_flags();ALLEGRO_BITMAP_WRAP u,v;BitmapState(){al_get_new_bitmap_wrap(&u,&v);}~BitmapState(){al_set_new_bitmap_flags(flags);al_set_new_bitmap_wrap(u,v);}};
struct DrawHold {bool held=al_is_bitmap_drawing_held();DrawHold(){if(held)al_hold_bitmap_drawing(false);}~DrawHold(){if(held)al_hold_bitmap_drawing(true);}};
}
struct Texture {std::string path;std::array<int,3> tint{};Bitmap image{nullptr,al_destroy_bitmap};size_t pixels=0;};
struct Visuals::Data {std::map<std::string,std::shared_ptr<Texture>> images;};
Visuals::Visuals():data_(std::make_unique<Data>()){}
Visuals::~Visuals()=default;
std::unique_ptr<Visuals> Visuals::prepare(const PsVectorWorld* world,const std::string& source,const Visuals* previous){
 require(world,"Missing vector world");auto definitions=cell::decode_materials(source);std::map<std::string,cell::Material> catalog;for(const auto& item:definitions)require(catalog.emplace(item.id,item).second,"Duplicate vector material: "+item.id);std::set<std::string> used;
 for(size_t i=0;i<ps_vector_world_shape_count(world);++i){PsVectorShapeInfo shape{};require(ps_vector_world_shape(world,i,&shape),"Vector shape metadata unavailable");used.insert(shape.material);}
 std::vector<cell::Material> selected;auto visuals=std::unique_ptr<Visuals>(new Visuals());size_t pixels=0;
 for(const auto& id:used){auto at=catalog.find(id);require(at!=catalog.end(),"Vector material missing: "+id);const auto& material=at->second;if(previous){auto old=previous->data_->images.find(id);if(old!=previous->data_->images.end()&&old->second->path==material.texture&&old->second->tint==material.tint){pixels+=old->second->pixels;visuals->data_->images.emplace(id,old->second);continue;}}selected.push_back(material);}
 auto textures=cell::load_material_images(selected,[](const std::string& path){const char* resolved=asset_read_path(path.c_str());return resolved?al_fopen(resolved,"rb"):nullptr;});DrawHold hold;
 for(size_t i=0;i<selected.size();++i){const auto& texture=textures[i];pixels+=size_t(texture.w)*size_t(texture.h);require(pixels<=8*1024*1024,"Material texture budget exceeded (8M aggregate pixels)");BitmapState state;al_set_new_bitmap_flags(ALLEGRO_VIDEO_BITMAP);al_set_new_bitmap_wrap(ALLEGRO_BITMAP_WRAP_REPEAT,ALLEGRO_BITMAP_WRAP_REPEAT);auto entry=std::make_shared<Texture>();entry->path=selected[i].texture;entry->tint=selected[i].tint;entry->pixels=size_t(texture.w)*size_t(texture.h);entry->image.reset(al_create_bitmap(texture.w,texture.h));require(bool(entry->image),"Vector material bitmap allocation failed");auto* lock=al_lock_bitmap(entry->image.get(),ALLEGRO_PIXEL_FORMAT_ABGR_8888_LE,ALLEGRO_LOCK_WRITEONLY);require(lock,"Vector material bitmap lock failed");for(int y=0;y<texture.h;++y)std::memcpy(static_cast<char*>(lock->data)+y*lock->pitch,texture.pixels.data()+size_t(y)*texture.w,size_t(texture.w)*sizeof(cell::MaterialPixel));al_unlock_bitmap(entry->image.get());visuals->data_->images.emplace(selected[i].id,std::move(entry));}
 require(pixels<=8*1024*1024,"Material texture budget exceeded (8M aggregate pixels)");
 return visuals;
}
void Visuals::draw_shape(const PsVectorWorld* world,size_t index,double x,double y,double width,double height)const{
 require(world&&std::isfinite(x)&&std::isfinite(y)&&std::isfinite(width)&&std::isfinite(height)&&width>0&&height>0,"Invalid vector viewport");
 double left=x-width*.5,top=y-height*.5;PsVectorShapeInfo shape{};require(ps_vector_world_shape(world,index,&shape),"Vector shape metadata unavailable");
 auto texture=data_->images.find(shape.material);require(texture!=data_->images.end(),"Vector texture missing");DrawHold hold;static std::vector<ALLEGRO_VERTEX> vertices;vertices.clear();vertices.reserve(std::min<size_t>(60000,shape.triangles*3));
 float light=shape.brightness/15.0f;auto tint=al_map_rgba_f(light,light,light,1.0f);
 for(size_t n=0;n<shape.triangles;++n){PsVectorTriangle triangle{};require(ps_vector_world_triangle(world,index,n,&triangle),"Vector triangle unavailable");for(int p=0;p<3;++p){double wx=triangle.xy[p*2],wy=triangle.xy[p*2+1];vertices.push_back({float(wx-left),float(wy-top),0,float(wx),float(wy),tint});}if(vertices.size()>=60000){al_draw_prim(vertices.data(),nullptr,texture->second->image.get(),0,int(vertices.size()),ALLEGRO_PRIM_TRIANGLE_LIST);vertices.clear();}}
 if(!vertices.empty())al_draw_prim(vertices.data(),nullptr,texture->second->image.get(),0,int(vertices.size()),ALLEGRO_PRIM_TRIANGLE_LIST);
}
void Visuals::draw(const PsVectorWorld* world,double x,double y,double width,double height)const{
 require(world&&std::isfinite(x)&&std::isfinite(y)&&std::isfinite(width)&&std::isfinite(height)&&width>0&&height>0,"Invalid vector viewport");
 double left=x-width*.5,top=y-height*.5;size_t count=0;char error[512]{};require(ps_vector_world_query(world,left,top,left+width,top+height,nullptr,0,&count,error,sizeof error),error);std::vector<size_t> indices(count);if(count)require(ps_vector_world_query(world,left,top,left+width,top+height,indices.data(),indices.size(),&count,error,sizeof error),error);
 std::stable_sort(indices.begin(),indices.end(),[&](size_t a,size_t b){PsVectorShapeInfo aa{},bb{};ps_vector_world_shape(world,a,&aa);ps_vector_world_shape(world,b,&bb);return aa.z<bb.z;});for(size_t i:indices)draw_shape(world,i,x,y,width,height);
}
}
