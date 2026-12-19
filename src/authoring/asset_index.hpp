// Project-local incremental image listing shared by editor pickers. Signed: President.
#pragma once
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <stdexcept>
#include <vector>
#include <windows.h>
namespace ps::assets {
namespace fs=std::filesystem;
struct Directory {long long stamp=0;std::vector<std::string> files,children;};
struct Index {bool loaded=false,dirty=false;std::map<std::string,Directory> directories;std::map<std::string,HANDLE> watches;~Index(){for(auto& w:watches)if(w.second!=INVALID_HANDLE_VALUE)FindCloseChangeNotification(w.second);}};
inline std::map<std::string,Index> indexes;
inline bool component(const std::string& value){return !value.empty()&&value!="."&&value!=".."&&value.find_first_of("/\\:")==std::string::npos&&std::none_of(value.begin(),value.end(),[](unsigned char c){return c<32;});}
inline bool relative(const std::string& value){if(value.empty()||value.front()=='/'||value.back()=='/')return false;size_t p=0;while(p<value.size()){auto n=value.find('/',p);if(n==value.npos)n=value.size();if(!component(value.substr(p,n-p)))return false;p=n+1;}return true;}
inline bool plain_directory(const fs::path& path){auto a=GetFileAttributesW(path.c_str());return a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_DIRECTORY)&&!(a&FILE_ATTRIBUTE_REPARSE_POINT);}
inline void load(Index& index,const fs::path& root){
 if(index.loaded)return;index.loaded=true;auto directory=root/".powersurge";if(!plain_directory(directory))return;auto file=directory/"asset-index.json";auto flags=GetFileAttributesW(file.c_str());if(flags==INVALID_FILE_ATTRIBUTES||(flags&FILE_ATTRIBUTE_REPARSE_POINT))return;
 try{std::error_code ec;if(fs::file_size(file,ec)>16*1024*1024||ec)return;std::ifstream input(file,std::ios::binary);auto j=nlohmann::json::parse(input);if(j.value("version",0)!=1||j.value("root",std::string{})!=root.generic_u8string()||!j.contains("directories")||!j["directories"].is_object())return;
  for(auto it=j["directories"].begin();it!=j["directories"].end();++it){if(!relative(it.key())||!it.value().is_object())continue;auto& item=it.value();if(!item.contains("stamp")||!item["stamp"].is_number_integer()||!item.contains("files")||!item["files"].is_array()||!item.contains("children")||!item["children"].is_array())continue;Directory d;d.stamp=item["stamp"].get<long long>();bool good=true;for(auto& x:item["files"]){if(!x.is_string()||!component(x.get<std::string>())){good=false;break;}d.files.push_back(x.get<std::string>());}for(auto& x:item["children"]){if(!x.is_string()||!component(x.get<std::string>())){good=false;break;}d.children.push_back(x.get<std::string>());}if(good)index.directories.emplace(it.key(),std::move(d));}
 }catch(...){index.directories.clear();}
}
inline void save(Index& index,const fs::path& root){
 if(!index.dirty)return;auto directory=root/".powersurge";if(!plain_directory(directory))return;auto file=directory/"asset-index.json";auto flags=GetFileAttributesW(file.c_str());if(flags!=INVALID_FILE_ATTRIBUTES&&(flags&FILE_ATTRIBUTE_REPARSE_POINT))return;
 try{nlohmann::json j={{"version",1},{"root",root.generic_u8string()},{"directories",nlohmann::json::object()}};for(auto& pair:index.directories)j["directories"][pair.first]={{"stamp",pair.second.stamp},{"files",pair.second.files},{"children",pair.second.children}};static unsigned serial=0;auto temp=directory/("asset-index.pending-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(++serial));{std::ofstream out(temp,std::ios::binary|std::ios::trunc);if(!out)return;out<<j.dump();out.flush();if(!out){out.close();std::error_code ec;fs::remove(temp,ec);return;}}if(!MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){std::error_code ec;fs::remove(temp,ec);return;}index.dirty=false;}catch(...){}
}
inline void visit(Index& index,const fs::path& root,const std::string& folder,std::vector<std::string>& out,bool force){
 auto path=root/fs::u8path(folder);if(!plain_directory(path))return;std::error_code ec;auto time=fs::last_write_time(path,ec);if(ec)throw std::runtime_error("Cannot inspect asset folder: "+ec.message());auto stamp=static_cast<long long>(time.time_since_epoch().count());auto found=index.directories.find(folder);
 if(force||found==index.directories.end()||found->second.stamp!=stamp){Directory next;next.stamp=stamp;fs::directory_iterator it(path,fs::directory_options::none,ec),end;if(ec)throw std::runtime_error("Cannot scan asset folder: "+ec.message());for(;it!=end;it.increment(ec)){if(ec)throw std::runtime_error("Cannot scan asset folder: "+ec.message());auto flags=GetFileAttributesW(it->path().c_str());if(flags==INVALID_FILE_ATTRIBUTES)throw std::runtime_error("Cannot inspect asset entry");if(flags&FILE_ATTRIBUTE_REPARSE_POINT)continue;auto name=it->path().filename().u8string();if(!component(name))continue;if(flags&FILE_ATTRIBUTE_DIRECTORY)next.children.push_back(name);else{auto ext=it->path().extension().u8string();std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return char(std::tolower(c));});if(ext==".png")next.files.push_back(name);}}if(ec)throw std::runtime_error("Cannot finish asset scan: "+ec.message());auto after=fs::last_write_time(path,ec);if(ec||after!=time)throw std::runtime_error("Asset folder changed during scan; refresh again");std::sort(next.files.begin(),next.files.end());std::sort(next.children.begin(),next.children.end());index.directories[folder]=std::move(next);index.dirty=true;found=index.directories.find(folder);}
 for(const auto& file:found->second.files)out.push_back(folder+"/"+file);auto children=found->second.children;for(const auto& child:children)visit(index,root,folder+"/"+child,out,force);
}
inline void refresh(const fs::path& project){auto root=fs::absolute(project).lexically_normal();auto& index=indexes[root.generic_u8string()];load(index,root);index.directories.clear();index.dirty=true;}
inline std::vector<std::string> pngs(const fs::path& project,const std::vector<std::string>& folders){auto root=fs::absolute(project).lexically_normal();auto key=root.generic_u8string();auto& index=indexes[key];load(index,root);std::vector<std::string> result;for(const auto& folder:folders){if(!relative(folder))throw std::runtime_error("Invalid asset folder");auto at=root;bool safe=true;for(auto& part:fs::u8path(folder)){at/=part;if(!plain_directory(at)){safe=false;break;}}if(!safe)continue;auto watch=index.watches.find(folder);if(watch==index.watches.end()){auto handle=FindFirstChangeNotificationW(at.c_str(),TRUE,FILE_NOTIFY_CHANGE_FILE_NAME|FILE_NOTIFY_CHANGE_DIR_NAME|FILE_NOTIFY_CHANGE_LAST_WRITE);watch=index.watches.emplace(folder,handle).first;}bool force=watch->second==INVALID_HANDLE_VALUE;if(!force&&WaitForSingleObject(watch->second,0)==WAIT_OBJECT_0){force=true;if(!FindNextChangeNotification(watch->second)){FindCloseChangeNotification(watch->second);watch->second=INVALID_HANDLE_VALUE;}}visit(index,root,folder,result,force);}std::sort(result.begin(),result.end());save(index,root);return result;}
}
