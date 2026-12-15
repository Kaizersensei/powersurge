// Guarded entity capture data; no runtime spawning is enabled here. Signed: President.
#pragma once
#include "prefab_records.hpp"
#include "../editor_shell/shell.h"
#include <cstring>
#include <functional>
#include <map>
#include <vector>
namespace ps::authoring {
struct PrefabEntitySource {BslPrefabEntityCapture placement{};std::vector<BslPrefabEntityField> fields;};
struct PrefabEntityResolvers {
 std::function<bool(const std::string&,const std::string&,const std::string&)> definition_matches;
 std::function<bool(const std::string&)> event_exists;
 std::function<bool(const PrefabEntitySource&)> references_complete;
};
template<size_t N> inline std::string prefab_entity_text(const char (&value)[N]){
 const void* end=std::memchr(value,0,N);prefab_require(end!=nullptr,"Unterminated entity snapshot text");return std::string(value,static_cast<const char*>(end));
}
inline std::string prefab_capture_entity(Json& record,const std::string& parent,const std::string& source_level,const std::string& kind,const std::string& definition,const PrefabEntitySource& source,const PrefabEntityResolvers& resolvers){
 validate_prefab(record);auto parent_offset=prefab_capture_parent(record,parent);prefab_require(kind=="actor"||kind=="object","Invalid prefab entity kind");prefab_text(Json{{"id",definition}},"id");
 const auto& capture=source.placement;auto script=prefab_entity_text(capture.script_class),name=prefab_entity_text(capture.name),event=prefab_entity_text(capture.event);prefab_text(Json{{"name",script}},"name");prefab_text(Json{{"name",name}},"name",true);prefab_text(Json{{"event",event}},"event",true);
 prefab_require(capture.source_id&&capture.fields>=0&&size_t(capture.fields)==source.fields.size()&&std::isfinite(capture.x)&&std::isfinite(capture.y),"Invalid entity snapshot");
 prefab_require(bool(resolvers.definition_matches)&&resolvers.definition_matches(kind,definition,script),"Entity definition is missing or does not match the source class");
 prefab_require(bool(resolvers.references_complete)&&resolvers.references_complete(source),"Entity references cannot be captured safely yet");
 if(!event.empty())prefab_require(bool(resolvers.event_exists)&&resolvers.event_exists(event),"Entity event definition is missing");
 std::map<std::string,Json> parameters;for(const auto& field:source.fields){auto key=prefab_entity_text(field.key);prefab_require(!key.empty(),"Entity parameter key is empty");for(unsigned char c:key)prefab_require((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_',"Invalid entity parameter key");prefab_require(std::isfinite(field.value)&&(!field.boolean||field.value==0||field.value==1),"Invalid entity parameter value");Json item={{"key",key},{"type",field.boolean?"bool":"number"},{"value",field.boolean?Json(field.value!=0):Json(field.value)}};prefab_require(parameters.emplace(key,std::move(item)).second,"Duplicate entity parameter");}
 Json copy=record;prefab_capture_source_level(copy,source_level);auto anchor=prefab_capture_anchor(copy,{capture.x,capture.y});double x=capture.x-anchor.x-parent_offset.x,y=capture.y-anchor.y-parent_offset.y;prefab_require(std::isfinite(x)&&std::isfinite(y),"Entity capture offset overflow");
 Json instance={{"script_class",script},{"parameters",Json::array()}};if(!event.empty())instance["event"]=event;for(auto& entry:parameters)instance["parameters"].push_back(std::move(entry.second));auto id=prefab_member_id(copy,kind.c_str());Json node={{"id",id},{"kind",kind},{"parent",parent},{"definition",definition},{"transform",{{"position",{x,y}},{"rotation",0},{"scale",{1,1}}}},{"instance",std::move(instance)}};if(!name.empty())node["name"]=name;copy["nodes"].push_back(std::move(node));validate_prefab(copy);record=std::move(copy);return id;
}
}
