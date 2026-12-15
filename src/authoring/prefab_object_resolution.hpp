// Object-template-backed preflight; caller supplies host, reference and identity checks. Signed: President.
#pragma once
#include "object_records.hpp"
#include "prefab_entity_plan.hpp"
#include "../foundation/foundation_host.h"
#include <memory>
namespace ps::authoring {
using ObjectTemplateSnapshot=std::map<std::string,ObjectTemplateDefinition>;
struct PrefabObjectHostChecks {
 std::function<bool(const std::string&)> class_available,event_exists;
 std::function<bool(const std::string&,const Json&)> parameter_allowed;
 std::function<bool(const std::string&,const std::string&)> event_allowed;
 std::function<bool(uint64_t,const std::string&,const std::string&,const std::string&)> identity_available;
};
inline PrefabEntityPlanResolvers prefab_object_resolvers(std::shared_ptr<const ObjectTemplateSnapshot> registry,PrefabObjectHostChecks host){
 PrefabEntityPlanResolvers result;
 result.definition_matches=[registry,host](const auto& kind,const auto& id,const auto& script){if(!registry||kind!="object"||!host.class_available)return false;auto it=registry->find(id);return it!=registry->end()&&it->second.script_class==script&&host.class_available(script);};
 result.parameter_allowed=[registry,host](const auto& kind,const auto& id,const Json& parameter){if(!registry||kind!="object"||!host.parameter_allowed)return false;auto it=registry->find(id);return it!=registry->end()&&object_template_parameter_allowed(it->second,parameter)&&host.parameter_allowed(it->second.script_class,parameter);};
 result.event_exists=host.event_exists;result.identity_available=host.identity_available;
 result.references_ready=[registry,host](const Json& node,const auto&,const auto&,const auto&){if(!registry||!node.contains("definition")||!node.at("definition").is_string()||!node.contains("instance")||!node.at("instance").is_object())return false;auto it=registry->find(node.at("definition").get<std::string>());if(it==registry->end()||it->second.reference_policy!="none")return false;if(!node.at("instance").contains("event"))return true;const auto& event=node.at("instance").at("event");return it->second.interact_event&&event.is_string()&&host.event_allowed&&host.event_allowed(it->second.script_class,event.get<std::string>());};
 return result;
}
/* Must be called on the editor thread; values are rechecked at any future commit. */
inline PrefabEntityPlanResolvers prefab_live_object_resolvers(std::shared_ptr<const ObjectTemplateSnapshot> registry,std::function<bool(const std::string&)> current_level_matches){
 PrefabObjectHostChecks host;
 host.class_available=[](const std::string& script){return bsl_shell_prefab_class_available(script.c_str());};
 host.event_exists=[](const std::string& event){return bsl_host_event_exists(event.c_str());};
 host.event_allowed=[](const std::string& script,const std::string& event){return bsl_shell_prefab_event_allowed(script.c_str(),event.c_str());};
 host.parameter_allowed=[](const std::string& script,const Json& value){
  if(!value.is_object()||!value.contains("key")||!value.at("key").is_string()||!value.contains("type")||!value.at("type").is_string()||!value.contains("value"))return false;
  const auto type=value.at("type").get<std::string>();const auto& number=value.at("value");
  if(type=="bool"&&number.is_boolean())return bsl_shell_prefab_parameter_allowed(script.c_str(),value.at("key").get<std::string>().c_str(),true,number.get<bool>()?1:0);
  if(type=="number"&&number.is_number())return bsl_shell_prefab_parameter_allowed(script.c_str(),value.at("key").get<std::string>().c_str(),false,number.get<double>());
  return false;
 };
 host.identity_available=[current_level_matches](uint64_t id,const auto& level,const auto&,const auto&){return current_level_matches&&current_level_matches(level)&&bsl_shell_prefab_identity_available(id);};
 return prefab_object_resolvers(std::move(registry),std::move(host));
}
}
