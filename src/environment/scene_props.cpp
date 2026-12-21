#include "depth_target.hpp"
#include "scene_props.h"
#include "scene_props.hpp"
#include "../authoring/render_records.hpp"
#include "../authoring/world_records.hpp"
#include "../lighting/render_util.hpp"
extern "C" {
#include "../core/asset.h"
#include "../core/logfile.h"
#include "../foundation/foundation_host.h"
}
#include <allegro5/allegro_image.h>
#include <allegro5/allegro_primitives.h>
#include <algorithm>
#include <cmath>
#include <locale>
#include <sstream>
#include <limits>
#include <optional>

namespace {
using ps::environment::Vector3;
using Bitmap=std::unique_ptr<ALLEGRO_BITMAP,decltype(&al_destroy_bitmap)>;
constexpr double pi=3.14159265358979323846;
struct Vertex {Vector3 position,normal;std::array<double,2> uv;};
struct Prop {
 std::vector<Vertex> vertices;
 ALLEGRO_BITMAP* texture;
 double cutoff;
 Vector3 minimum{INFINITY,INFINITY,INFINITY},maximum{-INFINITY,-INFINITY,-INFINITY};
};
using Image=std::unique_ptr<image_t,decltype(&image_destroy)>;
std::map<std::string,Image> images;
unsigned image_pixels=0;
std::map<std::string,std::vector<Vertex>> meshes;
std::vector<std::pair<double,std::vector<Prop>>> layers;
Bitmap target(nullptr,al_destroy_bitmap);
bool loaded=false,draw_error=false;
ps::lighting::Settings light;

const char fragment[]=FRAGMENT_SHADER_GLSL_PREFIX("highp") R"GLSL(
uniform sampler2D tex;
uniform bool use_tex;
uniform float alpha_cutoff;
void main(){
 vec4 raw=use_tex?texture2D(tex,v_texcoord):vec4(1.);
 if(raw.a<max(alpha_cutoff,.0001))discard;
 if(raw.a>=.999&&raw.r>=.999&&raw.g<=.001&&raw.b>=.999)discard;
 gl_FragColor=vec4(clamp(raw.rgb/raw.a*v_color.rgb,0.,1.),1.);
}
)GLSL";

Vector3 add(Vector3 a,Vector3 b){return {a[0]+b[0],a[1]+b[1],a[2]+b[2]};}
Vector3 subtract(Vector3 a,Vector3 b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
Vector3 scale(Vector3 a,double f){return {a[0]*f,a[1]*f,a[2]*f};}
Vector3 cross(Vector3 a,Vector3 b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
double dot(Vector3 a,Vector3 b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
Vector3 unit(Vector3 a){
 const double length=std::sqrt(dot(a,a));
 if(!std::isfinite(length)||length<=1e-10)throw std::runtime_error("Degenerate model normal");
 return scale(a,1/length);
}
void require(bool okay,const char* why){if(!okay)throw std::runtime_error(why);}

std::string read_obj(const std::string& path){
 const auto* file=asset_read_path(path.c_str());
 std::unique_ptr<ALLEGRO_FILE,decltype(&al_fclose)> input(file?al_fopen(file,"rb"):nullptr,al_fclose);
 require(bool(input),"Missing model asset");
 const auto bytes=al_fsize(input.get());
 require(bytes>0&&bytes<=4*1024*1024,"Model exceeds the OBJ file budget");
 std::string raw(size_t(bytes),'\0');
 require(al_fread(input.get(),raw.data(),raw.size())==raw.size(),"Cannot read model asset");
 return raw;
}

int index_of(const std::string& text,size_t count){
 if(text.empty())return -1;
 size_t end=0;
 const long index=std::stol(text,&end);
 const long offset=index<0?long(count)+index:index-1;
 require(end==text.size()&&index&&offset>=0&&size_t(offset)<count,"OBJ index outside its source array");
 return int(offset);
}

std::vector<Vertex> parse_obj(const std::string& source){
 std::vector<Vector3> positions,normals;
 std::vector<std::array<double,2>> uv;
 std::vector<Vertex> vertices;
 std::istringstream input(source);
 input.imbue(std::locale::classic());
 for(std::string line;std::getline(input,line);){
  if(const auto comment=line.find('#');comment!=std::string::npos)line.resize(comment);
  std::istringstream row(line);row.imbue(std::locale::classic());
  std::string op;row>>op;
  if(op=="v"||op=="vn"){
   Vector3 value{};
   for(auto& n:value)require(bool(row>>n)&&std::isfinite(n)&&std::abs(n)<=10000,"Invalid OBJ position or normal");
   (op=="v"?positions:normals).push_back(value);
  }else if(op=="vt"){
   std::array<double,2> value{};
   for(auto& n:value)require(bool(row>>n)&&std::isfinite(n)&&std::abs(n)<=10000,"Invalid OBJ texture coordinate");
   uv.push_back(value);
  }else if(op=="f"){
   struct Corner {int position,uv,normal;};
   std::vector<Corner> face;
   for(std::string token;row>>token;){
    const auto slash=token.find('/');
    const auto normal=slash==token.npos?token.npos:token.find('/',slash+1);
    const auto v=index_of(token.substr(0,slash),positions.size());
    const auto t=slash==token.npos?-1:index_of(token.substr(slash+1,normal==token.npos?normal:normal-slash-1),uv.size());
    const auto n=normal==token.npos?-1:index_of(token.substr(normal+1),normals.size());
    require(v>=0&&face.size()<64,"Invalid or oversized OBJ face");
    face.push_back({v,t,n});
   }
   require(face.size()>=3,"OBJ face needs at least three vertices");
   const auto at=[&](size_t i){return positions[face[i].position];};
   const auto geometric=unit(cross(subtract(at(1),at(0)),subtract(at(2),at(0))));
   for(size_t i=0;i<face.size();++i){
    const auto a=at(i),b=at((i+1)%face.size()),c=at((i+2)%face.size());
    require(std::abs(dot(subtract(a,at(0)),geometric))<.001&&dot(cross(subtract(b,a),subtract(c,b)),geometric)>0,
            "OBJ faces must be planar and convex. Triangulate this face before importing");
   }
   for(size_t n=1;n+1<face.size();++n)for(auto i:{size_t(0),n,n+1}){
    const auto v=face[i];
    vertices.push_back({positions[v.position],v.normal<0?geometric:unit(normals[v.normal]),
                        v.uv<0?std::array<double,2>{}:uv[v.uv]});
    require(vertices.size()<=180000,"Visual model exceeds the triangle budget");
   }
  }
  require(positions.size()<=65536&&uv.size()<=65536&&normals.size()<=65536,"OBJ attribute budget exceeded");
 }
 require(!vertices.empty(),"OBJ contains no supported faces");
 return vertices;
}

std::vector<Vertex> card(double width,double height){
 return {{{-width/2,0,0},{0,0,1},{0,0}},{{width/2,0,0},{0,0,1},{1,0}},{{width/2,height,0},{0,0,1},{1,1}},
         {{-width/2,0,0},{0,0,1},{0,0}},{{width/2,height,0},{0,0,1},{1,1}},{{-width/2,height,0},{0,0,1},{0,1}}};
}

Vector3 rotate(Vector3 value,Vector3 rotation){
 for(int axis=0;axis<3;++axis){
  const int a=(axis+1)%3,b=(axis+2)%3;
  const double radians=rotation[axis]*pi/180.,s=std::sin(radians),c=std::cos(radians);
  const double old=value[a];value[a]=c*old-s*value[b];value[b]=s*old+c*value[b];
 }
 return value;
}

ALLEGRO_BITMAP* asset_texture(const std::string& path){
 if(path.empty())return nullptr;
 const auto found=images.find(path);
 if(found!=images.end())return IMAGE2BITMAP(found->second.get());
 constexpr unsigned budget=16*1024*1024;
 char error[512]{};
 Image image(image_try_load_owned_png(path.c_str(),budget-image_pixels,error,sizeof error),image_destroy);
 require(bool(image),error);
 image_pixels+=unsigned(image_width(image.get())*image_height(image.get()));
 return IMAGE2BITMAP(images.emplace(path,std::move(image)).first->second.get());
}

void load(){
 if(loaded)return;
 loaded=true;
 const auto* level=ps::authoring::world_snapshot().levels.by_scene(bsl_engine_level_file());
 if(!level)return;
 const auto& registry=ps::authoring::render_snapshot();
 const auto placements=registry.visual_placements.find(level->id);
 if(placements==registry.visual_placements.end())return;
 light={};light.energy=0;light.ambient_energy=1;light.ambient={1,1,1};
 const auto ref=registry.level_profiles.find(level->id);
 if(ref!=registry.level_profiles.end()&&!ref->second.empty()){
  const auto& profile=registry.profiles.at(ref->second);
  if(profile.driver=="static"){
   light.ambient_energy=float(profile.energy);
   std::copy(profile.ambient.begin(),profile.ambient.end(),light.ambient.begin());
   if(!profile.sun.empty())light=ps::lighting::detail::light_settings(registry,profile.sun,profile.id);
  }
 }
 std::map<double,std::vector<Prop>> ordered;
 const double projection_angle=ps::vector_terrain::VisualDepth{}.angle_degrees*pi/180.;
 const double depth_x=std::cos(projection_angle),depth_y=std::sin(projection_angle);
 size_t count=0;
 for(const auto& item:placements->second)try{
  const auto& definition=registry.visual_models.at(item.model);
  std::string path=definition.texture;
  const auto material=item.material.empty()?definition.material:item.material;
  if(!material.empty())
   for(const auto& library:registry.libraries)for(const auto& row:library.second.materials)
    if(row.at("id")==material)path=row.at("texture").get<std::string>();
  Prop prop{{},asset_texture(path),definition.alpha_cutoff};
  if(definition.kind=="card")prop.vertices=card(definition.width,definition.height);
  else{
   auto found=meshes.find(definition.source);
   if(found==meshes.end()){
    auto next=parse_obj(read_obj(definition.source));
    require(count+next.size()<=360000,"Loaded visual props exceed the level triangle budget");
    found=meshes.emplace(definition.source,std::move(next)).first;
   }
   prop.vertices=found->second;
  }
  require(count+prop.vertices.size()<=360000,"Loaded visual props exceed the level triangle budget");
  count+=prop.vertices.size();
  const auto s=item.scale,h=item.shear,r=item.rotation;
  const auto ex=rotate({s[0],0,0},r),ey=rotate({h[0]*s[1],s[1],0},r),ez=rotate({h[1]*s[2],h[2]*s[2],s[2]},r);
  const auto nx=cross(ey,ez),ny=cross(ez,ex),nz=cross(ex,ey);
  for(auto& vertex:prop.vertices){
   const auto p=vertex.position,n=vertex.normal;
   auto world=scale(add(add(scale(ex,p[0]),scale(ey,p[1])),scale(ez,p[2])),32.);
   world[2]+=item.depth_m*32.;
   // Push world Z along the same default rear axis as vector extrusion.
   vertex.position={item.position[0]+world[0]-world[2]*depth_x,
                    item.position[1]-world[1]-world[2]*depth_y,-world[2]};
   auto normal=unit(add(add(scale(nx,n[0]),scale(ny,n[1])),scale(nz,n[2])));
   vertex.normal={normal[0],-normal[1],normal[2]};
   for(size_t axis=0;axis<3;++axis){
    prop.minimum[axis]=std::min(prop.minimum[axis],vertex.position[axis]);
    prop.maximum[axis]=std::max(prop.maximum[axis],vertex.position[axis]);
   }
  }
  ordered[item.z].push_back(std::move(prop));
 }catch(const std::exception& e){logfile_message("Visual placement '%s': %s",item.id.c_str(),e.what());}
 for(auto& entry:ordered)layers.emplace_back(entry.first,std::move(entry.second));
}

void ensure_target(int w,int h){
 if(target&&al_get_bitmap_width(target.get())==w&&al_get_bitmap_height(target.get())==h)return;
 ALLEGRO_STATE allocation;al_store_state(&allocation,ALLEGRO_STATE_NEW_BITMAP_PARAMETERS);
 al_set_new_bitmap_flags(ALLEGRO_VIDEO_BITMAP);
 al_set_new_bitmap_format(ALLEGRO_PIXEL_FORMAT_ANY_WITH_ALPHA);al_set_new_bitmap_depth(24);
 Bitmap next(al_create_bitmap(w,h),al_destroy_bitmap);
 al_restore_state(&allocation);
 require(bool(next),"Cannot allocate 3D prop depth buffer");
 target.swap(next);
}

void draw_layer(const std::vector<Prop>& group,double camera_x,double camera_y,double width,double height){
 auto* current=al_get_target_bitmap();
 if(!current)return;
 const int w=al_get_bitmap_width(current),h=al_get_bitmap_height(current);
 const auto l=camera_x-width*.5,t=camera_y-height*.5;
 double minimum=std::numeric_limits<double>::infinity(),maximum=-minimum;
 std::vector<const Prop*> visible;
 for(const auto& prop:group){
  if(prop.maximum[0]<=l||prop.minimum[0]>=l+width||prop.maximum[1]<=t||prop.minimum[1]>=t+height)continue;
  visible.push_back(&prop);
  minimum=std::min(minimum,prop.minimum[2]);maximum=std::max(maximum,prop.maximum[2]);
 }
 if(visible.empty())return;
 const double range=std::max(1.,maximum-minimum);
 {
  ps::render::DepthTargetState state;
  ensure_target(w,h);
  al_set_target_bitmap(target.get());
  ALLEGRO_TRANSFORM identity,projection;
  al_identity_transform(&identity);al_use_transform(&identity);
  al_identity_transform(&projection);al_orthographic_transform(&projection,0,0,-1,width,height,1);
  al_use_projection_transform(&projection);
  al_set_clipping_rectangle(0,0,w,h);
  al_set_blender(ALLEGRO_ADD,ALLEGRO_ONE,ALLEGRO_ZERO);
  al_set_render_state(ALLEGRO_DEPTH_TEST,1);
  al_set_render_state(ALLEGRO_DEPTH_FUNCTION,ALLEGRO_RENDER_LESS_EQUAL);
  al_set_render_state(ALLEGRO_WRITE_MASK,ALLEGRO_MASK_DEPTH|ALLEGRO_MASK_RGBA);
  al_clear_to_color(al_map_rgba(0,0,0,0));al_clear_depth_buffer(1);
  constexpr auto name="__ps_visual_prop_v1";
  auto* shader=shader_exists(name)?shader_get(name):nullptr;
  if(!shader){
   char error[512]{};shader=shader_try_create(name,fragment,error,sizeof error);
   if(!shader)throw std::runtime_error(error);
  }
  const double a=light.angle*pi/180,e=light.elevation*pi/180;
  const Vector3 direction{std::cos(a)*std::cos(e),std::sin(a)*std::cos(e),std::sin(e)};
  std::vector<ALLEGRO_VERTEX> vertices;
  for(const auto* item:visible){
   const auto& prop=*item;
   vertices.clear();vertices.reserve(prop.vertices.size());
   const int tw=prop.texture?al_get_bitmap_width(prop.texture):1,th=prop.texture?al_get_bitmap_height(prop.texture):1;
   for(const auto& vertex:prop.vertices){
    auto p=vertex.position, n=vertex.normal;
    const auto diffuse=std::max(0.,dot(n,direction))*light.energy;
    auto channel=[&](int i){return float(std::pow(std::max(0.,light.ambient_energy*std::pow(light.ambient[i],2.2)+diffuse*std::pow(light.color[i],2.2)),1./2.2));};
    const auto color=al_map_rgba_f(channel(0),channel(1),channel(2),1);
    vertices.push_back({float(p[0]-l),float(p[1]-t),float((p[2]-minimum)/range*1.8-.9),
                        float(vertex.uv[0]*tw),float((1-vertex.uv[1])*th),color});
   }
   shader_set_float(shader,"alpha_cutoff",float(prop.cutoff));
   require(shader_set_active(shader),"Cannot activate the 3D prop material");
   al_draw_prim(vertices.data(),nullptr,prop.texture,0,int(vertices.size()),ALLEGRO_PRIM_TRIANGLE_LIST);
  }
 }
 al_draw_scaled_bitmap(target.get(),0,0,w,h,0,0,float(width),float(height),0);
}
}

extern "C" size_t ps_scene_props_layers(){
 try{load();return layers.size();}
 catch(const std::exception& e){logfile_message("Visual props unavailable: %s",e.what());return 0;}
}
extern "C" size_t ps_scene_props_count(){
 size_t count=0;for(const auto& layer:layers)count+=layer.second.size();return count;
}
extern "C" double ps_scene_props_z(size_t layer){return layer<layers.size()?layers[layer].first:0;}
extern "C" void ps_scene_props_draw(size_t layer,double x,double y,double w,double h){
 if(layer>=layers.size()||draw_error)return;
 try{draw_layer(layers[layer].second,x,y,w,h);}
 catch(const std::exception& e){draw_error=true;logfile_message("Visual props could not draw: %s",e.what());}
}
extern "C" void ps_scene_props_release(){
 layers.clear();meshes.clear();images.clear();target.reset();image_pixels=0;loaded=false;draw_error=false;
}
