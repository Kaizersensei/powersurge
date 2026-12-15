// Versioned level/sequence records; spatial geometry remains Surge-owned. Signed: President.
#pragma once
#include "documents.hpp"
#include "prefab_records.hpp"
#include "object_records.hpp"
#include "../editor_shell/scene_hierarchy.hpp"
#include "../walls/records.hpp"
#include "../foundation/level_records.hpp"
#include "../foundation/weather_records.hpp"
#include <set>
namespace ps::authoring {
inline std::string world_text(const Json& j,const char* key){if(!j.contains(key)||!j[key].is_string())throw std::runtime_error(std::string(key)+": text required");auto value=j[key].get<std::string>();if(value.size()>256||value.find('\0')!=value.npos)throw std::runtime_error(std::string(key)+": invalid text");return value;}
inline bool world_bool(const Json& j,const char* key){if(!j.contains(key)||!j[key].is_boolean())throw std::runtime_error(std::string(key)+": boolean required");return j[key].get<bool>();}
inline double world_number(const Json& j,const char* key){if(!j.contains(key)||!j[key].is_number())throw std::runtime_error(std::string(key)+": number required");double n=j[key].get<double>();if(!std::isfinite(n))throw std::runtime_error(std::string(key)+": finite number required");return n;}
inline bsl::LevelDefinition level_definition(const Json& j){
 if(world_text(j,"kind")!="level"){throw std::runtime_error("Expected a level record");}
 auto& p=j.at("properties");auto& w=p.at("weather");auto& l=j.at("location");bsl::LevelDefinition d;
 d.id=world_text(j,"id");d.name=world_text(j,"name");d.scene=world_text(j,"scene");d.parent=world_text(j,"parent");d.country=world_text(l,"country");d.locality=world_text(l,"locality");d.editable=world_bool(p,"editable");d.weather={world_text(w,"region"),world_text(w,"hemisphere"),world_text(w,"preset"),world_bool(w,"indoor"),world_number(w,"wind_factor"),world_number(w,"precipitation_factor")};
 const auto& t=p.at("terrain");if(!t.is_null())d.terrain={world_text(t,"document"),world_text(t,"materials")};return d;
}
// The renderer uses float Z, an approximate tie, layer priority, and stable enqueue order.
// A later candidate wins an equal-priority tie.
inline bool prefab_pick_above(double z,int priority,double previous_z,int previous_priority,bool later=true){float a=float(z),b=float(previous_z);if(std::fabs(a-b)*10.0f<0.000001f)return priority>previous_priority||(priority==previous_priority&&later);return a>b;}
// Level records own placement identity and transform; definitions remain in the prefab registry.
struct LinkedPrefabPlacement {std::string id,prefab;Json transform;bool locked=true;std::string name;};
inline std::vector<LinkedPrefabPlacement> level_prefab_placements(const Json& level,const std::map<std::string,Json>& definitions){
 std::vector<LinkedPrefabPlacement> result;const auto& properties=level.at("properties");if(!properties.contains("prefab_placements"))return result;
 const auto& placements=properties.at("prefab_placements");prefab_require(placements.is_array(),"Level prefab placements must be an array");std::set<std::string> ids;
 for(const auto& item:placements){
  prefab_copy_known_fields(item,{"id","prefab","mode","transform","locked","name"});auto id=prefab_text(item,"id"),reference=prefab_text(item,"prefab");
  prefab_require(ids.insert(id).second,"Duplicate level prefab placement identity");prefab_require(prefab_text(item,"mode")=="linked","Unsupported prefab placement mode");
  auto found=definitions.find(reference);prefab_require(found!=definitions.end(),"Level prefab definition missing");validate_prefab(found->second);prefab_local_matrix(item);prefab_copy_known_fields(item.at("transform"),{"position","rotation","scale"});
  if(item.contains("locked"))prefab_require(item.at("locked").is_boolean(),"Prefab lock must be boolean");
  std::string name=item.contains("name")?prefab_text(item,"name",true):std::string{};result.push_back({id,reference,item.at("transform"),item.value("locked",true),name});
 }
 return result;
}
inline void level_set_prefab_transform(Json& level,const std::string& id,const Json& transform){
 prefab_copy_known_fields(transform,{"position","rotation","scale"});Json wrapper={{"transform",transform}};prefab_transform(wrapper);prefab_local_matrix(wrapper);
 Json copy=level;auto& rows=copy.at("properties").at("prefab_placements");prefab_require(rows.is_array(),"Invalid prefab placement list");auto at=std::find_if(rows.begin(),rows.end(),[&](const Json& item){return prefab_text(item,"id")==id;});prefab_require(at!=rows.end(),"Prefab placement no longer exists");
 if(at->contains("locked"))prefab_require(at->at("locked").is_boolean(),"Prefab lock must be boolean");(*at)["transform"]=transform;level=std::move(copy);
}
// Move multiple linked placements in one level-document draft; member locks do not prevent moving a placement.
inline void level_translate_prefab_group(Json& level,const std::vector<std::string>& ids,double dx,double dy){
 prefab_require(!ids.empty()&&std::isfinite(dx)&&std::isfinite(dy)&&(dx!=0||dy!=0),"Select prefab placements and provide a nonzero finite offset");
 std::set<std::string> remaining(ids.begin(),ids.end());prefab_require(remaining.size()==ids.size()&&!remaining.count(""),"Duplicate or empty prefab placement identity");
 auto next=level;auto& rows=next.at("properties").at("prefab_placements");prefab_require(rows.is_array(),"Invalid prefab placement list");std::set<std::string> seen;
 for(auto& row:rows){auto id=prefab_text(row,"id");prefab_require(seen.insert(id).second,"Duplicate level prefab placement identity");if(!remaining.erase(id))continue;
  prefab_copy_known_fields(row.at("transform"),{"position","rotation","scale"});prefab_local_matrix(row);auto& position=row["transform"]["position"];double x=prefab_number(position[0]),y=prefab_number(position[1]),nx=x+dx,ny=y+dy;
  prefab_require(std::isfinite(nx)&&std::isfinite(ny)&&(!dx||(nx!=x&&nx-x==dx))&&(!dy||(ny!=y&&ny-y==dy)),"Prefab group offset cannot be represented consistently");position=Json::array({nx,ny});prefab_local_matrix(row);
 }
 prefab_require(remaining.empty(),"A prefab group member no longer exists");level=std::move(next);
}
struct DuplicatedPrefabGroup {std::string root;std::vector<std::string> placements;};
// Duplicate only prefab placements and nested groups, leaving the level unchanged on refusal.
inline DuplicatedPrefabGroup level_duplicate_prefab_group(Json& level,const std::string& group,double dx,double dy){
 auto next=level;auto graph=ps::editor::hierarchy_from_level(next);const auto original_nodes=graph.at("nodes");std::map<std::string,const Json*> nodes;std::map<std::string,std::vector<std::string>> children;std::set<std::string> node_ids;
 for(const auto& node:original_nodes){auto id=ps::editor::hierarchy_text(node,"id"),parent=ps::editor::hierarchy_text(node,"parent",true);nodes.emplace(id,&node);children[parent].push_back(id);node_ids.insert(id);}
 auto root=nodes.find(group);prefab_require(root!=nodes.end()&&ps::editor::hierarchy_text(*root->second,"kind")=="group","Prefab group no longer exists");
 std::vector<std::string> order,pending{group};while(!pending.empty()){auto id=pending.back();pending.pop_back();order.push_back(id);const auto& node=*nodes.at(id);auto kind=ps::editor::hierarchy_text(node,"kind");prefab_require(kind=="group"||kind=="prefab","Only prefab-only groups can be duplicated");if(kind=="group")prefab_copy_known_fields(node,{"id","kind","parent","name"});else prefab_copy_known_fields(node,{"id","kind","parent","target"});auto found=children.find(id);if(found!=children.end())for(auto child=found->second.rbegin();child!=found->second.rend();++child)pending.push_back(*child);}
 auto& rows=next.at("properties").at("prefab_placements");prefab_require(rows.is_array(),"Invalid prefab placement list");std::map<std::string,Json> placements;std::set<std::string> placement_ids;for(const auto& row:rows){auto id=prefab_text(row,"id");prefab_require(placements.emplace(id,row).second,"Duplicate level prefab placement identity");placement_ids.insert(id);}
 std::map<std::string,std::string> remapped_nodes;for(const auto& id:order)remapped_nodes.emplace(id,prefab_fresh_member_id(node_ids,ps::editor::hierarchy_text(*nodes.at(id),"kind")=="group"?"group":"element"));DuplicatedPrefabGroup result;result.root=remapped_nodes.at(group);
 for(const auto& id:order){Json node=*nodes.at(id);auto kind=ps::editor::hierarchy_text(node,"kind"),parent=ps::editor::hierarchy_text(node,"parent",true);node["id"]=remapped_nodes.at(id);if(id!=group)node["parent"]=remapped_nodes.at(parent);
  if(kind=="prefab"){auto target=ps::editor::hierarchy_text(node,"target");auto found=placements.find(target);prefab_require(found!=placements.end(),"A prefab group member no longer exists");auto copy=found->second;prefab_copy_known_fields(copy,{"id","prefab","mode","transform","locked","name"});prefab_require(prefab_text(copy,"mode")=="linked","Unsupported prefab placement mode");prefab_copy_known_fields(copy.at("transform"),{"position","rotation","scale"});prefab_local_matrix(copy);auto fresh=prefab_fresh_member_id(placement_ids,"placement");copy["id"]=fresh;copy["locked"]=true;node["target"]=fresh;rows.push_back(std::move(copy));result.placements.push_back(fresh);}
  graph["nodes"].push_back(std::move(node));
 }
 prefab_require(!result.placements.empty(),"Prefab group has no placements");ps::editor::hierarchy_to_level(next,graph);level_translate_prefab_group(next,result.placements,dx,dy);level=std::move(next);return result;
}
// Delete a prefab-only hierarchy subtree and its placements in one level-document update.
inline void level_delete_prefab_group(Json& level,const std::string& group){
 auto next=level;auto graph=ps::editor::hierarchy_from_level(next);const auto original_nodes=graph.at("nodes");std::map<std::string,const Json*> nodes;std::map<std::string,std::vector<std::string>> children;
 for(const auto& node:original_nodes){auto id=ps::editor::hierarchy_text(node,"id"),parent=ps::editor::hierarchy_text(node,"parent",true);nodes.emplace(id,&node);children[parent].push_back(id);}
 auto root=nodes.find(group);prefab_require(root!=nodes.end()&&ps::editor::hierarchy_text(*root->second,"kind")=="group","Prefab group no longer exists");
 std::set<std::string> removed_nodes,removed_placements;std::vector<std::string> pending{group};while(!pending.empty()){auto id=pending.back();pending.pop_back();prefab_require(removed_nodes.insert(id).second,"Duplicate hierarchy member");const auto& node=*nodes.at(id);auto kind=ps::editor::hierarchy_text(node,"kind");prefab_require(kind=="group"||kind=="prefab","Only prefab-only groups can be deleted here");if(kind=="group")prefab_copy_known_fields(node,{"id","kind","parent","name"});else{prefab_copy_known_fields(node,{"id","kind","parent","target"});prefab_require(removed_placements.insert(ps::editor::hierarchy_text(node,"target")).second,"Duplicate prefab group member");}auto found=children.find(id);if(found!=children.end())for(const auto& child:found->second)pending.push_back(child);}
 prefab_require(!removed_placements.empty(),"Prefab group has no placements");auto& rows=next.at("properties").at("prefab_placements");prefab_require(rows.is_array(),"Invalid prefab placement list");std::set<std::string> seen,remaining=removed_placements;
 for(const auto& row:rows){auto id=prefab_text(row,"id");prefab_require(seen.insert(id).second,"Duplicate level prefab placement identity");if(remaining.erase(id))prefab_copy_known_fields(row,{"id","prefab","mode","transform","locked","name"});}
 prefab_require(remaining.empty(),"A prefab group member no longer exists");rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const Json& row){return removed_placements.count(prefab_text(row,"id"))!=0;}),rows.end());Json kept=Json::array();for(const auto& node:original_nodes)if(!removed_nodes.count(ps::editor::hierarchy_text(node,"id")))kept.push_back(node);graph["nodes"]=std::move(kept);ps::editor::hierarchy_to_level(next,graph);level=std::move(next);
}
inline void level_relink_prefab(Json& level,const std::string& id,const Json& definition){
 prefab_validate_visual_scene(definition);auto reference=prefab_text(definition,"id");Json copy=level;auto& rows=copy.at("properties").at("prefab_placements");prefab_require(rows.is_array(),"Invalid prefab placement list");std::set<std::string> ids;for(const auto& item:rows)prefab_require(ids.insert(prefab_text(item,"id")).second,"Duplicate level prefab placement identity");auto at=std::find_if(rows.begin(),rows.end(),[&](const Json& item){return prefab_text(item,"id")==id;});prefab_require(at!=rows.end(),"Prefab placement no longer exists");
 prefab_copy_known_fields(*at,{"id","prefab","mode","transform","locked","name"});prefab_require(prefab_text(*at,"mode")=="linked","Unsupported prefab placement mode");prefab_text(*at,"prefab");prefab_local_matrix(*at);prefab_copy_known_fields(at->at("transform"),{"position","rotation","scale"});if(at->contains("locked"))prefab_require(at->at("locked").is_boolean(),"Prefab lock must be boolean");if(at->contains("name"))prefab_text(*at,"name",true);(*at)["prefab"]=reference;level=std::move(copy);
}
// A private working copy for one unlocked placement. The caller owns persistence and commits.
struct PrefabInstanceEdit {std::string level_id,placement_id;Json placement,base,draft;std::vector<Json> undo,redo;};
inline Json prefab_instance_edit_placement(const Json& level,const std::string& id){
 const auto& rows=level.at("properties").at("prefab_placements");prefab_require(rows.is_array(),"Invalid prefab placement list");std::set<std::string> ids;const Json* found=nullptr;for(const auto& item:rows){auto item_id=prefab_text(item,"id");prefab_require(ids.insert(item_id).second,"Duplicate level prefab placement identity");if(item_id==id)found=&item;}prefab_require(found!=nullptr,"Prefab placement no longer exists");
 prefab_copy_known_fields(*found,{"id","prefab","mode","transform","locked","name"});prefab_require(prefab_text(*found,"mode")=="linked","Unsupported prefab placement mode");prefab_text(*found,"prefab");prefab_local_matrix(*found);prefab_copy_known_fields(found->at("transform"),{"position","rotation","scale"});if(found->contains("locked"))prefab_require(found->at("locked").is_boolean(),"Prefab lock must be boolean");if(found->contains("name"))prefab_text(*found,"name",true);return *found;
}
inline PrefabInstanceEdit prefab_instance_edit_begin(const Json& level,const std::string& id,const Json& definition){
 auto level_id=prefab_text(level,"id");prefab_require(level_id.rfind("level:",0)==0&&level_id.size()>6,"Invalid level identity");auto placement=prefab_instance_edit_placement(level,id);prefab_require(!placement.value("locked",true),"Unlock prefab members before editing");prefab_validate_visual_scene(definition);prefab_require(prefab_text(placement,"prefab")==prefab_text(definition,"id"),"Placement does not use this prefab definition");return {level_id,id,placement,definition,definition,{},{}};
}
// Local member edits remain valid when only the containing placement moves.
inline bool prefab_instance_edit_rebase_position(PrefabInstanceEdit& session,const Json& level,const Json& current_definition){
 if(prefab_text(level,"id")!=session.level_id||current_definition!=session.base)return false;auto placement=prefab_instance_edit_placement(level,session.placement_id);if(placement==session.placement||placement.value("locked",true))return false;auto expected=session.placement;expected["transform"]["position"]=placement.at("transform").at("position");if(expected!=placement)return false;session.placement=std::move(placement);return true;
}
inline void prefab_instance_edit_verify(const PrefabInstanceEdit& session,const Json& level,const Json& current_definition,bool check_draft=true){
 prefab_require(prefab_text(level,"id")==session.level_id,"Level changed during prefab edit");auto placement=prefab_instance_edit_placement(level,session.placement_id);prefab_require(placement==session.placement,"Prefab placement changed during member edit");prefab_require(!placement.value("locked",true),"Prefab members are locked");prefab_require(current_definition==session.base,"Prefab definition changed during member edit");if(check_draft){prefab_validate_visual_scene(session.draft);prefab_require(prefab_text(session.draft,"id")==prefab_text(session.base,"id"),"Prefab edit changed definition identity");}
}
inline Json prefab_instance_edit_prepare(const PrefabInstanceEdit& session,const Json& level,const Json& current_definition){prefab_instance_edit_verify(session,level,current_definition);return session.draft;}
// Keep recovery below its existing file-size limit; retain the newest available history.
inline void prefab_instance_edit_trim_history(PrefabInstanceEdit& session){
 constexpr size_t safe_limit=7u*1024u*1024u;size_t fixed=session.placement.dump().size()+session.base.dump().size()+session.draft.dump().size();size_t budget=fixed<safe_limit?safe_limit-fixed:0,total=0;for(const auto& item:session.undo)total+=item.dump().size();for(const auto& item:session.redo)total+=item.dump().size();while(total>budget&&!session.undo.empty()){total-=session.undo.front().dump().size();session.undo.erase(session.undo.begin());}while(total>budget&&!session.redo.empty()){total-=session.redo.front().dump().size();session.redo.erase(session.redo.begin());}
}
inline bool prefab_instance_edit_change(PrefabInstanceEdit& session,Json draft){
 prefab_validate_visual_scene(draft);prefab_require(prefab_text(draft,"id")==prefab_text(session.base,"id"),"Prefab edit changed definition identity");prefab_require(draft.dump().size()<=1024*1024,"Prefab instance draft exceeds limit");if(draft==session.draft)return false;session.undo.push_back(session.draft);session.redo.clear();session.draft=std::move(draft);prefab_instance_edit_trim_history(session);return true;
}
inline bool prefab_instance_edit_undo(PrefabInstanceEdit& session){if(session.undo.empty())return false;session.redo.push_back(session.draft);session.draft=std::move(session.undo.back());session.undo.pop_back();prefab_instance_edit_trim_history(session);return true;}
inline bool prefab_instance_edit_redo(PrefabInstanceEdit& session){if(session.redo.empty())return false;session.undo.push_back(session.draft);session.draft=std::move(session.redo.back());session.redo.pop_back();prefab_instance_edit_trim_history(session);return true;}
inline void prefab_instance_edit_revert(PrefabInstanceEdit& session,const Json& level,const Json& current_definition){prefab_instance_edit_verify(session,level,current_definition,false);session.draft=session.base;session.undo.clear();session.redo.clear();}
// Check terrain for every placement of a changed shared definition in one level snapshot.
inline void prefab_preflight_level_geometry(const Json& level,const Json& definition,const std::map<std::string,std::pair<int,int>>* image_dimensions=nullptr){
 const auto& properties=level.at("properties");if(!properties.contains("prefab_placements"))return;const auto& rows=properties.at("prefab_placements");prefab_require(rows.is_array(),"Invalid prefab placement list");auto level_id=prefab_text(level,"id"),reference=prefab_text(definition,"id");std::set<std::string> ids;bool validated=false;
 for(const auto& item:rows){auto id=prefab_text(item,"id");prefab_require(ids.insert(id).second,"Duplicate level prefab placement identity");if(prefab_text(item,"prefab")!=reference)continue;try{if(!validated){prefab_validate_visual_scene(definition);validated=true;}prefab_copy_known_fields(item,{"id","prefab","mode","transform","locked","name"});prefab_require(prefab_text(item,"mode")=="linked","Unsupported prefab placement mode");prefab_copy_known_fields(item.at("transform"),{"position","rotation","scale"});if(item.contains("locked"))prefab_require(item.at("locked").is_boolean(),"Prefab lock must be boolean");if(item.contains("name"))prefab_text(item,"name",true);auto matrix=prefab_local_matrix(item);auto shapes=prefab_prepare_world_shapes(definition,id,matrix,.25);auto decorations=prefab_prepare_decoration_members(definition,id,matrix);prefab_require(!shapes.empty()||!decorations.empty(),"Linked prefab must retain at least one terrain or decoration member");if(image_dimensions)for(const auto& member:decorations){auto dimensions=image_dimensions->find(member.source);prefab_require(dimensions!=image_dimensions->end(),"Decoration image dimensions unavailable");prefab_decoration_quad(member,dimensions->second.first,dimensions->second.second);}}catch(const std::exception& e){throw std::runtime_error("Level "+level_id+", prefab placement "+id+": "+e.what());}}
}
struct SequenceDefinition {std::string id,name,file;std::vector<std::string> levels;};
struct WorldRegistry {bsl::LevelRegistry levels;std::vector<SequenceDefinition> sequences;std::map<std::string,ps::walls::Layout> walls;std::map<std::string,std::vector<LinkedPrefabPlacement>> prefab_placements;std::map<std::string,Json> prefab_definitions;std::map<std::string,ObjectTemplateDefinition> object_templates;
 const SequenceDefinition* sequence(const std::string& id)const{for(auto& s:sequences)if(s.id==id)return &s;return nullptr;}
 const SequenceDefinition* route(const std::string& file)const{for(auto& s:sequences)if(s.file==file)return &s;return nullptr;}
};
inline SequenceDefinition sequence_definition(const Json& j){SequenceDefinition s{world_text(j,"id"),world_text(j,"name"),world_text(j,"file"),{}};if(world_text(j,"kind")!="sequence"||!j.at("levels").is_array()||j["levels"].empty()||j["levels"].size()>256)throw std::runtime_error("Sequence requires1–256 registered levels");for(auto& id:j["levels"]){if(!id.is_string()||id.get_ref<const std::string&>().size()>128)throw std::runtime_error("Sequence level ID required");s.levels.push_back(id.get<std::string>());}return s;}
inline WorldRegistry compile_world(const std::vector<Json>& records){
 auto catalog=compiled_levels();catalog.records.clear();for(auto& j:records)if(j.value("kind",std::string{})=="level")catalog.records.push_back(level_definition(j));if(catalog.records.empty())catalog=compiled_levels();WorldRegistry result{bsl::LevelRegistry(std::move(catalog)),{},{},{},{},{}};result.object_templates=compile_object_templates(records);auto climate=compiled_weather();
 for(auto& d:result.levels.catalog().records){if(!d.weather.region.empty()&&std::none_of(climate.regions.begin(),climate.regions.end(),[&](auto& r){return r.id==d.weather.region;}))throw std::runtime_error("Unknown weather region: "+d.weather.region);if(!d.weather.preset.empty()&&std::none_of(climate.presets.begin(),climate.presets.end(),[&](auto& p){return p.id==d.weather.preset;}))throw std::runtime_error("Unknown weather preset: "+d.weather.preset);}
 std::set<std::string> ids,files;for(auto& j:records)if(j.value("kind",std::string{})=="sequence"){
 auto d=sequence_definition(j);auto ascii=[](unsigned char c){return c<128&&(std::isalnum(c)||c=='_'||c=='-'||c=='.');};auto file=d.file;std::transform(file.begin(),file.end(),file.begin(),[](unsigned char c){return char(std::tolower(c));});
 if(d.id.rfind("sequence:",0)!=0||d.id.size()<=9||d.id.size()>128||!std::all_of(d.id.begin()+9,d.id.end(),ascii)||d.name.empty()||d.name.size()>128||d.file.size()<12||d.file.size()>256||d.file.rfind("quests/",0)!=0||d.file.substr(d.file.size()-4)!=".qst"||d.file.find("..")!=file.npos||d.file.find("/./")!=file.npos||d.file.find("//")!=file.npos||!std::all_of(d.file.begin(),d.file.end(),[&](unsigned char c){return c=='/'||ascii(c);})||!ids.insert(d.id).second||!files.insert(file).second)throw std::runtime_error("Invalid/duplicate sequence identity or route");
 for(auto& id:d.levels){if(!result.levels.by_id(id))throw std::runtime_error("Missing sequence level: "+id);}
 result.sequences.push_back(std::move(d));if(result.sequences.size()>256)throw std::runtime_error("Sequence registry limit");
 }
 for(const auto& record:records)if(record.value("kind",std::string{})=="prefab"){auto id=prefab_text(record,"id");prefab_require(result.prefab_definitions.emplace(id,record).second,"Duplicate prefab definition identity");}
 for(const auto& j:records)if(j.value("kind",std::string{})=="level"){
  auto id=j.at("id").get<std::string>();if(j.at("properties").contains("walls"))result.walls.emplace(id,ps::walls::decode(j["properties"]["walls"]));
  if(j.at("properties").contains("prefab_placements"))result.prefab_placements.emplace(id,level_prefab_placements(j,result.prefab_definitions));
 }
 return result;
}
inline void require_loadable_linked_prefabs(const WorldRegistry& registry,const std::string& changed_kind,const std::string& changed_id){
 for(const auto& level:registry.prefab_placements){if(changed_kind=="level"&&level.first!=changed_id)continue;
  for(const auto& placement:level.second){if(changed_kind=="prefab"&&placement.prefab!=changed_id)continue;
   auto definition=registry.prefab_definitions.find(placement.prefab);prefab_require(definition!=registry.prefab_definitions.end(),"Linked prefab definition missing");
   try{prefab_validate_visual_scene(definition->second);}catch(const std::exception& e){throw std::runtime_error("Level "+level.first+", prefab "+placement.prefab+": "+e.what());}
  }
 }
}
// Only a registered terrain member of a saved placement may resolve to a prefab.
inline const LinkedPrefabPlacement* prefab_placement_for_terrain(const WorldRegistry& registry,const std::string& level_id,const std::string& runtime_id){
 std::string instance,member;if(!prefab_parse_terrain_runtime_id(runtime_id,instance,member))return nullptr;
 auto level=registry.prefab_placements.find(level_id);if(level==registry.prefab_placements.end())return nullptr;
 for(const auto& placement:level->second)if(placement.id==instance){auto definition=registry.prefab_definitions.find(placement.prefab);if(definition==registry.prefab_definitions.end())return nullptr;
  for(const auto& node:definition->second.at("nodes"))if(node.value("kind",std::string{})=="terrain"&&node.value("id",std::string{})==member)return &placement;return nullptr;
 }
 return nullptr;
}
inline const LinkedPrefabPlacement* prefab_placement_for_decoration(const WorldRegistry& registry,const std::string& level_id,const std::string& instance,const std::string& member){
 auto level=registry.prefab_placements.find(level_id);if(level==registry.prefab_placements.end())return nullptr;for(const auto& placement:level->second)if(placement.id==instance){auto definition=registry.prefab_definitions.find(placement.prefab);if(definition==registry.prefab_definitions.end())return nullptr;for(const auto& node:definition->second.at("nodes"))if(node.value("kind",std::string{})=="decoration"&&node.value("id",std::string{})==member)return &placement;return nullptr;}return nullptr;
}
inline Json level_prefab_snapshot(const WorldRegistry& registry,const std::string& level_id){
 Json snapshot=Json::array();auto placements=registry.prefab_placements.find(level_id);if(placements==registry.prefab_placements.end())return snapshot;
 for(const auto& placement:placements->second){auto definition=registry.prefab_definitions.find(placement.prefab);prefab_require(definition!=registry.prefab_definitions.end(),"Level prefab definition missing");snapshot.push_back({{"instance_id",placement.id},{"definition",definition->second},{"transform",placement.transform}});}
 return snapshot;
}
const WorldRegistry& world_snapshot();
}
