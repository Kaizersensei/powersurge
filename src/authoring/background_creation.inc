// Background records publish new files/index only; attachment is a separate ordinary save. Signed: President.
namespace {
using BackgroundStamp=std::pair<uintmax_t,fs::file_time_type>;
BackgroundStamp background_stamp(const fs::path& p){return {fs::file_size(p),fs::last_write_time(p)};}
std::array<int,2> background_png_size(const fs::path& path){
 auto name=path.u8string();auto* previous=al_get_new_file_interface();al_set_standard_file_interface();auto* raw=al_fopen(name.c_str(),"rb");al_set_new_file_interface(previous);std::unique_ptr<ALLEGRO_FILE,decltype(&al_fclose)> file(raw,al_fclose);char error[512]="";std::unique_ptr<image_t,decltype(&image_destroy)> image(image_try_load_owned_png_file(raw,16*1024*1024,true,error,sizeof error),image_destroy);require(bool(image),error);return {image_width(image.get()),image_height(image.get())};
}
}
std::string Workspace::create_background(const std::string& kind,const std::string& slug,const std::string& name,const std::string& owner,const std::string& source){
 require(!dirty(),"Save/discard shared drafts before creating a background record");Lock lock(root_/"database");require(!creation_pending(),"Resolve interrupted creation first");require(read_file(root_/"database/project.json")==project_baseline_,"Project index changed; reopen before creation");for(auto& p:documents_)require(read_file(source_path(p.second->file))==p.second->baseline,"Open source changed; resolve before creation");require(project_baseline_.size()<=1024*1024,"Source index exceeds recovery limit");
 int width=0,height=0;std::map<fs::path,BackgroundStamp> assets;
 if(kind=="background_layer_template"){require(background::authoring_source_path(source),"Choose a PNG below images/background");auto path=project_file(root_,source);auto stamp=background_stamp(path);auto size=background_png_size(path);require(background_stamp(path)==stamp,"Selected PNG changed while decoding");assets.emplace(path,stamp);width=size[0];height=size[1];}
 auto plan=background_record_plan(parse(project_baseline_),kind,slug,name,owner,source,width,height);std::map<std::string,std::string> inputs;
 auto records=read_records([&](const std::string& file){if(file=="project.json")return plan.index.dump();auto added=plan.files.find("database/"+file);if(added!=plan.files.end())return added->second;auto raw=read_file(source_path(file));inputs["database/"+file]=raw;return raw;});
 append_level_files(records,root_,[&](const std::string& file){return inputs[file]=read_file(source_path(file));});
 compile(records);auto registry=compile_render(records);
 for(auto& entry:registry.background_templates){auto path=project_file(root_,entry.second.source);auto stamp=background_stamp(path);auto previous=assets.find(path);require(previous==assets.end()||previous->second==stamp,"PNG changed before validation");assets[path]=stamp;}background::validate_sources(root_,registry.background_templates,registry.backgrounds);
 for(auto& file:plan.files){no_alias(project_file(root_,file.first));no_alias(project_file(root_,file.first+".create.pending"));}
 auto before=project_baseline_,after=plan.index.dump(2)+'\n';Json journal={{"format",1},{"operation","create_background_record"},{"record_version",2},{"record_kind",kind},{"slug",slug},{"name",name},{"owner",owner},{"source",source},{"width",width},{"height",height},{"before",before},{"after",after},{"files",plan.files}};auto marker=project_file(root_,std::string("database/")+creation_marker);install_new(marker,journal.dump(2));bool committed=false;
 try{
  for(auto& file:plan.files){auto path=project_file(root_,file.first);no_alias(path);install_new(path,file.second);}
  for(auto& input:inputs)require(read_file(project_file(root_,input.first))==input.second,"Creation source changed; index not published");for(auto& asset:assets)require(background_stamp(asset.first)==asset.second,"PNG changed before publication");for(auto& file:plan.files)require(read_file(project_file(root_,file.first))==file.second,"New background file changed before publication");require(read_file(root_/"database/project.json")==before,"Index changed during creation; recovery pending");atomic_file(root_/"database/project.json",after);committed=true;
 }catch(...){if(!committed){try{recover_creation_locked(root_);}catch(...){}}throw;}
 try{refresh_index();}catch(const std::exception& e){throw std::runtime_error(std::string("Background record committed; recover/refresh before retrying. ID ")+plan.id+": "+e.what());}std::error_code error;fs::remove(marker,error);return plan.id;
}
void Workspace::attach_background(const std::string& level,const std::string& composition){
 auto document=open(level);require(!document->dirty(),"Save/discard this level's draft before attachment");auto registry=compile_render(candidate(nullptr));auto found=registry.backgrounds.find(composition);require(found!=registry.backgrounds.end()&&found->second.owner==level,"Composition belongs to another or missing level");auto j=parse(document->source);require(j.at("kind")=="level","Background attachment requires a level record");auto& attachment=j["properties"]["background"];if(attachment.is_null())attachment=Json::object();require(attachment.is_object(),"Invalid background attachment");attachment["composition"]=composition;edit(*document,j.dump(2)+'\n');save(*document);
}
