// Indexed definitions and sparse property layers; no runtime/file ownership. Signed: President.
#pragma once
#include "../authoring/documents.hpp"
extern "C" {
#include "../entities/background.h"
}
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>
namespace ps::background {
using Json=authoring::Json;
inline void require(bool okay,const char* why){if(!okay)throw std::runtime_error(why);}
inline unsigned atlas_budget(unsigned resident,unsigned staged){require(resident<=64u*1024*1024&&staged<=32u*1024*1024&&uint64_t(resident)+staged<=64u*1024*1024,"Background old+staged atlas budget exceeded");return std::min(32u*1024*1024-staged,64u*1024*1024-resident-staged);}
inline bool local_id(const std::string& id){return !id.empty()&&id.size()<=128&&std::all_of(id.begin(),id.end(),[](unsigned char c){return c<128&&(std::isalnum(c)||c=='_'||c=='-'||c=='.');});}
inline bool source_path(const std::string& s){if(s.size()>256||s.size()<5||s.substr(s.size()-4)!=".png"||(s.rfind("images/",0)!=0&&s.rfind("textures/",0)!=0&&s.rfind("generated/",0)!=0)||s.find("..")!=s.npos||s.find("//")!=s.npos||s.find("/./")!=s.npos)return false;return std::all_of(s.begin(),s.end(),[](unsigned char c){return c<128&&(std::isalnum(c)||c=='_'||c=='-'||c=='.'||c=='/');});}
// New authoring uses a dedicated folder; existing runtime references retain compatibility. Signed: President.
inline bool authoring_source_path(const std::string& s){return source_path(s)&&s.rfind("images/background/",0)==0;}
inline Json default_properties(){return {{"position",{0,0}},{"origin",{0,0}},{"parallax",{0,0}},{"velocity",{0,0}},{"scale",{1,1}},{"tint",{1,1,1}},{"opacity",1},{"repeat",{false,false}},{"visible",true},{"pass","background"}};}
inline BgProperties properties(const Json& j){
 require(j.is_object()&&j.size()==10,"Background properties require their ten fields");auto allowed=default_properties();for(auto it=j.begin();it!=j.end();++it)require(allowed.contains(it.key()),"Unknown background property");
 auto vector=[&](const char* key,double low,double high){auto& a=j.at(key);require(a.is_array()&&a.size()==2,"Background vector requires two components");v2d_t out{};float* v[]={&out.x,&out.y};for(int i=0;i<2;++i){require(a[i].is_number(),"Numeric background component required");double n=a[i].get<double>();require(std::isfinite(n)&&n>=low&&n<=high,"Background vector out of range");*v[i]=float(n);}return out;};
 BgProperties p{};p.position=vector("position",-1e7,1e7);p.origin=vector("origin",-4096,4096);p.parallax=vector("parallax",-8,8);p.velocity=vector("velocity",-16384,16384);p.scale=vector("scale",.03125,16);
 require(j["tint"].is_array()&&j["tint"].size()==3,"Background tint requires three channels");for(int i=0;i<3;++i){require(j["tint"][i].is_number(),"Numeric tint required");double n=j["tint"][i].get<double>();require(std::isfinite(n)&&n>=0&&n<=1,"Background tint out of range");p.tint[i]=float(n);}
 require(j["opacity"].is_number(),"Background opacity required");double opacity=j["opacity"].get<double>();require(std::isfinite(opacity)&&opacity>=0&&opacity<=1,"Background opacity out of range");p.opacity=float(opacity);
 require(j["visible"].is_boolean()&&j["repeat"].is_array()&&j["repeat"].size()==2&&j["repeat"][0].is_boolean()&&j["repeat"][1].is_boolean(),"Background visibility/repeat flags required");p.visible=j["visible"];p.repeat_x=j["repeat"][0];p.repeat_y=j["repeat"][1];require(j["pass"]=="background"||j["pass"]=="foreground","Unknown background pass");p.foreground=false; /* Legacy pass metadata is retained but inactive. */return p;
}
inline Json patched(Json base,const Json& patch){require(patch.is_object()&&patch.size()<=10,"Background overrides must be a bounded object");for(auto it=patch.begin();it!=patch.end();++it){require(base.contains(it.key()),"Unknown background override");base[it.key()]=it.value();}properties(base);return base;}
struct LayerTemplate {std::string id,source;std::vector<BgFrame> frames;bool loop=false;Json defaults;};
struct Placement {std::string id,definition;Json overrides;};
struct Composition {std::string id,owner;std::vector<Placement> layers;};
struct LayerState {
 Json defaults,authored,runtime;
 Json effective()const{return patched(patched(defaults,authored),runtime);}
};
inline LayerTemplate layer_template(const Json& j){
 LayerTemplate d;d.id=j.at("id").get<std::string>();d.source=j.at("source").get<std::string>();require(source_path(d.source),"Safe relative background PNG path required");d.defaults=j.at("defaults");properties(d.defaults);require(j.at("loop").is_boolean(),"Background loop flag required");d.loop=j["loop"];
 auto& frames=j.at("frames");require(frames.is_array()&&!frames.empty()&&frames.size()<=256,"Background animation requires1–256 frames");double total=0;for(auto& row:frames){auto& a=row.at("rect");require(a.is_array()&&a.size()==4,"Background source rect requires four integers");int v[4];for(int i=0;i<4;++i){require(a[i].is_number_integer(),"Integer background source rect required");double n=a[i].get<double>();require(n>=0&&n<=4096,"Background source rect out of range");v[i]=int(n);}require(v[2]>0&&v[3]>0&&v[0]+v[2]<=4096&&v[1]+v[3]<=4096,"Invalid source rect dimensions");require(row.at("seconds").is_number(),"Background frame duration required");double seconds=row["seconds"].get<double>();require(std::isfinite(seconds)&&seconds>=1e-6&&seconds<=60,"Invalid fractional background duration");total+=seconds;require(total<=3600,"Background animation length budget exceeded");if(!d.frames.empty())require(v[2]==d.frames[0].width&&v[3]==d.frames[0].height,"Frames require a consistent tile size");d.frames.push_back({v[0],v[1],v[2],v[3],seconds});}return d;
}
void validate_sources(const std::filesystem::path&,const std::map<std::string,LayerTemplate>&,const std::map<std::string,Composition>&);
inline Composition composition(const Json& j){Composition d;d.id=j.at("id").get<std::string>();d.owner=j.at("level").get<std::string>();auto& layers=j.at("layers");require(layers.is_array()&&layers.size()<=64,"Composition has at most64 layers");std::set<std::string> ids;for(auto& row:layers){Placement p{row.at("id").get<std::string>(),row.at("template").get<std::string>(),row.at("overrides")};require(local_id(p.id)&&ids.insert(p.id).second,"Invalid/duplicate background placement ID");patched(default_properties(),p.overrides);d.layers.push_back(std::move(p));}return d;}
}
