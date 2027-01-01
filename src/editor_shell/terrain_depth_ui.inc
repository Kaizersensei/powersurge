// Level projection controls in the native terrain inspector. Signed: Graphite.
void terrain_depth_input(const char* label,const char* command,double value,double step,double fast,const char* format){
 editor_field_label(label);
 ImGui::SetNextItemWidth(-1);
 ImGui::PushID(command);
 if(ImGui::InputDouble("##value",&value,step,fast,format,ImGuiInputTextFlags_EnterReturnsTrue))
  submit(command,value);
 ImGui::PopID();
}

bool depth_inspector_probe=false,depth_inspector_drawn=false;

void terrain_shape_faces(uint8_t hidden){
 if(!ImGui::CollapsingHeader("Shape faces"))return;
 ImGui::BeginDisabled(state.readonly);
 constexpr const char* labels[]={"Front","Top","Left","Right"};
 auto updated=hidden;
 for(size_t i=0;i<std::size(labels);++i){
  auto bit=ps::vector_terrain::face_bit(ps::vector_terrain::FaceGroup(i));
  bool visible=!(hidden&bit);
  if(ImGui::Checkbox(labels[i],&visible))updated^=bit;
 }
 if(updated!=hidden)submit("terrain.depth.hidden_faces",updated);
 ImGui::EndDisabled();
}

void terrain_shape_depth(BslTerrainDepthState& settings){
 if(!ImGui::CollapsingHeader("Shape depth"))return;
 ImGui::BeginDisabled(state.readonly);
 editor_field_label("Thickness");
 int unit=settings.extrusion_mode;
 ImGui::SetNextItemWidth(-1);
 if(ImGui::Combo("##shape_thickness",&unit,"Level\0Pixels\0Steps\0")){
  if(unit==0)submit("terrain.depth.inherit",0);
  else if(unit==1)submit("terrain.depth.depth_pixels",std::min(1024.,settings.pixels*(settings.extrusion_mode==2?settings.extrusion_value:1.)));
  else submit("terrain.depth.depth_steps",1);
 }
 if(settings.extrusion_mode==2&&settings.pixels==0)
  ImGui::TextDisabled("Set a nonzero level depth for steps.");
 if(settings.extrusion_mode==1)
  terrain_depth_input("Depth (px)","terrain.depth.depth_pixels",settings.extrusion_value,1,16,"%.1f");
 if(settings.extrusion_mode==2)
  terrain_depth_input("Depth steps","terrain.depth.depth_steps",settings.extrusion_value,1,4,"%.0f");
 editor_field_label("Layer step");
 ImGui::SetNextItemWidth(-1);
 if(ImGui::InputInt("##shape_depth_step",&settings.depth_step,1,4,ImGuiInputTextFlags_EnterReturnsTrue))
  submit("terrain.depth.step",settings.depth_step);
 if(ImGui::IsItemHovered())ImGui::SetTooltip("Positive steps move back. Negative steps move forward.");
 if(settings.depth_step&&settings.pixels==0)
  ImGui::TextDisabled("Set Level depth to see the offset.");
 if(ImGui::Checkbox("Set Wall Z",&settings.wall_z_override))
  submit("terrain.depth.wall_z_override",settings.wall_z_override);
 if(settings.wall_z_override){
  terrain_depth_input("Wall Z","terrain.depth.wall_z",settings.wall_z,.01,.1,"%.2f");
  if(settings.wall_z>=settings.front_z)ImGui::TextDisabled("Wall Z is limited by Front Z.");
 }
 ImGui::EndDisabled();
}

void terrain_depth_properties(){
 BslTerrainDepthState settings{};
 if(!bsl_shell_terrain_depth_state(&settings))return;
 if(settings.selected){
  terrain_shape_depth(settings);
  terrain_shape_faces(settings.hidden_faces);
 }
 if(depth_inspector_probe)ImGui::SetNextItemOpen(true,ImGuiCond_Always);
 if(!ImGui::CollapsingHeader("Level depth"))return;
 if(depth_inspector_probe)depth_inspector_drawn=true;
 ImGui::BeginDisabled(state.readonly);
 if(bsl_shell_depth_preset_name(0)){
  ImGui::SetNextItemWidth(-1);
  if(ImGui::BeginCombo("##depth_preset","Apply saved depth preset")){
   for(int i=0;const char* name=bsl_shell_depth_preset_name(i);++i){
    ImGui::PushID(i);
    if(ImGui::Selectable(name))submit("terrain.depth.preset",i);
    ImGui::PopID();
   }
   ImGui::EndCombo();
  }
 }
 terrain_depth_input("Action plane offset (px)","terrain.depth.action_plane_pixels",settings.action_plane_pixels,1,16,"%.1f");
 ImGui::TextDisabled("All solid shapes; collision stays fixed in world space.");
 terrain_depth_input("Depth (px)","terrain.depth.pixels",settings.pixels,1,16,"%.0f");
 terrain_depth_input("Angle (degrees)","terrain.depth.angle",settings.angle,1,15,"%.1f");
 terrain_depth_input("Parallax X","terrain.depth.parallax_x",settings.parallax_x,.05,.25,"%.2f");
 terrain_depth_input("Parallax Y","terrain.depth.parallax_y",settings.parallax_y,.05,.25,"%.2f");
 terrain_depth_input("Depth origin X (px)","terrain.depth.origin_x",settings.origin_x,1,32,"%.0f");
 terrain_depth_input("Depth origin Y (px)","terrain.depth.origin_y",settings.origin_y,1,32,"%.0f");
 if(ImGui::Checkbox("Draw rear face",&settings.rear_cap))
  submit("terrain.depth.rear_cap",settings.rear_cap);
 editor_field_label("Side material");
 ImGui::SetNextItemWidth(-1);
 const auto* side=settings.side_material<0?"Use each shape's material":bsl_shell_palette_name(2,settings.side_material);
 if(ImGui::BeginCombo("##depth_side_material",side,ImGuiComboFlags_HeightLarge)){
  if(ImGui::Selectable("Use each shape's material",settings.side_material<0))
   submit("terrain.depth.side_material",-1);
  static char filter[128]{};
  ImGui::SetNextItemWidth(-1);
  ImGui::InputTextWithHint("##depth_side_search","Search materials",filter,sizeof filter);
  for(int i=0;i<state.materials;++i){
   const auto* name=bsl_shell_palette_name(2,i);
   if(!contains(name,filter))continue;
   ImGui::PushID(i);
   if(ImGui::Selectable(name,settings.side_material==i))submit("terrain.depth.side_material",i);
   ImGui::PopID();
  }
  ImGui::EndCombo();
 }
 if(settings.selected&&ImGui::Checkbox("Apply depth to selected shape",&settings.participating))
  submit("terrain.depth.participates",settings.participating);
 ImGui::EndDisabled();
}
