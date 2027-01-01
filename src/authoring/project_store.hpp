// Persistent source roots and immutable generated revisions. Signed: President.
#pragma once
#include "world_records.hpp"
#include <fstream>
#include <random>
#include <chrono>
#include <sstream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif
namespace ps::project {
using namespace ps::authoring;
inline void need(bool ok,const std::string& why){if(!ok)throw std::runtime_error(why);}
inline bool linked(const fs::path& p){
#ifdef _WIN32
 auto a=GetFileAttributesW(p.c_str());return a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_REPARSE_POINT);
#else
 return fs::is_symlink(fs::symlink_status(p));
#endif
}
inline fs::path plain(const fs::path& p){auto path=fs::absolute(p).lexically_normal();while(path.has_relative_path()&&path.filename().empty())path=path.parent_path();auto at=path.root_path();for(auto& part:path.relative_path()){at/=part;need(!linked(at),"Linked project paths are unsupported: "+at.u8string());}return path;}
inline fs::path relative(const fs::path& root,const std::string& value){need(!value.empty()&&value.size()<512&&value.find('\\')==value.npos&&value.find(':')==value.npos,"Invalid project-relative path");auto p=fs::u8path(value);need(!p.is_absolute()&&p.lexically_normal()==p,"Invalid project-relative path");for(auto& part:p)need(part!=".."&&part!=".","Path escapes project");return plain(root/p);}
inline std::string stamp(){std::random_device r;std::ostringstream out;out<<std::hex<<std::chrono::system_clock::now().time_since_epoch().count()<<r()<<r();return out.str();}
inline bool label(const std::string& s){return !s.empty()&&s.size()<=128&&std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32;});}
inline std::string digest(const fs::path& p){need(!linked(p)&&fs::is_regular_file(p),"Missing/linked source asset");auto size=fs::file_size(p);need(size<=536870912ULL,"Asset exceeds512MiB");std::ifstream f(p,std::ios::binary);need(bool(f),"Cannot read source asset");uint64_t hash=14695981039346656037ULL,total=0;char bytes[65536];while(f){f.read(bytes,sizeof bytes);auto n=f.gcount();total+=uint64_t(n);for(std::streamsize i=0;i<n;++i){hash^=static_cast<unsigned char>(bytes[i]);hash*=1099511628211ULL;}}need(f.eof()&&total==size,"Asset changed while reading");return std::to_string(size)+":"+std::to_string(hash);}
using Files=std::map<std::string,std::string>;
inline bool snapshot_excluded(const std::string& rel){auto slash=rel.find('/');auto first=rel.substr(0,slash);std::transform(first.begin(),first.end(),first.begin(),[](unsigned char c){return char(std::tolower(c));});if(first==".powersurge"||first==".userdata"||first=="userdata"||first==".git"||first=="labs")return true;if(slash!=std::string::npos)return false;return first=="logfile.txt"||first=="powersurge.exe"||first=="powersurge.ini"||first=="powersurge-preview.ini"||first==".content-stage-v1.txt"||first==".strip-state"||first=="build-info.json"||first=="dependency-packages.json"||(first.size()>4&&first.substr(first.size()-4)==".dll");}
inline Files inventory(const fs::path& root){plain(root);need(!fs::exists(root/"database/.authoring-create.json")&&!fs::exists(root/"database/.authoring-create.json.create.pending"),"Resolve interrupted level creation before copying project content");need(fs::is_directory(root),"Source content is missing");Files files;uint64_t total=0;for(fs::recursive_directory_iterator it(root),end;it!=end;++it){auto& e=*it;auto name=e.path().lexically_relative(root).generic_u8string();if(snapshot_excluded(name)){if(e.is_directory())it.disable_recursion_pending();continue;}need(!linked(e.path()),"Linked source content refused");if(e.is_directory())continue;need(e.is_regular_file(),"Unsupported source entry");need(e.path().extension()!=".pending"&&e.path().filename()!=".authoring-write.lock","Finish interrupted source writes before copying");total+=e.file_size();need(files.size()<20000&&total<=2147483648ULL,"Project exceeds snapshot limits");files[name]=digest(e.path());}return files;}
inline WorldRegistry world(const fs::path& content){auto records=read_records([&](const std::string& p){return read_file(relative(content,"database/"+p));});append_level_files(records,content);compile(records);return compile_world(records);}
struct Manifest {fs::path root;Json json;std::string baseline,scene;fs::path content()const{return json.at("format")==2?root:root/"content";}};
inline Manifest load(const fs::path& path){auto root=plain(path);if(root.filename()=="powersurge.project.json")root=root.parent_path();auto bytes=read_file(root/"powersurge.project.json");auto j=parse(bytes);need((j.at("format")==1||j.at("format")==2)&&j.at("kind")=="powersurge-project","Unsupported project format; files preserved");need(j.at("id").is_string()&&j.at("name").is_string()&&j.at("entry_level").is_string(),"Invalid project manifest");auto id=j["id"].get<std::string>();need(label(j["name"].get<std::string>())&&id.rfind("project:",0)==0&&label(id),"Invalid project identity/name");auto content=plain(j.at("format")==2?root:root/"content");if(j.at("format")==1)need(fs::is_regular_file(content/"lab-content.marker"),"Project runtime pack is missing");auto index=parse(read_file(content/"database/project.json"));need(index.at("project_id")==id,"Project/database identities differ");auto records=project_records(content);
 compile(records);
 auto definitions=compile_world(records);
 auto key=j["entry_level"].get<std::string>();
 auto* level=definitions.levels.by_id(key);
 // Keep the saved entry intact on disk when a shared scene is removed. Signed: President.
 bool unavailable=!level||!level->editable;
 if(level&&level->editable){
  const auto metadata=level->scene.substr(0,level->scene.size()-4)+".level.json";
  if(fs::is_regular_file(content/fs::u8path(metadata))){
   try{
    for(const auto& item:records)if(item.at("id")==key){
     unavailable=!level_share_info(content,item,records).issues.empty();
     break;
    }
   }catch(const std::exception&){unavailable=true;}
  }
 }
 if(unavailable&&key.rfind("level:user-",0)==0){
  level=definitions.levels.by_id("level:editor-base");
  need(level&&level->editable,"Saved level is unavailable and the editor starter level is missing");
  j["entry_level"]=level->id;
 }
 need(level&&level->editable,"Project entry is missing or not editable");
 need(fs::is_regular_file(relative(content,level->scene)),"Project entry scene is missing");
 plain(root/".powersurge");need(fs::is_directory(root/".powersurge"),"Project local-state directory is missing");return {root,std::move(j),bytes,level->scene};}
inline void save(Manifest& m,const std::string& level){need(read_file(m.root/"powersurge.project.json")==m.baseline,"Project settings changed externally; reopen before saving");auto definitions=world(m.content());auto* entry=definitions.levels.by_id(level);need(entry&&entry->editable&&fs::is_regular_file(relative(m.content(),entry->scene)),"Cannot save an unavailable or uneditable entry level");auto next=m.json;next["entry_level"]=level;auto bytes=next.dump(2)+"\n";atomic_file(m.root/".powersurge/manifest-backup.json",m.baseline);need(read_file(m.root/"powersurge.project.json")==m.baseline,"Project settings changed during save");atomic_file(m.root/"powersurge.project.json",bytes);m.baseline=bytes;m.json=std::move(next);m.scene=definitions.levels.by_id(level)->scene;}
inline bool contains_path(const fs::path& base,const fs::path& child){auto a=plain(base).generic_u8string(),b=plain(child).generic_u8string();while(!a.empty()&&a.back()=='/')a.pop_back();while(!b.empty()&&b.back()=='/')b.pop_back();a+='/';b+='/';
#ifdef _WIN32
 std::transform(a.begin(),a.end(),a.begin(),[](unsigned char c){return char(std::tolower(c));});std::transform(b.begin(),b.end(),b.begin(),[](unsigned char c){return char(std::tolower(c));});
#endif
 return b.rfind(a,0)==0;}
inline Manifest create(const fs::path& source,const fs::path& destination,const std::string& name,const std::string& scene){need(label(name),"Project name: use1–128 bytes without control characters");auto from=plain(source),root=plain(destination);need(!contains_path(from,root)&&!contains_path(root,from),"Project source/destination must not overlap");need(fs::is_directory(root.parent_path()),"Choose an existing parent folder");need(!fs::exists(root),"Destination already exists; choose a new project folder");auto content=inventory(from);auto definitions=world(from);std::string entry;if(auto* level=definitions.levels.by_scene(scene);level&&level->editable)entry=level->id;if(entry.empty())entry="level:editor-base";need(definitions.levels.by_id(entry)!=nullptr,"Select a registered editable source level");need(fs::create_directory(root),"Cannot allocate destination; existing files preserved");try{fs::create_directory(root/".powersurge");atomic_file(root/".powersurge/incomplete.json",Json{{"format",1},{"operation","create_project"},{"name",name}}.dump());fs::create_directory(root/"content");for(auto& file:content){auto target=relative(root/"content",file.first);fs::create_directories(target.parent_path());need(fs::copy_file(from/fs::u8path(file.first),target),"Cannot copy source asset");need(digest(target)==file.second,"Copied asset differs from source");}need(content==inventory(from),"Source changed during project copy; incomplete destination preserved");auto id="project:"+stamp();auto index=parse(read_file(root/"content/database/project.json"));index["project_id"]=id;index["name"]=name;atomic_file(root/"content/database/project.json",index.dump(2)+"\n");Json manifest={{"format",1},{"kind","powersurge-project"},{"id",id},{"name",name},{"entry_level",entry}};atomic_file(root/"powersurge.project.json",manifest.dump(2)+"\n");auto result=load(root);atomic_file(root/".gitignore","/.powersurge/\n/content/logfile.txt\n");fs::remove(root/".powersurge/incomplete.json");return result;}catch(const std::exception& e){throw std::runtime_error(std::string(e.what())+". Incomplete project preserved at "+root.u8string());}}
struct GenerationLock {
#ifdef _WIN32
 HANDLE handle=INVALID_HANDLE_VALUE;explicit GenerationLock(const fs::path& root){auto file=plain(root/".powersurge/generation.lock");handle=CreateFileW(file.c_str(),GENERIC_READ|GENERIC_WRITE|DELETE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr);need(handle!=INVALID_HANDLE_VALUE,"Another generation operation owns this project");}~GenerationLock(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);}
#else
 int handle=-1;explicit GenerationLock(const fs::path& root){handle=::open(plain(root/".powersurge/generation.lock").c_str(),O_CREAT|O_RDWR,0600);need(handle>=0,"Cannot lock generation");if(flock(handle,LOCK_EX|LOCK_NB)){::close(handle);handle=-1;throw std::runtime_error("Another generation operation owns this project");}}~GenerationLock(){if(handle>=0){flock(handle,LOCK_UN);::close(handle);}}
#endif
 GenerationLock(const GenerationLock&)=delete;GenerationLock& operator=(const GenerationLock&)=delete;
};
// Immutable output revisions publish through one recipe file. Rebuild never overwrites source maps.
inline Json generated(const Manifest& project,const std::string& key,const std::string& source,const std::string& source_at_generation,const Json& parameters,const std::map<std::string,std::string>& outputs,const std::string& expected=""){
 GenerationLock lock(project.root);need(load(project.root).json["id"]==project.json["id"],"Project identity changed");
 need(!key.empty()&&key.size()<=48&&std::all_of(key.begin(),key.end(),[](unsigned char c){return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-';}),"Invalid generation key");need(parameters.is_object()&&!outputs.empty()&&outputs.size()<=8,"Invalid generation recipe");auto content=project.content();auto input=relative(content,source);need(!contains_path(content/"generated",input)&&!contains_path(content/"images/generated",input),"Generated input chaining requires a future dependency contract");auto source_version=digest(input);need(source_version==source_at_generation,"Source changed since generation began; old recipe preserved");for(auto& output:outputs){need(output.first=="normal"||output.first=="height"||output.first=="roughness"||output.first=="ao"||output.first=="emission","Unsupported generated map role");need(output.second.size()<=8*1024*1024,"Generated map exceeds8MiB");}
 auto legacy=relative(content,"generated/"+key),modern=relative(content,"images/generated/"+key);need(!(fs::exists(legacy)&&fs::exists(modern)),"Generated family exists in both locations; resolve ownership first");auto base=fs::exists(legacy)?legacy:modern;if(!fs::exists(base))fs::create_directories(base);auto owner=base/"recipe.json";need(!linked(owner),"Linked recipe refused");bool exists=fs::exists(owner);need(exists?!expected.empty()&&read_file(owner)==expected:expected.empty(),"Recipe changed or is not owned by this operation");if(exists){auto old=parse(expected);need(old.at("format")==1&&old.at("kind")=="generated-texture-recipe"&&old.at("id")=="generated:"+key,"Unknown recipe preserved");}else {auto marker=base/"generation-owner.json";auto identity=Json{{"format",1},{"kind","generated-texture-family"},{"id","generated:"+key}};if(fs::exists(marker))need(parse(read_file(marker))==identity,"Unknown generation owner preserved");else {need(fs::is_empty(base),"Unregistered generated directory preserved");atomic_file(marker,identity.dump(2));}}auto revision=stamp();auto folder=plain(base/revision);need(fs::create_directory(folder),"Cannot create generated revision");Json recipe=exists?parse(expected):Json::object();recipe["format"]=1;recipe["kind"]="generated-texture-recipe";recipe["id"]="generated:"+key;recipe["source"]=source;recipe["source_fingerprint"]=source_version;recipe["parameters"]=parameters;recipe["outputs"]=Json::object();
 for(auto& output:outputs){need(output.first=="normal"||output.first=="height"||output.first=="roughness"||output.first=="ao"||output.first=="emission","Unsupported generated map role");need(output.second.size()<=8*1024*1024,"Generated map exceeds8MiB");auto file=folder/(output.first+".png");atomic_file(file,output.second);recipe["outputs"][output.first]={{"path",file.lexically_relative(content).generic_u8string()},{"fingerprint",digest(file)}};}
 need(digest(input)==source_version,"Source changed during generation; old recipe preserved");need(exists?read_file(owner)==expected:!fs::exists(owner),"Recipe changed during generation; outputs retained without publication");atomic_file(owner,recipe.dump(2)+"\n");return recipe;
}
}
