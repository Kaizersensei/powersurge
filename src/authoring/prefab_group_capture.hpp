// Atomic capture of a scene hierarchy subtree into a prefab. Signed: President.
#pragma once
#include "prefab_records.hpp"
#include "../editor_shell/scene_hierarchy.hpp"
#include <map>
#include <set>
#include <string>
#include <vector>
namespace ps::authoring {
inline std::string prefab_capture_scene_group(Json& record,const std::string& parent,const std::string& source_level,const Json& hierarchy,const std::string& root,const std::map<std::string,std::string>& terrain,const std::map<std::string,Json>& decorations,bool omit_objects=false){
 ps::editor::validate_hierarchy(hierarchy);validate_prefab(record);auto parent_offset=prefab_capture_parent(record,parent);
 std::map<std::string,const Json*> nodes;std::map<std::string,std::vector<const Json*>> children;
 for(const auto& node:hierarchy.at("nodes")){nodes.emplace(ps::editor::hierarchy_text(node,"id"),&node);children[ps::editor::hierarchy_text(node,"parent",true)].push_back(&node);}
 auto found=nodes.find(root);prefab_require(found!=nodes.end()&&ps::editor::hierarchy_text(*found->second,"kind")=="group","Capture requires an existing scene group");
 Json copy=record;prefab_capture_source_level(copy,source_level);auto reserved=prefab_reserved_ids(copy);std::string captured_root;
 struct Pending {const Json* node;std::string parent;};std::vector<Pending> pending{{found->second,parent}};
 while(!pending.empty()){
  auto item=std::move(pending.back());pending.pop_back();const auto& source=*item.node;auto kind=ps::editor::hierarchy_text(source,"kind");
  for(auto it=source.begin();it!=source.end();++it){const auto& key=it.key();prefab_require(key=="id"||key=="kind"||key=="parent"||(kind=="group"&&key=="name")||(kind!="group"&&key=="target"),"Scene hierarchy contains unsupported metadata");}
  if(kind=="group"){
   auto id=prefab_fresh_member_id(reserved,"group"),name=ps::editor::hierarchy_text(source,"name",true);if(name.empty())name="Group";
   copy["nodes"].push_back({{"id",id},{"name",name},{"kind","group"},{"parent",item.parent},{"transform",{{"position",{0,0}},{"rotation",0},{"scale",{1,1}}}}});if(captured_root.empty())captured_root=id;
   auto it=children.find(ps::editor::hierarchy_text(source,"id"));if(it!=children.end())for(auto child=it->second.rbegin();child!=it->second.rend();++child)pending.push_back({*child,id});
  }else if(kind=="terrain"){
   auto target=ps::editor::hierarchy_text(source,"target");auto it=terrain.find(target);prefab_require(it!=terrain.end(),"Terrain member is unavailable");auto document=ps::vector_terrain::decode(it->second);prefab_require(document.shapes.size()==1&&document.shapes.front().id==target,"Terrain snapshot identity mismatch");auto shape=document.shapes.front();prefab_require(!shape.contours.empty(),"Captured terrain has no contours");for(const auto& contour:shape.contours)prefab_require(contour.closed,"Only closed terrain can be captured");auto anchor=prefab_capture_anchor(copy,shape.transform.position);double x=shape.transform.position.x-anchor.x-parent_offset.x,y=shape.transform.position.y-anchor.y-parent_offset.y;prefab_require(std::isfinite(x)&&std::isfinite(y),"Terrain capture offset overflow");auto id=prefab_fresh_member_id(reserved,"terrain");shape.id=id+"-shape";shape.transform.position={0,0};auto encoded=Json::parse(ps::vector_terrain::encode(ps::vector_terrain::Document{{shape}}));copy["nodes"].push_back({{"id",id},{"name",shape.name},{"kind","terrain"},{"parent",item.parent},{"transform",{{"position",{x,y}},{"rotation",0},{"scale",{1,1}}}},{"shape",encoded["shapes"][0]}});
  }else if(kind=="decoration"){
   auto it=decorations.find(ps::editor::hierarchy_text(source,"target"));prefab_require(it!=decorations.end()&&it->second.is_object(),"Decoration member is unavailable");const auto& d=it->second;auto path=prefab_text(d,"source"),name=prefab_text(d,"name",true);prefab_require(prefab_decoration_path(path),"Decoration source must be a PNG below images/decoration");auto anchor=prefab_capture_anchor(copy,{prefab_number(d.at("x")),prefab_number(d.at("y"))});double x=prefab_number(d.at("x"))-anchor.x-parent_offset.x,y=prefab_number(d.at("y"))-anchor.y-parent_offset.y;prefab_require(std::isfinite(x)&&std::isfinite(y),"Decoration capture offset overflow");auto id=prefab_fresh_member_id(reserved,"decoration");copy["nodes"].push_back({{"id",id},{"name",name.empty()?"Decoration":name},{"kind","decoration"},{"parent",item.parent},{"transform",{{"position",{x,y}},{"rotation",0},{"scale",{1,1}}}},{"source",path},{"z",d.at("z")},{"brightness_factor",brightness_read(d)},{"opacity",d.value("opacity",1.)},{"flip_x",d.at("flip_x")},{"flip_y",d.at("flip_y")}});if(d.contains("depth_card"))copy["nodes"].back()["depth_card"]=d.at("depth_card");
   if(d.contains("depth_step"))copy["nodes"].back()["depth_step"]=d.at("depth_step");
   prefab_capture_decoration_orientation(copy["nodes"].back(),d.value("quarter_turns",0),d.value("image_width",0),d.value("image_height",0));
  }else if(kind=="object"&&omit_objects)continue;
  else throw std::runtime_error("Actor or object prefab capture is not available yet");
 }
 validate_prefab(copy);record=std::move(copy);return captured_root;
}
}
