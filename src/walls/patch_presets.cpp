// Per-texture sidecars with guarded replacement and previous-good backup. Signed: Atlas.
#include "patch_presets.hpp"
#include "../authoring/documents.hpp"
#include <atomic>
#include <chrono>
#include <fstream>
#include <random>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif
namespace ps::walls::presets {
namespace {
using Stamp=std::pair<uintmax_t,fs::file_time_type>;
bool linked(const fs::path& p){
#ifdef _WIN32
 auto a=GetFileAttributesW(p.c_str());return a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_REPARSE_POINT);
#else
 return fs::is_symlink(fs::symlink_status(p));
#endif
}
fs::path fenced(const fs::path& root,const std::string& relative){
 require(!linked(root)&&fs::is_directory(root)&&fs::canonical(root)==root,"Mounted preset root changed");
 auto p=root;for(auto& part:fs::u8path(relative)){require(part!="."&&part!=".."&&!part.empty(),"Unsafe preset path");p/=part;require(!linked(p),"Linked preset path refused");}
 auto resolved=fs::weakly_canonical(p).lexically_relative(root);require(!resolved.empty()&&!resolved.is_absolute()&&*resolved.begin()!="..","Preset path escaped mounted project");return p;
}
std::string relative_name(const std::string& source){require(source_path(source),"Patch source must be a PNG below walls/ or images/walls/");return source+".patch.json";}
struct Bytes {bool exists=false;std::string value;};
Bytes read(const fs::path& root,const std::string& relative){auto p=fenced(root,relative);if(!fs::exists(p))return {};require(fs::is_regular_file(p)&&fs::file_size(p)<=1024*1024,"Preset file missing, oversized or nonregular");auto raw=authoring::read_file(p);require(raw.size()<=1024*1024,"Preset exceeds1MiB");fenced(root,relative);return {true,std::move(raw)};}
bool equal(const Bytes& a,const Bytes& b){return a.exists==b.exists&&a.value==b.value;}
void unchanged(const fs::path& root,const std::string& name,const Bytes& expected){require(equal(read(root,name),expected),"Preset changed externally; reload before saving; existing file preserved");}
void identity(const Json& j,const std::string& source){require(j.is_object()&&number(j,"version",1,1)==1&&j.contains("kind")&&j["kind"]=="wall_patch"&&j.contains("source")&&j["source"].is_string()&&j["source"].get<std::string>()==source&&j.contains("patch")&&j["patch"].is_object(),"Unknown preset version/identity; metadata preserved");}
Json patch(const Json& wall){
 require(wall.is_object()&&wall.contains("margins"),"Patch margins required");Json out={{"margins",wall.at("margins")},{"tile_center",flag(wall,"tile_center",true)},{"tile_edges",flag(wall,"tile_edges",true)}};
 if(wall.contains("cells"))out["cells"]=wall["cells"];return out;
}
Wall parsed_patch(const Json& value,const std::string& source,int width,int height){
 require(value.is_object()&&value.contains("tile_center")&&value.contains("tile_edges"),"Complete patch tiling flags required");
 auto j=patch(value);j["id"]="patch";j["name"]="Patch";j["source"]=source;j["rect"]={0,0,4096,4096};
 auto decoded=decode(Json{{"version",1},{"instances",Json::array({j})}}).walls.front();validate_image(decoded,width,height);return decoded;
}
struct Image {Stamp stamp;int width,height;};
Image image(const fs::path& root,const std::string& source,const ImageProbe& probe){
 auto p=fenced(root,source);require(fs::is_regular_file(p),"Missing wall PNG");auto before=Stamp{fs::file_size(p),fs::last_write_time(p)};auto dimensions=probe(p);p=fenced(root,source);require(before==Stamp{fs::file_size(p),fs::last_write_time(p)},"Wall PNG changed while decoding");require(dimensions.first>=1&&dimensions.second>=1&&dimensions.first<=4096&&dimensions.second<=4096,"Wall PNG dimensions must be1..4096");return {before,dimensions.first,dimensions.second};
}
void image_unchanged(const fs::path& root,const std::string& source,const Image& loaded){auto p=fenced(root,source);require(Stamp{fs::file_size(p),fs::last_write_time(p)}==loaded.stamp,"Wall PNG changed before preset publication");}
std::string nonce(){std::random_device random;static std::atomic<unsigned long long> serial{0};return std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+"-"+std::to_string(++serial)+"-"+std::to_string(random());}
struct Lock {
 fs::path file;
#ifdef _WIN32
 HANDLE handle=INVALID_HANDLE_VALUE;
#else
 int handle=-1;
#endif
 explicit Lock(fs::path path):file(std::move(path)){
#ifdef _WIN32
  handle=CreateFileW(file.c_str(),GENERIC_READ|GENERIC_WRITE|DELETE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr);require(handle!=INVALID_HANDLE_VALUE,"Preset is busy or lock already exists; file preserved");
#else
  handle=::open(file.c_str(),O_WRONLY|O_CREAT|O_EXCL,0600);require(handle>=0,"Preset is busy or lock already exists; file preserved");
#endif
 }
 ~Lock(){
#ifdef _WIN32
  if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);
#else
  if(handle>=0){::close(handle);::unlink(file.c_str());}
#endif
 }
 Lock(const Lock&)=delete;Lock& operator=(const Lock&)=delete;
};
void publish_new(const fs::path& root,const std::string& relative,const std::string& bytes){
 auto pending=relative+"."+nonce()+".pending";auto temp=fenced(root,pending);require(!fs::exists(temp),"Preset staging name collision");bool staged=false;
 try{authoring::atomic_file(temp,bytes);staged=true;auto target=fenced(root,relative);require(!fs::exists(target),"Preset appeared during save; foreign file preserved");
#ifdef _WIN32
  require(MoveFileExW(temp.c_str(),target.c_str(),MOVEFILE_WRITE_THROUGH),"New preset publication failed; existing file preserved");staged=false;
#else
  require(::link(temp.c_str(),target.c_str())==0,"New preset publication failed; existing file preserved");fs::remove(temp);staged=false;
#endif
 }catch(...){if(staged){std::error_code ec;fs::remove(temp,ec);}throw;}
}
}
Store::Store(fs::path mounted_root,ImageProbe actual_png_probe):root_(fs::absolute(mounted_root).lexically_normal()),probe_(std::move(actual_png_probe)){
 require(bool(probe_),"Actual PNG decoder required for patch presets");require(fs::is_directory(root_)&&!linked(root_)&&fs::canonical(root_)==root_,"Use a canonical mounted project folder without links");
}
fs::path Store::path(const std::string& source)const{return fenced(root_,relative_name(source));}
Snapshot Store::load(const std::string& source)const{
 auto name=relative_name(source);auto bytes=read(root_,name);auto png=image(root_,source,probe_);Json j;
 if(bytes.exists){j=authoring::parse(bytes.value);identity(j,source);parsed_patch(j["patch"],source,png.width,png.height);}unchanged(root_,name,bytes);image_unchanged(root_,source,png);return {root_,source,bytes.exists,bytes.value,std::move(j)};
}
Snapshot Store::save(const Snapshot& expected,const Json& wall,const std::function<void()>& before_commit)const{
 require(expected.root==root_,"Preset snapshot belongs to another mounted project");auto name=relative_name(expected.source);require(wall.is_object()&&wall.contains("source")&&wall["source"]==expected.source,"Selected wall and preset texture differ");auto lock_path=fenced(root_,name+".lock");Lock lock(lock_path);
 Bytes baseline{expected.exists,expected.baseline};unchanged(root_,name,baseline);auto png=image(root_,expected.source,probe_);auto values=patch(wall);parsed_patch(values,expected.source,png.width,png.height);
 Json next=baseline.exists?authoring::parse(baseline.value):Json{{"version",1},{"kind","wall_patch"},{"source",expected.source},{"patch",Json::object()}};identity(next,expected.source);
 for(auto* key:{"margins","tile_center","tile_edges"})next["patch"][key]=values[key];if(values.contains("cells"))next["patch"]["cells"]=values["cells"];else next["patch"].erase("cells");
 auto bytes=next.dump(2)+'\n';require(bytes.size()<=1024*1024,"Preset exceeds1MiB");if(baseline.exists&&bytes==baseline.value)return {root_,expected.source,true,bytes,std::move(next)};
 auto backup_name=name+".previous";if(baseline.exists){auto backup=read(root_,backup_name);if(backup.exists)identity(authoring::parse(backup.value),expected.source);unchanged(root_,name,baseline);unchanged(root_,backup_name,backup);image_unchanged(root_,expected.source,png);if(backup.exists)authoring::atomic_file(fenced(root_,backup_name),baseline.value);else publish_new(root_,backup_name,baseline.value);}
 if(before_commit)before_commit();unchanged(root_,name,baseline);image_unchanged(root_,expected.source,png);if(baseline.exists)authoring::atomic_file(fenced(root_,name),bytes);else publish_new(root_,name,bytes);
 return {root_,expected.source,true,bytes,std::move(next)};
}
Json Store::apply(const Snapshot& snapshot,const Json& wall)const{
 require(snapshot.root==root_,"Preset snapshot belongs to another mounted project");require(source_path(snapshot.source)&&wall.is_object()&&wall.contains("source")&&wall["source"]==snapshot.source,"Selected wall and preset texture differ");unchanged(root_,relative_name(snapshot.source),Bytes{snapshot.exists,snapshot.baseline});if(!snapshot.exists)return wall;
 auto j=authoring::parse(snapshot.baseline);identity(j,snapshot.source);auto png=image(root_,snapshot.source,probe_);parsed_patch(j["patch"],snapshot.source,png.width,png.height);
 auto out=wall;for(auto* key:{"margins","tile_center","tile_edges"})out[key]=j["patch"][key];if(j["patch"].contains("cells"))out["cells"]=j["patch"]["cells"];else out.erase("cells");auto decoded=decode(Json{{"version",1},{"instances",Json::array({out})}});validate_image(decoded.walls.front(),png.width,png.height);image_unchanged(root_,snapshot.source,png);unchanged(root_,relative_name(snapshot.source),Bytes{snapshot.exists,snapshot.baseline});return out;
}
}
