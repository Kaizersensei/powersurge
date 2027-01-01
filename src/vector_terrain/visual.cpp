// Draws authored vector triangles with world-aligned repeating material textures. Signed: President.
#define ALLEGRO_UNSTABLE
#include "visual.hpp"
#include "frame_metrics.h"
#include "../labs/portable.h"
#include <cstdlib>
#include <climits>
#include <cstdint>
#include "../core/brightness_scope.hpp"
#include "../cell_terrain/material_images.hpp"
#include "../lighting/render_util.hpp"
#include "../environment/depth_target.hpp"
#include "../environment/canvas_effect.h"
#include "../authoring/world_records.hpp"
extern "C" {
#include "../core/asset.h"
#include "../entities/renderqueue.h"
#include "../core/logfile.h"
#include "../foundation/foundation_host.h"
}
#include <allegro5/allegro.h>
#include <allegro5/allegro_primitives.h>
#include <allegro5/allegro_opengl.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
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
struct Texture {
 bool opaque=false;
 std::string path;
 std::array<int,3> tint{};
 Bitmap image{nullptr,al_destroy_bitmap};
};

namespace {
struct SideEdge {
 Point start,end;
 double u0,u1;
 uint8_t face;
};
struct DepthNeighbour {
 std::shared_ptr<const PreparedShape> shape;
 bool owns_coincident_edge;
 bool operator==(const DepthNeighbour& other)const{
  return shape==other.shape&&owns_coincident_edge==other.owns_coincident_edge;
 }
};
struct TerrainGpuMesh;
struct DepthMesh {
 mutable std::shared_ptr<TerrainGpuMesh> gpu;
 std::shared_ptr<const PreparedShape> source;
 std::vector<DepthNeighbour> neighbours;
 std::vector<SideEdge> edges;
};
struct Projection {
 VisualDepth depth;
 Point offset;
 double step_pixels;
};
struct DepthSurface {
 std::shared_ptr<const DepthMesh> mesh;
 Projection projection;
};

Projection projection_for(const VisualDepth& depth){
 const double angle=depth.angle_degrees*3.14159265358979323846/180.0;
 return {depth,{depth.pixels*std::cos(angle),depth.pixels*std::sin(angle)},depth.pixels};
}

Point rear_offset(const Projection& projection,Point camera,Point origin){
 const auto& depth=projection.depth;
 Point shift{(camera.x-origin.x)*depth.parallax.x,(camera.y-origin.y)*depth.parallax.y};
 const double length=std::hypot(shift.x,shift.y);
 const double cap=projection.step_pixels;
 const double factor=cap>0?depth.pixels/std::max(cap,length):0.;
 shift.x*=factor;
 shift.y*=factor;
 return {projection.offset.x+shift.x,projection.offset.y+shift.y};
}

static uint8_t side_face(Point start,Point end){
 const double x=end.y-start.y,y=start.x-end.x;
 if(y<=-std::abs(x))return face_bit(FaceGroup::Top);
 if(y>=std::abs(x))return 0; // Downward sides keep the normal facing test.
 return face_bit(x<0?FaceGroup::Left:FaceGroup::Right);
}
constexpr double seam_tolerance=.002; // Two units of the terrain Boolean grid.

struct BoundaryEdge {Point start,end;};
struct EdgeSpan {double start,end;};

std::optional<VisualDepth> effective_depth(const Document& document,const Shape& shape){
 if(!shape.depth_enabled)return {};
 auto depth=shape.extrusion.mode!=Extrusion::Level?level_depth(document):
            document.shared_depth?*document.shared_depth:shape.visual_depth;
 depth.pixels=shape.extrusion.length(depth.pixels);
 if(!depth.pixels)return {};
 return depth;
}

float projected_wall_z(const Shape& shape){
 const float front=float(shape.z);
 const float upper=std::nextafter(front,-std::numeric_limits<float>::infinity());
 return shape.wall_z?std::min(float(*shape.wall_z),upper):upper;
}
struct LayerKey {
 float z;
 int depth_step;
 bool walls;
 bool operator<(const LayerKey& other)const{
  if(z!=other.z)return z<other.z;
  if(depth_step!=other.depth_step)return depth_step>other.depth_step;
  return walls&&!other.walls;
 }
};

std::vector<DepthNeighbour> depth_neighbours(const World& world,size_t index,const VisualDepth& depth){
 const auto& shapes=world.shapes();
 const auto& shape=*shapes[index];
 const auto& bounds=shape.bounds;
 if(bounds.empty)return {};
 auto nearby=world.query(bounds.left-seam_tolerance,bounds.top-seam_tolerance,
                         bounds.right+seam_tolerance,bounds.bottom+seam_tolerance);
 std::vector<DepthNeighbour> neighbours;
 for(size_t other:nearby){
  if(other==index)continue;
  const auto& candidate=shapes[other];
  const auto neighbour_depth=effective_depth(world.document(),candidate->definition);
  if(!neighbour_depth || candidate->definition.depth_step!=shape.definition.depth_step ||
     neighbour_depth->pixels!=depth.pixels || neighbour_depth->angle_degrees!=depth.angle_degrees ||
     neighbour_depth->parallax.x!=depth.parallax.x || neighbour_depth->parallax.y!=depth.parallax.y)
   continue;
  const float candidate_z=projected_wall_z(candidate->definition),shape_z=projected_wall_z(shape.definition);
  neighbours.push_back({candidate,candidate_z>shape_z||(candidate_z==shape_z&&other>index)});
 }
 return neighbours;
}

void collect_boundary(const Region& region,std::vector<BoundaryEdge>& edges,uint8_t hidden=0){
 for(const auto& ring:region.rings){
  for(size_t i=0;i<ring.size();++i){
   const auto a=ring[i], b=ring[(i+1)%ring.size()];
   if(!(side_face(a,b)&hidden))edges.push_back({a,b});
  }
 }
}

// The Boolean union supplies the exterior. Project its matching segments onto
// the authored edge so clipping preserves that shape's wall UV and normal.
void matching_spans(const SideEdge& source,const std::vector<BoundaryEdge>& boundary,std::vector<EdgeSpan>& spans){
 spans.clear();
 const double length=source.u1-source.u0;
 const Point axis{(source.end.x-source.start.x)/length,(source.end.y-source.start.y)/length};
 const double left=std::min(source.start.x,source.end.x)-seam_tolerance;
 const double right=std::max(source.start.x,source.end.x)+seam_tolerance;
 const double top=std::min(source.start.y,source.end.y)-seam_tolerance;
 const double bottom=std::max(source.start.y,source.end.y)+seam_tolerance;
 for(const auto& edge:boundary){
  if(std::max(edge.start.x,edge.end.x)<left||std::min(edge.start.x,edge.end.x)>right||
     std::max(edge.start.y,edge.end.y)<top||std::min(edge.start.y,edge.end.y)>bottom)
   continue;
  const Point a{edge.start.x-source.start.x,edge.start.y-source.start.y};
  const Point b{edge.end.x-source.start.x,edge.end.y-source.start.y};
  if(std::abs(a.x*axis.y-a.y*axis.x)>seam_tolerance||std::abs(b.x*axis.y-b.y*axis.x)>seam_tolerance)
   continue;
  // Only an edge with the same outward side can belong to this wall.
  const double start=std::max(0.,a.x*axis.x+a.y*axis.y);
  const double end=std::min(length,b.x*axis.x+b.y*axis.y);
  if(end-start>1e-8)spans.push_back({start,end});
 }
 std::sort(spans.begin(),spans.end(),[](EdgeSpan a,EdgeSpan b){return a.start<b.start;});
 size_t size=0;
 for(const auto span:spans){
  if(size&&span.start<=spans[size-1].end+seam_tolerance)
   spans[size-1].end=std::max(spans[size-1].end,span.end);
  else spans[size++]=span;
 }
 spans.resize(size);
}

void append_side(DepthMesh& mesh,const SideEdge& edge,double start,double end){
 if(end-start<=1e-8)return;
 const auto position=[&](double distance){
  const double factor=distance/(edge.u1-edge.u0);
  return Point{edge.start.x+(edge.end.x-edge.start.x)*factor,
               edge.start.y+(edge.end.y-edge.start.y)*factor};
 };
 mesh.edges.push_back({position(start),position(end),edge.u0+start,edge.u0+end,edge.face});
}

std::shared_ptr<const DepthMesh> prepare_depth(std::shared_ptr<const PreparedShape> shape,std::vector<DepthNeighbour> neighbours){
 auto mesh=std::make_shared<DepthMesh>();
 mesh->source=std::move(shape);
 mesh->neighbours=std::move(neighbours);
 std::vector<BoundaryEdge> exterior,owned_by_others;
 if(!mesh->neighbours.empty()){
  std::vector<const Region*> regions{&mesh->source->region};
  regions.reserve(mesh->neighbours.size()+1);
  for(const auto& neighbour:mesh->neighbours){
   regions.push_back(&neighbour.shape->region);
   if(neighbour.owns_coincident_edge)
    collect_boundary(neighbour.shape->region,owned_by_others,neighbour.shape->definition.hidden_faces);
  }
  collect_boundary(unite(regions),exterior);
 }
 std::vector<EdgeSpan> visible,owned;
 for(const auto& ring:mesh->source->region.rings){
  double distance=0;
  for(size_t i=0;i<ring.size();++i){
   const auto a=ring[i],b=ring[(i+1)%ring.size()];
   const double length=std::hypot(b.x-a.x,b.y-a.y);
   if(length<=1e-8)continue;
   const SideEdge edge{a,b,distance,distance+length,side_face(a,b)};
   distance+=length;
   if(mesh->neighbours.empty()){
    mesh->edges.push_back(edge);
    continue;
   }
   matching_spans(edge,exterior,visible);
   if(visible.empty())continue;
   matching_spans(edge,owned_by_others,owned);
   // A coincident exterior wall belongs to the foremost visible shape once.
   for(auto span:visible){
    for(auto other:owned){
     if(other.end<=span.start)continue;
     if(other.start>=span.end)break;
     append_side(*mesh,edge,span.start,other.start);
     span.start=other.end;
    }
    append_side(*mesh,edge,span.start,span.end);
   }
  }
 }
 return mesh;
}

std::vector<cell::MaterialTexture> load_images(const std::vector<cell::Material>& materials){
 return cell::load_material_images(materials,[](const std::string& path){
  const char* resolved=asset_read_path(path.c_str());
  return resolved?al_fopen(resolved,"rb"):nullptr;
 });
}

std::shared_ptr<Texture> upload(const cell::Material& material,const cell::MaterialTexture& texture){
 BitmapState state;
 al_set_new_bitmap_flags(ALLEGRO_VIDEO_BITMAP);
 al_set_new_bitmap_wrap(ALLEGRO_BITMAP_WRAP_REPEAT,ALLEGRO_BITMAP_WRAP_REPEAT);
 auto result=std::make_shared<Texture>();
 result->opaque=std::all_of(texture.pixels.begin(),texture.pixels.end(),[](const auto& p){
  return p.a==255 && !(p.r==255 && p.g==0 && p.b==255);
 });
 result->path=material.texture;
 result->tint=material.tint;
 result->image.reset(al_create_bitmap(texture.w,texture.h));
 require(bool(result->image),"Vector material bitmap allocation failed");
 auto* lock=al_lock_bitmap(result->image.get(),ALLEGRO_PIXEL_FORMAT_ABGR_8888_LE,ALLEGRO_LOCK_WRITEONLY);
 require(lock,"Vector material bitmap lock failed");
 for(int y=0;y<texture.h;++y)
  std::memcpy(static_cast<char*>(lock->data)+y*lock->pitch,
              texture.pixels.data()+size_t(y)*texture.w,size_t(texture.w)*sizeof(cell::MaterialPixel));
 al_unlock_bitmap(result->image.get());
 return result;
}

#include "surface_pass.inc"

class Triangles {
public:
 Triangles(ALLEGRO_BITMAP* texture,std::vector<ALLEGRO_VERTEX>& scratch):texture_(texture),vertices_(scratch){vertices_.clear();}
 void add(ALLEGRO_VERTEX a,ALLEGRO_VERTEX b,ALLEGRO_VERTEX c){
  vertices_.push_back(a);vertices_.push_back(b);vertices_.push_back(c);
  if(vertices_.size()>=60000)flush();
 }
 void flush(){
  if(vertices_.empty())return;
  ps_perf_count(PS_DRAWS,1);
  ps_perf_count(PS_VERTICES,vertices_.size());
  al_draw_prim(vertices_.data(),nullptr,texture_,0,int(vertices_.size()),ALLEGRO_PRIM_TRIANGLE_LIST);
  vertices_.clear();
 }
private:
 ALLEGRO_BITMAP* texture_;
 std::vector<ALLEGRO_VERTEX>& vertices_;
};

void draw_cap(Triangles& batch,const PreparedShape& shape,Point corner,Point offset,ALLEGRO_COLOR tint,float z=0){
 auto vertex=[&](Point point){
  return ALLEGRO_VERTEX{float(point.x+offset.x-corner.x),float(point.y+offset.y-corner.y),z,
                        float(point.x),float(point.y),tint};
 };
 for(const auto& triangle:shape.triangles)
  batch.add(vertex(triangle[0]),vertex(triangle[1]),vertex(triangle[2]));
 batch.flush();
}

constexpr float front_depth=-.8f;

#include "gpu_mesh.inc"

void draw_sides(Triangles& batch,const DepthMesh& mesh,Point corner,Point offset,float rear_depth,float texture_depth,float light,bool lit){
 // Resolved outer and hole loops have opposite winding. In both cases the solid
 // lies on the same side of each oriented edge.
 for(const auto& item:mesh.edges){
  const auto* edge=&item;
  if(edge->face&mesh.source->definition.hidden_faces)continue;
  const double facing=(edge->end.y-edge->start.y)*offset.x-(edge->end.x-edge->start.x)*offset.y;
  if(facing<=1e-8)continue;
  const double dx=edge->end.x-edge->start.x,dy=edge->end.y-edge->start.y;
  const float shade=float(0.72+0.18*std::clamp(-dx/std::hypot(dx,dy),-1.,1.));
  const double length=std::hypot(dx,dy);
  const auto tint=lit?al_map_rgba_f(float(.5+.5*dy/length),float(.5-.5*dx/length),.5f,1):
                      al_map_rgba_f(light*shade,light*shade,light*shade,1);
  auto vertex=[&](Point p,double u,bool rear){
   return ALLEGRO_VERTEX{float(p.x+(rear?offset.x:0)-corner.x),float(p.y+(rear?offset.y:0)-corner.y),
                         rear?rear_depth:front_depth,float(u),rear?texture_depth:0,tint};
  };
  auto a=vertex(edge->start,edge->u0,false), b=vertex(edge->end,edge->u1,false);
  auto c=vertex(edge->end,edge->u1,true), d=vertex(edge->start,edge->u0,true);
  batch.add(a,b,c);
  batch.add(a,c,d);
 }
 batch.flush();
}
}

namespace {
struct ProjectedDepth {
 const DepthSurface* surface;
 Point offset;
};
void prepare_depth_target(Bitmap& target,int w,int h){
 if(target&&al_get_bitmap_width(target.get())>=w&&al_get_bitmap_height(target.get())>=h)return;
 ALLEGRO_STATE allocation;al_store_state(&allocation,ALLEGRO_STATE_NEW_BITMAP_PARAMETERS);
 // Transient color and depth are cleared on every use. Avoid maintaining
 // a preserved CPU copy and leave room for camera-driven growth.
 al_set_new_bitmap_flags(ALLEGRO_VIDEO_BITMAP|ALLEGRO_NO_PRESERVE_TEXTURE);
 al_set_new_bitmap_format(ALLEGRO_PIXEL_FORMAT_ANY_WITH_ALPHA);
 al_set_new_bitmap_depth(24);
 auto capacity=[](int requested,int previous){
  if(previous>=requested)return previous;
  const int rounded=(requested+63)/64*64;
  return std::max(rounded,std::min(2048,previous+previous/2));
 };
 const int capacity_w=capacity(w,target?al_get_bitmap_width(target.get()):0);
 const int capacity_h=capacity(h,target?al_get_bitmap_height(target.get()):0);
 Bitmap replacement(al_create_bitmap(capacity_w,capacity_h),al_destroy_bitmap);
 al_restore_state(&allocation);
 require(bool(replacement),"Could not allocate terrain depth target");
 target.swap(replacement);
}
}

struct Visuals::Data {
 mutable TerrainTimers timers;
 mutable std::map<const PreparedShape*,std::shared_ptr<TerrainGpuMesh>> fronts;
 std::map<std::string,std::shared_ptr<Texture>> images;
 std::map<const PreparedShape*,DepthSurface> depth;
 Projection decoration_plane;
 Point depth_origin;
 std::map<std::string,std::shared_ptr<SurfaceStyle>> styles;
 std::map<int,double> depth_margins;
 mutable Bitmap depth_target{nullptr,al_destroy_bitmap};
 mutable std::vector<ALLEGRO_VERTEX> scratch;
 mutable bool depth_failure_reported=false;
};
Visuals::Visuals():data_(std::make_unique<Data>()){}
Visuals::~Visuals()=default;
void Visuals::discard_gpu(){
 ++terrain_generation;
 data_->timers.discard();
 data_->fronts.clear();
 for(auto& entry:data_->depth)entry.second.mesh->gpu.reset();
 data_->depth_target.reset();
}

std::unique_ptr<Visuals> Visuals::prepare(const PsVectorWorld* world,const std::string& source,const Visuals* previous){
 require(world,"Missing vector world");
 std::map<std::string,cell::Material> catalog;
 for(const auto& item:cell::decode_materials(source))
  require(catalog.emplace(item.id,item).second,"Duplicate vector material: "+item.id);
 std::set<std::string> front, optional;
 auto visuals=std::unique_ptr<Visuals>(new Visuals());
 const auto& prepared=visual_world(world);
 visuals->data_->depth_origin=prepared.document().depth_origin;
 const auto& shared=prepared.document().shared_depth;
 const PreparedShape* legacy_plane=nullptr;
 const auto reference=level_depth(prepared.document());
 if(shared)visuals->data_->decoration_plane=projection_for(*shared);
 for(size_t index=0;index<prepared.shapes().size();++index){
  const auto& shape=prepared.shapes()[index];
  if(previous){
   auto old=previous->data_->fronts.find(shape.get());
   if(old!=previous->data_->fronts.end())visuals->data_->fronts.emplace(shape.get(),old->second);
  }
  front.insert(shape->definition.material);
  auto& layer_margin=visuals->data_->depth_margins[shape->definition.depth_step];
  const auto shape_depth=effective_depth(prepared.document(),shape->definition);
  if(!shape_depth)continue;
  const auto& depth=*shape_depth;
  if(!depth.side_material.empty())optional.insert(depth.side_material);
  auto neighbours=depth_neighbours(prepared,index,depth);
  auto found=previous?previous->data_->depth.find(shape.get()):visuals->data_->depth.end();
  const auto mesh=previous&&found!=previous->data_->depth.end()&&found->second.mesh->neighbours==neighbours?
                  found->second.mesh:prepare_depth(shape,std::move(neighbours));
  auto projection=projection_for(depth);
  if(shared)projection.step_pixels=shared->pixels;
  else if(shape->definition.extrusion.mode!=Extrusion::Level)projection.step_pixels=reference.pixels;
  if(!shared && (!legacy_plane ||
     (shape->definition.collision && !legacy_plane->definition.collision) ||
     (shape->definition.collision==legacy_plane->definition.collision &&
      shape->definition.visual_depth.pixels>legacy_plane->definition.visual_depth.pixels))){
   legacy_plane=shape.get();
   visuals->data_->decoration_plane=projection_for(shape->definition.visual_depth);
  }
  visuals->data_->depth.emplace(shape.get(),DepthSurface{mesh,std::move(projection)});
  const double margin=depth.pixels*(depth.parallax.x||depth.parallax.y?2:1);
  layer_margin=std::max(layer_margin,margin);
 }
 auto reuse=[&](const cell::Material& material){
  if(!previous)return false;
  auto old=previous->data_->images.find(material.id);
  if(old==previous->data_->images.end()||old->second->path!=material.texture||old->second->tint!=material.tint)return false;
  visuals->data_->images.emplace(material.id,old->second);
  return true;
 };
 std::vector<cell::Material> pending;
 for(const auto& id:front){
  const auto found=catalog.find(id);
  require(found!=catalog.end(),"Vector material missing: "+id);
  if(!reuse(found->second))pending.push_back(found->second);
 }
 auto textures=load_images(pending);
 DrawHold hold;
 for(size_t i=0;i<pending.size();++i)
  visuals->data_->images.emplace(pending[i].id,upload(pending[i],textures[i]));
 for(const auto& id:optional){
  if(front.count(id))continue;
  try{
   const auto found=catalog.find(id);
   require(found!=catalog.end(),"Material is not registered");
   if(!reuse(found->second)){
    auto side=load_images({found->second});
    visuals->data_->images.emplace(id,upload(found->second,side.front()));
   }
  }catch(const std::exception& e){
   logfile_message("Terrain side material '%s': %s. Using front material.",id.c_str(),e.what());
  }
 }
 prepare_surface_styles(visuals->data_->styles,visuals->data_->images,
                        previous?&previous->data_->styles:nullptr,previous?&previous->data_->images:nullptr);
 return visuals;
}

Point Visuals::decoration_offset(double z,Point camera) const{
 if(!data_->decoration_plane.depth.pixels || z>=.5)return {};
 const double fraction=1-2*std::max(0.,z);
 const auto rear=rear_offset(data_->decoration_plane,camera,data_->depth_origin);
 return {rear.x*fraction,rear.y*fraction};
}

// Graphite. Wall UVs use authored length. Camera parallax only changes the shear.
double Visuals::step_length()const{return data_->decoration_plane.depth.pixels;}

Point Visuals::extrusion_offset(double pixels,Point camera)const{
 auto projection=data_->decoration_plane;
 if(pixels<0)return rear_offset(projection,camera,data_->depth_origin);
 projection.depth.pixels=pixels;
 const double a=projection.depth.angle_degrees*3.14159265358979323846/180.;
 projection.offset={pixels*std::cos(a),pixels*std::sin(a)};
 return rear_offset(projection,camera,data_->depth_origin);
}

Point Visuals::depth_offset(int step,Point camera)const{
 if(!step||!data_->decoration_plane.depth.pixels)return {};
 const auto rear=rear_offset(data_->decoration_plane,camera,data_->depth_origin);
 return {rear.x*step,rear.y*step};
}

std::vector<size_t> Visuals::projected_shapes(const PsVectorWorld* world,double left,double top,double right,double bottom,Point camera,bool walls)const{
 const auto& prepared=visual_world(world);
 std::vector<size_t> visible;
 for(const auto& [step,wall_margin]:data_->depth_margins){
  const auto shift=depth_offset(step,camera);
  const double margin=walls?wall_margin:0;
  auto candidates=prepared.query(left-shift.x-margin,top-shift.y-margin,
                                 right-shift.x+margin,bottom-shift.y+margin);
  for(size_t index:candidates){
   const auto& shape=prepared.shapes()[index];
   if(shape->definition.depth_step!=step)continue;
   Point rear{};
   if(walls){
    auto found=data_->depth.find(shape.get());
    if(found!=data_->depth.end())rear=rear_offset(found->second.projection,camera,data_->depth_origin);
   }
   const auto& b=shape->bounds;
   if(b.right+shift.x+std::max(0.,rear.x)<=left||b.left+shift.x+std::min(0.,rear.x)>=right||
      b.bottom+shift.y+std::max(0.,rear.y)<=top||b.top+shift.y+std::min(0.,rear.y)>=bottom)
    continue;
   visible.push_back(index);
  }
 }
 std::sort(visible.begin(),visible.end());
 return visible;
}

std::vector<size_t> Visuals::visible_shapes(const PsVectorWorld* world,double left,double top,double right,double bottom)const{
 return projected_shapes(world,left,top,right,bottom,{(left+right)*.5,(top+bottom)*.5},true);
}

std::vector<size_t> Visuals::projected_fronts(const PsVectorWorld* world,double left,double top,double right,double bottom,Point camera)const{
 return projected_shapes(world,left,top,right,bottom,camera,false);
}

std::vector<RenderLayer> Visuals::visible_layers(const PsVectorWorld* world,double x,double y,double width,double height)const{
 require(world&&std::isfinite(x)&&std::isfinite(y)&&std::isfinite(width)&&std::isfinite(height)&&width>0&&height>0,"Invalid vector viewport");
 auto indices=visible_shapes(world,x-width*.5,y-height*.5,x+width*.5,y+height*.5);
 const auto& shapes=visual_world(world).shapes();
 std::map<LayerKey,std::vector<size_t>> groups;
 for(size_t index:indices){
  const auto& shape=*shapes[index];
  const auto& definition=shape.definition;
  if(definition.opacity==0)continue;
  if(!(definition.hidden_faces&face_bit(FaceGroup::Front)))
   groups[{float(definition.z),definition.depth_step,false}].push_back(index);
  if(data_->depth.count(&shape))
   groups[{projected_wall_z(definition),definition.depth_step,true}].push_back(index);
 }
 std::vector<RenderLayer> layers;
 layers.reserve(groups.size());
 // Composite relief after resolving its depth. Preserve the usual single opaque batch.
 for(auto& [key,indices]:groups){
  if(!key.walls){
   layers.push_back({key.z,key.depth_step,false,std::move(indices)});
   continue;
  }
  size_t first=0;
  while(first<indices.size()){
   const double opacity=shapes[indices[first]]->definition.opacity;
   size_t end=first+1;
   while(end<indices.size()&&shapes[indices[end]]->definition.opacity==opacity)++end;
   if(first==0&&end==indices.size())
    layers.push_back({key.z,key.depth_step,true,std::move(indices)});
   else
    layers.push_back({key.z,key.depth_step,true,std::vector<size_t>(indices.begin()+first,indices.begin()+end)});
   first=end;
  }
 }
 return layers;
}

void Visuals::draw_layer(const PsVectorWorld* world,const RenderLayer& layer,double x,double y,double width,double height)const{
 TerrainSubmission timing(data_->timers);
 const auto& prepared=visual_world(world);
 const auto shift=depth_offset(layer.depth_step,{x,y});
 const Point corner{x-width*.5-shift.x,y-height*.5-shift.y};
 auto style_for=[&](const std::string& id){
  const auto found=data_->styles.find(id);
  return found==data_->styles.end()?nullptr:found->second.get();
 };
 DrawHold hold;
 if(!layer.walls){
  for(size_t index:layer.indices){
   const auto& shape=*prepared.shapes()[index];
   const auto& definition=shape.definition;
   const auto front=data_->images.find(definition.material);
   require(front!=data_->images.end(),"Vector texture missing");
   const float brightness=float(definition.brightness);
   const float light=std::min(brightness,1.f);
   ps::render::CanvasEffect effect("terrain",definition.id.c_str(),brightness);
   SurfacePass material(effect?nullptr:style_for(front->first),brightness);
   ps::render::BrightnessScope boost(effect||material.active()?1.f:brightness);
   Triangles batch(front->second->image.get(),data_->scratch);
   const float opacity=float(definition.opacity);
   const float value=(effect?1.f:light)*opacity;
   // Lit meshes encode normals in RGB. The surface pass applies alpha after lighting.
   const auto tint=material.active()?al_map_rgba_f(.5f,.5f,1,opacity):al_map_rgba_f(value,value,value,opacity);
   if(!mesh_enabled() || !gpu_front(data_->fronts[&shape],shape,front->second->image.get(),corner,tint))
    draw_cap(batch,shape,corner,{},tint);
  }
  return;
 }
 std::vector<ProjectedDepth> relief;
 double left=width,top=height,right=0,bottom=0,max_depth=0;
 for(size_t index:layer.indices){
  const auto& shape=*prepared.shapes()[index];
  auto found=data_->depth.find(&shape);
  if(found==data_->depth.end())continue;
  const auto& surface=found->second;
  const auto offset=rear_offset(surface.projection,{x,y},data_->depth_origin);
  // Keep the layer depth scale stable even when clipping removes every edge
  // of one shape. A rear cap still requires its complete projected bounds.
  const auto& mesh=*surface.mesh;
  bool contributes=false;
  auto include=[&](double px,double py){
   left=std::min(left,px-corner.x);
   top=std::min(top,py-corner.y);
   right=std::max(right,px-corner.x);
   bottom=std::max(bottom,py-corner.y);
   contributes=true;
  };
  if(surface.projection.depth.rear_cap){
   const auto& b=shape.bounds;
   include(b.left+offset.x,b.top+offset.y);
   include(b.right+offset.x,b.bottom+offset.y);
  }
  for(const auto& edge:mesh.edges){
   if(edge.face&shape.definition.hidden_faces)continue;
   const double facing=(edge.end.y-edge.start.y)*offset.x-(edge.end.x-edge.start.x)*offset.y;
   if(!(facing>1e-8))continue;
   const double x0=std::min(edge.start.x,edge.end.x)+std::min(0.,offset.x);
   const double x1=std::max(edge.start.x,edge.end.x)+std::max(0.,offset.x);
   const double y0=std::min(edge.start.y,edge.end.y)+std::min(0.,offset.y);
   const double y1=std::max(edge.start.y,edge.end.y)+std::max(0.,offset.y);
   if(x1<corner.x-1 || x0>corner.x+width+1 || y1<corner.y-1 || y0>corner.y+height+1)continue;
   include(x0-1,y0-1);
   include(x1+1,y1+1);
  }
  if(contributes)relief.push_back({&surface,offset});
  max_depth=std::max(max_depth,surface.projection.depth.pixels);
 }
 const double x0=std::max(0.,std::floor(left)),y0=std::max(0.,std::floor(top));
 const double x1=std::min(width,std::ceil(right)),y1=std::min(height,std::ceil(bottom));
 const double span_x=x1-x0,span_y=y1-y0;
 if(!relief.empty()&&span_x>0&&span_y>0){
  try{
   auto* output=al_get_target_bitmap();
   require(output,"Missing terrain render target");
   // At wide editor zoom, the temporary target is bounded by the actual screen pixels.
   const int w=int(std::ceil(span_x*std::min(1.,al_get_bitmap_width(output)/width)));
   const int h=int(std::ceil(span_y*std::min(1.,al_get_bitmap_height(output)/height)));
   const float opacity=float(relief.front().surface->mesh->source->definition.opacity);
   const bool direct=opacity==1.f&&direct_terrain_target(output,width,height) &&
       shader_get_active()==shader_get_default() &&
       std::all_of(relief.begin(),relief.end(),[&](const ProjectedDepth& item){
        const auto& d=item.surface->mesh->source->definition;
        if(d.brightness!=1)return false;
        auto found=data_->images.find(item.surface->projection.depth.side_material);
        if(found==data_->images.end())found=data_->images.find(d.material);
        return found!=data_->images.end() && found->second->opaque && !style_for(found->first);
       });
   {
    ps::render::DepthTargetState state;
    auto& target=data_->depth_target;
    if(direct)ps_perf_count(PS_DIRECT,1);
    if(!direct){
     ps_perf_count(PS_TARGETS,1);
     ps_perf_count(PS_AREA,double(w)*h);
     prepare_depth_target(target,w,h);
     al_set_target_bitmap(target.get());
     ALLEGRO_TRANSFORM identity,projection;
     al_identity_transform(&identity);al_use_transform(&identity);
     al_identity_transform(&projection);
     al_orthographic_transform(&projection,0,0,-1,
            float(al_get_bitmap_width(target.get())*span_x/w),float(al_get_bitmap_height(target.get())*span_y/h),1);
     al_use_projection_transform(&projection);
     al_set_clipping_rectangle(0,0,w,h);
     al_set_blender(ALLEGRO_ADD,ALLEGRO_ONE,ALLEGRO_ZERO);
     al_clear_to_color(al_map_rgba(0,0,0,0));
    }
    al_set_render_state(ALLEGRO_DEPTH_TEST,1);
    al_set_render_state(ALLEGRO_DEPTH_FUNCTION,ALLEGRO_RENDER_LESS_EQUAL);
    al_set_render_state(ALLEGRO_WRITE_MASK,ALLEGRO_MASK_DEPTH|ALLEGRO_MASK_RGBA);
    al_clear_depth_buffer(1);
    require(shader_set_active(shader_get("alpha test")),"Could not activate terrain depth drawing");
    const Point local=direct?corner:Point{corner.x+x0,corner.y+y0};
    for(const auto& item:relief){
     const auto& mesh=*item.surface->mesh;
     const auto& shape=*mesh.source;
     const auto& definition=shape.definition;
     const auto& depth=item.surface->projection.depth;
     auto texture=data_->images.find(depth.side_material);
     if(texture==data_->images.end())texture=data_->images.find(definition.material);
     const float brightness=float(definition.brightness);
     const float rear_depth=front_depth+1.6f*float(depth.pixels/max_depth);
     ps::render::CanvasEffect effect("terrain",definition.id.c_str(),brightness);
     SurfacePass material(effect?nullptr:style_for(texture->first),brightness);
     ps::render::BrightnessScope boost(effect||material.active()?1.f:brightness);
     const float light=effect?1.f:std::min(brightness,1.f);
     Triangles batch(texture->second->image.get(),data_->scratch);
     if(gpu_relief(mesh,texture->second->image.get(),local,item.offset,rear_depth,
                   float(depth.pixels),light,material.active(),depth.rear_cap))continue;
     if(depth.rear_cap){
      const auto tint=material.active()?al_map_rgba_f(.5f,.5f,1,1):al_map_rgba_f(light*.60f,light*.60f,light*.60f,1);
      draw_cap(batch,shape,local,item.offset,tint,rear_depth);
     }
     draw_sides(batch,mesh,local,item.offset,rear_depth,float(depth.pixels),light,material.active());
    }
   }
   if(!direct){
    auto tint=al_map_rgba_f(opacity,opacity,opacity,opacity);
    al_draw_tinted_scaled_bitmap(data_->depth_target.get(),tint,0,0,w,h,float(x0),float(y0),float(span_x),float(span_y),0);
   }
  }catch(const std::exception& e){
   if(!data_->depth_failure_reported)logfile_message("Terrain extrusion unavailable: %s. Drawing the front faces.",e.what());
   data_->depth_failure_reported=true;
  }
 }

}

void Visuals::draw(const PsVectorWorld* world,double x,double y,double width,double height)const{
 for(const auto& layer:visible_layers(world,x,y,width,height))draw_layer(world,layer,x,y,width,height);
}
}
