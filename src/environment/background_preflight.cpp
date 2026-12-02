// Same bounded RGBA decoder as runtime, using CPU bitmaps for save validation. Signed: President.
#include "background_records.hpp"
#include "../core/owned_png.h"
#include <memory>
#include <array>
namespace ps::background {
void validate_sources(const std::filesystem::path& root,const std::map<std::string,LayerTemplate>& templates,const std::map<std::string,Composition>& compositions){
 std::map<std::string,std::array<int,2>> sizes;std::map<std::string,uint64_t> pixels;
 for(auto& entry:templates){auto& d=entry.second;auto found=sizes.find(d.source);if(found==sizes.end()){
  auto path=root/std::filesystem::u8path(d.source);auto identity=std::make_pair(std::filesystem::file_size(path),std::filesystem::last_write_time(path));auto name=path.u8string();auto* previous=al_get_new_file_interface();al_set_standard_file_interface();auto* raw=al_fopen(name.c_str(),"rb");al_set_new_file_interface(previous);std::unique_ptr<ALLEGRO_FILE,decltype(&al_fclose)> file(raw,al_fclose);char error[512]="";std::unique_ptr<image_t,decltype(&image_destroy)> image(image_try_load_owned_png_file(raw,16*1024*1024,true,error,sizeof error),image_destroy);if(!image)throw std::runtime_error(d.source+": "+error);require(identity==std::make_pair(std::filesystem::file_size(path),std::filesystem::last_write_time(path)),"Background source changed during validation");found=sizes.emplace(d.source,std::array<int,2>{image_width(image.get()),image_height(image.get())}).first;
 }
 for(auto& f:d.frames)require(f.x+f.width<=found->second[0]&&f.y+f.height<=found->second[1],"Background frame exceeds decoded image");pixels[d.id]=uint64_t(found->second[0])*found->second[1];
 }
 for(auto& c:compositions){uint64_t count=0;for(auto& layer:c.second.layers)count+=pixels.at(layer.definition);require(count<=32*1024*1024,"Background composition atlas residency exceeds32M pixels");}
}
}
