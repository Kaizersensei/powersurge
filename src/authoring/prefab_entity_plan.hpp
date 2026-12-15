// Preflight only: prefab entity members are not spawned by this module. Signed: President.
#pragma once
#include "prefab_entity_capture.hpp"
#include <functional>
#include <set>
#include <vector>
namespace ps::authoring {
struct PrefabPreparedEntity {
 std::string level_id,instance_id,member_id,kind,definition,script_class,name,event;
 uint64_t runtime_id=0;double x=0,y=0;Json parameters=Json::array();
};
/* Callbacks must be read-only; references_ready confirms already resolved/remapped references. */
struct PrefabEntityPlanResolvers {
 std::function<bool(const std::string&,const std::string&,const std::string&)> definition_matches;
 std::function<bool(const std::string&)> event_exists;
 std::function<bool(const std::string&,const std::string&,const Json&)> parameter_allowed;
 std::function<bool(uint64_t,const std::string&,const std::string&,const std::string&)> identity_available;
 std::function<bool(const Json&,const std::string&,const std::string&,const std::string&)> references_ready;
};
// Candidates are not reservations; a future commit must reserve and revalidate them.
inline uint64_t prefab_entity_candidate_id(const std::string& level,const std::string& instance,const std::string& member){
 auto key=std::to_string(level.size())+":"+level+prefab_terrain_runtime_id(instance,member);uint64_t hash=UINT64_C(14695981039346656037);for(unsigned char c:key){hash^=c;hash*=UINT64_C(1099511628211);}prefab_require(hash!=0,"Prefab entity identity cannot be zero");return hash;
}
inline std::vector<PrefabPreparedEntity> prefab_prepare_entities(const Json& record,const std::string& level,const std::string& instance,const PrefabMatrix& instance_to_world,const PrefabEntityPlanResolvers& resolvers){
 prefab_copy_known_fields(record,{"version","kind","id","name","nodes","retired_ids","capture_anchor","capture_level","tags"});prefab_text(Json{{"id",level}},"id");prefab_require(level.rfind("level:",0)==0&&level.size()>6,"Prefab entity requires a registered level identity");prefab_validate_instance(instance,instance_to_world);auto transforms=prefab_composed_transforms(record);std::set<uint64_t> identities;std::vector<PrefabPreparedEntity> result;
 for(const auto& node:record.at("nodes")){
  auto kind=prefab_text(node,"kind");if(kind!="actor"&&kind!="object"){prefab_copy_check_member(node);continue;}
  prefab_copy_known_fields(node,{"id","name","kind","parent","transform","definition","instance"});prefab_copy_known_fields(node.at("transform"),{"position","rotation","scale"});
  prefab_validate_entity_instance(node);auto member=prefab_text(node,"id"),definition=prefab_text(node,"definition");prefab_require(node.contains("instance")&&node.at("instance").is_object(),"Prefab entity instance data required");const auto& data=node.at("instance");prefab_copy_known_fields(data,{"script_class","parameters","event"});auto script=prefab_text(data,"script_class"),name=node.contains("name")?prefab_text(node,"name",true):std::string{},event=data.contains("event")?prefab_text(data,"event"):std::string{};prefab_require(script.size()<128&&name.size()<128,"Prefab entity class or name is too long for the host");
  prefab_require(bool(resolvers.definition_matches)&&resolvers.definition_matches(kind,definition,script),"Prefab entity definition is missing or changed");if(!event.empty())prefab_require(bool(resolvers.event_exists)&&resolvers.event_exists(event),"Prefab entity event is missing");prefab_require(data.contains("parameters")&&data.at("parameters").is_array(),"Prefab entity parameters required");
  std::set<std::string> keys;for(const auto& parameter:data.at("parameters")){prefab_copy_known_fields(parameter,{"key","type","value"});auto key=prefab_text(parameter,"key"),type=prefab_text(parameter,"type");prefab_require(key.size()<64&&keys.insert(key).second,"Duplicate or oversized prefab entity parameter");for(unsigned char c:key)prefab_require((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_',"Invalid prefab entity parameter key");prefab_require(parameter.contains("value"),"Prefab entity parameter value required");if(type=="bool")prefab_require(parameter.at("value").is_boolean(),"Prefab entity boolean parameter required");else if(type=="number")prefab_number(parameter.at("value"));else throw std::runtime_error("Unsupported prefab entity parameter type");prefab_require(bool(resolvers.parameter_allowed)&&resolvers.parameter_allowed(kind,definition,parameter),"Prefab entity parameter is not valid for its definition");}
  prefab_require(bool(resolvers.references_ready)&&resolvers.references_ready(node,level,instance,member),"Prefab entity references require resolution or remapping");auto transform=prefab_multiply(instance_to_world,transforms.at(member));constexpr double epsilon=1e-9;prefab_require(std::abs(transform.xx-1)<epsilon&&std::abs(transform.yy-1)<epsilon&&std::abs(transform.xy)<epsilon&&std::abs(transform.yx)<epsilon,"Prefab entity rotation and scaling are not supported");prefab_require(std::abs(transform.tx)<=1e7&&std::abs(transform.ty)<=1e7,"Prefab entity position is outside supported coordinates");prefab_require(double(float(transform.tx))==transform.tx&&double(float(transform.ty))==transform.ty,"Prefab entity position is not exactly representable by the host");
  uint64_t id=prefab_entity_candidate_id(level,instance,member);prefab_require(identities.insert(id).second&&bool(resolvers.identity_available)&&resolvers.identity_available(id,level,instance,member),"Prefab entity identity conflicts with an existing placement");result.push_back({level,instance,member,kind,definition,script,name,event,id,transform.tx,transform.ty,data.at("parameters")});
 }
 return result;
}
}
