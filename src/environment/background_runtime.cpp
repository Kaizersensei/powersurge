// Staged resources, sparse overrides and canonical simulation adapter. Signed: President.
#include "background_runtime.h"
#include "background_records.hpp"
#include "background_preview.hpp"
#include "../core/owned_png.h"
extern "C" {
#include "../core/asset.h"
}
#include "../authoring/render_records.hpp"
#include "../authoring/world_records.hpp"
extern "C" {
#include "../foundation/foundation_host.h"
#include "../core/logfile.h"
}
#include <memory>
#include <cstdio>
#include <type_traits>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
namespace {
using namespace ps;using Json=authoring::Json;
struct State {
 std::string composition,owner,root;std::map<std::string,background::LayerState> layers;
 std::map<std::string,std::string> definitions,clips;bool ready=false;uint64_t generation=0,token=0,revision=1;double last=0;unsigned pixels=0;
};
std::map<bgtheme_t*,State> states;uint64_t next_token=0;
void diagnostic(char* error,unsigned capacity,const char* text){if(error&&capacity)std::snprintf(error,capacity,"%s",text);}
using Theme=std::unique_ptr<bgtheme_t,decltype(&background_unload)>;
struct Staged {State state;Theme theme{nullptr,background_unload};};
std::pair<uintmax_t,std::filesystem::file_time_type> identity(const std::filesystem::path& path){return {std::filesystem::file_size(path),std::filesystem::last_write_time(path)};}
std::filesystem::path source(const std::string& root,const std::string& relative){
 auto path=std::filesystem::u8path(root);for(auto& part:std::filesystem::u8path(relative)){path/=part;auto status=std::filesystem::symlink_status(path);background::require(!std::filesystem::is_symlink(status),"Linked background source refused");
#ifdef _WIN32
 auto attributes=GetFileAttributesW(path.c_str());background::require(attributes!=INVALID_FILE_ATTRIBUTES&&!(attributes&FILE_ATTRIBUTE_REPARSE_POINT),"Linked/missing background source refused");
#endif
 }background::require(std::filesystem::is_regular_file(path),"Missing background source");return path;
}
Staged stage(const authoring::RenderRegistry& registry,const background::Composition& composition,const std::string& root,const char* fallback,bgtheme_t* previous=nullptr,const State* old=nullptr){
 background::require(!al_is_bitmap_drawing_held(),"Background staging requires an idle update boundary");
 Staged out;auto& state=out.state;state.composition=composition.id;state.owner=composition.owner;state.root=root;
 unsigned resident=0;for(auto& entry:states){background::require(entry.second.pixels<=64*1024*1024-resident,"Background peak residency exceeded");resident+=entry.second.pixels;}
 using Image=std::unique_ptr<image_t,decltype(&image_destroy)>;std::vector<Image> images;std::vector<BgLayerSource> descriptors;std::map<std::filesystem::path,std::pair<uintmax_t,std::filesystem::file_time_type>> identities;
 images.reserve(composition.layers.size());descriptors.reserve(composition.layers.size());
 for(auto& placed:composition.layers){
  auto& definition=registry.background_templates.at(placed.definition);background::LayerState layer{definition.defaults,placed.overrides,Json::object()};
  bool retain=old&&old->composition==composition.id&&old->definitions.count(placed.id)&&old->definitions.at(placed.id)==placed.definition;
  if(retain)layer.runtime=old->layers.at(placed.id).runtime;
  auto properties=background::properties(layer.effective());auto path=source(root,definition.source);auto stamp=identity(path);identities.emplace(path,stamp);
  Json clip={{"source",definition.source},{"loop",definition.loop},{"size",stamp.first},{"stamp",stamp.second.time_since_epoch().count()},{"frames",Json::array()}};
  for(auto& f:definition.frames)clip["frames"].push_back({f.x,f.y,f.width,f.height,f.seconds});state.clips[placed.id]=clip.dump();state.definitions[placed.id]=placed.definition;
  background::require(resident+state.pixels<64*1024*1024,"Background old+staged atlas budget exceeded");
  unsigned budget=background::atlas_budget(resident,state.pixels);char reason[512]="";auto name=path.u8string();auto* previous_interface=al_get_new_file_interface();al_set_standard_file_interface();auto* raw=al_fopen(name.c_str(),"rb");al_set_new_file_interface(previous_interface);std::unique_ptr<ALLEGRO_FILE,decltype(&al_fclose)> file(raw,al_fclose);
  Image image(image_try_load_owned_png_file(raw,budget,false,reason,sizeof reason),image_destroy);if(!image)throw std::runtime_error(definition.source+": "+reason);background::require(identity(path)==stamp,"Background source changed during staging");state.pixels+=image_width(image.get())*image_height(image.get());
  descriptors.push_back({placed.id.c_str(),image.get(),definition.frames.data(),int(definition.frames.size()),definition.loop,properties});images.push_back(std::move(image));state.layers.emplace(placed.id,std::move(layer));
 }
 for(auto& input:identities)background::require(identity(input.first)==input.second,"Background source changed during staging");
 char reason[512]="";auto* created=background_create_managed(fallback,descriptors.data(),int(descriptors.size()),reason,sizeof reason);if(!created)throw std::runtime_error(reason);for(auto& image:images)image.release();out.theme.reset(created);
 if(old&&old->composition==composition.id)background_editor_copy_flags(created,previous);
 if(old){state.ready=old->ready;state.last=old->last;state.generation=old->generation;state.token=old->token;state.revision=old->revision+1;
  for(auto& layer:state.clips)if(old->definitions.count(layer.first)&&old->definitions.at(layer.first)==state.definitions.at(layer.first)&&old->clips.at(layer.first)==layer.second)background::require(background_managed_copy_phase(created,previous,layer.first.c_str()),"Background phase transfer refused");
 }else {BslWorldTimeProbe clock{};bsl_host_world_time_probe(&clock);if(clock.available){state.ready=true;state.generation=clock.generation;state.last=clock.simulation;}state.token=++next_token;}
 return out;
}
}
extern "C" bool ps_background_context(const bgtheme_t* theme,PsBackgroundInfo* output){
 if(output)*output={};auto found=states.find(const_cast<bgtheme_t*>(theme));if(found==states.end()||!output)return false;auto& state=found->second;BslWorldTimeProbe clock{};bsl_host_world_time_probe(&clock);if(!clock.available)return false;
 output->token=state.token;output->revision=state.revision;output->generation=clock.generation;output->atlas_pixels=state.pixels;std::snprintf(output->composition,sizeof output->composition,"%s",state.composition.c_str());std::snprintf(output->level,sizeof output->level,"%s",state.owner.c_str());return true;
}
extern "C" bool ps_background_info(const bgtheme_t* theme,PsBackgroundInfo* output){if(!background_is_managed(theme)){if(output)*output={};return false;}return ps_background_context(theme,output);}
extern "C" void ps_background_watch(bgtheme_t* theme,const char* scene){
 try{if(!theme||states.count(theme))return;auto* level=authoring::world_snapshot().levels.by_scene(scene?scene:"");if(!level)return;State state;state.owner=level->id;state.root=std::filesystem::canonical(std::filesystem::u8path(asset_gamedir())).u8string();state.token=++next_token;state.pixels=unsigned(std::min<unsigned long long>(UINT32_MAX,background_resident_pixels(theme)));states.emplace(theme,std::move(state));}catch(const std::exception& e){logfile_message("Background setup unavailable: %s",e.what());}
}
extern "C" bgtheme_t* ps_background_load(const char* scene,const char* fallback,int* status,char* error,unsigned capacity){
 if(status)*status=0;diagnostic(error,capacity,"");
 try{
  if(!scene||!fallback)throw std::invalid_argument("Background scene/fallback required");auto* level=authoring::world_snapshot().levels.by_scene(scene);if(!level)return nullptr;auto& registry=authoring::render_snapshot();auto binding=registry.level_backgrounds.find(level->id);if(binding==registry.level_backgrounds.end())return nullptr;
  if(status)*status=-1;auto out=stage(registry,registry.backgrounds.at(binding->second),std::filesystem::canonical(std::filesystem::u8path(asset_gamedir())).u8string(),fallback);auto* theme=out.theme.get();states.emplace(theme,std::move(out.state));out.theme.release();if(status)*status=1;return theme;
 }catch(const std::exception& e){if(status)*status=-1;diagnostic(error,capacity,e.what());return nullptr;}
}
namespace ps::background {
authoring::Json inspect(const bgtheme_t* theme,const std::string& id){auto found=states.find(const_cast<bgtheme_t*>(theme));if(found==states.end()||!found->second.layers.count(id))return Json::object();auto& p=found->second.layers.at(id);return {{"runtime",p.runtime},{"effective",p.effective()}};}
void preview(bgtheme_t* theme,const PsBackgroundInfo& expected,const std::vector<authoring::Json>& records){
 auto found=states.find(theme);require(found!=states.end(),"No registered background to preview");auto& state=found->second;PsBackgroundInfo current{};require(ps_background_context(theme,&current)&&current.token==expected.token&&current.revision==expected.revision&&current.generation==expected.generation,"Stale background preview request");
 require(state.root==std::filesystem::canonical(std::filesystem::u8path(asset_gamedir())).u8string(),"Background preview project changed");require(state.revision<UINT64_MAX,"Background revision exhausted");
 auto registry=authoring::compile_render(records);auto link=registry.level_backgrounds.find(state.owner);require(link!=registry.level_backgrounds.end(),"Save a registered background attachment before preview");bool retained=link->second==state.composition;auto out=stage(registry,registry.backgrounds.at(link->second),state.root,background_filepath(theme),retained?theme:nullptr,retained?&state:nullptr);out.state.token=state.token;out.state.revision=state.revision+1;
 static_assert(std::is_nothrow_swappable<State>::value,"Background commit must not allocate");
 require(background_managed_swap(theme,out.theme.get()),"Background commit requires an idle update boundary");std::swap(state,out.state);
 // out owns the previous payload, never a map entry keyed by the live address.
}
}
extern "C" void ps_background_forget(bgtheme_t* theme){states.erase(theme);}
extern "C" void ps_background_sync(bgtheme_t* theme){
 try{
  auto found=states.find(theme);if(found==states.end())return;auto& s=found->second;BslWorldTimeProbe clock{};bsl_host_world_time_probe(&clock);if(!clock.available){s.ready=false;return;}
  if((s.generation&&s.generation!=clock.generation)||(s.ready&&clock.simulation<s.last)){
   auto staged=s.layers;std::vector<std::pair<std::string,BgProperties>> properties;properties.reserve(staged.size());
   for(auto& layer:staged){layer.second.runtime=Json::object();auto p=background::properties(layer.second.effective());if(!background_managed_validate(theme,layer.first.c_str(),&p))throw std::runtime_error("Background reset properties refused");properties.emplace_back(layer.first,p);}
   for(auto& layer:properties){background_managed_apply(theme,layer.first.c_str(),&layer.second);background_managed_reset(theme,layer.first.c_str());}s.layers.swap(staged);s.ready=false;
  }
  double delta=s.ready?clock.simulation-s.last:0;if(!background_managed_advance(theme,delta))throw std::runtime_error("Background simulation delta refused");s.ready=true;s.generation=clock.generation;s.last=clock.simulation;
 }catch(const std::exception& e){logfile_message("Background synchronization unavailable: %s",e.what());}catch(...){logfile_message("Background synchronization unavailable");}
}

namespace {
int apply(bgtheme_t* theme,const char* placement,const char* text,bool runtime,char* error,unsigned capacity){
 diagnostic(error,capacity,"");try{auto found=states.find(theme);if(found==states.end()||!placement||!text)throw std::invalid_argument("Registered composition/layer/patch required");auto layer=found->second.layers.find(placement);if(layer==found->second.layers.end())throw std::invalid_argument("Unknown background placement");size_t length=0;while(length<=16384&&text[length])++length;if(length>16384)throw std::invalid_argument("Background patch size exceeded");auto patch=authoring::parse(text);background::require(patch.is_object()&&patch.size()<=10,"Background property patch requires an object");auto next=layer->second;if(runtime){for(auto it=patch.begin();it!=patch.end();++it)next.runtime[it.key()]=it.value();}else{next.authored=std::move(patch);auto authored=background::properties(background::patched(next.defaults,next.authored));if(!background_managed_validate(theme,placement,&authored))throw std::invalid_argument("Authored background properties refused");}auto properties=background::properties(next.effective());if(!background_managed_apply(theme,placement,&properties))throw std::invalid_argument("Background native property validation refused");layer->second=std::move(next);return 0;}catch(const std::exception& e){diagnostic(error,capacity,e.what());return -1;}
}
}
extern "C" int ps_background_override(bgtheme_t* theme,const char* placement,const char* json,char* error,unsigned capacity){return apply(theme,placement,json,true,error,capacity);}
extern "C" int ps_background_authored_properties(bgtheme_t* theme,const char* placement,const char* json,char* error,unsigned capacity){return apply(theme,placement,json,false,error,capacity);}
extern "C" int ps_background_reset(bgtheme_t* theme,const char* placement,char* error,unsigned capacity){
 diagnostic(error,capacity,"");try{auto found=states.find(theme);if(found==states.end()||!placement)throw std::invalid_argument("Unknown managed background");auto layer=found->second.layers.find(placement);if(layer==found->second.layers.end())throw std::invalid_argument("Unknown background placement");auto next=layer->second;next.runtime=Json::object();auto properties=background::properties(next.effective());if(!background_managed_apply(theme,placement,&properties)||!background_managed_reset(theme,placement))throw std::runtime_error("Background reset refused");layer->second=std::move(next);return 0;}catch(const std::exception& e){diagnostic(error,capacity,e.what());return -1;}
}
