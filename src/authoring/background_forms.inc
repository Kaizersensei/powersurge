void background_creation_prompt(bool layer,const std::string& owner="");
// Shared background forms and explicit preview requests; Workspace remains the draft owner. Signed: President.
struct BackgroundRequest {bgtheme_t* theme;PsBackgroundInfo expected;std::vector<Json> records;std::string project;};
std::optional<BackgroundRequest> background_pending;std::map<std::string,std::string> background_displayed;
std::string background_preview_message;unsigned long long background_display_token=0,background_display_revision=0;int background_draws=0;
std::map<std::string,int> background_selection;
bool background_arrange=false,background_view_active=false;
void background_view_controls(const PsBackgroundInfo&);
bool background_properties(Json& value,const Json& defaults,bool sparse){
 auto before=value;auto allowed=ps::background::default_properties();
 for(auto it=allowed.begin();it!=allowed.end();++it){auto key=it.key();RenderFormId scope(key.c_str());bool override=!sparse||value.contains(key);
  if(sparse){if(ImGui::Checkbox(("Override "+key).c_str(),&override)){if(override)value[key]=defaults.at(key);else value.erase(key);}}
  else ImGui::TextUnformatted(key.c_str());
  Json current=override?value.at(key):defaults.at(key);RenderFormDisabled disabled(!override);ImGui::SetNextItemWidth(-1);
  if(current.is_array()&&current.size()==2&&current[0].is_boolean()){bool a=current[0],b=current[1];bool changed=ImGui::Checkbox("Repeat X",&a);ImGui::SameLine();changed|=ImGui::Checkbox("Y",&b);if(changed)value[key]={a,b};}
  else if(current.is_array()&&current.size()==2){float a[2]={current[0].get<float>(),current[1].get<float>()};if(ImGui::DragFloat2("##value",a,key=="parallax"?.01f:.25f))value[key]={a[0],a[1]};}
  else if(key=="tint"){float a[3]={current[0].get<float>(),current[1].get<float>(),current[2].get<float>()};if(ImGui::ColorEdit3("##value",a))value[key]={a[0],a[1],a[2]};}
  else if(key=="opacity"){float n=current.get<float>();if(ImGui::SliderFloat("##value",&n,0,1))value[key]=n;}
  else if(key=="visible"){bool n=current.get<bool>();if(ImGui::Checkbox("Visible",&n))value[key]=n;}
  else if(key=="pass"){const char* options[]={"Background","Foreground"};int n=current=="foreground";if(ps::ui::combo("##value",&n,options,2))value[key]=n?"foreground":"background";}
 }
 return value!=before;
}
void background_template_form(Json& j){
 ps::background::layer_template(j);text_field(j,"name","Name");text_field(j,"source","RGBA PNG / sheet (images/background)");ImGui::TextWrapped("New or changed image paths use images/background. Existing legacy references remain valid; .bg scripts keep their declared image paths.");
 bool loop=j["loop"];if(ImGui::Checkbox("Loop",&loop))j["loop"]=loop;
 if(ImGui::CollapsingHeader("Animation frames")){auto& frames=j["frames"];int remove=-1;for(int i=0;i<int(frames.size());++i){RenderFormId row(std::to_string(i).c_str());ImGui::Text("Frame %d",i+1);int r[4];for(int n=0;n<4;++n)r[n]=frames[i]["rect"][n];if(ImGui::InputInt4("x / y / width / height",r))frames[i]["rect"]={r[0],r[1],r[2],r[3]};double seconds=frames[i]["seconds"];if(ImGui::InputDouble("Seconds",&seconds,0,0,"%.8f"))frames[i]["seconds"]=seconds;if(frames.size()>1&&ImGui::SmallButton("Remove frame"))remove=i;}if(remove>=0)frames.erase(frames.begin()+remove);if(frames.size()<256&&ps::ui::icon_button("Duplicate last frame")){auto copy=frames.back();frames.push_back(std::move(copy));}}
 if(ImGui::CollapsingHeader("Template defaults"))background_properties(j["defaults"],ps::background::default_properties(),false);
 ImGui::TextWrapped("Position/origin: pixels. Parallax: camera factor. Velocity: pixels per simulation second. Save changes the template; Preview drafts refreshes the loaded composition.");
}
std::string background_new_id(const Json& layers){
 std::random_device random;for(;;){char value[64];std::snprintf(value,sizeof value,"layer-%08x%08x%08x%08x",unsigned(random()),unsigned(random()),unsigned(random()),unsigned(random()));std::string id=value;if(std::none_of(layers.begin(),layers.end(),[&](const Json& row){return row["id"]==id;}))return id;}
}
void background_composition_form(Json& j){
 auto composition=ps::background::composition(j);text_field(j,"name","Name");ImGui::TextWrapped("Owner: %s",composition.owner.c_str());auto& layers=j["layers"];int& selected_layer=background_selection[composition.id];selected_layer=std::clamp(selected_layer,0,std::max(0,int(layers.size())-1));
 ImGui::TextUnformatted("Layer order (far to near within each pass)");
 ImGui::BeginChild("Background layer list",ImVec2(0,ImGui::GetTextLineHeightWithSpacing()*5),ImGuiChildFlags_Borders);
 for(int i=0;i<int(layers.size());++i){auto label=layers[i]["id"].get<std::string>()+" | "+layers[i]["template"].get<std::string>();if(ImGui::Selectable(label.c_str(),selected_layer==i))selected_layer=i;}ImGui::EndChild();

 {RenderFormDisabled disabled(workspace->dirty()||workspace->creation_pending());if(ps::ui::icon_button("New layer template..."))background_creation_prompt(true);}
 if(layers.size()<64&&ps::ui::icon_button("Add layer")){auto found=std::find_if(workspace->entries().begin(),workspace->entries().end(),[](const Entry& e){return e.kind=="background_layer_template";});if(found!=workspace->entries().end()){auto id=background_new_id(layers);layers.push_back({{"id",id},{"template",found->id},{"overrides",Json::object()}});selected_layer=int(layers.size())-1;}}
 if(!layers.empty()){
  ImGui::SameLine();if(layers.size()<64&&ps::ui::icon_button("Duplicate")){auto copy=layers[selected_layer];copy["id"]=background_new_id(layers);layers.insert(layers.begin()+selected_layer+1,copy);++selected_layer;}
  if(ps::ui::icon_button("Remove layer")){layers.erase(layers.begin()+selected_layer);selected_layer=std::min(selected_layer,std::max(0,int(layers.size())-1));return;}
  ImGui::SameLine();{RenderFormDisabled disabled(selected_layer==0);if(ps::ui::icon_button("Earlier")){std::swap(layers[selected_layer],layers[selected_layer-1]);--selected_layer;}}
  ImGui::SameLine();{RenderFormDisabled disabled(selected_layer+1==int(layers.size()));if(ps::ui::icon_button("Later")){std::swap(layers[selected_layer],layers[selected_layer+1]);++selected_layer;}}
  auto& row=layers[selected_layer];RenderFormId layer_scope(row["id"].get<std::string>().c_str());ImGui::TextWrapped("Stable ID: %s",row["id"].get_ref<const std::string&>().c_str());picker(row,"template","Layer template","background_layer_template",false);
  auto template_doc=workspace->open(row["template"].get<std::string>());auto definition=parse(template_doc->source);auto parsed=ps::background::layer_template(definition);auto& overrides=row["overrides"];ps::background::patched(parsed.defaults,overrides);
  if(ps::ui::icon_button("Edit shared template...")){selected=template_doc->id;section="Background Layers";visible=true;focus_requested=true;}
  ImGui::TextWrapped("Unchecked properties inherit the template. Retargeting a layer to a different template starts new runtime state.");
  auto live=ps::background::inspect(level_background(),row["id"].get<std::string>());PsBackgroundInfo info{};
  if(ps_background_info(level_background(),&info)&&composition.id==info.composition&&!live.empty()&&!live["runtime"].empty()){ImGui::TextWrapped("Runtime overrides remain active until reset:");ImGui::TextWrapped("%s",live["runtime"].dump().c_str());}
  background_properties(overrides,parsed.defaults,true);
  if(ps_background_info(level_background(),&info)&&composition.id==info.composition)background_view_controls(info);
 }
}
void background_queue(){
 if(!workspace||!editing_current())throw std::runtime_error("Preview requires the loaded level's project");auto* theme=const_cast<bgtheme_t*>(level_background());PsBackgroundInfo expected{};if(!ps_background_context(theme,&expected))throw std::runtime_error("Register this level before background preview");
 BackgroundRequest request{theme,expected,workspace->background_preview_records(),workspace->root().u8string()};background_pending=std::move(request);background_preview_message="Preview queued for the next update.";
}

bool background_is_current(const PsBackgroundInfo& info){
 if(background_display_token!=info.token||background_display_revision!=info.revision)return false;
 for(auto& entry:background_displayed){auto doc=workspace->open(entry.first);if(doc->external||parse(doc->source).dump()!=entry.second)return false;}return true;
}
