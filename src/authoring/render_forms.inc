struct RenderFormId {explicit RenderFormId(const char* id){ImGui::PushID(id);}~RenderFormId(){ImGui::PopID();}};
struct RenderFormDisabled {explicit RenderFormDisabled(bool value){ImGui::BeginDisabled(value);}~RenderFormDisabled(){ImGui::EndDisabled();}};
struct RenderFormCombo {~RenderFormCombo(){ImGui::EndCombo();}};
void render_form_shape(Json j){auto kind=j.at("kind").get<std::string>();if(kind=="lighting_profile"){j["sun"]=nullptr;j["moon"]=nullptr;}if(kind=="terrain_material_library")for(auto& m:j.at("materials")){m["shader"]=nullptr;if(m.contains("parameters"))render_require(m["parameters"].is_object(),"Invalid material parameter object");m["parameters"]=Json::object();}compile_render({j});}
// Physical texture choices retain their explicit path; selecting one only changes the shared draft. Signed: President.
std::vector<std::string> material_texture_choices;std::string material_texture_root,material_texture_filter;
void material_scan_textures(){
 if(!workspace)throw std::runtime_error("Open a project before browsing textures");auto root=workspace->root();auto found=ps::assets::pngs(root,{"textures","images/textures"});found.erase(std::remove_if(found.begin(),found.end(),[](const auto& name){return !(render_path(name,"textures/",".png")||render_path(name,"images/textures/",".png"));}),found.end());material_texture_choices.swap(found);material_texture_root=root.u8string();
}
void material_texture_picker(Json& material){
 if(workspace&&material_texture_root!=workspace->root().u8string()){material_texture_choices.clear();material_texture_root.clear();}
 if(ImGui::Button("Scan project textures"))guarded([]{material_scan_textures();});ImGui::SameLine();ImGui::TextDisabled("%zu found",material_texture_choices.size());
 if(material_texture_root.empty())return;ImGui::SetNextItemWidth(-1);input("Filter texture paths",material_texture_filter);
 if(ImGui::BeginCombo("Choose texture",material["texture"].get<std::string>().c_str())){RenderFormCombo close_combo;for(auto& path:material_texture_choices)if((material_texture_filter.empty()||path.find(material_texture_filter)!=std::string::npos)&&ImGui::Selectable(path.c_str(),material["texture"]==path))material["texture"]=path;}
 ImGui::TextWrapped("PNG compatibility is checked when saving. Choosing an image edits this material; it does not create a new material.");
}
// Original Terrain groups plus project-specific lighting/profile surfaces. Signed: President.
std::map<std::string,int> material_selection;std::string material_new_key,material_new_name;
void render_number_field(Json& j,const char* key,const char* label) {
 double value=j.at(key).get<double>();ImGui::TextUnformatted(label);ImGui::SetNextItemWidth(-1);
 if(ImGui::InputDouble(("##"+std::string(key)).c_str(),&value,.05,1,"%.4f")&&std::isfinite(value))j[key]=value;
}
void render_color_field(Json& j,const char* key,const char* label) {
 auto value=render_color(j.at(key));float color[3]={float(value[0]),float(value[1]),float(value[2])};
 if(ImGui::ColorEdit3(label,color))j[key]=Json::array({color[0],color[1],color[2]});
}
void render_bool_field(Json& j,const char* key,const char* label) {bool value=render_flag(j,key);if(ImGui::Checkbox(label,&value))j[key]=value;}
void light_form(Json& j) {
 text_field(j,"name","Name:");ImGui::TextWrapped("Directional lights now drive static terrain and the normal-map study. Calendar/local lighting remains pending. Positions and attachments belong to Surge placements, not this definition.");
 named_option(j,"type","Light type",{{"directional","Directional"},{"point","Point"},{"spot","Spot"}});
 render_bool_field(j,"enabled","Enabled by default");render_color_field(j,"color","Light color (sRGB)");render_number_field(j,"energy","Intensity (relative energy)");
 render_number_field(j,"angle_degrees","Direction: degrees clockwise from world right");render_number_field(j,"elevation_degrees","Elevation:0 grazing /90 toward viewer");
 {RenderFormDisabled disabled(j["type"]=="directional");render_number_field(j,"height_m","Virtual height above the2D surface (m)");render_number_field(j,"range_m","Range (m)");render_number_field(j,"falloff","Falloff exponent");}
 {RenderFormDisabled disabled(j["type"]!="spot");render_number_field(j,"inner_degrees","Inner cone half-angle (degrees)");render_number_field(j,"outer_degrees","Outer cone half-angle (degrees)");}
 render_bool_field(j,"shadows","Request direct-light shadows (renderer pending)");disabled_text("Placement / runtime overrides","Surge helper adapter pending","One spatial authority: use the Surge level view when the light instance adapter is ready.");
}
void lighting_form(Json& j) {
 text_field(j,"name","Name:");ImGui::TextWrapped("Static profiles now light receiving terrain materials, or provide ambient-only light without a daylight reference. Calendar profiles retain unlit terrain until projection is implemented; gameplay queries remain pending. These fields do not create a second calendar or weather simulation.");
 named_option(j,"driver","Baseline driver",{{"static","Static"},{"calendar","Shared calendar"}});render_color_field(j["ambient"],"color","Ambient color (sRGB)");render_number_field(j["ambient"],"energy","Ambient intensity");
 picker(j,"sun","Daylight definition (directional):","light");picker(j,"moon","Night definition (directional):","light");
 disabled_text("Regional / indoor / event overrides","Projection service pending","The profile is the baseline. Existing calendar/weather supply context; local/event override ownership will be explicit.");
}
void shader_form(Json& j) {
 text_field(j,"name","Name:");disabled_text("Registered program",j.at("program").get<std::string>().c_str(),"Program ABI/source replacement uses Source data and validation; compilation/trust approval is not implemented in this stage.");
 ImGui::TextWrapped("Builtin lit shading is available on terrain with a static level profile and receiving material, as well as the normal-map study. Other terrain retains its appearance. Trusted-source shader execution is pending; merely registering source does not execute it.");
 if(j["source"].is_string())text_field(j,"source","Registered shader source:");
 for(auto it=j["parameters"].begin();it!=j["parameters"].end();++it){RenderFormId parameter_id(it.key().c_str());ImGui::SeparatorText(it.key().c_str());auto type=render_text(it.value(),"type");disabled_text("Type",type.c_str(),"A program's parameter ABI is protected; the default value is editable.");if(type=="float"||type=="int"){double value=it.value()["default"].get<double>();if(ImGui::InputDouble("Default",&value,.05,1,"%.4f")&&std::isfinite(value)){if(type=="int")it.value()["default"]=int64_t(std::clamp(value,-1000000.,1000000.));else it.value()["default"]=value;}}else if(type=="bool")render_bool_field(it.value(),"default","Default");else if(type=="color")render_color_field(it.value(),"default","Default");else ImGui::TextWrapped("Vector defaults are editable in Source data.");}
}
void depth_preset_number(Json& row,const char* key,const char* label,double low,double high,double step,const char* format){
 auto value=row.at(key).get<double>();
 ImGui::TextUnformatted(label);
 ImGui::SetNextItemWidth(-1);
 if(ImGui::InputDouble(("##"+std::string(key)).c_str(),&value,step,step*10,format,ImGuiInputTextFlags_EnterReturnsTrue)&&
    std::isfinite(value)&&value>=low&&value<=high)
  row[key]=value;
}
void depth_presets_form(Json& library){
 if(!ImGui::CollapsingHeader("Level depth presets"))return;
 auto presets=library.value("depth_presets",Json::array());
 int removed=-1;
 for(int i=0;i<int(presets.size());++i){
  ImGui::PushID(i);
  auto& preset=presets[i];
  const auto label=preset.at("name").get<std::string>()+"###depth_preset";
  if(ImGui::TreeNode(label.c_str())){
   auto name=preset.at("name").get<std::string>();
   if(input("Name",name)&&!name.empty()&&name.size()<=256&&
      std::none_of(name.begin(),name.end(),[](unsigned char ch){return ch<32;}))
    preset["name"]=std::move(name);
   depth_preset_number(preset,"pixels","Depth (px)",0,1024,1,"%.0f");
   depth_preset_number(preset,"angle_degrees","Angle (degrees)",-180,180,1,"%.1f");
   depth_preset_number(preset,"parallax_x","Parallax X",-1,1,.05,"%.2f");
   depth_preset_number(preset,"parallax_y","Parallax Y",-1,1,.05,"%.2f");
   render_bool_field(preset,"rear_cap","Draw rear face");
   BslTerrainDepthState current{};
   if(bsl_shell_terrain_depth_state(&current)&&ImGui::Button("Copy current level values")){
    preset["pixels"]=current.pixels;preset["angle_degrees"]=current.angle;
    preset["parallax_x"]=current.parallax_x;preset["parallax_y"]=current.parallax_y;
    preset["rear_cap"]=current.rear_cap;
   }
   if(ImGui::Button("Remove preset"))removed=i;
   ImGui::TreePop();
  }
  ImGui::PopID();
 }
 if(removed>=0)presets.erase(presets.begin()+removed);
 ImGui::BeginDisabled(presets.size()>=64);
 if(ImGui::Button("Add depth preset"))
  presets.push_back({{"name","New depth preset"},{"pixels",32},{"angle_degrees",ps::vector_terrain::VisualDepth::default_angle_degrees},
                     {"parallax_x",0},{"parallax_y",0},{"rear_cap",false}});
 ImGui::EndDisabled();
 if(!presets.empty()||library.contains("depth_presets"))library["depth_presets"]=std::move(presets);
}
void material_form(Json& library) {
 text_field(library,"name","Library name:");disabled_text("Compatibility attachment",library.at("legacy_path").get<std::string>().c_str(),"This indexed library is authoritative; the old file is used only by projects without the indexed adapter. Attachment changes require migration.");
 depth_presets_form(library);
 auto& materials=library.at("materials");render_require(materials.is_array()&&!materials.empty()&&materials.size()<=4096,"Invalid material list; use Source data or Undo");auto& at=material_selection[library.at("id").get<std::string>()];at=std::clamp(at,0,int(materials.size())-1);
 if(ImGui::BeginCombo("Material",materials.at(at).at("name").get<std::string>().c_str())){RenderFormCombo close_combo;for(size_t i=0;i<materials.size();++i)if(ImGui::Selectable(materials[i]["name"].get<std::string>().c_str(),int(i)==at))at=int(i);}else ps::ui::wheel_selection(at,int(materials.size()));
 if(ImGui::CollapsingHeader("Add material")){
  ImGui::TextWrapped("Copy the selected material as a starting point. Existing material IDs and order remain unchanged.");ImGui::SetNextItemWidth(-1);input("New material key",material_new_key);ImGui::SetNextItemWidth(-1);input("New material name",material_new_name);
  bool key_ok=!material_new_key.empty()&&material_new_key.size()<=119&&std::all_of(material_new_key.begin(),material_new_key.end(),[](unsigned char c){return c<128&&(std::isalnum(c)||c=='_'||c=='-'||c=='.');});auto id=std::string("material:")+material_new_key;bool used=std::any_of(materials.begin(),materials.end(),[&](const auto& entry){return entry.at("id")==id;});bool name_ok=!material_new_name.empty()&&material_new_name.size()<=128&&std::none_of(material_new_name.begin(),material_new_name.end(),[](unsigned char c){return c<32;});
  {RenderFormDisabled disabled(!key_ok||used||!name_ok||materials.size()>=4096);if(ImGui::Button("Add material to draft")){auto added=materials.at(at);added["id"]=id;added["name"]=material_new_name;materials.push_back(std::move(added));at=int(materials.size())-1;material_new_key.clear();material_new_name.clear();}}
  ImGui::TextWrapped("Choose a unique key across all material libraries. Save validates the new entry and its assets. Removing or reordering existing materials needs a migration.");
 }

 auto& authored=materials.at(at);auto m=authored;if(!m.contains("maps"))m["maps"]=Json::object();for(auto* role:{"normal","height","roughness","ao","emission"})if(!m["maps"].contains(role))m["maps"][role]=nullptr;if(!m.contains("normal_convention"))m["normal_convention"]="opengl";if(!m.contains("lighting"))m["lighting"]={{"receive",false},{"block",true},{"transmission",0}};if(!m.contains("bevel")||m["bevel"].is_null())m["bevel"]={{"enabled",false},{"profile","linear"},{"width_m",.0625},{"depth_m",.0625},{"smoothness",.5},{"contact","separate"}};auto view_before=m;RenderFormId material_id(m.at("id").get<std::string>().c_str());disabled_text("Material ID",m.at("id").get<std::string>().c_str(),"Stable identity; removing or reordering materials needs reference migration.");text_field(m,"name","Display name:");text_field(m,"texture","Color texture (textures/ or images/textures/):");material_texture_picker(m);
 float tint[3];for(int i=0;i<3;++i)tint[i]=m.at("tint").at(i).get<float>()/255.f;if(ImGui::ColorEdit3("Tint",tint))for(int i=0;i<3;++i)m["tint"][i]=int(std::round(std::clamp(tint[i],0.f,1.f)*255));
 ImGui::TextWrapped("Color texture and tint are runtime-bound. Save, then start/reload a test. The current session keeps its immutable saved registry.");
 if(ImGui::CollapsingHeader("Surface / normal maps (opt-in study)")){picker(m,"shader","Shader profile:","shader_profile");for(auto* role:{"normal","height","roughness","ao","emission"}){RenderFormId role_id(role);std::string path=m["maps"][role].is_string()?m["maps"][role].get<std::string>():"";ImGui::TextUnformatted(role);ImGui::SetNextItemWidth(-1);if(input("##map",path))m["maps"][role]=path.empty()?Json(nullptr):Json(path);}named_option(m,"normal_convention","Normal convention",{{"opengl","OpenGL"},{"directx","DirectX (green conversion required)"}});ImGui::TextWrapped("Normal maps, UV transforms and scalar lighting parameters work on static-profile terrain and in the study. Height, roughness/AO/emission map sampling and calendar light projection remain pending. Normal maps are raw data; color is sRGB.");}
 if(ImGui::CollapsingHeader("Light blocking (queries pending)")){render_bool_field(m["lighting"],"receive","Receives light");render_bool_field(m["lighting"],"block","Blocks direct light");render_number_field(m["lighting"],"transmission","Transmission:0 opaque /1 transparent");ImGui::TextWrapped("Independent of collision. Per-shape overrides and safe self-occlusion rules are not yet bound.");}
 if(ImGui::CollapsingHeader("Bevel defaults (visual only)")){auto& b=m["bevel"];render_bool_field(b,"enabled","Bevel enabled");named_option(b,"profile","Profile",{{"linear","Linear"},{"round","Round"},{"concave","Concave"}});render_number_field(b,"width_m","Width (m)");render_number_field(b,"depth_m","Visual depth (m)");render_number_field(b,"smoothness","Smoothness0–1");named_option(b,"contact","Contact",{{"separate","Separate"},{"continuous","Continuous surface"},{"soft_seam","Soft seam"}});ImGui::TextWrapped("Any touching neighbor may participate; no common group is required. Surface relief never changes collision.");}
 disabled_text("Physical / acoustic / impact profiles","Existing references preserved","Editing those service profiles requires their own registry surface; material soundboards remain separate from visual shaders.");disabled_text("Original terrain encounter / vehicle rules","Not bound","No equivalent runtime binding is present in this surface.");for(auto it=m.begin();it!=m.end();++it)if(it.value()!=view_before.at(it.key()))authored[it.key()]=it.value();
}

bool sky_form_drawn=false;
// Saved sky definitions feed the same renderer used by the native proof.
void sky_form(Json& j){
 sky_form_drawn=true;
 text_field(j,"name","Name:");ImGui::TextWrapped("Registered sky: periodic sRGB gradients, procedural clouds and celestial discs. Save and start a fresh test to use edited definitions. Moon orbit/phase and terrain daylight binding remain pending.");
 if(ImGui::CollapsingHeader("Horizon",ImGuiTreeNodeFlags_DefaultOpen)){auto& h=j["horizon"];render_number_field(h,"fraction","Reference viewport fraction");render_number_field(h,"reference_altitude_m","Reference altitude (m)");double percent=h.at("altitude_parallax").get<double>()*100;if(ImGui::InputDouble("Foreground movement (%)",&percent,.1,1,"%.4f")&&std::isfinite(percent))h["altitude_parallax"]=percent/100;ImGui::TextWrapped("Default1%%:1m horizon movement per100m foreground movement. Positive altitude moves the horizon down. Level attachment supplies pixel origin and metres scale.");render_number_field(h,"minimum_fraction","Minimum viewport fraction");render_number_field(h,"maximum_fraction","Maximum viewport fraction");}
 if(ImGui::CollapsingHeader("Celestial cycle")){for(auto* key:{"latitude_degrees","axial_tilt_degrees","northern_summer_fraction","twilight_degrees"})render_number_field(j["cycle"],key,key);render_number_field(j,"view_azimuth_degrees","View azimuth (degrees)");for(auto* key:{"sun","moon"}){RenderFormId id(key);ImGui::SeparatorText(key);render_bool_field(j[key],"enabled","Enabled");render_color_field(j[key],"color","Color");render_number_field(j[key],"radius_fraction","Radius / viewport height");render_number_field(j[key],"energy","Energy");}}
 if(ImGui::CollapsingHeader("Day palette")){ImGui::TextWrapped("Stops interpolate cyclically across midnight. Phase0 is midnight;0.5 is noon. Stop creation/removal is available in Source data.");for(size_t i=0;i<j["palette"].size();++i){RenderFormId id(std::to_string(i).c_str());auto& stop=j["palette"][i];ImGui::SeparatorText(("Stop "+std::to_string(i+1)).c_str());if(i)render_number_field(stop,"phase","Day phase");else ImGui::TextUnformatted("Phase0 (cycle anchor)");render_color_field(stop,"top","Top");render_color_field(stop,"horizon","Horizon");render_color_field(stop,"bottom","Below horizon");}}
 if(ImGui::CollapsingHeader("Procedural clouds")){auto& c=j["clouds"];render_bool_field(c,"enabled","Clouds enabled");render_color_field(c,"color","Base cloud color");for(auto* key:{"scale","coverage","softness","opacity","wind_response","night_brightness","seed"})render_number_field(c,key,key);for(int i=0;i<2;++i){double n=c["velocity_noise_per_second"][i];if(ImGui::InputDouble(i?"Vertical noise units / second":"Horizontal noise units / second",&n,.001,.01,"%.5f")&&std::isfinite(n))c["velocity_noise_per_second"][i]=n;}ImGui::TextWrapped("Fixed four-octave procedural profile; motion follows simulation time and atmospheric wind. No sprite images or extra weather clock.");}
 if(ImGui::CollapsingHeader("Weather appearance")){for(auto it=j["weather"].begin();it!=j["weather"].end();++it){RenderFormId id(it.key().c_str());ImGui::SeparatorText(it.key().c_str());render_number_field(it.value(),"coverage","Cloud coverage");render_number_field(it.value(),"opacity","Cloud opacity");render_color_field(it.value(),"cloud_color","Cloud tint");render_color_field(it.value(),"sky_tint","Sky tint");}ImGui::TextWrapped("Mappings consume effective atmosphere before indoor masking. Add/remove preset mappings in Source data.");}
}
void sky_level_form(Json& j){
 RenderFormId sky_scope("level-sky");
 if(!ImGui::CollapsingHeader("Sky / far background"))return;auto& properties=j["properties"];
 if(!properties.contains("sky")||properties["sky"].is_null()){if(ImGui::Button("Add sky attachment"))ps::environment::sky_attachment_defaults(properties["sky"],properties.at("terrain").is_null()?0:4096);return;}
 auto& s=properties["sky"];picker(s,"profile","Sky profile","sky_profile");if(s["profile"].is_null()||s["profile"]=="")return;
 ps::environment::sky_attachment_defaults(s,properties.at("terrain").is_null()?0:4096);
 render_number_field(s,"origin_y_px","World zero / native Y (pixels)");render_number_field(s,"px_per_m","Pixels per metre");render_bool_field(s,"visible_indoors","Visible indoors through transparent backgrounds");ImGui::TextWrapped("Sky draws below authored backgrounds. Opaque artwork hides it. Level parentage does not inherit this attachment.");
}
