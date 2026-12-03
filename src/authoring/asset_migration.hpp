// Read-only first-pass asset migration preview. No filesystem mutations. Signed: President.
#pragma once
#include "../core/asset_alias.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace ps::asset_migration {
namespace fs=std::filesystem;
struct Move { std::string source, destination, conflict; };
struct Reference { std::string file, source, destination, status; size_t line=0; };
struct Preview { fs::path root; std::vector<Move> moves; std::vector<Reference> references; size_t files=0, linked=0, text_scanned=0, text_skipped=0, unresolved=0; };
inline bool linked(const fs::path& path) {
#ifdef _WIN32
 auto attr=GetFileAttributesW(path.c_str());return attr!=INVALID_FILE_ATTRIBUTES&&(attr&FILE_ATTRIBUTE_REPARSE_POINT);
#else
 return fs::is_symlink(fs::symlink_status(path));
#endif
}
inline std::string fold(std::string s) { for(char& c:s) if(c>='A'&&c<='Z')c=char(c-'A'+'a');return s; }
// Only explicitly registered mappings are proposed; other roots remain unchanged.
inline std::string destination(const std::string& path) {
 char output[2048];if(ps_asset_alias_map(path.c_str(),output,sizeof output,true))return output;return {};
}
inline bool text_file(const fs::path& p) {
 auto ext=fold(p.extension().u8string());static const std::set<std::string> types={".json",".ss",".spr",".chr",".qst",".lev",".bg",".brk",".fnt",".ini",".cfg",".txt",".csv"};return types.count(ext)!=0;
}
inline bool literal_path(const std::string& path) {
 if(path.empty()||path.size()>1024||path.find('\\')!=path.npos||path.find(":")!=path.npos||path.find("//")!=path.npos||path.find("/../")!=path.npos||path.find("/./")!=path.npos||path.back()=='/'||path.back()=='.')return false;
 auto slash=path.find_last_of('/');return slash!=path.npos&&path.find('.',slash)!=path.npos;
}
inline Preview scan(const fs::path& project) {
 auto root=fs::canonical(project);if(!fs::is_directory(root)||linked(project)||linked(root))throw std::runtime_error("Asset preview needs an ordinary project folder");
 Preview result;result.root=root;std::map<std::string,std::vector<std::string>> occupied;std::set<std::string> files,linked_paths;std::vector<std::pair<fs::path,std::string>> texts;
 for(auto it=fs::recursive_directory_iterator(root),end=fs::recursive_directory_iterator();it!=end;++it){
  const auto& item=*it;if(linked(item.path())){++result.linked;linked_paths.insert(fold(item.path().lexically_relative(root).generic_u8string()));if(item.is_directory())it.disable_recursion_pending();continue;}
  if(item.is_directory()){occupied[fold(item.path().lexically_relative(root).generic_u8string())].push_back(item.path().lexically_relative(root).generic_u8string());continue;}if(!item.is_regular_file())throw std::runtime_error("Unsupported asset preview entry");
  auto path=item.path().lexically_relative(root).generic_u8string();if(path.empty()||path.size()>1024)throw std::runtime_error("Invalid project path in asset preview");
  if(++result.files>50000)throw std::runtime_error("Asset preview exceeds 50,000 files");
  occupied[fold(path)].push_back(path);files.insert(fold(path));
  auto next=destination(path);if(!next.empty())result.moves.push_back({path,next,{}});if(text_file(item.path()))texts.push_back({item.path(),path});
 }
 std::map<std::string,std::vector<size_t>> proposed;
 for(size_t i=0;i<result.moves.size();++i)proposed[fold(result.moves[i].destination)].push_back(i);
 for(auto& row:result.moves){auto key=fold(row.destination);auto present=occupied.find(key);if(present!=occupied.end())row.conflict="Destination exists: "+present->second.front();else if(proposed[key].size()>1)row.conflict="Multiple source files map to this destination";else{auto slash=key.find('/');while(slash!=std::string::npos){auto parent=key.substr(0,slash);if(files.count(parent)){row.conflict="Parent path is a file: "+parent;break;}slash=key.find('/',slash+1);}}}
 std::map<std::string,std::string> conflicts;for(auto& row:result.moves)conflicts[fold(row.source)]=row.conflict;
 size_t total_bytes=0;
 for(const auto& item:texts){std::error_code ec;auto bytes=fs::file_size(item.first,ec);if(ec||bytes>2*1024*1024||total_bytes+bytes>64*1024*1024){++result.text_skipped;continue;}std::ifstream in(item.first,std::ios::binary);if(!in){++result.text_skipped;continue;}total_bytes+=size_t(bytes);++result.text_scanned;std::string line;size_t number=0;
  while(std::getline(in,line)){++number;for(size_t i=0;i<line.size();++i){char quote=line[i];if(quote!='"'&&quote!='\'')continue;size_t start=++i;bool escaped=false;while(i<line.size()&&line[i]!=quote){if(line[i]=='\\'){escaped=true;if(i+1<line.size())++i;}++i;}if(i>=line.size())break;auto path=line.substr(start,i-start);auto target=destination(path);if(target.empty())continue;if(escaped||!literal_path(path)){++result.unresolved;continue;}if(result.references.size()>=20000)throw std::runtime_error("Asset preview exceeds 20,000 literal references");std::string status;auto source=fold(path);bool skipped=false;for(auto& link:linked_paths)if(source==link||source.rfind(link+"/",0)==0){skipped=true;break;}if(skipped)status="Source is under a skipped link";else if(!files.count(source))status="Source not found";else if(occupied[source].size()!=1)status="Ambiguous source case";else if(!conflicts[source].empty())status="Destination conflict; keep original reference";else status="Proposed reference";result.references.push_back({item.second,path,target,status,number});}}
  if(in.bad())throw std::runtime_error("Cannot finish reading an asset reference file");
 }
 std::sort(result.moves.begin(),result.moves.end(),[](const Move& a,const Move& b){return a.source<b.source;});return result;
}
}
