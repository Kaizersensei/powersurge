// Database prefab graph validation. Runtime placement and export are not bound yet. Signed: President.
#pragma once
#include "documents.hpp"
#include "brightness.hpp"
#include "../vector_terrain/tools.hpp"
#include "../vector_terrain/collision.hpp"
#include "../vector_terrain/world.hpp"
#include <cmath>
#include <limits>
#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <stdexcept>
#include <random>
#include <cstdio>
#include <initializer_list>
#include <cstdint>

namespace ps::authoring {
struct PrefabDependencies {
 std::set<std::string> materials, images, definitions, actors, objects;
};
inline void prefab_require(bool okay,const char* message){if(!okay)throw std::runtime_error(message);}
inline std::string prefab_text(const Json& value,const char* key,bool allow_empty=false){
 prefab_require(value.is_object()&&value.contains(key)&&value[key].is_string(),"Prefab text field required");
 auto text=value[key].get<std::string>();
 prefab_require((allow_empty||!text.empty())&&text.size()<=256,"Invalid prefab text length");
 for(unsigned char c:text)prefab_require(c>=32&&c!=127,"Invalid prefab text character");
 return text;
}
inline double prefab_number(const Json& value){prefab_require(value.is_number(),"Prefab transform requires numbers");double n=value.get<double>();prefab_require(std::isfinite(n),"Prefab transform must be finite");return n;}
inline void prefab_transform(const Json& node){
 prefab_require(node.contains("transform")&&node["transform"].is_object(),"Prefab transform required");auto& t=node["transform"];
 prefab_require(t.contains("position")&&t["position"].is_array()&&t["position"].size()==2&&t.contains("scale")&&t["scale"].is_array()&&t["scale"].size()==2&&t.contains("rotation"),"Invalid prefab transform");
 prefab_number(t["position"][0]);prefab_number(t["position"][1]);prefab_number(t["rotation"]);
 prefab_require(std::abs(prefab_number(t["scale"][0]))>1e-9&&std::abs(prefab_number(t["scale"][1]))>1e-9,"Prefab scale must be nonzero");
}
inline bool prefab_decoration_path(const std::string& path){
 if(path.rfind("images/decoration/",0)!=0||path.find('\\')!=path.npos||path.find(':')!=path.npos)return false;
 auto relative=fs::u8path(path);auto extension=relative.extension().u8string();std::transform(extension.begin(),extension.end(),extension.begin(),[](unsigned char c){return char(std::tolower(c));});if(relative.is_absolute()||extension!=".png")return false;
 for(auto& part:relative)if(part.empty()||part=="."||part=="..")return false;
 return true;
}
inline std::vector<PrefabDependencyDiagnostic> prefab_dependency_report(const PrefabDependencies& deps,const std::set<std::string>& materials,bool material_registry_available,const std::function<std::string(const std::string&)>& image_status){
 std::vector<PrefabDependencyDiagnostic> result;
 for(const auto& id:deps.materials)result.push_back({"material",id,!material_registry_available?"not checked":materials.count(id)?"available":"missing"});
 for(const auto& id:deps.images)result.push_back({"image",id,image_status(id)});
 for(const auto& id:deps.actors)result.push_back({"actor definition",id,"not checked"});
 for(const auto& id:deps.objects)result.push_back({"object definition",id,"not checked"});
 return result;
}
// Validate known authored fields without discarding unknown forward-compatible metadata.
inline void prefab_validate_entity_instance(const Json& node){
 if(!node.contains("instance"))return;
 const auto& data=node.at("instance");
 prefab_require(data.is_object(),"Prefab entity instance must be an object");
 auto script=prefab_text(data,"script_class");
 prefab_require(script.size()<128,"Prefab entity script class is too long");
 if(node.contains("name"))prefab_require(prefab_text(node,"name",true).size()<128,"Prefab entity label is too long");
 if(data.contains("event"))prefab_text(data,"event");
 prefab_require(data.contains("parameters")&&data.at("parameters").is_array()&&data.at("parameters").size()<=4096,"Prefab entity parameters must be an array within host capacity");
 std::set<std::string> keys;
 for(const auto& parameter:data.at("parameters")){
  prefab_require(parameter.is_object(),"Prefab entity parameter must be an object");
  auto key=prefab_text(parameter,"key"),type=prefab_text(parameter,"type");
  prefab_require(key.size()<64&&keys.insert(key).second,"Duplicate or oversized prefab entity parameter");
  for(unsigned char c:key)prefab_require((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_',"Invalid prefab entity parameter key");
  prefab_require(parameter.contains("value"),"Prefab entity parameter value required");
  if(type=="bool")prefab_require(parameter.at("value").is_boolean(),"Prefab entity boolean parameter required");
  else if(type=="number"){
   prefab_require(parameter.at("value").is_number(),"Prefab entity numeric parameter required");
   prefab_require(std::isfinite(parameter.at("value").get<double>()),"Prefab entity numeric parameter must be finite");
  }else throw std::runtime_error("Unsupported prefab entity parameter type");
 }
}
inline PrefabDependencies validate_prefab(const Json& record){
 prefab_require(prefab_text(record,"kind")=="prefab","Expected prefab record");auto id=prefab_text(record,"id");
 prefab_require(id.rfind("prefab:",0)==0&&id.size()>7,"Prefab ID must begin with prefab:");prefab_text(record,"name");
 prefab_require(record.contains("version")&&record["version"].is_number_integer()&&record["version"]==1,"Unsupported prefab version");
 prefab_require(record.contains("nodes")&&record["nodes"].is_array(),"Prefab nodes required");
 if(record.contains("tags")){
  const auto& tags=record.at("tags");prefab_require(tags.is_array()&&tags.size()<=32,"Prefab tags must be an array of at most 32 entries");std::set<std::string> seen;
  for(const auto& item:tags){prefab_require(item.is_string(),"Prefab tag must be text");auto tag=item.get<std::string>();prefab_require(!tag.empty()&&tag.size()<=64&&tag.front()!=' '&&tag.back()!=' ',"Invalid prefab tag length or spacing");for(unsigned char c:tag)prefab_require(c>=32&&c!=127&&c!=',',"Invalid prefab tag character");prefab_require(seen.insert(tag).second,"Duplicate prefab tag");}
 }
 if(record.contains("capture_anchor")){const auto& a=record.at("capture_anchor");prefab_require(a.is_array()&&a.size()==2,"Invalid prefab capture anchor");for(const auto& v:a)prefab_require(std::abs(prefab_number(v))<=1e9,"Prefab capture anchor outside supported coordinates");}
 if(record.contains("capture_level"))prefab_text(record,"capture_level");
 std::set<std::string> retired;
 if(record.contains("retired_ids")){prefab_require(record["retired_ids"].is_array(),"Retired prefab IDs must be an array");for(const auto& item:record["retired_ids"]){prefab_require(item.is_string(),"Retired prefab ID must be text");auto id=item.get<std::string>();prefab_require(!id.empty()&&id.size()<=256,"Invalid retired prefab ID");for(unsigned char c:id)prefab_require(c>=32&&c!=127,"Invalid retired prefab ID character");prefab_require(retired.insert(id).second,"Duplicate retired prefab ID");}}
 struct Entry {std::string parent,kind;};std::map<std::string,Entry> nodes;PrefabDependencies deps;
 for(auto& node:record["nodes"]){
  auto node_id=prefab_text(node,"id"),kind=prefab_text(node,"kind"),parent=prefab_text(node,"parent",true);prefab_transform(node);
  prefab_require(!retired.count(node_id),"Active prefab member uses a retired ID");
  prefab_require(nodes.emplace(node_id,Entry{parent,kind}).second,"Duplicate prefab member ID");
  if(node.contains("name"))prefab_text(node,"name",true);
  if(kind=="group")continue;
  if(kind=="terrain"){
   prefab_require(node.contains("shape")&&node["shape"].is_object(),"Terrain member needs a vector shape");
   Json document={{"format","powersurge-vector-terrain"},{"version",1},{"shapes",Json::array({node["shape"]})}};
   auto parsed=ps::vector_terrain::decode(document.dump());prefab_require(parsed.shapes.size()==1&&!parsed.shapes[0].contours.empty(),"Terrain requires one shape with contours");
   for(const auto& contour:parsed.shapes[0].contours)prefab_require(contour.closed,"Prefab terrain must be closed");
   deps.materials.insert(parsed.shapes[0].material);
  }else if(kind=="decoration"){
   auto source=prefab_text(node,"source");prefab_require(prefab_decoration_path(source),"Decoration source must be a PNG below images/decoration");
   if(node.contains("flip_x"))prefab_require(node["flip_x"].is_boolean(),"Decoration horizontal flip must be boolean");
   if(node.contains("flip_y"))prefab_require(node["flip_y"].is_boolean(),"Decoration vertical flip must be boolean");
   if(node.contains("z")){double z=prefab_number(node["z"]);prefab_require(z>=0&&z<=1,"Decoration Z-layer must be between 0 and 1");}
   if(node.contains("depth_card"))prefab_require(node.at("depth_card").is_boolean(),"Invalid decoration depth orientation");
   if(node.contains("depth_step")){prefab_require(node["depth_step"].is_number_integer(),"Decoration depth must be an integer");auto n=node["depth_step"].get<double>();prefab_require(n>=std::numeric_limits<int>::min()&&n<=std::numeric_limits<int>::max(),"Decoration depth out of range");}
   (void)brightness_read(node);
   if(node.contains("opacity")){
    double opacity=prefab_number(node.at("opacity"));
    prefab_require(opacity>=0&&opacity<=1,"Decoration opacity must be between 0 and 1");
   }
   deps.images.insert(source);
  }else if(kind=="actor"||kind=="object"){auto reference=prefab_text(node,"definition");prefab_validate_entity_instance(node);deps.definitions.insert(reference);(kind=="actor"?deps.actors:deps.objects).insert(reference);}
  else throw std::runtime_error("Unsupported prefab member kind");
 }
 for(auto& entry:nodes){auto& parent=entry.second.parent;if(!parent.empty()){auto it=nodes.find(parent);prefab_require(it!=nodes.end()&&it->second.kind=="group","Prefab parent must identify a group");}}
 // Follow parent links once per node, marking finished chains to avoid recursion.
 std::map<std::string,int> state;
 for(auto& entry:nodes){std::string next=entry.first;std::vector<std::string> chain;while(!next.empty()&&state[next]==0){state[next]=1;chain.push_back(next);next=nodes.at(next).parent;}prefab_require(next.empty()||state[next]!=1,"Prefab parent cycle");for(auto& part:chain)state[part]=2;}
 return deps;
}
// Full affine matrices retain shear caused by rotated non-uniform parent scales.
struct PrefabMatrix {double xx=1,xy=0,yx=0,yy=1,tx=0,ty=0;};
inline PrefabMatrix prefab_multiply(const PrefabMatrix& a,const PrefabMatrix& b){
 PrefabMatrix m{a.xx*b.xx+a.xy*b.yx,a.xx*b.xy+a.xy*b.yy,a.yx*b.xx+a.yy*b.yx,a.yx*b.xy+a.yy*b.yy,a.xx*b.tx+a.xy*b.ty+a.tx,a.yx*b.tx+a.yy*b.ty+a.ty};
 prefab_require(std::isfinite(m.xx)&&std::isfinite(m.xy)&&std::isfinite(m.yx)&&std::isfinite(m.yy)&&std::isfinite(m.tx)&&std::isfinite(m.ty),"Composed prefab transform overflow");return m;
}
inline PrefabMatrix prefab_local_matrix(const Json& node){
 prefab_transform(node);const auto& t=node.at("transform");double angle=prefab_number(t.at("rotation"))*(3.14159265358979323846/180.0),c=std::cos(angle),s=std::sin(angle),sx=prefab_number(t.at("scale")[0]),sy=prefab_number(t.at("scale")[1]);
 return {c*sx,-s*sy,s*sx,c*sy,prefab_number(t.at("position")[0]),prefab_number(t.at("position")[1])};
}
inline std::map<std::string,PrefabMatrix> prefab_composed_transforms(const Json& record){
 validate_prefab(record);std::map<std::string,const Json*> nodes;std::map<std::string,PrefabMatrix> result;
 for(const auto& node:record.at("nodes"))nodes.emplace(prefab_text(node,"id"),&node);
 for(const auto& entry:nodes){std::vector<std::string> pending;auto id=entry.first;
  while(!id.empty()&&!result.count(id)){pending.push_back(id);id=prefab_text(*nodes.at(id),"parent",true);}
  PrefabMatrix parent=id.empty()?PrefabMatrix{}:result.at(id);
  while(!pending.empty()){id=pending.back();pending.pop_back();parent=prefab_multiply(parent,prefab_local_matrix(*nodes.at(id)));result.emplace(id,parent);}
 }
 return result;
}
// Keep the authored shape transform separate: outline expansion happens in shape-local space.
// The full order is node_to_world * shape transform * local geometry.
inline std::string prefab_terrain_runtime_id(const std::string& instance,const std::string& member){return std::to_string(instance.size())+":"+instance+member;}
inline bool prefab_parse_terrain_runtime_id(const std::string& value,std::string& instance,std::string& member){
 auto separator=value.find(':');if(separator==std::string::npos||separator==0||separator>3||(separator>1&&value[0]=='0'))return false;
 size_t length=0;for(size_t i=0;i<separator;++i){unsigned char c=value[i];if(c<'0'||c>'9')return false;length=length*10+size_t(c-'0');}
 if(length==0||length>256||value.size()<=separator+1+length||value.size()-separator-1-length>256)return false;
 instance=value.substr(separator+1,length);member=value.substr(separator+1+length);return true;
}
struct PrefabTerrainMember {
 std::string instance_id, member_id;
 ps::vector_terrain::Shape shape;
 PrefabMatrix node_to_world;
};
inline void prefab_validate_instance(const std::string& instance_id,const PrefabMatrix& instance_to_world){
 prefab_text(Json{{"id",instance_id}},"id");
 prefab_require(std::isfinite(instance_to_world.xx)&&std::isfinite(instance_to_world.xy)&&std::isfinite(instance_to_world.yx)&&std::isfinite(instance_to_world.yy)&&std::isfinite(instance_to_world.tx)&&std::isfinite(instance_to_world.ty),"Invalid prefab instance transform");
 long double determinant=(long double)instance_to_world.xx*instance_to_world.yy-(long double)instance_to_world.xy*instance_to_world.yx;
 prefab_require(std::isfinite(determinant)&&determinant!=0,"Prefab instance transform must be invertible");
}
inline std::vector<PrefabTerrainMember> prefab_prepare_terrain_members(const Json& record,const std::string& instance_id,const PrefabMatrix& instance_to_world){
 prefab_validate_instance(instance_id,instance_to_world);auto transforms=prefab_composed_transforms(record);std::vector<PrefabTerrainMember> result;
 for(const auto& node:record.at("nodes"))if(prefab_text(node,"kind")=="terrain"){
  auto id=prefab_text(node,"id");
  Json document={{"format","powersurge-vector-terrain"},{"version",1},{"shapes",Json::array({node.at("shape")})}};
  auto parsed=ps::vector_terrain::decode(document.dump());
  result.push_back({instance_id,id,std::move(parsed.shapes.at(0)),prefab_multiply(instance_to_world,transforms.at(id))});
 }
 return result;
}
// Image-space flips are applied to texture coordinates before the parent transform.
struct PrefabDecorationMember {std::string instance_id,member_id,source;PrefabMatrix node_to_world;double z=.5,brightness=1.;bool flip_x=false,flip_y=false;int depth_step=0;double opacity=1.;bool depth_card=false;};
struct PrefabDecorationVertex {ps::vector_terrain::Point position;double u=0,v=0;};
inline std::vector<PrefabDecorationMember> prefab_prepare_decoration_members(const Json& record,const std::string& instance_id,const PrefabMatrix& instance_to_world){
 prefab_validate_instance(instance_id,instance_to_world);auto transforms=prefab_composed_transforms(record);std::vector<PrefabDecorationMember> result;
 for(const auto& node:record.at("nodes"))if(prefab_text(node,"kind")=="decoration"){
  auto id=prefab_text(node,"id");result.push_back({instance_id,id,prefab_text(node,"source"),prefab_multiply(instance_to_world,transforms.at(id)),node.value("z",.5),brightness_read(node),node.value("flip_x",false),node.value("flip_y",false),node.value("depth_step",0),node.value("opacity",1.),node.value("depth_card",false)});
 }
 return result;
}
inline std::array<PrefabDecorationVertex,4> prefab_decoration_quad(const PrefabDecorationMember& member,int width,int height){
 prefab_require(width>0&&height>0,"Decoration image dimensions must be positive");const auto& m=member.node_to_world;prefab_validate_instance(member.instance_id,m);
 std::array<PrefabDecorationVertex,4> vertices{};const double xs[]={0.,double(width),double(width),0.},ys[]={0.,0.,double(height),double(height)};
 for(size_t i=0;i<vertices.size();++i){double x=m.xx*xs[i]+m.xy*ys[i]+m.tx,y=m.yx*xs[i]+m.yy*ys[i]+m.ty;prefab_require(std::isfinite(x)&&std::isfinite(y)&&std::abs(x)<=1e9&&std::abs(y)<=1e9,"Prefab decoration outside supported coordinates");vertices[i]={{x,y},member.flip_x?double(width)-xs[i]:xs[i],member.flip_y?double(height)-ys[i]:ys[i]};}
 return vertices;
}
inline bool prefab_decoration_quad_contains(const std::array<PrefabDecorationVertex,4>& quad,double x,double y){
 if(!std::isfinite(x)||!std::isfinite(y))return false;bool positive=false,negative=false;const auto o=quad[0].position,a1=quad[1].position,a3=quad[3].position;double area=(a1.x-o.x)*(a3.y-o.y)-(a1.y-o.y)*(a3.x-o.x);
 for(size_t i=0;i<4;i++){const auto a=quad[i].position,b=quad[(i+1)%4].position;double cross=(b.x-a.x)*(y-a.y)-(b.y-a.y)*(x-a.x);if(!std::isfinite(cross))return false;positive|=cross>0;negative|=cross<0;}
 return std::isfinite(area)&&area!=0&&!(positive&&negative);
}
// Prepared geometry is transient; it never replaces the editable vector definition.
struct PrefabTerrainGeometry {
 PrefabTerrainMember member;
 ps::vector_terrain::Region region;
 std::vector<ps::vector_terrain::Triangle> triangles;
 ps::vector_terrain::CollisionSource collision;
};
inline PrefabTerrainGeometry prefab_prepare_terrain_geometry(const PrefabTerrainMember& member,double world_tolerance){
 const auto& m=member.node_to_world;
 prefab_require(std::isfinite(world_tolerance)&&world_tolerance>0,"Invalid prefab terrain tolerance");
 prefab_require(std::isfinite(m.xx)&&std::isfinite(m.xy)&&std::isfinite(m.yx)&&std::isfinite(m.yy)&&std::isfinite(m.tx)&&std::isfinite(m.ty),"Invalid prefab terrain transform");
 long double determinant=(long double)m.xx*m.yy-(long double)m.xy*m.yx;
 prefab_require(std::isfinite(determinant)&&determinant!=0,"Prefab terrain transform must be invertible");
 // The Frobenius norm is a conservative upper bound on magnification.
 double magnification=std::hypot(std::hypot(m.xx,m.xy),std::hypot(m.yx,m.yy));
 prefab_require(std::isfinite(magnification)&&magnification>0,"Invalid prefab terrain magnification");
 double tolerance=world_tolerance/magnification;
 prefab_require(std::isfinite(tolerance)&&tolerance>0,"Invalid prefab terrain local tolerance");
 auto region=ps::vector_terrain::coverage(member.shape,tolerance);
 for(auto& ring:region.rings){
  for(auto& point:ring){double x=m.xx*point.x+m.xy*point.y+m.tx,y=m.yx*point.x+m.yy*point.y+m.ty;prefab_require(std::isfinite(x)&&std::isfinite(y)&&std::abs(x)<=1e9&&std::abs(y)<=1e9,"Prefab terrain outside supported coordinates");point={x,y};}
  if(determinant<0)std::reverse(ring.begin(),ring.end());
 }
 auto triangles=ps::vector_terrain::triangulate(region);
 auto collision=ps::vector_terrain::prepare_collision(member.shape,region);
 // Length-prefixing makes the pair unambiguous without restricting member names.
 collision.shape_id=prefab_terrain_runtime_id(member.instance_id,member.member_id);
 return {member,std::move(region),std::move(triangles),std::move(collision)};
}
using PrefabTerrainCache=std::map<std::string,std::shared_ptr<const ps::vector_terrain::PreparedShape>>;
inline std::vector<std::shared_ptr<const ps::vector_terrain::PreparedShape>> prefab_prepare_world_shapes(const Json& record,const std::string& instance_id,const PrefabMatrix& instance_to_world,double tolerance,const PrefabTerrainCache* previous=nullptr){
 prefab_require(std::isfinite(tolerance)&&tolerance>0,"Invalid prefab terrain tolerance");std::vector<std::shared_ptr<const ps::vector_terrain::PreparedShape>> result;
 for(const auto& member:prefab_prepare_terrain_members(record,instance_id,instance_to_world)){
  const auto& m=member.node_to_world;auto id=prefab_terrain_runtime_id(member.instance_id,member.member_id);auto source=ps::vector_terrain::encode(ps::vector_terrain::Document{{member.shape}});auto signature=Json::array({"prefab-terrain-v1",source,m.xx,m.xy,m.yx,m.yy,m.tx,m.ty,tolerance}).dump();
  if(previous){auto found=previous->find(id);if(found!=previous->end()&&found->second&&found->second->signature==signature){result.push_back(found->second);continue;}}
  auto geometry=prefab_prepare_terrain_geometry(member,tolerance);auto shape=std::make_shared<ps::vector_terrain::PreparedShape>();
  shape->definition=geometry.member.shape;shape->definition.id=geometry.collision.shape_id;shape->signature=std::move(signature);shape->region=std::move(geometry.region);shape->triangles=std::move(geometry.triangles);shape->collision=std::move(geometry.collision);result.push_back(std::move(shape));
 }
 return result;
}
inline std::set<std::string> prefab_reserved_ids(const Json& record){
 std::set<std::string> ids;for(const auto& node:record.at("nodes"))ids.insert(node.at("id").get<std::string>());if(record.contains("retired_ids"))for(const auto& item:record.at("retired_ids"))ids.insert(item.get<std::string>());return ids;
}
inline std::string prefab_fresh_member_id(std::set<std::string>& ids,const char* prefix){
 static std::random_device random;
 for(int attempt=0;attempt<128;attempt++){char suffix[33];std::snprintf(suffix,sizeof suffix,"%08x%08x%08x%08x",unsigned(random()),unsigned(random()),unsigned(random()),unsigned(random()));std::string id=std::string(prefix)+"-"+suffix;if(ids.insert(id).second)return id;}
 throw std::runtime_error("Unable to generate a unique prefab member ID");
}
inline std::string prefab_member_id(const Json& record,const char* prefix){auto ids=prefab_reserved_ids(record);return prefab_fresh_member_id(ids,prefix);}
inline std::string prefab_add_group(Json& record,const std::string& parent){
 validate_prefab(record);auto id=prefab_member_id(record,"group");
 Json copy=record;copy["nodes"].push_back({{"id",id},{"name","Group"},{"kind","group"},{"parent",parent},{"transform",{{"position",{0,0}},{"rotation",0},{"scale",{1,1}}}}});validate_prefab(copy);record=std::move(copy);return id;
}
inline std::string prefab_add_terrain(Json& record,const std::string& parent,ps::vector_terrain::Template type,const std::string& material,double width,double height){
 validate_prefab(record);auto id=prefab_member_id(record,"terrain");auto shape=ps::vector_terrain::make_template(type,id+"-shape",material,width,height);auto encoded=Json::parse(ps::vector_terrain::encode(ps::vector_terrain::Document{{shape}}));
 Json copy=record;copy["nodes"].push_back({{"id",id},{"name",shape.name},{"kind","terrain"},{"parent",parent},{"transform",{{"position",{0,0}},{"rotation",0},{"scale",{1,1}}}},{"shape",encoded["shapes"][0]}});validate_prefab(copy);record=std::move(copy);return id;
}
inline std::string prefab_add_decoration(Json& record,const std::string& parent,const std::string& source){
 validate_prefab(record);prefab_require(prefab_decoration_path(source),"Decoration source must be a PNG below images/decoration");auto id=prefab_member_id(record,"decoration");
 Json copy=record;copy["nodes"].push_back({{"id",id},{"name","Decoration"},{"kind","decoration"},{"parent",parent},{"transform",{{"position",{0,0}},{"rotation",0},{"scale",{1,1}}}},{"source",source},{"z",0.5},{"brightness_factor",1.0},{"flip_x",false},{"flip_y",false}});validate_prefab(copy);record=std::move(copy);return id;
}
inline ps::vector_terrain::Point prefab_capture_parent(const Json& record,const std::string& parent){
 if(parent.empty())return {};auto matrices=prefab_composed_transforms(record);auto found=matrices.find(parent);prefab_require(found!=matrices.end(),"Prefab capture parent is missing");const auto& m=found->second;constexpr double epsilon=1e-9;prefab_require(std::abs(m.xx-1)<epsilon&&std::abs(m.yy-1)<epsilon&&std::abs(m.xy)<epsilon&&std::abs(m.yx)<epsilon,"Capture into rotated or scaled groups is not supported; choose the root or a translation-only group");return {m.tx,m.ty};
}
inline void prefab_capture_source_level(Json& record,const std::string& level){
 prefab_text(Json{{"id",level}},"id");if(record.contains("capture_level"))prefab_require(prefab_text(record,"capture_level")==level,"Capture source level differs; use a different prefab");else record["capture_level"]=level;
}
inline ps::vector_terrain::Point prefab_capture_anchor(Json& record,ps::vector_terrain::Point source){
 prefab_require(std::isfinite(source.x)&&std::isfinite(source.y)&&std::abs(source.x)<=1e9&&std::abs(source.y)<=1e9,"Capture origin outside supported coordinates");
 if(!record.contains("capture_anchor")){for(const auto& node:record.at("nodes"))prefab_require(prefab_text(node,"kind")=="group","Existing members have no capture anchor; define one or use a new prefab");record["capture_anchor"]=Json::array({source.x,source.y});}const auto& a=record.at("capture_anchor");prefab_require(a.is_array()&&a.size()==2,"Invalid prefab capture anchor");return {prefab_number(a[0]),prefab_number(a[1])};
}
inline std::string prefab_capture_decoration(Json& record,const std::string& parent,const std::string& source,const std::string& name,double z,double brightness,bool flip_x,bool flip_y){
 Json copy=record;auto id=prefab_add_decoration(copy,parent,source);auto& node=copy["nodes"].back();if(!name.empty())node["name"]=name;node["z"]=z;brightness_write(node,brightness);node["flip_x"]=flip_x;node["flip_y"]=flip_y;validate_prefab(copy);record=std::move(copy);return id;
}
inline std::string prefab_capture_decoration_at(Json& record,const std::string& parent,const std::string& source,const std::string& name,double z,double brightness,bool flip_x,bool flip_y,ps::vector_terrain::Point position){
 validate_prefab(record);auto parent_offset=prefab_capture_parent(record,parent);Json copy=record;auto anchor=prefab_capture_anchor(copy,position);auto id=prefab_capture_decoration(copy,parent,source,name,z,brightness,flip_x,flip_y);double x=position.x-anchor.x-parent_offset.x,y=position.y-anchor.y-parent_offset.y;prefab_require(std::isfinite(x)&&std::isfinite(y),"Decoration capture offset overflow");copy["nodes"].back()["transform"]["position"]=Json::array({x,y});validate_prefab(copy);record=std::move(copy);return id;
}
// Preserve the level placement's upper-left bounds when rotating about the image origin.
inline void prefab_capture_decoration_orientation(Json& node,int turns,int width,int height){
 prefab_require(turns>=0&&turns<4,"Invalid decoration orientation");if(!turns)return;
 prefab_require(width>0&&height>0,"Rotated decoration requires image dimensions");auto& transform=node.at("transform");auto& position=transform.at("position");
 if(turns==1||turns==2)position[0]=prefab_number(position[0])+(turns==1?height:width);
 if(turns==2||turns==3)position[1]=prefab_number(position[1])+(turns==2?height:width);
 transform["rotation"]=turns*90;
}
inline std::string prefab_capture_terrain(Json& record,const std::string& parent,const std::string& encoded){
 validate_prefab(record);auto parent_offset=prefab_capture_parent(record,parent);auto selected=ps::vector_terrain::decode(encoded);prefab_require(!selected.shapes.empty(),"Select terrain to capture");
 for(const auto& shape:selected.shapes){prefab_require(!shape.contours.empty(),"Captured terrain has no contours");for(const auto& contour:shape.contours)prefab_require(contour.closed,"Only closed terrain can be captured");}
 Json copy=record;const auto pivot=prefab_capture_anchor(copy,selected.shapes.front().transform.position);auto reserved=prefab_reserved_ids(copy);std::string target=parent,selected_id;
 if(selected.shapes.size()>1){auto group=prefab_fresh_member_id(reserved,"group");copy["nodes"].push_back({{"id",group},{"name","Captured terrain"},{"kind","group"},{"parent",parent},{"transform",{{"position",{0,0}},{"rotation",0},{"scale",{1,1}}}}});target=group;selected_id=group;}
 for(auto shape:selected.shapes){
  auto id=prefab_fresh_member_id(reserved,"terrain");double x=shape.transform.position.x-pivot.x-parent_offset.x,y=shape.transform.position.y-pivot.y-parent_offset.y;prefab_require(std::isfinite(x)&&std::isfinite(y),"Terrain capture offset overflow");shape.id=id+"-shape";shape.transform.position={0,0};
  auto data=Json::parse(ps::vector_terrain::encode(ps::vector_terrain::Document{{shape}}));copy["nodes"].push_back({{"id",id},{"name",shape.name},{"kind","terrain"},{"parent",target},{"transform",{{"position",{x,y}},{"rotation",0},{"scale",{1,1}}}},{"shape",data["shapes"][0]}});if(selected_id.empty())selected_id=id;
 }
 validate_prefab(copy);record=std::move(copy);return selected_id;
}
inline void prefab_reparent(Json& record,const std::string& id,const std::string& parent){
 Json copy=record;bool found=false;for(auto& node:copy.at("nodes"))if(node.at("id")==id){node["parent"]=parent;found=true;break;}prefab_require(found,"Prefab member no longer exists");validate_prefab(copy);record=std::move(copy);
}
inline void prefab_reparent_in_place(Json& record,const std::string& id,const std::string& parent){
 validate_prefab(record);const Json* member=nullptr;for(const auto& node:record.at("nodes"))if(prefab_text(node,"id")==id){member=&node;break;}prefab_require(member!=nullptr,"Prefab member no longer exists");
 auto old_parent=prefab_text(*member,"parent",true);if(old_parent==parent)return;auto old_offset=prefab_capture_parent(record,old_parent),new_offset=prefab_capture_parent(record,parent);
 const auto& position=member->at("transform").at("position");double x=prefab_number(position[0])+old_offset.x-new_offset.x,y=prefab_number(position[1])+old_offset.y-new_offset.y;prefab_require(std::isfinite(x)&&std::isfinite(y),"Reparented position overflow");
 Json copy=record;prefab_reparent(copy,id,parent);for(auto& node:copy.at("nodes"))if(prefab_text(node,"id")==id){node["transform"]["position"]=Json::array({x,y});break;}validate_prefab(copy);record=std::move(copy);
}
inline bool prefab_has_children(const Json& record,const std::string& id){for(const auto& node:record.at("nodes"))if(node.at("parent")==id)return true;return false;}
inline std::set<std::string> prefab_blocked_parents(const Json& record,const std::string& id){
 std::map<std::string,std::vector<std::string>> children;for(const auto& node:record.at("nodes"))children[node.at("parent").get<std::string>()].push_back(node.at("id").get<std::string>());
 std::set<std::string> blocked;std::vector<std::string> pending{id};while(!pending.empty()){auto next=std::move(pending.back());pending.pop_back();if(!blocked.insert(next).second)continue;auto found=children.find(next);if(found!=children.end())pending.insert(pending.end(),found->second.begin(),found->second.end());}return blocked;
}
inline void prefab_copy_known_fields(const Json& value,std::initializer_list<const char*> allowed){
 prefab_require(value.is_object(),"Invalid prefab copy data");for(auto it=value.begin();it!=value.end();++it){bool known=false;for(auto key:allowed)if(it.key()==key){known=true;break;}prefab_require(known,"Cannot duplicate members with unsupported fields; original is intact");}
}
inline void prefab_copy_check_member(const Json& node){
 auto kind=prefab_text(node,"kind");prefab_require(kind=="group"||kind=="terrain"||kind=="decoration","Duplicating actor or object members is not available yet");
 if(kind=="group")prefab_copy_known_fields(node,{"id","name","kind","parent","transform"});
 else if(kind=="decoration")prefab_copy_known_fields(node,{"id","name","kind","parent","transform","source","z","brightness","brightness_factor","opacity","flip_x","flip_y","depth_step","depth_card"});
 else {
  prefab_copy_known_fields(node,{"id","name","kind","parent","transform","shape"});const auto& shape=node.at("shape");
  prefab_copy_known_fields(shape,{"id","name","material","position","rotation","scale","collision","route","z","brightness","brightness_factor","opacity","blend","blend_cells","filled","outline_width","contours","frame","visual_depth","depth_enabled","hidden_faces","depth_step","depth_pixels","depth_steps","action_step","wall_z"});
  for(const auto& contour:shape.at("contours")){prefab_copy_known_fields(contour,{"id","closed","hole","width","nodes","samples"});for(const auto& point:contour.at("nodes"))prefab_copy_known_fields(point,{"id","position","in","out","curve"});}
 }
 prefab_copy_known_fields(node.at("transform"),{"position","rotation","scale"});
}
inline void prefab_validate_visual_scene(const Json& definition){
 prefab_copy_known_fields(definition,{"version","kind","id","name","nodes","retired_ids","capture_anchor","capture_level","tags"});validate_prefab(definition);
 for(const auto& node:definition.at("nodes")){auto kind=prefab_text(node,"kind");prefab_require(kind=="group"||kind=="terrain"||kind=="decoration","Prefab contains members not supported by this scene");prefab_copy_check_member(node);}
}
inline void prefab_validate_terrain_only(const Json& definition){
 prefab_copy_known_fields(definition,{"version","kind","id","name","nodes","retired_ids","capture_anchor","capture_level","tags"});validate_prefab(definition);
 for(const auto& node:definition.at("nodes")){auto kind=prefab_text(node,"kind");prefab_require(kind=="group"||kind=="terrain","Mixed prefab cannot be loaded until its other members are supported");prefab_copy_check_member(node);}
}
inline std::string prefab_duplicate_subtree(Json& record,const std::string& id,double dx,double dy){
 validate_prefab(record);prefab_require(std::isfinite(dx)&&std::isfinite(dy),"Invalid prefab copy offset");
 bool found=false;for(const auto& node:record.at("nodes"))if(node.at("id")==id){found=true;break;}prefab_require(found,"Prefab member no longer exists");
 auto selected=prefab_blocked_parents(record,id);for(const auto& node:record.at("nodes"))if(selected.count(prefab_text(node,"id")))prefab_copy_check_member(node);
 Json copy=record;auto& members=copy.at("nodes");auto reserved=prefab_reserved_ids(record);std::map<std::string,std::string> identities;std::vector<size_t> created;
 for(const auto& node:record.at("nodes")){
  auto old=prefab_text(node,"id");if(!selected.count(old))continue;auto kind=prefab_text(node,"kind");auto fresh=prefab_fresh_member_id(reserved,kind.c_str());Json duplicate=node;duplicate["id"]=fresh;if(kind=="terrain")duplicate["shape"]["id"]=fresh+"-shape";
  identities.emplace(old,fresh);members.push_back(std::move(duplicate));created.push_back(members.size()-1);
 }
 for(size_t index:created){auto& member=members.at(index);auto parent=prefab_text(member,"parent",true);auto target=identities.find(parent);if(target!=identities.end())member["parent"]=target->second;}
 const auto& new_id=identities.at(id);auto duplicate=std::find_if(members.begin(),members.end(),[&](const Json& member){return member.at("id")==new_id;});prefab_require(duplicate!=members.end(),"Prefab copy root is missing");
 auto& position=(*duplicate)["transform"]["position"];double x=prefab_number(position[0])+dx,y=prefab_number(position[1])+dy;prefab_require(std::isfinite(x)&&std::isfinite(y),"Prefab copy offset overflow");position=Json::array({x,y});
 validate_prefab(copy);record=std::move(copy);return new_id;
}
inline void prefab_delete_subtree(Json& record,const std::string& id){
 validate_prefab(record);bool found=false;for(const auto& node:record.at("nodes")){if(node.at("id")==id)found=true;prefab_copy_check_member(node);}prefab_require(found,"Prefab member no longer exists");
 auto removed=prefab_blocked_parents(record,id);Json copy=record;Json remaining=Json::array();if(!copy.contains("retired_ids"))copy["retired_ids"]=Json::array();
 for(const auto& node:record.at("nodes")){auto member=prefab_text(node,"id");if(removed.count(member))copy["retired_ids"].push_back(member);else remaining.push_back(node);}
 copy["nodes"]=std::move(remaining);validate_prefab(copy);record=std::move(copy);
}
// Image export never replaces the source composite; ancestors retain the subgroup's visual transform.
inline Json prefab_export_scope(const Json& record,const std::string& group){
 validate_prefab(record);if(group.empty()){prefab_validate_visual_scene(record);return record;}std::map<std::string,const Json*> indexed;for(const auto& node:record.at("nodes"))indexed.emplace(prefab_text(node,"id"),&node);auto found=indexed.find(group);prefab_require(found!=indexed.end()&&prefab_text(*found->second,"kind")=="group","Export scope must identify a group");auto included=prefab_blocked_parents(record,group);auto ancestor=prefab_text(*found->second,"parent",true);while(!ancestor.empty()){included.insert(ancestor);ancestor=prefab_text(*indexed.at(ancestor),"parent",true);}Json scoped=record;scoped["nodes"]=Json::array();for(const auto& node:record.at("nodes"))if(included.count(prefab_text(node,"id")))scoped["nodes"].push_back(node);prefab_validate_visual_scene(scoped);return scoped;
}
struct PrefabExportBounds {int64_t left=0,top=0,width=0,height=0;size_t terrain=0,decorations=0;};
inline PrefabExportBounds prefab_export_bounds(const Json& scope,const std::map<std::string,std::pair<int,int>>& images){
 prefab_validate_visual_scene(scope);auto terrain=prefab_prepare_world_shapes(scope,"export-bounds",PrefabMatrix{},.25);auto decorations=prefab_prepare_decoration_members(scope,"export-bounds",PrefabMatrix{});double left=0,top=0,right=0,bottom=0;bool any=false;auto include=[&](ps::vector_terrain::Point p){prefab_require(std::isfinite(p.x)&&std::isfinite(p.y)&&std::abs(p.x)<=1e9&&std::abs(p.y)<=1e9,"Export bounds outside supported coordinates");if(!any){left=right=p.x;top=bottom=p.y;any=true;}else{left=std::min(left,p.x);top=std::min(top,p.y);right=std::max(right,p.x);bottom=std::max(bottom,p.y);}};
 for(const auto& shape:terrain)for(const auto& ring:shape->region.rings)for(const auto& point:ring)include(point);for(const auto& member:decorations){auto found=images.find(member.source);prefab_require(found!=images.end(),"Export image dimensions unavailable");for(const auto& vertex:prefab_decoration_quad(member,found->second.first,found->second.second))include(vertex.position);}prefab_require(any,"Prefab export scope has no visible geometry");auto l=std::floor(left),t=std::floor(top),r=std::ceil(right),b=std::ceil(bottom);prefab_require(r>l&&b>t,"Prefab export bounds are empty");return {int64_t(l),int64_t(t),int64_t(r-l),int64_t(b-t),terrain.size(),decorations.size()};
}
inline void prefab_delete_leaf(Json& record,const std::string& id){
 prefab_require(!prefab_has_children(record,id),"Remove or reparent child members first");Json copy=record;auto& nodes=copy.at("nodes");auto it=std::find_if(nodes.begin(),nodes.end(),[&](const Json& n){return n.at("id")==id;});prefab_require(it!=nodes.end(),"Prefab member no longer exists");nodes.erase(it);if(!copy.contains("retired_ids"))copy["retired_ids"]=Json::array();copy["retired_ids"].push_back(id);validate_prefab(copy);record=std::move(copy);
}
}
