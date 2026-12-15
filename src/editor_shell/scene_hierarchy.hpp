// Scene hierarchy identities and transactional group operations. Signed: President.
#pragma once
#include <nlohmann/json.hpp>
#include <algorithm>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace ps::editor {
using HierarchyJson = nlohmann::json;
inline void hierarchy_require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
inline std::string hierarchy_text(const HierarchyJson& node,const char* key,bool allow_empty=false){
 hierarchy_require(node.contains(key)&&node.at(key).is_string(),"Hierarchy field must be text");
 auto value=node.at(key).get<std::string>();hierarchy_require(allow_empty||!value.empty(),"Hierarchy identity must not be empty");
 hierarchy_require(std::none_of(value.begin(),value.end(),[](unsigned char c){return c<32;}),"Hierarchy text contains control characters");return value;
}
inline void validate_hierarchy(const HierarchyJson& hierarchy){
 hierarchy_require(hierarchy.is_object()&&hierarchy.value("version",0)==1&&hierarchy.contains("nodes")&&hierarchy.at("nodes").is_array(),"Unsupported scene hierarchy");
 std::map<std::string,std::pair<std::string,std::string>> nodes;std::set<std::pair<std::string,std::string>> targets;
 for(const auto& node:hierarchy.at("nodes")){
  hierarchy_require(node.is_object(),"Invalid hierarchy node");auto id=hierarchy_text(node,"id"),kind=hierarchy_text(node,"kind"),parent=hierarchy_text(node,"parent",true);
  hierarchy_require(kind=="group"||kind=="terrain"||kind=="decoration"||kind=="object"||kind=="prefab","Unsupported hierarchy node kind");
  hierarchy_require(nodes.emplace(id,std::make_pair(kind,parent)).second,"Duplicate hierarchy node identity");
  if(kind=="group"){hierarchy_text(node,"name",true);hierarchy_require(!node.contains("target"),"A group cannot reference a level element");}
  else{auto target=hierarchy_text(node,"target");hierarchy_require(targets.emplace(kind,target).second,"Level element appears more than once in hierarchy");}
 }
 for(const auto& pair:nodes){const auto& parent=pair.second.second;if(!parent.empty()){auto found=nodes.find(parent);hierarchy_require(found!=nodes.end()&&found->second.first=="group","Hierarchy parent must be an existing group");}}
 std::map<std::string,int> state;for(const auto& pair:nodes){auto id=pair.first;std::vector<std::string> path;while(!id.empty()&&state[id]==0){state[id]=1;path.push_back(id);id=nodes.at(id).second;}hierarchy_require(id.empty()||state[id]!=1,"Hierarchy cycle detected");for(const auto& visited:path)state[visited]=2;}
}
inline HierarchyJson empty_hierarchy(){return {{"version",1},{"nodes",HierarchyJson::array()}};}
inline HierarchyJson hierarchy_from_level(const HierarchyJson& level){
 hierarchy_require(level.is_object()&&level.value("kind",std::string{})=="level"&&level.contains("properties")&&level.at("properties").is_object(),"A level record with properties is required");
 const auto& properties=level.at("properties");if(!properties.contains("scene_hierarchy"))return empty_hierarchy();auto hierarchy=properties.at("scene_hierarchy");validate_hierarchy(hierarchy);return hierarchy;
}
inline void hierarchy_to_level(HierarchyJson& level,const HierarchyJson& hierarchy){
 hierarchy_require(level.is_object()&&level.value("kind",std::string{})=="level"&&level.contains("properties")&&level.at("properties").is_object(),"A level record with properties is required");
 validate_hierarchy(hierarchy);auto next=level;next["properties"]["scene_hierarchy"]=hierarchy;level.swap(next);
}
inline void hierarchy_add_group(HierarchyJson& hierarchy,const std::string& id,const std::string& name,const std::string& parent){
 validate_hierarchy(hierarchy);hierarchy_require(!name.empty(),"Group name is required");auto next=hierarchy;next["nodes"].push_back({{"id",id},{"kind","group"},{"parent",parent},{"name",name}});validate_hierarchy(next);hierarchy.swap(next);
}
inline void hierarchy_rename_group(HierarchyJson& hierarchy,const std::string& id,const std::string& name){
 validate_hierarchy(hierarchy);hierarchy_require(!name.empty(),"Group name is required");auto next=hierarchy;auto& nodes=next["nodes"];auto at=std::find_if(nodes.begin(),nodes.end(),[&](const auto& node){return hierarchy_text(node,"id")==id;});hierarchy_require(at!=nodes.end()&&hierarchy_text(*at,"kind")=="group","Group not found");(*at)["name"]=name;validate_hierarchy(next);hierarchy.swap(next);
}
// Ungroup keeps direct children at the former group position in sibling order.
inline void hierarchy_ungroup(HierarchyJson& hierarchy,const std::string& id){
 validate_hierarchy(hierarchy);
 auto next=hierarchy;
 const auto& nodes=next.at("nodes");
 auto group=std::find_if(nodes.begin(),nodes.end(),[&](const auto& node){return hierarchy_text(node,"id")==id;});
 hierarchy_require(group!=nodes.end()&&hierarchy_text(*group,"kind")=="group","Group not found");
 for(auto it=group->begin();it!=group->end();++it){
  const auto& key=it.key();
  hierarchy_require(key=="id"||key=="kind"||key=="parent"||key=="name","Group has unsupported metadata; ungroup refused");
 }
 auto parent=hierarchy_text(*group,"parent",true);
 HierarchyJson direct=HierarchyJson::array();
 for(auto node:nodes){if(hierarchy_text(node,"parent",true)==id){node["parent"]=parent;direct.push_back(std::move(node));}}
 HierarchyJson result=HierarchyJson::array();
 for(const auto& node:nodes){
  if(hierarchy_text(node,"id")==id){for(const auto& child:direct)result.push_back(child);}
  else if(hierarchy_text(node,"parent",true)!=id)result.push_back(node);
 }
 next["nodes"]=std::move(result);
 validate_hierarchy(next);
 hierarchy.swap(next);
}
// Forget a leaf reference only; element data remains owned by the level.
inline void hierarchy_forget_element(HierarchyJson& hierarchy,const std::string& kind,const std::string& target){
 validate_hierarchy(hierarchy);hierarchy_require(kind=="terrain"||kind=="decoration"||kind=="object"||kind=="prefab","Unsupported element kind");auto next=hierarchy;auto& nodes=next["nodes"];
 auto found=std::find_if(nodes.begin(),nodes.end(),[&](const auto& node){return hierarchy_text(node,"kind")==kind&&hierarchy_text(node,"target")==target;});
 hierarchy_require(found!=nodes.end(),"Element reference not found");for(auto field=found->begin();field!=found->end();++field){const auto& key=field.key();hierarchy_require(key=="id"||key=="kind"||key=="parent"||key=="target","Element reference has unsupported metadata; removal refused");}
 nodes.erase(found);validate_hierarchy(next);hierarchy.swap(next);
}
inline void hierarchy_reparent(HierarchyJson& hierarchy,const std::string& id,const std::string& parent){
 validate_hierarchy(hierarchy);auto next=hierarchy;auto& nodes=next["nodes"];auto at=std::find_if(nodes.begin(),nodes.end(),[&](const auto& node){return hierarchy_text(node,"id")==id;});hierarchy_require(at!=nodes.end(),"Hierarchy node not found");(*at)["parent"]=parent;validate_hierarchy(next);hierarchy.swap(next);
}
inline void hierarchy_reparent_element(HierarchyJson& hierarchy,const std::string& kind,const std::string& target,const std::string& new_id,const std::string& parent){
 validate_hierarchy(hierarchy);hierarchy_require(kind=="terrain"||kind=="decoration"||kind=="object"||kind=="prefab","Unsupported element kind");hierarchy_require(!target.empty(),"Element identity is required");auto next=hierarchy;std::string id;for(const auto& node:next.at("nodes"))if(hierarchy_text(node,"kind")==kind&&hierarchy_text(node,"target")==target){id=hierarchy_text(node,"id");break;}
 if(id.empty()){if(parent.empty())return;next["nodes"].push_back({{"id",new_id},{"kind",kind},{"parent",parent},{"target",target}});validate_hierarchy(next);}else hierarchy_reparent(next,id,parent);hierarchy.swap(next);
}
inline void hierarchy_group(HierarchyJson& hierarchy,const std::vector<std::string>& selected,const std::string& group_id,const std::string& name,const std::string& parent){
 validate_hierarchy(hierarchy);hierarchy_require(!selected.empty(),"Select elements before grouping");std::set<std::string> ids(selected.begin(),selected.end());hierarchy_require(ids.size()==selected.size(),"Duplicate selected hierarchy identity");auto next=hierarchy;auto& nodes=next["nodes"];HierarchyJson grouped=HierarchyJson::array();bool inserted=false;size_t found=0;
 std::map<std::string,std::string> parents;for(const auto& node:nodes)parents.emplace(hierarchy_text(node,"id"),hierarchy_text(node,"parent",true));for(const auto& id:ids){auto at=parents.find(id);hierarchy_require(at!=parents.end(),"Selected hierarchy node is missing");auto ancestor=at->second;while(!ancestor.empty()){hierarchy_require(!ids.count(ancestor),"Select a group or its descendants, not both");ancestor=parents.at(ancestor);}}
 for(auto node:nodes){auto id=hierarchy_text(node,"id");if(ids.count(id)){if(!inserted){grouped.push_back({{"id",group_id},{"kind","group"},{"parent",parent},{"name",name}});inserted=true;}node["parent"]=group_id;++found;}grouped.push_back(std::move(node));}
 hierarchy_require(found==ids.size(),"Selected hierarchy node is missing");next["nodes"]=std::move(grouped);validate_hierarchy(next);hierarchy.swap(next);
}
// Add only references for ungrouped elements; the owning level data is never copied.
inline void hierarchy_group_elements(HierarchyJson& hierarchy,const std::vector<std::pair<std::string,std::string>>& elements,const std::string& group_id,const std::string& name,const std::string& parent){
 validate_hierarchy(hierarchy);hierarchy_require(!elements.empty(),"Select elements before grouping");auto next=hierarchy;std::set<std::string> reserved;std::map<std::pair<std::string,std::string>,std::string> existing;
 for(const auto& node:next.at("nodes")){auto id=hierarchy_text(node,"id"),kind=hierarchy_text(node,"kind");reserved.insert(id);if(kind!="group")existing.emplace(std::make_pair(kind,hierarchy_text(node,"target")),id);}
 hierarchy_require(!group_id.empty()&&!reserved.count(group_id),"Group identity is already in use");reserved.insert(group_id);std::set<std::pair<std::string,std::string>> seen;std::vector<std::string> selected;size_t serial=1;
 for(const auto& element:elements){hierarchy_require(element.first=="terrain"||element.first=="decoration"||element.first=="object"||element.first=="prefab","Unsupported selected element kind");hierarchy_require(!element.second.empty()&&seen.insert(element).second,"Invalid or duplicate selected element");auto found=existing.find(element);if(found!=existing.end()){selected.push_back(found->second);continue;}std::string id;do{id="element-"+std::to_string(serial++);hierarchy_require(serial!=0,"Hierarchy identity space exhausted");}while(reserved.count(id));reserved.insert(id);next["nodes"].push_back({{"id",id},{"kind",element.first},{"parent",""},{"target",element.second}});selected.push_back(std::move(id));}
 hierarchy_group(next,selected,group_id,name,parent);hierarchy.swap(next);
}
}
