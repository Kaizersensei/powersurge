// Structural background setup uses Workspace publication and ordinary level saves. Signed: President.
int background_setup_draws=0;
bool background_create_popup=false,background_create_layer=false;
std::string background_create_key="new-background",background_create_name="New background",background_create_owner,background_create_project,background_create_source,background_asset_search;
std::vector<std::string> background_assets;std::map<std::string,std::string> background_attachment_choice;
bool background_asset_link(const fs::path& path){
#ifdef _WIN32
 auto flags=GetFileAttributesW(path.c_str());return flags!=INVALID_FILE_ATTRIBUTES&&(flags&FILE_ATTRIBUTE_REPARSE_POINT);
#else
 return fs::is_symlink(path);
#endif
}
void background_scan_assets(){
 background_assets.clear();for(auto folder:{"images/background"}){auto root=workspace->root()/folder;if(!fs::is_directory(root)||background_asset_link(workspace->root()/"images")||background_asset_link(root))continue;std::error_code error;fs::recursive_directory_iterator at(root,fs::directory_options::none,error),end;if(error)throw std::runtime_error("Cannot scan project PNG folder");
  for(;at!=end;at.increment(error)){if(error)throw std::runtime_error("Cannot scan project PNG folder");auto relative=at->path().lexically_relative(workspace->root()).generic_u8string();
#ifdef _WIN32
   auto flags=GetFileAttributesW(at->path().c_str());bool linked=flags!=INVALID_FILE_ATTRIBUTES&&(flags&FILE_ATTRIBUTE_REPARSE_POINT);
#else
   bool linked=at->is_symlink();
#endif
   if(linked){if(at->is_directory())at.disable_recursion_pending();continue;}if(at->is_regular_file()&&ps::background::authoring_source_path(relative)){if(background_assets.size()>=65536)throw std::runtime_error("PNG asset listing exceeds65536 paths; narrow the asset folders");background_assets.push_back(relative);}
  }
 if(error)throw std::runtime_error("Cannot finish project PNG scan");}std::sort(background_assets.begin(),background_assets.end());
}
void background_creation_prompt(bool layer,const std::string& owner){background_create_project=workspace->root().u8string();background_create_layer=layer;background_create_key=layer?"new-layer":"new-background";background_create_name=layer?"New layer template":"New background";background_create_owner=owner;background_create_source.clear();background_asset_search.clear();if(layer)background_scan_assets();background_create_popup=true;visible=true;focus_requested=true;}
void background_retain_source(const char* why){if(ps_lab_active()&&!ps_lab_automatic()&&!ps_lab_retain_project(workspace->root().u8string().c_str(),why))throw std::runtime_error("Cannot retain the authoring source; no write started");}
void background_creation_ui(){
 bool section_match=section=="Backgrounds"||section=="Background Layers";if(section_match){RenderFormDisabled disabled(workspace->dirty()||workspace->creation_pending());if(ps::ui::icon_button(section=="Backgrounds"?"New background...":"New layer template..."))guarded([&]{PsBackgroundInfo context{};ps_background_context(level_background(),&context);background_creation_prompt(section=="Background Layers",context.level);});if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))ImGui::SetTooltip("Save/discard all shared drafts and resolve pending creation first.");}
 if(background_create_popup){ImGui::OpenPopup("Create background record");background_create_popup=false;}
 if(ImGui::BeginPopupModal("Create background record",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
  if(background_create_project!=workspace->root().u8string())ImGui::TextWrapped("The source project changed. Cancel and reopen this dialog.");ImGui::SetNextItemWidth(480);input("Name",background_create_name);ImGui::SetNextItemWidth(480);input("Stable key",background_create_key);
  if(background_create_layer){ImGui::TextWrapped("Choose an existing PNG below images/background (subfolders supported). Registration decodes its full image as the first frame; sheet frames can be edited afterward.");input("Filter paths",background_asset_search);if(ps::ui::icon_button("Refresh image list"))guarded(background_scan_assets);
   ImGui::SetNextItemWidth(480);if(ImGui::BeginCombo("Project PNG",background_create_source.empty()?"Choose image...":background_create_source.c_str())){for(auto& path:background_assets)if(background_asset_search.empty()||ImStristr(path.c_str(),nullptr,background_asset_search.c_str(),nullptr))if(ImGui::Selectable(path.c_str(),path==background_create_source))background_create_source=path;ImGui::EndCombo();}else{std::vector<std::string> filtered;for(auto& path:background_assets)if(background_asset_search.empty()||ImStristr(path.c_str(),nullptr,background_asset_search.c_str(),nullptr))filtered.push_back(path);int index=int(std::find(filtered.begin(),filtered.end(),background_create_source)-filtered.begin());if(ps::ui::wheel_selection(index,int(filtered.size())))background_create_source=filtered[index];}
  }else {Json owner={{"level",background_create_owner}};picker(owner,"level","Owning level","level",false);background_create_owner=owner["level"].get<std::string>();ImGui::TextWrapped("Creates an empty registered composition. Attach it to its level separately; existing scenery is not converted automatically.");}
  ImGui::TextWrapped("New files and the index are published through creation recovery. No existing record is overwritten.");
  {RenderFormDisabled disabled(background_create_project!=workspace->root().u8string()||workspace->dirty()||workspace->creation_pending()||(background_create_layer?background_create_source.empty():background_create_owner.empty()));if(ps::ui::icon_button("Create record"))guarded([&]{background_retain_source("New background definition retained");selected=workspace->create_background(background_create_layer?"background_layer_template":"background_composition",background_create_key,background_create_name,background_create_layer?"":background_create_owner,background_create_layer?background_create_source:"");section=background_create_layer?"Background Layers":"Backgrounds";message="Created "+selected+". Composition attachment is separate; do not create it again if attachment fails.";ImGui::CloseCurrentPopup();});}
  ImGui::SameLine();if(ps::ui::icon_button("Cancel"))ImGui::CloseCurrentPopup();if(!message.empty())ImGui::TextWrapped("%s",message.c_str());ImGui::EndPopup();
 }
}
void background_attach_saved(const PsBackgroundInfo& context,const std::string& choice){background_retain_source("Background attachment retained");workspace->attach_background(context.level,choice);background_queue();background_preview_message="Attachment saved; preview queued. On preview failure the definition stays registered for retry.";}
void background_attachment_form(const PsBackgroundInfo& context){
 auto level=workspace->open(context.level);ImGui::TextWrapped("Level: %s",context.level);auto& choice=background_attachment_choice[context.level];std::vector<std::string> ids{""},labels{"Choose composition..."};for(auto& entry:workspace->entries())if(entry.kind=="background_composition"){auto document=workspace->open(entry.id);auto j=parse(document->source);if(j.at("level")==context.level){ids.push_back(entry.id);labels.push_back(j.value("name",entry.id)+" ["+entry.id+"]");}}
 if(choice.empty()&&*context.composition)choice=context.composition;int index=int(std::find(ids.begin(),ids.end(),choice)-ids.begin());if(index==int(ids.size()))index=0;std::vector<const char*> options;for(auto& label:labels)options.push_back(label.c_str());ImGui::SetNextItemWidth(-1);if(ps::ui::combo("Composition",&index,options.data(),int(options.size())))choice=ids[index];
 {RenderFormDisabled disabled(choice.empty()||level->dirty()||workspace->creation_pending()||!editing_current());if(ps::ui::icon_button("Save attachment + preview"))guarded([&]{background_attach_saved(context,choice);});}
 {RenderFormDisabled disabled(workspace->dirty()||workspace->creation_pending());if(ps::ui::icon_button("Create background..."))guarded([&]{background_creation_prompt(false,context.level);});}
 ImGui::TextWrapped("Attachment is a separate level save. A failed attachment never removes or recreates the registered definition.");
}
