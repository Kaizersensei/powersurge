#include "../walls/runtime.hpp"
#include "documents.hpp"
#include "../editor_shell/scene_hierarchy.hpp"
#include "../editor_shell/history_order.h"
#include "field_definition.hpp"
#include "render_records.hpp"
#include "world_records.hpp"
#include "prefab_records.hpp"
#include "object_records.hpp"
#include "level_creation.hpp"
#include "background_creation.hpp"
#include "prefab_creation.hpp"
#include "../core/owned_png.h"
#include "../cell_terrain/materials.hpp"
#include "../cell_terrain/material_images.hpp"
#include "../vector_terrain/storage.hpp"
#include "scoped_state.hpp"
#include "event_catalog.hpp"
#include "../foundation/gameplay_records.hpp"
#include "../foundation/learning_records.hpp"
#include <atomic>
#include <array>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <iterator>
#include <limits>
#include <set>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#include <sys/file.h>
#endif
namespace ps::authoring {
namespace {
void require(bool b,const std::string& s){if(!b)throw std::runtime_error(s);}
bool link(const fs::path& p);
// Match the runtime's attached-library-first palette merge and validate the
// effective color textures using the same decoder as vector terrain playback.
void require_prefab_level_materials(const fs::path& root,const RenderRegistry& registry,const Json& level,const Json& prefab){
 const auto& terrain=level.at("properties").at("terrain");auto level_id=level.at("id").get<std::string>();require(!terrain.is_null(),"Level "+level_id+" needs a vector terrain attachment before linked prefabs can load");auto path=terrain.at("materials").get<std::string>();
 const TerrainMaterialLibrary* attached=nullptr;for(const auto& item:registry.libraries)if(render_fold(item.second.path)==render_fold(path)){attached=&item.second;break;}if(!attached)return;
 std::map<std::string,cell::Material> available;auto add=[&](const TerrainMaterialLibrary& library){for(auto& material:cell::decode_materials(library.legacy)){auto id=material.id;available.emplace(std::move(id),std::move(material));}};add(*attached);for(const auto& item:registry.libraries)if(item.second.palette)add(item.second);
 std::vector<cell::Material> used;for(const auto& id:validate_prefab(prefab).materials){auto found=available.find(id);require(found!=available.end(),"Prefab material "+id+" is unavailable in level "+level_id+"; add it to the level library or a shared palette");used.push_back(found->second);}
 try{cell::load_material_images(used,[&](const std::string& name){auto relative=fs::u8path(name);require(!name.empty()&&!relative.is_absolute()&&name.find('\\')==name.npos&&name.find(':')==name.npos,"Unsafe material texture path");auto image=root;require(!link(image),"Linked project root refused");for(const auto& part:relative){require(part!="."&&part!=".."&&!part.empty(),"Unsafe material texture path");image/=part;require(!link(image),"Linked material texture refused");}auto filename=image.u8string();auto* previous=al_get_new_file_interface();al_set_standard_file_interface();auto* file=al_fopen(filename.c_str(),"rb");al_set_new_file_interface(previous);return file;});}catch(const std::exception& e){throw std::runtime_error("Level "+level_id+": prefab terrain texture unavailable: "+e.what());}
}
bool link(const fs::path& p){
#ifdef _WIN32
 auto a=GetFileAttributesW(p.c_str());return a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_REPARSE_POINT);
#else
 return fs::is_symlink(fs::symlink_status(p));
#endif
}
void relative(const std::string& s){fs::path p=fs::u8path(s);require(!s.empty()&&s.size()<256&&!p.is_absolute()&&s.find('\\')==s.npos&&s.find(':')==s.npos,"Unsafe record path");for(auto& part:p)require(part!=".."&&part!="."&&!part.empty(),"Unsafe path component");require(s.rfind("records/",0)==0&&p.extension()==".json","Records must be JSON below records/");}
std::string text(const Json& j,const char* key,const std::string& fallback="",bool optional=false){if(optional&&!j.contains(key))return fallback;require(j.contains(key)&&j[key].is_string(),std::string(key)+": text required");auto s=j[key].get<std::string>();require(s.size()<=65536&&s.find('\0')==s.npos,std::string(key)+": invalid text");return s;}
int integer(const Json& j,const char* key,int fallback=0,bool optional=false){if(optional&&!j.contains(key))return fallback;require(j.contains(key)&&j[key].is_number_integer(),std::string(key)+": integer required");if(j[key].is_number_unsigned()){auto n=j[key].get<uint64_t>();require(n<=INT32_MAX,"Integer out of range");return int(n);}auto n=j[key].get<int64_t>();require(n>=INT32_MIN&&n<=INT32_MAX,"Integer out of range");return int(n);}
std::vector<std::string> strings(const Json& j,const char* key,bool optional=false){if(optional&&!j.contains(key))return {};require(j.contains(key)&&j[key].is_array(),std::string(key)+": list required");std::vector<std::string> v;for(auto& x:j[key]){require(x.is_string(),"Text list entry required");auto value=x.get<std::string>();require(value.size()<=65536&&value.find('\0')==value.npos,"Invalid text list entry");v.push_back(std::move(value));}return v;}
std::string key(const std::string& s){uint64_t h=14695981039346656037ULL;for(unsigned char c:s){h^=c;h*=1099511628211ULL;}return std::to_string(h);}
struct Lock {
#ifdef _WIN32
 HANDLE h=INVALID_HANDLE_VALUE;explicit Lock(const fs::path& root){h=CreateFileW((root/".authoring-write.lock").c_str(),GENERIC_READ|GENERIC_WRITE|DELETE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr);require(h!=INVALID_HANDLE_VALUE,"Another editor is saving this project; draft preserved");}~Lock(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
#else
 int h=-1;explicit Lock(const fs::path& root){h=::open((root/".authoring-write.lock").c_str(),O_CREAT|O_RDWR,0600);if(h<0)throw std::runtime_error("Cannot lock project");if(flock(h,LOCK_EX|LOCK_NB)){::close(h);h=-1;throw std::runtime_error("Another editor is saving");}}~Lock(){if(h>=0){flock(h,LOCK_UN);::close(h);}}
#endif
};
}
Json parse(const std::string& bytes){
 require(bytes.size()<=8*1024*1024,"JSON document exceeds 8 MiB");std::vector<std::set<std::string>> keys;
 auto callback=[&](int depth,Json::parse_event_t event,Json& value){require(depth<=32,"JSON nesting limit");if(event==Json::parse_event_t::object_start)keys.emplace_back();else if(event==Json::parse_event_t::object_end)keys.pop_back();else if(event==Json::parse_event_t::key)require(keys.back().insert(value.get<std::string>()).second,"Duplicate JSON key");return true;};
 return Json::parse(bytes,callback);
}
std::string read_file(const fs::path& p){require(!link(p),"Linked document refused: "+p.filename().u8string());std::error_code ec;auto n=fs::file_size(p,ec);require(!ec&&n<=8*1024*1024,"Missing or oversized document: "+p.filename().u8string());std::ifstream f(p,std::ios::binary);require(bool(f),"Cannot open document");std::string s{std::istreambuf_iterator<char>(f),{}};require(s.size()==n,"Document changed while reading");return s;}
// Prefabs are published only by the vector scene; reject attachments that would
// silently bypass it or fail on reload. Never modify the terrain document here.
void require_prefab_vector_attachment(const fs::path& root,const Json& level){
 const auto& terrain=level.at("properties").at("terrain");auto id=level.at("id").get<std::string>();require(!terrain.is_null(),"Level "+id+" needs a vector terrain attachment before linked prefabs can load");
 auto name=terrain.at("document").get<std::string>();auto relative=fs::u8path(name);require(!name.empty()&&!relative.is_absolute()&&name.find('\\')==name.npos&&name.find(':')==name.npos,"Level "+id+": unsafe terrain document path");auto path=root;require(!link(path),"Level "+id+": linked project root refused");for(const auto& part:relative){require(part!="."&&part!=".."&&!part.empty(),"Level "+id+": unsafe terrain document path");path/=part;require(!link(path),"Level "+id+": linked terrain document refused");}
 try{ps::vector_terrain::decode(ps::vector_terrain::read_document(path));}catch(const std::exception& e){throw std::runtime_error("Level "+id+": vector terrain attachment cannot load: "+e.what());}
}
void atomic_file(const fs::path& target,const std::string& bytes){
 require(!link(target)&&!link(target.parent_path()),"Linked save target refused");require(bytes.size()<=8*1024*1024,"Save exceeds document limit");static std::atomic<unsigned> serial{0};auto temp=target;temp+="."+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+"-"+std::to_string(++serial)+".pending";
 bool created=false;try{
#ifdef _WIN32
  HANDLE f=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);require(f!=INVALID_HANDLE_VALUE,"Cannot create temporary save; original intact");created=true;DWORD written=0;bool okay=WriteFile(f,bytes.data(),DWORD(bytes.size()),&written,nullptr)&&written==bytes.size()&&FlushFileBuffers(f);CloseHandle(f);require(okay,"Temporary save write failed; original intact");
#else
  int f=::open(temp.c_str(),O_CREAT|O_EXCL|O_WRONLY,0600);require(f>=0,"Cannot create temporary save");created=true;size_t at=0;while(at<bytes.size()){auto n=::write(f,bytes.data()+at,bytes.size()-at);if(n<=0){::close(f);throw std::runtime_error("Temporary save write failed");}at+=n;}bool okay=fsync(f)==0;::close(f);require(okay,"Temporary save flush failed");
#endif
  require(read_file(temp)==bytes,"Temporary save verification failed; original intact");
#ifdef _WIN32
  require(MoveFileExW(temp.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH),"Atomic replacement failed; original intact");
#else
  fs::rename(temp,target);
#endif
 }catch(...){if(created){std::error_code ec;fs::remove(temp,ec);}throw;}
}
std::vector<Json> read_records(const Read& read){
 auto project=parse(read("project.json"));require(integer(project,"format")==1,"Unsupported database format; files preserved");text(project,"project_id");require(project.contains("records")&&project["records"].is_array()&&project["records"].size()<=4096,"Invalid record index");std::set<std::string> ids,paths;std::vector<Json> records;size_t total=0;
 for(auto& entry:project["records"]){auto id=text(entry,"id"),file=text(entry,"file");relative(file);require(ids.insert(id).second&&paths.insert(file).second,"Duplicate registry identity/path");auto raw=read(file);require(raw.size()<=1024*1024,"Record exceeds 1 MiB");total+=raw.size();require(total<=64*1024*1024,"Database exceeds 64 MiB");auto j=parse(raw);require(text(j,"id")==id,"Record identity differs from index: "+id);require(integer(j,"version")==1,"Unsupported record version: "+id);text(j,"name");records.push_back(std::move(j));}
 return records;
}
// Portable levels use the same schema and validation as registered levels. Signed: President.
static std::string level_file_key(const Json& level){
 auto scene=text(level,"scene");
 require(scene.size()>11&&scene.size()<240&&scene.rfind("levels/",0)==0&&scene.substr(scene.size()-4)==".lev"&&scene.find_first_of("/\\:",7)==scene.npos,"Invalid standalone scene path");
 return scene.substr(0,scene.size()-4)+".level.json";
}
void append_level_files(std::vector<Json>& records,const fs::path& root,const Read& read,std::vector<std::string>* warnings){
 auto folder=root/"levels";
 require(!link(folder),"Linked level folder refused");
 if(!fs::exists(folder))return;
 std::vector<std::string> files;
 for(const auto& entry:fs::directory_iterator(folder)){
  auto name=entry.path().filename().u8string();
  if(name.size()<=11||name.compare(name.size()-11,11,".level.json")!=0)continue;
  std::error_code ec;
  if(link(entry.path())||!entry.is_regular_file(ec)){
   if(warnings)warnings->push_back(name+": expected a regular file");
   continue;
  }
  files.push_back("levels/"+name);
 }
 std::sort(files.begin(),files.end());
 std::set<std::string> identities, scenes;
 for(const auto& j:records){
  identities.insert(render_fold(text(j,"id")));
  if(j.value("kind","")=="level")scenes.insert(render_fold(text(j,"scene")));
 }
 const auto registered_count=records.size();
 std::set<std::string> terrain_paths;
 for(const auto& j:records)if(j.value("kind","")=="level"){
  auto document=level_definition(j).terrain.document;
  if(!document.empty())terrain_paths.insert(render_fold(document));
 }
 size_t total=0;
 for(const auto& file:files){
  try{
   require(file.find_first_of("/\\:",7)==file.npos,"Invalid scene filename");
   require(scenes.size()<1024,"Project level limit reached");
   auto expected_scene=root/fs::u8path(file.substr(0,file.size()-11)+".lev");
   require(!link(expected_scene)&&fs::is_regular_file(expected_scene),"Missing or linked scene");
   require(!link(root/fs::u8path(file)),"Linked level definition");
   auto bytes=read?read(file):read_file(root/fs::u8path(file));
   total+=bytes.size();
   require(bytes.size()<=1024*1024&&total<=64*1024*1024,"Level definitions exceed size limit");
   auto j=parse(bytes);
   require(integer(j,"version")==1&&text(j,"kind")=="level"&&level_file_key(j)==file,"Invalid level definition: "+file);
   text(j,"name");
   auto level=level_definition(j);
   require(level.id.size()<=128,"Level identity exceeds editor limit");
   bsl::LevelCatalog local=compiled_levels();
   auto standalone=level;
   standalone.parent.clear();
   local.records={standalone};
   (void)bsl::LevelRegistry(std::move(local));
   auto identity=render_fold(level.id), scene_key=render_fold(level.scene);
   require(!identities.count(identity)&&!scenes.count(scene_key),"Duplicate level identity or scene");
   if(j.at("properties").contains("walls"))(void)ps::walls::decode(j.at("properties").at("walls"));
   if(!level.terrain.document.empty()){
    auto path=fs::u8path(level.terrain.document);
    require(!link(root/"terrain"),"Linked terrain folder");
    auto target=root;
    for(const auto& part:path){
     target/=part;
     require(!link(target),"Linked terrain document");
    }
    require(fs::is_regular_file(target),"Missing terrain document");
    require(!terrain_paths.count(render_fold(level.terrain.document)),"Terrain document is already used by another level");
   }
   // Use the same validation for startup, preview, draft validation and File > Open.
   // Shared records can refer back to the imported level, so validate against a
   // temporary registry with this level as owner, without inserting a DB entry.
   const auto& properties=j.at("properties");
   bool references=!level.weather.region.empty()||!level.weather.preset.empty();
   for(auto it=properties.begin();it!=properties.end();++it)
    if(it.key()!="terrain"&&it.key()!="editable"&&it.key()!="weather"&&it.key()!="walls")references=true;
   if(references){
    std::vector<Json> context(records.begin(),records.begin()+registered_count);
    context.push_back(j);
    context.back()["parent"]="";
    auto world=compile_world(context);
    (void)compile_render(context);
    auto placements=world.prefab_placements.find(level.id);
    if(placements!=world.prefab_placements.end()){
     std::set<std::string> seen;
     for(const auto& placement:placements->second)if(seen.insert(placement.prefab).second)
      (void)validate_prefab(world.prefab_definitions.at(placement.prefab));
    }
   }
   if(!level.terrain.document.empty())terrain_paths.insert(render_fold(level.terrain.document));
   identities.insert(identity);
   scenes.insert(scene_key);
   records.push_back(std::move(j));
  }catch(const std::exception& e){
   if(warnings)warnings->push_back(file+": "+e.what());
  }
 }
 // Validate the full parent chain after discovery, including parents sorted after their children.
 // A copied child with no parent definition must not prevent unrelated levels from opening.
 std::map<std::string,std::string> parents;
 for(const auto& record:records)if(record.value("kind","")=="level")
  parents.emplace(text(record,"id"),text(record,"parent"));
 auto first=records.begin()+registered_count;
 auto rejected=std::remove_if(first,records.end(),[&](const Json& record){
  auto id=text(record,"id");
  for(int n=0;n<65;++n){
   auto found=parents.find(id);
   if(found==parents.end())break;
   if(found->second.empty())return false;
   id=found->second;
  }
  if(warnings)warnings->push_back(level_file_key(record)+": unresolved or cyclic parent level");
  return true;
 });
 records.erase(rejected,records.end());
}
// Portable sharing inventory: direct paths and effective shared definitions. Signed: President.
LevelShareInfo level_share_info(const fs::path& root,const Json& record,const std::vector<Json>& records){
 LevelShareInfo result;
 auto level=level_definition(record);
 auto file=[&](const std::string& name){
  if(name.empty()||result.files.count(name))return;
  auto path=fs::u8path(name);
  if(path.is_absolute()||path.has_root_name()||name.find_first_of("\\:")!=name.npos){
   result.issues.insert("Unsafe asset path: "+name);
   return;
  }
  auto at=root;
  for(const auto& part:path){
   if(part.empty()||part==".."||part=="."){result.issues.insert("Invalid asset path: "+name);return;}
   at/=part;
   if(link(at)){result.issues.insert("Linked asset: "+name);return;}
  }
  std::error_code ec;
  if(!fs::is_regular_file(at,ec))result.issues.insert("Missing file: "+name);
  else result.files.insert(name);
 };
 file(level.scene);
 file(level_file_key(record));
 // Follow literal references written by the scene serializer. Do not execute scene scripts.
 std::set<std::string> themes,profiles;
 auto scan=[&](const std::string& path,bool scene){
  if(!result.files.count(path))return;
  std::ifstream in(root/fs::u8path(path),std::ios::binary);
  require(bool(in),"Cannot read "+path);
  std::string line;
  while(std::getline(in,line)){
   std::istringstream tokens(line);
   std::string key,name;
   if(!(tokens>>key)||key.rfind("//",0)==0)continue;
   if(scene&&(key=="sprite"||key=="object"||key=="item")){
    if(tokens>>std::quoted(name))result.definitions.insert(key+": "+name);
    continue;
   }
   if(scene&&key=="brick"){
    while(tokens>>name)if(name.rfind("texture:",0)==0&&name!="texture:default")
     result.definitions.insert("Decoration texture: "+name.substr(8));
    continue;
   }
   if(key!="theme"&&key!="bgtheme"&&key!="grouptheme"&&key!="music"&&key!="entity"&&key!="setup"&&
      key!="source_file"&&key!="surface_profile"&&key!="texture")continue;
   if(!(tokens>>std::quoted(name))||name.empty())continue;
   if(key=="entity"||key=="setup"){
    do{result.definitions.insert("Script: "+name);}while(key=="setup"&&(tokens>>std::quoted(name))&&name.rfind("//",0)!=0);
   }else if(key=="texture"){
    if(tokens>>std::quoted(name))file(name);
   }else{
    file(name);
    if(key=="theme"||key=="bgtheme"||key=="grouptheme")themes.insert(name);
    if(key=="surface_profile")profiles.insert(name);
   }
  }
  require(in.eof(),"Unable to finish reading "+path);
 };
 scan(level.scene,true);
 for(const auto& theme:themes)scan(theme,false);
 for(const auto& profile:profiles)scan(profile,false);
 std::map<std::string,std::string> indexed;
 auto index=parse(read_file(root/"database/project.json"));
 for(const auto& item:index.at("records")){
  auto name=text(item,"file");
  relative(name);
  indexed.emplace(text(item,"id"),"database/"+name);
 }
 if(!level.parent.empty())result.definitions.insert(level.parent);
 if(!level.weather.region.empty())result.definitions.insert(level.weather.region);
 if(!level.weather.preset.empty())result.definitions.insert(level.weather.preset);
 const auto& properties=record.at("properties");
 if(properties.contains("walls")){
  auto layout=ps::walls::decode(properties.at("walls"));
  for(const auto& wall:layout.walls)file(wall.source);
 }
 std::set<std::string> used;
 if(!level.terrain.document.empty()){
  file(level.terrain.document);
  if(result.files.count(level.terrain.document)){
   auto source=ps::vector_terrain::read_document(root/fs::u8path(level.terrain.document));
   if(parse(source).value("format",std::string{})=="powersurge-vector-terrain"){
    auto terrain=ps::vector_terrain::decode(source);
    for(const auto& shape:terrain.shapes)used.insert(shape.material);
   }else{
    auto terrain=cell::decode(source);
    for(const auto& shape:terrain.shapes)used.insert(shape.material);
   }
  }
 }
 if(properties.contains("prefab_placements")){
  std::map<std::string,Json> definitions;
  for(const auto& row:records)if(row.value("kind","")=="prefab")definitions.emplace(text(row,"id"),row);
  for(const auto& placement:level_prefab_placements(record,definitions)){
   if(!result.definitions.insert(placement.prefab).second)continue;
   auto dependencies=validate_prefab(definitions.at(placement.prefab));
   for(const auto& id:dependencies.actors)result.definitions.insert("Actor: "+id);
   for(const auto& id:dependencies.objects)result.definitions.insert("Object: "+id);
   used.insert(dependencies.materials.begin(),dependencies.materials.end());
   for(const auto& image:dependencies.images)file(image);
   result.definitions.insert(dependencies.definitions.begin(),dependencies.definitions.end());
  }
 }
 auto registry=compile_render(records);
 if(!level.terrain.materials.empty()){
  auto legacy=registry.legacy_materials(level.terrain.materials);
  if(legacy.empty()){
   file(level.terrain.materials);
   if(result.files.count(level.terrain.materials))legacy=read_file(root/fs::u8path(level.terrain.materials));
  }
  auto add=[&](const std::string& data,const std::string& library){
   for(const auto& material:cell::decode_materials(data)){
    if(!used.erase(material.id))continue;
    if(!library.empty())result.definitions.insert(library);
    result.definitions.insert(material.id);
    file(material.texture);
    for(const auto& item:registry.libraries)if(item.second.id==library){
     for(const auto& definition:item.second.materials)if(definition.at("id")==material.id){
      if(definition.contains("maps"))for(const auto& map:definition.at("maps"))
       if(map.is_string())file(map.get<std::string>());
      if(definition.contains("shader")&&definition.at("shader").is_string()&&!definition.at("shader").get_ref<const std::string&>().empty())
       result.definitions.insert(definition.at("shader").get<std::string>());
      break;
     }
     break;
    }
   }
  };
  if(!legacy.empty()){
   std::string owner;
   for(const auto& item:registry.libraries)if(render_fold(item.second.path)==render_fold(level.terrain.materials)){
    owner=item.second.id;
    break;
   }
   if(!owner.empty()&&!used.empty())result.definitions.insert(owner);
   add(legacy,owner);
   for(const auto& item:registry.libraries)if(item.second.palette&&!used.empty())add(item.second.legacy,item.second.id);
  }
 }
 for(const auto& id:used)result.issues.insert("Missing material: "+id);
 // Collect explicit IDs in lighting, sky and other level-owned links.
 std::set<std::string> known;
 for(const auto& j:records)known.insert(text(j,"id"));
 std::function<void(const Json&)> references=[&](const Json& value){
  if(value.is_string()){
   const auto& id=value.get_ref<const std::string&>();
   if(id!=level.id&&known.count(id))result.definitions.insert(id);
  }else if(value.is_object()||value.is_array())for(const auto& nested:value)references(nested);
 };
 references(properties);
 // Follow named definitions once, even when their records refer to one another.
 std::map<std::string,const Json*> by_id;
 for(const auto& row:records)by_id.emplace(text(row,"id"),&row);
 std::set<std::string> visited;
 std::vector<std::string> queue(result.definitions.begin(),result.definitions.end());
 while(!queue.empty()){
  auto key=std::move(queue.back());
  queue.pop_back();
  if(!visited.insert(key).second)continue;
  auto source=indexed.find(key);
  if(source!=indexed.end())file(source->second);
  auto found=by_id.find(key);
  if(found==by_id.end())continue;
  const auto& row=*found->second;
  if(row.at("kind")=="level"){
   if(source==indexed.end())file(level_file_key(row));
   continue;
  }
  std::function<void(const Json&)> collect=[&](const Json& value){
   if(value.is_string()){
    const auto& name=value.get_ref<const std::string&>();
    if(name!=level.id&&known.count(name)&&result.definitions.insert(name).second)queue.push_back(name);
    if(name.rfind("images/",0)==0||name.rfind("textures/",0)==0||name.rfind("walls/",0)==0||name.rfind("shaders/",0)==0)
     file(name);
   }else if(value.is_object()||value.is_array())for(const auto& nested:value)collect(nested);
  };
  if(row.at("kind")!="terrain_material_library")collect(row);
 }
 return result;
}
std::vector<Json> project_records(const fs::path& root,std::vector<std::string>* warnings){
 auto records=read_records([&](const std::string& file){return read_file(root/"database"/fs::u8path(file));});
 append_level_files(records,root,{},warnings);
 return records;
}
bsl::Catalog compile(const std::vector<Json>& records){
 std::vector<bsl::ItemDef> items;std::vector<bsl::EffectDef> effects;std::vector<bsl::DialogueDef> dialogues;std::vector<bsl::FieldDef> fields;std::vector<bsl::SwitchDef> flags;std::vector<bsl::VariableDef> vars;std::vector<bsl::EventDef> events;

 compile_world(records);compile_render(records);
 auto learning=compiled_learning_catalog();std::set<std::string> abilities;for(auto& a:learning.abilities)abilities.insert(a.id);
 for(auto& j:records){auto id=text(j,"id"),kind=text(j,"kind");try{
  if(kind=="item"){auto storage=text(j,"storage");require(storage=="stack"||storage=="unique","Unknown storage");items.push_back({id,text(j,"name"),storage=="stack"?bsl::Storage::stack:bsl::Storage::unique,integer(j,"max_stack"),text(j,"slot","",true),text(j,"effect","",true),text(j,"category","misc",true),text(j,"description","",true)});}
  else if(kind=="effect")effects.push_back({id,integer(j,"amount")});
  else if(kind=="dialogue")dialogues.push_back({id,text(j,"text"),strings(j,"choices"),strings(j,"outcomes",true),strings(j,"choice_help",true)});
  else if(kind=="field")fields.push_back(field_definition(j));
  else if(kind=="switch"||kind=="variable"){auto scope=text(j,"scope");require(scope=="session"||scope=="player","Unknown scope");auto s=scope=="session"?bsl::Scope::session:bsl::Scope::player;if(kind=="switch"){require(j.contains("initial")&&j["initial"].is_boolean(),"Boolean initial value required");flags.push_back({id,s,j["initial"].get<bool>()});}else vars.push_back({id,s,integer(j,"initial"),integer(j,"minimum"),integer(j,"maximum")});}
  else if(kind=="event"){require(j.contains("commands")&&j["commands"].is_array(),"Event commands required");bsl::EventDef event{id,{}};for(auto& c:j["commands"]){command_shape(c);event_external_references(c);auto op=text(c,"op");auto* operation=command_spec(op);require(operation,"Unrecognized event command: "+op);auto target=text(c,"target","",true);if(op=="grant_skill"||op=="revoke_skill")require(abilities.count(target),"Missing registered ability: "+target);int value=0;if(op=="set_switch"||op=="if_switch"){const char* field=op=="if_switch"?"equals":"value";require(c.contains(field)&&c[field].is_boolean(),"Boolean event value required");value=c[field].get<bool>()?1:0;}else if(op=="wait_ticks")value=integer(c,"ticks");else if(op=="grant_item"||op=="remove_item"||op=="buy_shop_item"||op=="sell_shop_item")value=integer(c,"quantity");else value=integer(c,"value",0,true);event.commands.push_back({operation->native,target,value,integer(c,"skip",0,true),text(c,"receipt","",true),text(c,"offer","",true),integer(c,"x",0,true),integer(c,"y",0,true)});}events.push_back(std::move(event));}
  else if(kind=="prefab"){validate_prefab(j);}
  else if(kind=="level"||kind=="sequence"||kind=="object_template"||render_kind(kind)){}
  else throw std::runtime_error("Unsupported record kind: "+kind);
 }catch(const std::exception& e){throw std::runtime_error(id+": "+e.what());}}
 bsl::Catalog catalog(std::move(items),std::move(effects),std::move(dialogues),std::move(fields),std::move(flags),std::move(vars),std::move(events));
 // Validate authored starting inventory against the same definitions before saving.
 auto profile=compiled_gameplay_profile();bsl::Inventory inventory(catalog);unsigned index=0;for(auto& item:profile.items)require(inventory.execute({"validate/"+std::to_string(index++),profile.player,bsl::Op::grant,item.definition,item.instance,"",item.quantity}).code==bsl::Code::ok,"Starting inventory conflicts with "+item.definition);
 return catalog;
}
void Workspace::owns(const Document& d)const{auto it=documents_.find(d.id);require(it!=documents_.end()&&it->second.get()==&d,"Document belongs to a different workspace");auto entry=std::find_if(entries_.begin(),entries_.end(),[&](const Entry& e){return e.id==d.id;});require(entry!=entries_.end()&&entry->file==d.file,"Document mapping changed");}
// The manifest and the records it names share containment checks. Signed: President.
static fs::path checked_database_path(const fs::path& root,const std::string& name){
 if(name!="project.json")relative(name);
 const auto database=root/"database";
 require(!link(root)&&!link(database)&&fs::canonical(root)==root,"Project/database directory was replaced");
 auto path=database;
 for(const auto& part:fs::u8path(name)){
  path/=part;
  require(!link(path),"Linked database path refused");
 }
 const auto rel=fs::weakly_canonical(path).lexically_relative(database);
 require(!rel.empty()&&!rel.is_absolute()&&*rel.begin()!="..","Database file escaped project root");
 return path;
}
static fs::path checked_record_path(const fs::path& root,const std::string& name){
 require(name!="project.json","The project index is not a record");
 if(name.rfind("levels/",0)==0){
  auto file=fs::u8path(name);
  require(file.parent_path()=="levels"&&name.find_first_of("\\:")==name.npos&&name.size()>18&&name.substr(name.size()-11)==".level.json","Invalid level document path");
  require(!link(root)&&fs::canonical(root)==root&&!link(root/"levels")&&!link(root/file),"Level directory or file replaced");
  return root/file;
 }
 return checked_database_path(root,name);
}
fs::path Workspace::draft_path(const std::string& id)const{return cache_/(key(id)+".draft.json");}
Workspace::Workspace(fs::path root,fs::path cache):root_(fs::canonical(root)),cache_(fs::absolute(cache)){
 require(fs::is_directory(root_)&&!link(root_/"database")&&!link(cache_),"Invalid project/cache root");fs::create_directories(cache_);auto marker=cache_/"owner.json";Json identity={{"format",1},{"root",root_.u8string()}};
 if(fs::exists(marker))require(parse(read_file(marker))==identity,"Recovery cache belongs to another project; preserved");else atomic_file(marker,identity.dump(2));
 refresh_index();

}
fs::path Workspace::source_path(const std::string& name)const{
 return checked_record_path(root_,name);
}

// The gameplay registry is immutable for a session. Preview and editor save
// may have changed just this level since boot. Never publish an open draft here.
Json saved_wall_layout(const fs::path& root,const std::string& id,const std::string& scene){
 const auto project=parse(read_file(checked_database_path(root,"project.json")));
 require(integer(project,"format")==1&&project.at("records").is_array()&&project.at("records").size()<=4096,
         "Invalid level index while loading walls");
 std::string file;
 for(const auto& item:project.at("records")){
  if(text(item,"id")!=id)continue;
  require(file.empty(),"Duplicate level record: "+id);
  file=text(item,"file");
  relative(file);
  require(file.rfind("levels/",0)!=0,"Indexed level cannot redirect to a standalone document");
 }
 if(file.empty())file=level_file_key(Json{{"scene",scene}});
 const auto source=checked_record_path(root,file);
 auto bytes=read_file(source);
 require(bytes.size()<=1024*1024,"Oversized level record: "+id);
 auto record=parse(bytes);
 require(text(record,"id")==id&&text(record,"kind")=="level"&&text(record,"scene")==scene&&integer(record,"version")==1,
         "Saved level identity changed while loading walls: "+id);
 return record.at("properties").value("walls",Json(nullptr));
}
std::shared_ptr<Document> Workspace::open(const std::string& id){auto old=documents_.find(id);if(old!=documents_.end())return old->second;auto e=std::find_if(entries_.begin(),entries_.end(),[&](const Entry& e){return e.id==id;});require(e!=entries_.end(),"Unknown record");auto d=std::make_shared<Document>(id,e->file);d->baseline=d->source=read_file(source_path(e->file));d->recovery=fs::exists(draft_path(id));documents_[id]=d;return d;}
void Workspace::edit(Document& d,const std::string& source,const std::string& group){
 owns(d);require(source.size()<=1024*1024,"Draft exceeds limit");if(source==d.source)return;
 std::string next=source,next_group=group;bool new_step=group.empty()||group!=d.merge||d.history_applied_order!=bsl_editor_history_current();
 if(new_step){uint64_t order=bsl_editor_history_next();d.undo.push_back({d.source,d.history_applied_order,order});if(d.undo.size()>128)d.undo.erase(d.undo.begin());d.history_applied_order=order;}
 d.merge.swap(next_group);d.redo.clear();d.source.swap(next);d.error.clear();
}
void Workspace::finish_edits(){for(auto& p:documents_)p.second->merge.clear();}
bool Workspace::undo(Document& d){owns(d);if(d.undo.empty()||d.undo.back().coordinated)return false;bsl_editor_history_next();auto& state=d.undo.back();d.redo.push_back({d.source,d.history_applied_order,state.step_order});d.history_applied_order=state.applied_order;d.source.swap(state.source);d.undo.pop_back();d.merge.clear();d.error.clear();return true;}
bool Workspace::redo(Document& d){owns(d);if(d.redo.empty()||d.redo.back().coordinated)return false;bsl_editor_history_next();auto& state=d.redo.back();d.undo.push_back({d.source,d.history_applied_order,state.step_order});d.history_applied_order=state.applied_order;d.source.swap(state.source);d.redo.pop_back();d.merge.clear();d.error.clear();return true;}
bool Workspace::edit_coordinated(Document& d,const std::string& expected,const std::string& source,uint64_t order){
 owns(d);require(d.source==expected,"Document changed during coordinated edit");require(source.size()<=1024*1024,"Draft exceeds limit");require(order&&order==bsl_editor_history_current()&&order>d.history_applied_order,"Invalid coordinated history order");if(source==d.source)return false;
 std::string next=source;d.undo.push_back({d.source,d.history_applied_order,order,true,0});if(d.undo.size()>128)d.undo.erase(d.undo.begin());d.history_applied_order=order;d.redo.clear();d.source.swap(next);d.merge.clear();d.error.clear();return true;
}
bool Workspace::undo_coordinated(Document& d,uint64_t order,const std::string& expected){
 owns(d);if(d.source!=expected||d.undo.empty()||!d.undo.back().coordinated||d.undo.back().step_order!=order||d.history_applied_order!=order)return false;
 auto& state=d.undo.back();d.redo.push_back({d.source,d.history_applied_order,order,true,state.applied_order});bsl_editor_history_next();d.history_applied_order=state.applied_order;d.source.swap(state.source);d.undo.pop_back();d.merge.clear();d.error.clear();return true;
}
bool Workspace::redo_coordinated(Document& d,uint64_t order,const std::string& expected){
 owns(d);if(d.source!=expected||d.redo.empty()||!d.redo.back().coordinated||d.redo.back().step_order!=order||d.redo.back().applied_order!=order||d.history_applied_order!=d.redo.back().expected_parent)return false;
 auto& state=d.redo.back();d.undo.push_back({d.source,d.history_applied_order,order,true,0});bsl_editor_history_next();d.history_applied_order=state.applied_order;d.source.swap(state.source);d.redo.pop_back();d.merge.clear();d.error.clear();return true;
}
bool Workspace::discard_coordinated_redo(Document& d,uint64_t order,const std::string& expected){
 owns(d);if(d.source!=expected||d.redo.empty()||!d.redo.back().coordinated||d.redo.back().step_order!=order||d.redo.back().applied_order!=order||d.history_applied_order!=d.redo.back().expected_parent)return false;d.redo.pop_back();return true;
}
bool Workspace::can_discard_coordinated_branch(const Document& d,uint64_t order)const{
 owns(d);if(!order||d.history_applied_order==order)return false;
 return std::none_of(d.undo.begin(),d.undo.end(),[order](const Document::HistoryState& state){return state.coordinated&&state.step_order==order;});
}
bool Workspace::discard_coordinated_branch(Document& d,uint64_t order){
 if(!can_discard_coordinated_branch(d,order))return false;
 auto matches=[order](const Document::HistoryState& state){return state.coordinated&&state.step_order==order;};
 auto found=std::find_if(d.redo.begin(),d.redo.end(),matches);
 if(found==d.redo.end())return true; // An intervening document edit may already have pruned the branch.
 d.redo.erase(d.redo.begin(),std::next(found));d.merge.clear();return true;
}
bool Workspace::can_clear_coordinated_history(const Document& d)const{owns(d);return true;}
bool Workspace::clear_coordinated_history(Document& d){
 owns(d);auto coordinated=[](const Document::HistoryState& state){return state.coordinated;};if(std::none_of(d.undo.begin(),d.undo.end(),coordinated)&&std::none_of(d.redo.begin(),d.redo.end(),coordinated))return false;d.undo.clear();d.redo.clear();d.history_applied_order=0;d.merge.clear();return true;
}
std::vector<Json> Workspace::candidate(const Document* replacement,std::map<std::string,std::string>* inputs)const{Read reader=[&](const std::string& name){auto raw=read_file(name=="project.json"?root_/"database/project.json":source_path(name));if(name=="project.json")require(raw==project_baseline_,"Database index changed externally; reopen project before saving");if(inputs)(*inputs)[name]=raw;if(replacement&&name==replacement->file)return replacement->source;return raw;};
 auto records=read_records(reader);
 append_level_files(records,root_,reader);
 require(records.size()==entries_.size(),"Level files changed externally. Reopen the project.");
 for(size_t i=0;i<records.size();++i)require(text(records[i],"id")==entries_[i].id,"Record identity changed. Reopen the project.");
 return records;}
std::vector<Json> Workspace::background_preview_records()const{
 require(!creation_pending(),"Resolve interrupted creation before background preview");
 std::map<std::string,std::string> drafts;
 for(auto& entry:entries_)if(entry.kind=="background_layer_template"||entry.kind=="background_composition"){
  auto found=documents_.find(entry.id);if(found==documents_.end())continue;auto& d=*found->second;
  require(read_file(source_path(d.file))==d.baseline,"External background edit; reload/resolve before preview");auto j=parse(d.source);
  if(entry.kind=="background_layer_template")require(j.at("source")==parse(d.baseline).at("source")||background::authoring_source_path(j.at("source").get<std::string>()),"Changed background source must be below images/background");
  require(text(j,"id")==entry.id&&text(j,"kind")==entry.kind&&integer(j,"version")==1,"Stable background identity/kind/version cannot change");drafts.emplace(d.file,d.source);
 }
 Read reader=[&](const std::string& name){if(name=="project.json"){auto raw=read_file(root_/"database/project.json");require(raw==project_baseline_,"Database index changed; reopen project before preview");return raw;}auto found=drafts.find(name);return found==drafts.end()?read_file(source_path(name)):found->second;};
 auto records=read_records(reader);
 append_level_files(records,root_,reader);
 require(records.size()==entries_.size(),"Level files changed externally. Reopen the project.");
 for(size_t i=0;i<records.size();++i)require(text(records[i],"id")==entries_[i].id,"Record identity changed. Reopen the project.");
 return records;
}
void Workspace::verify_source(const Document& d)const{owns(d);require(read_file(source_path(d.file))==d.baseline&&!link(root_/"database/project.json")&&read_file(root_/"database/project.json")==project_baseline_,"Source/index changed externally; preview refused, draft preserved");}
std::vector<std::string> Workspace::prefab_material_ids()const{
 auto registry=compile_render(candidate(nullptr));std::set<std::string> ids;for(const auto& library:registry.libraries)for(const auto& material:library.second.materials)ids.insert(material.at("id").get<std::string>());return {ids.begin(),ids.end()};
}
std::vector<PrefabDependencyDiagnostic> Workspace::prefab_report(const Document& d,const Json* definition_override,std::map<std::string,std::pair<int,int>>* image_dimensions)const{
 owns(d);auto definition=definition_override?*definition_override:parse(d.source);auto dependencies=validate_prefab(definition);
 auto registry=compile_render(candidate(&d));std::set<std::string> materials;
 for(const auto& library:registry.libraries)for(const auto& material:library.second.materials)materials.insert(material.at("id").get<std::string>());
 std::map<std::string,std::pair<int,int>> dimensions;
 auto image_status=[&](const std::string& path){
  try{
   auto at=root_;if(link(at))return std::string("unsafe link");for(const auto& part:fs::u8path(path)){at/=part;if(link(at))return std::string("unsafe link");}
   std::error_code ec;bool found=fs::is_regular_file(at,ec);if(ec&&ec!=std::errc::no_such_file_or_directory)return std::string("not checked");if(!found)return std::string("missing in project");
   auto size=fs::file_size(at);auto modified=fs::last_write_time(at);auto* previous=al_get_new_file_interface();al_set_standard_file_interface();auto* raw=al_fopen(at.u8string().c_str(),"rb");al_set_new_file_interface(previous);if(!raw)return std::string("unreadable PNG");
   std::unique_ptr<ALLEGRO_FILE,decltype(&al_fclose)> file(raw,al_fclose);char error[512]{};std::unique_ptr<image_t,decltype(&image_destroy)> image(image_try_load_owned_png_file(raw,16*1024*1024,true,error,sizeof error),image_destroy);if(!image)return std::string("invalid PNG: ")+error;
   auto verify=root_;for(const auto& part:fs::u8path(path)){verify/=part;if(link(verify))return std::string("unsafe link");}if(fs::file_size(at)!=size||fs::last_write_time(at)!=modified)return std::string("not checked: image changed");
   dimensions.emplace(path,std::make_pair(image_width(image.get()),image_height(image.get())));return std::string("available");
  }catch(const std::exception&){return std::string("not checked: image access failed");}
 };
 auto report=prefab_dependency_report(dependencies,materials,!registry.libraries.empty(),image_status);
 try{for(const auto& member:prefab_prepare_decoration_members(definition,"dependency-check",PrefabMatrix{})){auto size=dimensions.find(member.source);if(size==dimensions.end())continue;try{prefab_decoration_quad(member,size->second.first,size->second.second);report.push_back({"decoration geometry",member.member_id,"available"});}catch(const std::exception& e){report.push_back({"decoration geometry",member.member_id,e.what()});}}}
 catch(const std::exception& e){report.push_back({"decoration geometry","prefab",e.what()});}
 if(image_dimensions)*image_dimensions=std::move(dimensions);return report;
}
void Workspace::preflight_prefab_placement(const Document& document,const Json& level,const Json& definition)const{
 verify_source(document);require(text(level,"kind")=="level"&&text(level,"id")==document.id,"Placement belongs to a different level");auto reference=prefab_text(definition,"id");bool found=false;const auto& rows=level.at("properties").at("prefab_placements");require(rows.is_array(),"Invalid prefab placement list");for(const auto& item:rows)if(prefab_text(item,"prefab")==reference)found=true;require(found,"Prefab placement is no longer present");
 require_prefab_vector_attachment(root_,level);auto registry=compile_render(candidate(&document));require_prefab_level_materials(root_,registry,level,definition);std::map<std::string,std::pair<int,int>> dimensions;for(const auto& dependency:prefab_report(document,&definition,&dimensions)){if(dependency.kind=="image")require(dependency.status=="available","Prefab image "+dependency.id+": "+dependency.status);else if(dependency.kind=="material")require(dependency.status!="missing","Prefab material "+dependency.id+" is not registered");}prefab_preflight_level_geometry(level,definition,&dimensions);
}
void Workspace::preflight_prefab_change(const Document& document,const Json& proposed)const{
 owns(document);auto reference=prefab_text(proposed,"id");std::vector<Json> levels;auto references=[&](const Json& level){const auto& properties=level.at("properties");if(!properties.contains("prefab_placements"))return false;const auto& rows=properties.at("prefab_placements");require(rows.is_array(),"Invalid prefab placement list");for(const auto& item:rows)if(prefab_text(item,"prefab")==reference)return true;return false;};
 auto records=candidate(nullptr);for(const auto& record:records)if(record.value("kind",std::string{})=="level"){if(references(record))levels.push_back(record);auto id=prefab_text(record,"id");auto found=documents_.find(id);if(found!=documents_.end()&&found->second->dirty()){verify_source(*found->second);auto draft=parse(found->second->source);if(draft!=record&&references(draft))levels.push_back(std::move(draft));}}
 if(levels.empty())return;std::map<std::string,std::pair<int,int>> dimensions;auto dependencies=prefab_report(document,&proposed,&dimensions);for(const auto& dependency:dependencies){if(dependency.kind=="image")require(dependency.status=="available","Prefab image "+dependency.id+": "+dependency.status);else if(dependency.kind=="material")require(dependency.status!="missing","Prefab material "+dependency.id+" is not registered");}auto registry=compile_render(records);for(const auto& level:levels){require_prefab_vector_attachment(root_,level);require_prefab_level_materials(root_,registry,level,proposed);prefab_preflight_level_geometry(level,proposed,&dimensions);}
}
void Workspace::validate(Document& d)const{owns(d);
 auto j=parse(d.source),baseline=parse(d.baseline);require(text(j,"id")==d.id&&text(j,"kind")==text(baseline,"kind")&&integer(j,"version")==1,"Stable identity/kind/version cannot change in this surface");
 if(text(j,"kind")=="background_layer_template")require(j.at("source")==baseline.at("source")||background::authoring_source_path(j.at("source").get<std::string>()),"Changed background source must be below images/background");
 if(text(j,"kind")=="switch"||text(j,"kind")=="variable")scoped_edit(baseline,j);
 if(text(j,"kind")=="level")require(j.at("scene")==baseline.at("scene")&&j.at("properties").at("terrain")==baseline.at("properties").at("terrain"),"Scene/terrain changes require a coordinated level migration; draft preserved");
 if(text(j,"kind")=="level"&&j.at("properties").contains("scene_hierarchy"))ps::editor::hierarchy_from_level(j);
 if(text(j,"kind")=="terrain_material_library"){require(j.value("palette",false)==baseline.value("palette",false),"Shared palette membership requires coordinated migration");require(j.at("legacy_path")==baseline.at("legacy_path"),"Changing a material-library attachment requires coordinated migration");auto a=baseline.at("materials"),b=j.at("materials");require(b.size()>=a.size(),"Material removal needs a reference migration");for(size_t i=0;i<a.size();++i)require(a[i].at("id")==b[i].at("id"),"Stable material identity/order cannot change in this surface");}
 if(text(j,"kind")=="sequence")require(j.at("file")==baseline.at("file"),"Sequence route changes require a coordinated migration; draft preserved");
 if(text(j,"kind")=="item")require(j.at("storage")==baseline.at("storage")&&j.at("slot")==baseline.at("slot"),"Structural storage/slot changes require a template migration; draft preserved");auto records=candidate(&d);compile(records);
 auto changed_kind=text(j,"kind");bool linked_change=changed_kind=="prefab"&&j!=baseline;
 if(changed_kind=="level")linked_change=j.at("properties").value("prefab_placements",Json::array())!=baseline.at("properties").value("prefab_placements",Json::array());
 if(linked_change){auto world=compile_world(records);require_loadable_linked_prefabs(world,changed_kind,d.id);if(changed_kind=="prefab")preflight_prefab_change(d,j);else if(changed_kind=="level"){
  auto registry=compile_render(records);auto placed=world.prefab_placements.find(d.id);std::set<std::string> checked;if(placed!=world.prefab_placements.end()&&!placed->second.empty())require_prefab_vector_attachment(root_,j);if(placed!=world.prefab_placements.end())for(const auto& item:placed->second)if(checked.insert(item.prefab).second){auto definition=world.prefab_definitions.find(item.prefab);require(definition!=world.prefab_definitions.end(),"Linked prefab definition missing");std::map<std::string,std::pair<int,int>> dimensions;auto dependencies=prefab_report(d,&definition->second,&dimensions);for(const auto& dependency:dependencies){if(dependency.kind=="image")require(dependency.status=="available","Prefab image "+dependency.id+": "+dependency.status);else if(dependency.kind=="material")require(dependency.status!="missing","Prefab material "+dependency.id+" is not registered");}require_prefab_level_materials(root_,registry,j,definition->second);prefab_preflight_level_geometry(j,definition->second,&dimensions);}
 }}
 if(render_kind(text(j,"kind"))){auto registry=compile_render(records);std::set<std::string> assets;for(auto& entry:registry.libraries)for(auto& m:entry.second.materials){assets.insert(m["texture"].get<std::string>());if(m.contains("maps"))for(auto& map:m["maps"])if(map.is_string())assets.insert(map.get<std::string>());}for(auto& layer:registry.background_templates)assets.insert(layer.second.source);for(auto& shader:registry.shaders)if(!shader.second.source.empty())assets.insert(shader.second.source);
  for(const auto& model:registry.visual_models){
   if(!model.second.source.empty())assets.insert(model.second.source);
   if(!model.second.texture.empty())assets.insert(model.second.texture);
  }
  for(auto& asset:assets){auto at=root_;for(auto& part:fs::u8path(asset)){at/=part;require(!link(at),"Linked rendering asset refused");}require(fs::is_regular_file(at),"Missing rendering asset: "+asset);}
  background::validate_sources(root_,registry.background_templates,registry.backgrounds);
  for(auto& entry:registry.libraries)for(auto color:cell::decode_materials(entry.second.legacy)){
   auto path=root_/fs::u8path(color.texture);auto identity=std::make_pair(fs::file_size(path),fs::last_write_time(path));auto key=path.u8string();auto old=validated_color_assets_.find(key);if(old!=validated_color_assets_.end()&&old->second==identity)continue;
   color.tint={255,255,255};cell::load_material_images({color},[&](const std::string& name){auto* previous=al_get_new_file_interface();al_set_standard_file_interface();auto* file=al_fopen((root_/fs::u8path(name)).u8string().c_str(),"rb");al_set_new_file_interface(previous);return file;});require(identity==std::make_pair(fs::file_size(path),fs::last_write_time(path)),"Rendering asset changed during validation");validated_color_assets_[key]=identity;
  }
 }
 if(text(j,"kind")=="level"&&j.at("properties").contains("walls"))ps::walls::validate_sources(root_,ps::walls::decode(j["properties"]["walls"]));
 if(text(j,"kind")=="level"&&j.at("properties").contains("background")){auto registry=compile_render(records);for(auto& layer:registry.background_templates){auto at=root_;for(auto& part:fs::u8path(layer.second.source)){at/=part;require(!link(at),"Linked background source refused");}require(fs::is_regular_file(at),"Missing background source");}background::validate_sources(root_,registry.background_templates,registry.backgrounds);}

}
void Workspace::save(Document& d){
 try{owns(d);source_path(d.file);Lock lock(root_/"database");require(!creation_pending(),"Resolve interrupted level creation before saving records");require(read_file(source_path(d.file))==d.baseline,"External file conflict; save refused, draft preserved");validate(d);if(!d.dirty())return;std::map<std::string,std::string> inputs;compile(candidate(&d,&inputs));
  auto recovery=draft_path(d.id);std::string owned_recovery;if(fs::exists(recovery)){require(!d.checkpoint.empty(),"Unowned recovery exists; recover or explicitly discard it before saving");owned_recovery=read_file(recovery);auto v=parse(owned_recovery);require(v.value("format",0)==1&&v.value("root","")==root_.u8string()&&v.value("id","")==d.id&&v.value("baseline","")==d.baseline&&v.value("source","")==d.checkpoint,"Recovery changed externally; save refused and recovery preserved");}else require(d.checkpoint.empty(),"Recovery disappeared; save refused and draft preserved");
  auto previous=cache_/(key(d.id)+".previous.json");atomic_file(previous,d.baseline);require(read_file(previous)==d.baseline,"Previous-good backup verification failed");
  for(auto& input:inputs)require(read_file(input.first=="project.json"?root_/"database/project.json":source_path(input.first))==input.second,"Validation input changed during save; draft preserved: "+input.first);require(read_file(source_path(d.file))==d.baseline,"File changed during validation; draft preserved");atomic_file(source_path(d.file),d.source);d.baseline=d.source;d.external=false;d.checkpoint.clear();
  for(auto& e:entries_)if(e.id==d.id)e.name=text(parse(d.source),"name");
  std::error_code cleanup;bool recovery_preserved=false;if(!owned_recovery.empty()&&fs::exists(recovery)){try{if(read_file(recovery)==owned_recovery)fs::remove(recovery,cleanup);else recovery_preserved=true;}catch(const std::exception&){recovery_preserved=true;}}d.recovery=bool(cleanup)||recovery_preserved;d.error=d.recovery?"Saved; recovery changed or could not be removed and was preserved":"";
 }catch(const std::exception& e){d.error=e.what();throw;}
}
#include "level_creation.inc"
#include "background_creation.inc"
#include "prefab_creation.inc"
void Workspace::save_all(){unsigned saved=0;for(auto& p:documents_)if(p.second->dirty()){try{save(*p.second);saved++;}catch(const std::exception& e){throw std::runtime_error("Saved "+std::to_string(saved)+" documents; "+p.first+": "+e.what());}}}
// Graphite. Poll metadata first. Periodically verify bytes even for tools that
// preserve timestamps. Save and recovery keep their own authoritative checks.
void Workspace::poll(){
 auto changed=[&](const fs::path& path,const std::string& baseline,bool external){
  require(!link(path),"Linked document refused: "+path.filename().u8string());
  auto stamp=fs::last_write_time(path);
  auto size=fs::file_size(path);
  auto& previous=poll_stamps_[path];
  if(!external && previous.first==stamp && size==baseline.size() && previous.second && previous.second<5){
   ++previous.second;
   return false;
  }
  bool differs=read_file(path)!=baseline;
  previous={stamp,1};
  return differs;
 };
 bool index_changed=changed(root_/"database/project.json",project_baseline_,index_external_);
 index_external_=index_changed;
 for(auto& p:documents_){
  auto& doc=*p.second;
  doc.external=index_changed||changed(source_path(doc.file),doc.baseline,doc.external);
 }
}
void Workspace::reload(Document& d,bool discard){owns(d);require(discard||!d.dirty(),"Reload would discard edits; choose Discard explicitly");auto bytes=read_file(source_path(d.file));require(text(parse(bytes),"id")==d.id,"Reloaded identity changed; existing draft preserved");d.baseline=d.source=bytes;d.external=false;d.error.clear();d.undo.clear();d.redo.clear();d.history_applied_order=0;d.merge.clear();d.checkpoint.clear();if(discard){auto file=draft_path(d.id);if(fs::exists(file)){auto j=parse(read_file(file));if(j.value("format",0)==1&&j.value("root","")==root_.u8string()&&j.value("id","")==d.id)fs::remove(file);}d.recovery=fs::exists(file);}}
void Workspace::checkpoint(){for(auto& p:documents_){auto& d=*p.second;if(!d.dirty()){
 if(!d.checkpoint.empty()){auto file=draft_path(d.id);if(fs::exists(file)){auto old=parse(read_file(file));require(old.value("format",0)==1&&old.value("root","")==root_.u8string()&&old.value("id","")==d.id&&old.value("baseline","")==d.baseline&&old.value("source","")==d.checkpoint,"Recovery changed externally; preserved");std::error_code error;fs::remove(file,error);require(!error,"Could not remove obsolete recovery checkpoint");}d.recovery=false;d.checkpoint.clear();}continue;
 }auto file=draft_path(d.id);if(fs::exists(file)){require(!d.checkpoint.empty(),"Unowned recovery exists; recover or explicitly discard it before checkpointing");auto old=parse(read_file(file));require(old.value("format",0)==1&&old.value("root","")==root_.u8string()&&old.value("id","")==d.id&&old.value("baseline","")==d.baseline&&old.value("source","")==d.checkpoint,"Recovery changed externally; checkpoint refused and recovery preserved");}else require(d.checkpoint.empty(),"Recovery disappeared; checkpoint refused and draft preserved");if(d.source==d.checkpoint)continue;Json saved={{"format",1},{"root",root_.u8string()},{"id",d.id},{"baseline",d.baseline},{"source",d.source}};atomic_file(file,saved.dump());d.checkpoint=d.source;d.recovery=true;}}
void Workspace::recover(Document& d){owns(d);auto j=parse(read_file(draft_path(d.id)));require(integer(j,"format")==1&&text(j,"root")==root_.u8string()&&text(j,"id")==d.id,"Recovery identity/version mismatch");require(j.contains("source")&&j["source"].is_string()&&j.contains("baseline")&&j["baseline"].is_string(),"Invalid recovery payload");auto source=j["source"].get<std::string>(),baseline=j["baseline"].get<std::string>();require(source.size()<=1024*1024&&baseline.size()<=1024*1024,"Recovery record exceeds limit");require(text(parse(baseline),"id")==d.id,"Invalid recovery baseline");edit(d,source);d.external=read_file(source_path(d.file))!=baseline;d.baseline=baseline;d.checkpoint=source;d.recovery=true;d.error=d.external?"Recovered draft conflicts with disk; source was not overwritten":"";}
namespace {
fs::path prefab_edit_recovery_path(const fs::path& cache,const std::string& level,const std::string& placement){
 prefab_text(Json{{"id",level}},"id");prefab_text(Json{{"id",placement}},"id");return cache/("prefab-instance-"+key(Json::array({level,placement}).dump())+".draft.json");
}
void prefab_edit_recovery_owner(const fs::path& cache,const fs::path& root){require(!link(cache)&&fs::is_directory(cache),"Prefab recovery folder unavailable");auto owner=parse(read_file(cache/"owner.json"));require(owner==Json({{"format",1},{"root",root.u8string()}}),"Prefab recovery folder belongs to another project");}
PrefabInstanceEdit prefab_edit_recovery_decode(const Json& value,const fs::path& root,const std::string& level,const std::string& placement){
 require(value.is_object()&&integer(value,"format")==1&&text(value,"root")==root.u8string()&&text(value,"level")==level&&text(value,"placement_id")==placement,"Prefab recovery identity/version mismatch");require(value.contains("placement")&&value.contains("base")&&value.contains("draft"),"Prefab recovery content missing");Json fake={{"id",level},{"properties",{{"prefab_placements",Json::array({value.at("placement")})}}}};auto session=prefab_instance_edit_begin(fake,placement,value.at("base"));session.draft=value.at("draft");require(session.draft.dump().size()<=1024*1024,"Prefab recovery draft exceeds limit");for(auto field:{"undo","redo"})if(value.contains(field)){require(value.at(field).is_array(),"Invalid prefab recovery history");auto& history=std::string(field)=="undo"?session.undo:session.redo;for(const auto& item:value.at(field)){require(item.dump().size()<=1024*1024,"Prefab recovery history entry exceeds limit");history.push_back(item);}}return session;
}
}
std::vector<PrefabRecoveryInfo> Workspace::list_prefab_edits()const{
 prefab_edit_recovery_owner(cache_,root_);std::vector<PrefabRecoveryInfo> result;for(const auto& item:fs::directory_iterator(cache_)){auto filename=item.path().filename().u8string();const std::string prefix="prefab-instance-",suffix=".draft.json";if(filename.rfind(prefix,0)!=0||filename.size()<=prefix.size()+suffix.size()||filename.compare(filename.size()-suffix.size(),suffix.size(),suffix)!=0)continue;PrefabRecoveryInfo row;row.file=filename;
  try{require(!link(item.path())&&item.is_regular_file(),"Recovery file is not a regular file");auto value=parse(read_file(item.path()));row.level=text(value,"level");row.placement=text(value,"placement_id");require(prefab_edit_recovery_path(cache_,row.level,row.placement).filename()==item.path().filename(),"Recovery filename does not match its identity");prefab_edit_recovery_decode(value,root_,row.level,row.placement);}catch(const std::exception& e){row.level.clear();row.placement.clear();row.error=e.what();}result.push_back(std::move(row));
 }std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.file<b.file;});return result;
}
bool Workspace::has_prefab_edit(const std::string& level,const std::string& placement)const{prefab_edit_recovery_owner(cache_,root_);auto path=prefab_edit_recovery_path(cache_,level,placement);return link(path)||fs::exists(path);}
void Workspace::checkpoint_prefab_edit(const PrefabInstanceEdit& session,std::string& revision){
 require(!link(root_)&&!link(root_/"database")&&fs::canonical(root_)==root_,"Project/database directory was replaced");Lock lock(root_/"database");prefab_edit_recovery_owner(cache_,root_);auto path=prefab_edit_recovery_path(cache_,session.level_id,session.placement_id);require(!link(path),"Linked prefab recovery file refused");Json value={{"format",1},{"root",root_.u8string()},{"level",session.level_id},{"placement_id",session.placement_id},{"placement",session.placement},{"base",session.base},{"draft",session.draft},{"undo",session.undo},{"redo",session.redo}};prefab_edit_recovery_decode(value,root_,session.level_id,session.placement_id);auto bytes=value.dump();require(bytes.size()<=8*1024*1024,"Prefab recovery exceeds limit");if(revision.empty())require(!fs::exists(path),"A prefab edit recovery already exists; recover or resolve it first");else require(fs::exists(path)&&read_file(path)==revision,"Prefab edit recovery changed externally; preserved");atomic_file(path,bytes);require(read_file(path)==bytes,"Prefab recovery verification failed");revision=std::move(bytes);
}
PrefabInstanceEdit Workspace::recover_prefab_edit(const std::string& level,const std::string& placement,std::string& revision)const{
 prefab_edit_recovery_owner(cache_,root_);auto raw=read_file(prefab_edit_recovery_path(cache_,level,placement));auto session=prefab_edit_recovery_decode(parse(raw),root_,level,placement);revision=std::move(raw);return session;
}
void Workspace::discard_prefab_edit(const std::string& level,const std::string& placement,const std::string& revision){
 require(!link(root_)&&!link(root_/"database")&&fs::canonical(root_)==root_,"Project/database directory was replaced");Lock lock(root_/"database");prefab_edit_recovery_owner(cache_,root_);auto path=prefab_edit_recovery_path(cache_,level,placement);require(!revision.empty()&&fs::exists(path)&&read_file(path)==revision,"Prefab edit recovery changed or is missing; preserved");prefab_edit_recovery_decode(parse(revision),root_,level,placement);std::error_code error;fs::remove(path,error);require(!error,"Could not remove prefab edit recovery");
}
void Workspace::stage_prefab_instance_update(const std::string& level,const std::string& placement,const std::string& revision){
 require(!link(root_)&&!link(root_/"database")&&fs::canonical(root_)==root_,"Project/database directory was replaced");Lock lock(root_/"database");require(!creation_pending(),"Resolve interrupted creation before staging prefab edits");std::string current_revision;auto session=recover_prefab_edit(level,placement,current_revision);require(!revision.empty()&&current_revision==revision,"Prefab edit recovery changed; working copy preserved");
 auto level_doc=open(level);auto base_doc=open(prefab_text(session.base,"id"));verify_source(*level_doc);verify_source(*base_doc);require(!(level_doc->recovery&&!level_doc->dirty())&&!(base_doc->recovery&&!base_doc->dirty()),"Resolve existing document recovery before staging prefab edits");auto proposed=prefab_instance_edit_prepare(session,parse(level_doc->source),parse(base_doc->baseline));auto current=parse(base_doc->source);require(current==session.base||current==proposed,"Shared prefab draft changed during member edit; both drafts preserved");preflight_prefab_change(*base_doc,proposed);
 for(const auto& item:documents_){const auto& d=*item.second;if(!d.dirty())continue;auto path=draft_path(d.id);if(fs::exists(path)){require(!d.checkpoint.empty(),"An unowned document recovery exists; preserve or resolve it before staging");auto previous=parse(read_file(path));require(previous.value("format",0)==1&&previous.value("root",std::string{})==root_.u8string()&&previous.value("id",std::string{})==d.id&&previous.value("baseline",std::string{})==d.baseline&&previous.value("source",std::string{})==d.checkpoint,"Document recovery changed externally; preserved");}else require(d.checkpoint.empty(),"Document recovery disappeared; staging refused");}
 if(current!=proposed){finish_edits();edit(*base_doc,proposed.dump(2)+'\n');finish_edits();}checkpoint();
 // The instance checkpoint is intentionally retained until the caller explicitly discards it.
}
void Workspace::stage_prefab_instance_copy(const std::string& level,const std::string& placement,const std::string& revision,const std::string& target){
 require(!link(root_)&&!link(root_/"database")&&fs::canonical(root_)==root_,"Project/database directory was replaced");Lock lock(root_/"database");require(!creation_pending(),"Resolve interrupted creation before relinking prefab edits");std::string stored;auto session=recover_prefab_edit(level,placement,stored);require(!revision.empty()&&stored==revision,"Prefab instance recovery changed; working copy preserved");auto level_doc=open(level),base_doc=open(prefab_text(session.base,"id")),target_doc=open(target);verify_source(*level_doc);verify_source(*base_doc);verify_source(*target_doc);require(!(level_doc->recovery&&!level_doc->dirty())&&!(base_doc->recovery&&!base_doc->dirty())&&!target_doc->recovery&&!target_doc->dirty(),"Resolve document recovery and save the target prefab before relinking");require(parse(base_doc->source)==session.base,"Shared prefab draft changed; instance recovery preserved");
 auto saved=parse(target_doc->baseline);prefab_validate_visual_scene(saved);require(prefab_text(saved,"id")!=prefab_text(session.base,"id"),"Choose a separate prefab definition");auto expected_definition=session.draft;expected_definition["id"]=prefab_text(saved,"id");expected_definition["name"]=prefab_text(saved,"name");require(saved==expected_definition,"Copied prefab differs from the instance working copy; recovery preserved");auto next=parse(level_doc->source);auto current=prefab_instance_edit_placement(next,placement);auto expected_placement=session.placement;expected_placement["prefab"]=target;bool already=current==expected_placement;
 if(already){auto shadow=next;for(auto& row:shadow["properties"]["prefab_placements"])if(prefab_text(row,"id")==placement){row=session.placement;break;}prefab_instance_edit_prepare(session,shadow,parse(base_doc->baseline));}else prefab_instance_edit_prepare(session,next,parse(base_doc->baseline));
 auto shapes=prefab_prepare_world_shapes(saved,placement,prefab_local_matrix(current),.25);bool has_decoration=false;for(const auto& node:saved.at("nodes"))has_decoration|=prefab_text(node,"kind")=="decoration";require(!shapes.empty()||has_decoration,"Copied prefab has no terrain or decoration to place");
 if(!already)level_relink_prefab(next,placement,saved);require_prefab_vector_attachment(root_,next);auto registry=compile_render(candidate(nullptr));require_prefab_level_materials(root_,registry,next,saved);std::map<std::string,std::pair<int,int>> dimensions;auto dependencies=prefab_report(*level_doc,&saved,&dimensions);for(const auto& dependency:dependencies){if(dependency.kind=="image")require(dependency.status=="available","Prefab image "+dependency.id+": "+dependency.status);else if(dependency.kind=="material")require(dependency.status!="missing","Prefab material "+dependency.id+" is not registered");}prefab_preflight_level_geometry(next,saved,&dimensions);
 for(const auto& item:documents_){const auto& d=*item.second;if(!d.dirty())continue;auto path=draft_path(d.id);if(fs::exists(path)){require(!d.checkpoint.empty(),"An unowned document recovery exists; preserve or resolve it before staging");auto previous=parse(read_file(path));require(previous.value("format",0)==1&&previous.value("root",std::string{})==root_.u8string()&&previous.value("id",std::string{})==d.id&&previous.value("baseline",std::string{})==d.baseline&&previous.value("source",std::string{})==d.checkpoint,"Document recovery changed externally; preserved");}else require(d.checkpoint.empty(),"Document recovery disappeared; staging refused");}
 if(!already){finish_edits();edit(*level_doc,next.dump(2)+'\n');finish_edits();}checkpoint();
 // The instance checkpoint remains until explicitly discarded by its owner.
}
std::vector<RetainedPrefab> Workspace::retained_prefabs()const{
 require(!link(root_)&&!link(root_/"database")&&fs::canonical(root_)==root_,"Project/database directory changed");
 require(read_file(root_/"database/project.json")==project_baseline_,"Project index changed; reopen before listing retained prefabs");
 auto directory=root_/"database/records";require(!link(directory)&&fs::is_directory(directory),"Record directory is unavailable");
 std::set<std::string> registered;for(const auto& entry:entries_)registered.insert(render_fold(entry.file));std::vector<RetainedPrefab> result;
 for(fs::recursive_directory_iterator it(directory),end;it!=end;++it){const auto path=it->path();if(link(path)){if(it->is_directory())it.disable_recursion_pending();continue;}if(!it->is_regular_file()||path.extension()!=".json")continue;
  auto file=path.lexically_relative(root_/"database").generic_u8string();if(registered.count(render_fold(file)))continue;
  try{auto source=read_file(source_path(file));auto value=parse(source);if(value.value("kind",std::string{})!="prefab")continue;validate_prefab(value);result.push_back({text(value,"id"),file,text(value,"name"),std::move(source)});}catch(const std::exception&){/* Other and malformed unregistered files are left untouched. */}
 }
 std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.file<b.file;});return result;
}
void Workspace::restore_prefab_to_library(const RetainedPrefab& retained){
 require(!link(root_)&&!link(root_/"database")&&fs::canonical(root_)==root_,"Project/database directory changed");Lock lock(root_/"database");require(!creation_pending(),"Resolve interrupted creation before restoring a prefab");require(!pending(),"Save or resolve open document drafts before restoring a prefab");
 for(const auto& entry:entries_)require(!fs::exists(draft_path(entry.id))&&!link(draft_path(entry.id)),"Resolve document recoveries before restoring a prefab");require(list_prefab_edits().empty(),"Resolve prefab instance recoveries before restoring a prefab");
 auto value=parse(retained.source);validate_prefab(value);require(text(value,"id")==retained.id&&text(value,"name")==retained.name,"Retained prefab identity changed");require(!fs::exists(draft_path(retained.id))&&!link(draft_path(retained.id)),"Resolve this prefab's recovery before restoring it");auto path=source_path(retained.file);require(read_file(path)==retained.source,"Retained prefab changed; refresh the list");
 for(const auto& entry:entries_)require(render_fold(entry.id)!=render_fold(retained.id)&&render_fold(entry.file)!=render_fold(retained.file),"Prefab identity or path is already registered");
 std::map<std::string,std::string> inputs;auto records=candidate(nullptr,&inputs);records.push_back(value);compile(records);auto index=parse(project_baseline_);require(index.at("records").is_array()&&index.at("records").size()<4096,"Project index is full or invalid");index["records"].push_back({{"id",retained.id},{"file",retained.file}});
 for(const auto& input:inputs)require(read_file(input.first=="project.json"?root_/"database/project.json":source_path(input.first))==input.second,"Project changed during restoration; no index was written");require(read_file(path)==retained.source&&read_file(root_/"database/project.json")==project_baseline_,"Prefab or index changed during restoration");atomic_file(root_/"database/project.json",index.dump(2)+'\n');
 try{refresh_index();}catch(const std::exception& e){throw std::runtime_error(std::string("Prefab restored to index; reopen project to refresh. ")+e.what());}
}
void Workspace::remove_prefab_from_library(const std::string& id,const std::string& expected_source){
 require(!link(root_)&&!link(root_/"database")&&fs::canonical(root_)==root_,"Project/database directory changed");
 auto target=open(id);require(text(parse(target->source),"kind")=="prefab","Only prefab definitions can be removed here");
 Lock lock(root_/"database");require(!creation_pending(),"Resolve interrupted creation before removing a prefab");
 require(!pending(),"Save or resolve open document drafts before removing a prefab");
 for(const auto& entry:entries_)require(!fs::exists(draft_path(entry.id))&&!link(draft_path(entry.id)),"Resolve document recoveries before removing a prefab");
 require(list_prefab_edits().empty(),"Resolve prefab instance recoveries before removing a prefab");
 require(target->source==expected_source&&target->baseline==expected_source,"Prefab definition changed; reopen removal confirmation");verify_source(*target);
 auto references=usages(id);require(references.empty(),references.empty()?"":("Prefab is referenced by "+references.front()+"; remove references first"));
 std::map<std::string,std::string> inputs;auto records=candidate(nullptr,&inputs);auto index=parse(project_baseline_);auto& entries=index.at("records");require(entries.is_array(),"Invalid project record index");size_t before=entries.size();
 entries.erase(std::remove_if(entries.begin(),entries.end(),[&](const Json& item){return text(item,"id")==id;}),entries.end());require(entries.size()+1==before,"Prefab index entry changed");
 records.erase(std::remove_if(records.begin(),records.end(),[&](const Json& item){return text(item,"id")==id;}),records.end());compile(records);
 for(const auto& input:inputs)require(read_file(input.first=="project.json"?root_/"database/project.json":source_path(input.first))==input.second,"Project changed during removal; no index was written");
 require(read_file(root_/"database/project.json")==project_baseline_,"Project index changed during removal");
 atomic_file(root_/"database/project.json",index.dump(2)+'\n');
 try{refresh_index();documents_.erase(id);}catch(const std::exception& e){throw std::runtime_error(std::string("Prefab removed from index; reopen project to refresh. The source file remains. ")+e.what());}
}
bool Workspace::dirty()const{for(auto& p:documents_)if(p.second->dirty())return true;return false;}
bool Workspace::pending()const{for(const auto& p:documents_)if(p.second->dirty()||p.second->recovery)return true;return false;}
std::vector<std::string> Workspace::usages(const std::string& id)const{std::vector<std::string> result;auto records=candidate(nullptr);std::string attachment;for(auto& j:records)if(j.value("id","")==id&&j.value("kind","")=="terrain_material_library")attachment=j["legacy_path"].get<std::string>();for(auto& j:records){bool found=false;std::function<void(const Json&)> visit=[&](const Json& v){if(v.is_string())found|=v.get<std::string>()==id||(!attachment.empty()&&render_fold(v.get<std::string>())==render_fold(attachment));else if(v.is_array()||v.is_object())for(auto& x:v)visit(x);};for(auto it=j.begin();it!=j.end();++it)if(it.key()!="id")visit(it.value());if(found)result.push_back(text(j,"id"));}return result;}
}
