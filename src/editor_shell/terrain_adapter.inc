
static int shell_paint_action=0;
// UI-neutral access to the existing terrain owner/history. Signed: President.
extern "C" void bsl_shell_terrain_snapshot(BslShellState* out){
 out->paint_action=shell_paint_action;out->terrain=active||bool(vector_authoring);out->vector_terrain=bool(vector_authoring);out->terrain_dirty=vector_authoring?vector_authoring->dirty():dirty;
 if(vector_authoring){out->vector_default_material=vector_material;
  out->vector_default_fill=vector_fill;
  out->vector_default_collision=vector_collision;
  out->vector_default_width=float(vector_width);
  out->vector_default_path_width=float(vector_path_width);
  out->vector_selection_count=int(vector_multi.size());out->material=vector_material;out->materials=int(cell_materials.size());out->vector_template=vector_template;out->vector_point_count=int(std::min<size_t>(vector_points.size(),INT_MAX));out->vector_pending=vector_pending;out->vector_hole=vector_hole;out->vector_carve=vector_carve;out->vector_union=vector_union;out->vector_nodes=vector_nodes_enabled;out->vector_affine=vector_affine_enabled;out->vector_invalid=!vector_authoring->draft().valid();out->vector_filled=vector_fill;out->vector_collision=vector_collision;out->vector_outline_width=float(vector_width);out->vector_path_width=float(vector_path_width);out->vector_sample_tolerance=float(vector_sample_tolerance);out->vector_sample_smoothness=float(vector_sample_smoothness);out->mode=vector_line_mode;out->curve=float(vector_line_curve);auto id=vector_authoring->identity(vector_selected);for(const auto& shape:vector_authoring->draft().current().shapes)if(shape.id==id){out->selected_shape=vector_selected;if(!out->selection){out->selected_x=float(shape.transform.position.x);out->selected_y=float(shape.transform.position.y);out->vector_rotation=float(shape.transform.rotation);out->vector_scale_x=float(shape.transform.scale_x);out->vector_scale_y=float(shape.transform.scale_y);out->vector_route=shape.route;out->vector_z=float(shape.z);out->vector_brightness=shape.brightness;out->vector_opacity=float(shape.opacity);snprintf(out->vector_name,sizeof out->vector_name,"%s",shape.name.c_str());if(shape.id==vector_node_shape)for(const auto& contour:shape.contours)if(contour.id==vector_node_contour)for(const auto& node:contour.nodes)if(node.id==vector_node_id){out->vector_node_selected=true;out->vector_node_curve=node.curve;out->vector_node_can_insert=contour.closed||size_t(&node-contour.nodes.data())+1<contour.nodes.size();out->vector_node_can_delete=contour.nodes.size()>(contour.closed?3u:2u);}{if(vector_multi.size()>1){for(int token:vector_multi){auto selected_id=vector_authoring->identity(token);for(const auto& item:vector_authoring->draft().current().shapes)if(item.id==selected_id){out->vector_mixed_material|=item.material!=shape.material;out->vector_mixed_fill|=item.filled!=shape.filled;out->vector_mixed_collision|=item.collision!=shape.collision;out->vector_has_depth_shift|=item.depth_step!=0;out->vector_mixed_route|=item.route!=shape.route;out->vector_mixed_z|=item.z!=shape.z;out->vector_mixed_brightness|=item.brightness!=shape.brightness;out->vector_mixed_opacity|=item.opacity!=shape.opacity;break;}}}out->vector_filled=shape.filled;out->vector_collision=shape.collision;out->vector_has_depth_shift|=shape.depth_step!=0;out->vector_outline_width=float(shape.outline_width);out->vector_open=!shape.contours.empty()&&std::all_of(shape.contours.begin(),shape.contours.end(),[](const auto& c){return !c.closed;});if(out->vector_open){out->vector_path_width=float(shape.contours.front().width);out->vector_sampled=shape.contours.size()==1&&shape.contours.front().samples.size()>=2;}out->material=material_index(shape.material);}snprintf(out->definition,sizeof out->definition,"%s",shape.id.c_str());}break;}return;}
 if(!active)return;
 const auto& s=chosen();out->selected_shape=selected;out->preset=s.preset=="round";
 out->mode=mode;out->curve=curve;out->blend=s.blend;out->blend_cells=s.blend_cells;
 out->material=material_index(s.material);out->materials=static_cast<int>(cell_materials.size());
 auto bevel=selected_bevel();out->bevel_override=s.bevel.has_value();out->bevel_enabled=bevel.enabled;out->bevel_profile=bevel.profile=="round"?1:bevel.profile=="concave"?2:0;out->bevel_contact=bevel.contact=="continuous"?1:bevel.contact=="soft_seam"?2:0;out->bevel_width=bevel.width_m;out->bevel_depth=bevel.depth_m;out->bevel_smoothness=bevel.smoothness;

 snprintf(out->message,sizeof out->message,"%s",message.c_str());
}
extern "C" bool bsl_shell_terrain_depth_state(BslTerrainDepthState* output){
 if(!output||!vector_authoring)return false;
 const auto& document=vector_authoring->draft().current();
 const auto depth=ps::vector_terrain::level_depth(document);
 *output={depth.pixels,depth.angle_degrees,depth.parallax.x,depth.parallax.y,
          document.depth_origin.x,document.depth_origin.y,
          depth.side_material.empty()?-1:material_index(depth.side_material),
          depth.rear_cap,false,false,0,0,0,0,false,document.action_plane_pixels};
 if(vector_multi.size()<=1){
  const auto id=vector_authoring->identity(vector_selected);
  for(const auto& shape:document.shapes)if(shape.id==id){
   output->selected=true;
   output->hidden_faces=shape.hidden_faces;
   output->depth_step=shape.depth_step;
   output->extrusion_mode=int(shape.extrusion.mode);
   output->extrusion_value=shape.extrusion.value;
   output->front_z=shape.z;
   output->wall_z_override=shape.wall_z.has_value();
   output->wall_z=shape.wall_z.value_or(std::max(0.,shape.z-.01));
   output->participating=shape.depth_enabled&&(shape.extrusion.mode!=ps::Extrusion::Level||document.shared_depth||depth.pixels==0||shape.visual_depth.pixels>0);
   break;
  }
 }
 return true;
}

extern "C" const char* bsl_shell_depth_preset_name(int index){
 try{
  const auto& presets=ps::authoring::render_snapshot().depth_presets;
  return index>=0&&size_t(index)<presets.size()?presets[size_t(index)].label.c_str():nullptr;
 }catch(...){return nullptr;}
}

static ps::vector_terrain::Shape& selected_depth_shape(ps::vector_terrain::Document& document){
 if(vector_multi.size()>1)throw std::runtime_error("Select one terrain shape");
 const auto id=vector_authoring->identity(vector_selected);
 auto selected=std::find_if(document.shapes.begin(),document.shapes.end(),[&](const auto& shape){return shape.id==id;});
 if(selected==document.shapes.end())throw std::runtime_error("Select a terrain shape first");
 return *selected;
}

static void terrain_depth_command(const char* field,double value){
 if(!std::isfinite(value))throw std::runtime_error("Depth settings must be finite");
 auto document=vector_authoring->draft().current();
 if(!strcmp(field,"inherit")||!strcmp(field,"depth_pixels")||!strcmp(field,"depth_steps")){
  // Fix the reference plane before editing thickness, including on legacy maps.
  ps::vector_terrain::enable_shared_depth(document);
  auto& shape=selected_depth_shape(document);
  const auto unit=!strcmp(field,"inherit")?ps::Extrusion::Level:
                  !strcmp(field,"depth_pixels")?ps::Extrusion::Pixels:ps::Extrusion::Steps;
  shape.extrusion={unit,value};
  if(!shape.extrusion.valid())throw std::runtime_error("Depth requires 0-1024 pixels or 0-32 whole steps");
  vector_authoring->replace(std::move(document));
  return;
 }
 if(!strcmp(field,"step")){
  if(value<std::numeric_limits<int>::min()||value>std::numeric_limits<int>::max()||std::floor(value)!=value)
   throw std::runtime_error("Depth step must be an integer");
  auto& shape=selected_depth_shape(document);
  shape.depth_step=int(value);
  vector_authoring->replace(std::move(document));
  return;
 }
 if(!strcmp(field,"action_plane_pixels")){
  document.action_plane_pixels=value;
  vector_authoring->replace(std::move(document));
  return;
 }
 if(!strcmp(field,"wall_z")||!strcmp(field,"wall_z_override")){
  auto& shape=selected_depth_shape(document);
  if(!strcmp(field,"wall_z")){
   if(value<0||value>1)throw std::runtime_error("Wall Z must be between 0 and 1");
   shape.wall_z=value;
  }
  else if(value==0)shape.wall_z.reset();
  else if(!shape.wall_z)shape.wall_z=std::max(0.,shape.z-.01);
  vector_authoring->replace(std::move(document));
  return;
 }
 if(!strcmp(field,"hidden_faces")){
  if(value<0||value>ps::vector_terrain::all_face_bits||std::floor(value)!=value)
   throw std::runtime_error("Invalid terrain face mask");
  selected_depth_shape(document).hidden_faces=uint8_t(value);
  vector_authoring->replace(std::move(document));
  return;
 }
 auto& depth=ps::vector_terrain::enable_shared_depth(document);
 if(!strcmp(field,"pixels"))depth.pixels=value;
 else if(!strcmp(field,"angle"))depth.angle_degrees=value;
 else if(!strcmp(field,"parallax_x"))depth.parallax.x=value;
 else if(!strcmp(field,"parallax_y"))depth.parallax.y=value;
 else if(!strcmp(field,"origin_x"))document.depth_origin.x=value;
 else if(!strcmp(field,"origin_y"))document.depth_origin.y=value;
 else if(!strcmp(field,"rear_cap"))depth.rear_cap=value!=0;
 else if(!strcmp(field,"preset")){
  const auto& presets=ps::authoring::render_snapshot().depth_presets;
  if(value<0||value>=double(presets.size())||std::floor(value)!=value)
   throw std::runtime_error("Depth preset is unavailable");
  auto copy=presets[size_t(value)].depth;
  copy.side_material=depth.side_material;
  depth=std::move(copy);
 }
 else if(!strcmp(field,"side_material")){
  if(value< -1 || value>=double(cell_materials.size()) || std::floor(value)!=value)
   throw std::runtime_error("Invalid depth face material");
  depth.side_material=value<0?std::string{}:cell_materials[size_t(value)].id;
 }
 else if(!strcmp(field,"participates"))selected_depth_shape(document).depth_enabled=value!=0;
 else throw std::runtime_error("Unknown depth setting");
 vector_authoring->replace(std::move(document));
}

extern "C" void bsl_shell_terrain_tool(bool enabled){
 if(vector_authoring){tool=enabled;if(enabled){vector_nodes_enabled=false;vector_node_drag={};}else{vector_pending=false;vector_points.clear();}return;}
 if(drag)try{commit();}catch(const std::exception& e){bsl_shell_note("terrain",e.what(),2);return;}tool=enabled&&active;pending=false;preview.valid=false;
}
extern "C" bool bsl_shell_vector_history_available(void){return bool(vector_authoring);}
extern "C" uint64_t bsl_shell_vector_history_step(bool redo){return vector_authoring?vector_authoring->history_step_order(redo):0;}
extern "C" uint64_t bsl_shell_vector_history_applied(void){return vector_authoring?vector_authoring->history_applied_order():0;}
extern "C" int bsl_shell_terrain_history_top(bool redo){if(!vector_authoring)return 0;const auto& draft=vector_authoring->draft();if(redo)return !draft.redo_target_id()?0:draft.coordinated_redo()?2:1;return !draft.undo_target_id()?0:draft.coordinated_undo()?2:1;}
extern "C" bool bsl_shell_terrain_clear_coordinated_history(void){return vector_authoring&&vector_authoring->clear_coordinated_history();}
extern "C" void bsl_shell_terrain_command(const char* id,double value){
 if(vector_authoring){try{
  if(!strncmp(id,"depth.",6)){terrain_depth_command(id+6,value);return;}
  if(!strcmp(id,"reload_materials")){auto selected_id=vector_material>=0&&vector_material<int(cell_materials.size())?cell_materials[vector_material].id:std::string{};auto registry=ps::authoring::Json::parse(vector_material_source);auto& entries=registry.at("materials");entries.erase(std::remove_if(entries.begin(),entries.end(),[](const auto& item){return item.at("id").template get<std::string>().rfind("material:file-",0)==0;}),entries.end());auto next=append_project_textures(registry.dump());auto definitions=cell::decode_materials(next);char failure[512]{};if(!ps_vector_scene_refresh_textures(next.data(),next.size(),failure,sizeof failure))throw std::runtime_error(failure);vector_material_source=std::move(next);cell_materials=std::move(definitions);textures.clear();textures.resize(cell_materials.size());bsl_shell_terrain_thumbs_clear();int selected=material_index(selected_id);vector_material=selected>=0?selected:0;bsl_shell_note("terrain","Texture list refreshed from the project; geometry and collision are unchanged.",0);}
  else if(!strcmp(id,"undo")){vector_pending=false;vector_points.clear();if(vector_authoring->draft().coordinated_undo())bsl_shell_note("terrain","This edit belongs to a group move; use the group history.",1);else vector_authoring->undo();}else if(!strcmp(id,"redo")){vector_pending=false;vector_points.clear();if(vector_authoring->draft().coordinated_redo())bsl_shell_note("terrain","This edit belongs to a group move; use the group history.",1);else vector_authoring->redo();}
  else if(!strcmp(id,"material")){if(!std::isfinite(value)||value<0||value>=double(cell_materials.size())||std::floor(value)!=value)throw std::runtime_error("Invalid vector material");vector_material=int(value);}
  else if(!strcmp(id,"vector.duplicate")){if(!std::isfinite(value)||value<0)throw std::runtime_error("Invalid duplicate offset");auto original=vector_authoring->identity(vector_selected);if(original.empty())throw std::runtime_error("Select a shape first");auto copy=vector_new_shape_id();if(vector_authoring->duplicate(original,copy,value,value)){vector_selected=vector_authoring->token(copy);vector_nodes_enabled=false;vector_node_shape.clear();vector_node_contour.clear();vector_node_id.clear();vector_node_drag={};bsl_shell_note("terrain","Shape duplicated. Undo is available.",0);}}
  else if(!strcmp(id,"vector.delete")){auto selected_id=vector_authoring->identity(vector_selected);if(selected_id.empty())throw std::runtime_error("Select a shape first");if(vector_authoring->erase(selected_id)){vector_selected=0;vector_nodes_enabled=false;vector_node_shape.clear();vector_node_contour.clear();vector_node_id.clear();vector_node_drag={};bsl_shell_note("terrain","Shape deleted. Undo is available.",0);}}
  else if(!strcmp(id,"vector.nodes")){vector_nodes_enabled=value!=0;if(vector_nodes_enabled)vector_affine_enabled=false;vector_node_drag={};vector_affine={};}
  else if(!strcmp(id,"vector.affine")){vector_affine_enabled=value!=0;if(vector_affine_enabled)vector_nodes_enabled=false;vector_node_drag={};vector_affine={};}
  else if(!strcmp(id,"vector.node_insert")){if(vector_node_shape.empty()||vector_node_contour.empty()||vector_node_id.empty())throw std::runtime_error("Select a point first");vector_authoring->insert_node(vector_node_shape,vector_node_contour,vector_node_id);}
  else if(!strcmp(id,"vector.node_delete")){if(vector_node_shape.empty()||vector_node_contour.empty()||vector_node_id.empty())throw std::runtime_error("Select a point first");if(vector_authoring->erase_node(vector_node_shape,vector_node_contour,vector_node_id)){vector_node_shape.clear();vector_node_contour.clear();vector_node_id.clear();}}
  else if(!strcmp(id,"vector.node_curve")){if(vector_node_shape.empty()||vector_node_contour.empty()||vector_node_id.empty())throw std::runtime_error("Select a point first");vector_authoring->set_node_curve(vector_node_shape,vector_node_contour,vector_node_id,value!=0);}
  else if(!strcmp(id,"vector.hole")){if(!std::isfinite(value)||std::floor(value)!=value||value<0||value>3)throw std::runtime_error("Invalid shape operation");vector_hole=value!=0;vector_carve=value==2;vector_union=value==3;if(vector_hole&&vector_template>4)vector_template=1;vector_pending=false;vector_points.clear();}
  else if(!strcmp(id,"vector.default_path_width")){if(!std::isfinite(value)||value<=0)throw std::runtime_error("Path width must be positive");vector_path_width=value;}
  else if(!strcmp(id,"vector.sample_tolerance")){if(!std::isfinite(value)||value<0)throw std::runtime_error("Invalid sample tolerance");vector_sample_tolerance=value;}
  else if(!strcmp(id,"vector.sample_smoothness")){if(!std::isfinite(value)||value<0||value>1)throw std::runtime_error("Invalid sample smoothness");vector_sample_smoothness=value;}
  else if(!strcmp(id,"vector.resimplify")){if(vector_authoring->resimplify_path(vector_authoring->identity(vector_selected),vector_sample_tolerance,vector_sample_smoothness)){vector_node_shape.clear();vector_node_contour.clear();vector_node_id.clear();vector_node_drag={};bsl_shell_note("terrain","Path regenerated from captured samples. Undo restores point edits.",0);}}
  else if(!strcmp(id,"vector.path_width"))vector_authoring->set_path_width(vector_authoring->identity(vector_selected),value);
  else if(!strcmp(id,"vector.line_mode")){if(!std::isfinite(value)||value<0||value>2||std::floor(value)!=value)throw std::runtime_error("Invalid line mode");vector_line_mode=int(value);}
  else if(!strcmp(id,"vector.line_curve")){if(!std::isfinite(value)||value<0||value>1)throw std::runtime_error("Invalid line curvature");vector_line_curve=value;}
  else if(!strcmp(id,"vector.default_fill"))vector_fill=value!=0;
  else if(!strcmp(id,"vector.default_collision"))vector_collision=value!=0;
  else if(!strcmp(id,"vector.default_width")){if(!std::isfinite(value)||value<=0)throw std::runtime_error("Outline width must be positive");vector_width=value;}
  else if(!strcmp(id,"vector.rotation")||!strcmp(id,"vector.scale_x")||!strcmp(id,"vector.scale_y")){auto* shape=vector_selected_shape();if(!shape)throw std::runtime_error("Select a shape first");auto transform=shape->transform;if(!strcmp(id,"vector.rotation"))transform.rotation=value;else if(!strcmp(id,"vector.scale_x"))transform.scale_x=value;else transform.scale_y=value;vector_authoring->set_transform(shape->id,transform.rotation,transform.scale_x,transform.scale_y);}
  else if(!strncmp(id,"vector.group.",13)){if(vector_multi.size()<2)throw std::runtime_error("Select multiple shapes first");auto document=vector_authoring->draft().current();for(auto& shape:document.shapes){int token=vector_authoring->token(shape.id);if(std::find(vector_multi.begin(),vector_multi.end(),token)==vector_multi.end())continue;if(!strcmp(id,"vector.group.fill"))shape.filled=value!=0;else if(!strcmp(id,"vector.group.collision"))shape.collision=value!=0;else if(!strcmp(id,"vector.group.route")){if(!std::isfinite(value)||value<0||value>2||std::floor(value)!=value)throw std::runtime_error("Invalid collision route");shape.route=int(value);}else if(!strcmp(id,"vector.group.z")){if(!std::isfinite(value)||value<0||value>1)throw std::runtime_error("Z-layer must be between 0 and 1");shape.z=value;}else if(!strcmp(id,"vector.group.opacity")){if(!std::isfinite(value)||value<0||value>1)throw std::runtime_error("Opacity must be between 0 and 1");shape.opacity=value;}else if(!strcmp(id,"vector.group.brightness")){if(!ps::authoring::brightness_valid(value))throw std::runtime_error("Invalid brightness");shape.brightness=value;}else if(!strcmp(id,"vector.group.material")){if(!std::isfinite(value)||value<0||value>=double(cell_materials.size())||std::floor(value)!=value)throw std::runtime_error("Invalid material");shape.material=cell_materials[int(value)].id;}else throw std::runtime_error("Unsupported group property");}vector_authoring->replace(std::move(document));}
  else if(!strcmp(id,"vector.fill"))vector_authoring->set_fill(vector_authoring->identity(vector_selected),value!=0);
  else if(!strcmp(id,"vector.route")){if(!std::isfinite(value)||std::floor(value)!=value||value<0||value>2)throw std::runtime_error("Invalid collision route");vector_authoring->set_route(vector_authoring->identity(vector_selected),int(value));}
  else if(!strcmp(id,"vector.z"))vector_authoring->set_z(vector_authoring->identity(vector_selected),value);
  else if(!strcmp(id,"vector.opacity"))vector_authoring->set_opacity(vector_authoring->identity(vector_selected),value);
  else if(!strcmp(id,"vector.brightness")){if(!ps::authoring::brightness_valid(value))throw std::runtime_error("Invalid brightness");vector_authoring->set_brightness(vector_authoring->identity(vector_selected),value);}
  else if(!strcmp(id,"vector.collision"))vector_authoring->set_collision(vector_authoring->identity(vector_selected),value!=0);
  else if(!strcmp(id,"vector.width"))vector_authoring->set_outline_width(vector_authoring->identity(vector_selected),value);
  else if(!strcmp(id,"vector.material")){if(!std::isfinite(value)||value<0||value>=double(cell_materials.size())||std::floor(value)!=value)throw std::runtime_error("Invalid vector material");vector_authoring->set_material(vector_authoring->identity(vector_selected),cell_materials[int(value)].id);}
  else if(!strcmp(id,"vector.sample")){auto selected_id=vector_authoring->identity(vector_selected);for(const auto& shape:vector_authoring->draft().published().shapes)if(shape.id==selected_id){int index=material_index(shape.material);if(index>=0)vector_material=index;break;}}
  else if(!strcmp(id,"vector.template")){if(!std::isfinite(value)||value<0||value>6||std::floor(value)!=value)throw std::runtime_error("Invalid vector template");if(vector_hole&&value>4)throw std::runtime_error("Holes require closed shapes");vector_template=int(value);vector_pending=false;vector_points.clear();}
  else if(!strcmp(id,"vector.finish_polygon")){if(vector_template==4)vector_finish_polygon();}
  else if(!strcmp(id,"vector.finish_path")){if(vector_template==6&&vector_pending)vector_finish_freehand();}
  else if(!strcmp(id,"vector.remove_point")){if(vector_template==4&&!vector_points.empty()){vector_points.pop_back();vector_pending=!vector_points.empty();}}
  else if(!strcmp(id,"finish")||!strcmp(id,"line")){vector_pending=false;vector_points.clear();}
 }catch(const std::exception& e){bsl_shell_note("terrain",e.what(),2);}return;}
 if(!active)return;
 struct RefreshPreview {~RefreshPreview(){if(pending&&preview.valid)update_preview(preview.stroke.u,preview.stroke.v);}} refresh;
 try{
  if(!strcmp(id,"brush")){brush=std::clamp((int)value,8,128);return;}
  if(!strcmp(id,"action")){commit();pending=false;preview.valid=false;shell_paint_action=std::clamp((int)value,0,2);return;}
  if(!strcmp(id,"finish")){commit();return;}
  if(!strcmp(id,"line")){pending=false;preview.valid=false;return;}
  if(!strcmp(id,"material")){assign_material(static_cast<int>(value));return;}
  if(!strncmp(id,"bevel.",6)){if(!std::isfinite(value))throw std::runtime_error("Invalid bevel value");auto b=selected_bevel();
   edit_surface([&]{if(!strcmp(id,"bevel.inherit")){chosen().bevel.reset();return;}
    if(!strcmp(id,"bevel.enabled"))b.enabled=value!=0;else if(!strcmp(id,"bevel.profile"))b.profile=value==1?"round":value==2?"concave":"linear";
    else if(!strcmp(id,"bevel.contact"))b.contact=value==1?"continuous":value==2?"soft_seam":"separate";
    else if(!strcmp(id,"bevel.width"))b.width_m=value;else if(!strcmp(id,"bevel.depth"))b.depth_m=value;else if(!strcmp(id,"bevel.smoothness"))b.smoothness=value;else throw std::runtime_error("Unknown bevel setting");chosen().bevel=b;});return;
  }
  if(!strcmp(id,"curve")){curve=std::clamp(value,0.,1.);return;}
  if(!strcmp(id,"mode_set")){mode=std::clamp(static_cast<int>(value),0,2);return;}
  if(!strcmp(id,"select")){selected=static_cast<int>(value);return;}
  editor_command(id);
 }catch(const std::exception& e){message=e.what();bsl_shell_note("terrain",e.what(),2);}
}
extern "C" bool bsl_shell_terrain_preflight(){
 try{
  if(vector_authoring){if(!vector_authoring->dirty())return true;vector_authoring->saveable();if(ps::vector_terrain::read_document(std::filesystem::u8path(path))!=loaded)throw std::runtime_error("Vector terrain changed externally; save refused");return true;}
  if(!active||!dirty)return true;commit();validate_materials(field.doc);if(read(path)!=loaded)throw std::runtime_error("Terrain changed externally; save refused");return true;
 }catch(const std::exception& e){bsl_shell_note("save",e.what(),2);return false;}
}
extern "C" bool bsl_shell_terrain_save(){
 if(vector_authoring){try{if(!vector_authoring->dirty())return true;auto data=vector_authoring->saveable();ps::vector_terrain::save_document(std::filesystem::u8path(path),loaded,data);loaded.swap(data);vector_authoring->mark_saved();bsl_shell_note("save","Vector terrain saved; previous version retained as backup.",0);return true;}catch(const std::exception& e){bsl_shell_note("save",e.what(),2);return false;}}
 if(!active||!dirty)return true;return save();
}
extern "C" void bsl_shell_terrain_deselect(){if(vector_authoring){vector_multi.clear();vector_selected=0;vector_nodes_enabled=false;vector_node_shape.clear();vector_node_contour.clear();vector_node_id.clear();vector_node_drag={};}}
extern "C" bool bsl_shell_terrain_probe(double x,double y,double* z,int* priority){if(!z||!priority||!vector_authoring)return false;int token=0;return vector_probe(x,y,token,*z,priority); }
extern "C" bool bsl_shell_terrain_pick(double x,double y){
 if(vector_authoring){auto previous=vector_multi;bool picked=vector_pick(x,y);if(!picked){vector_selected=0;vector_multi.clear();}else if(std::find(previous.begin(),previous.end(),vector_selected)!=previous.end())vector_multi=std::move(previous);else vector_multi.assign(1,vector_selected);return picked;}
 if(!active)return false;
 const auto* s=field.sample(x-origin,y-origin);if(!s)return false;selected=s->id;return true;
}
extern "C" int bsl_shell_vector_select_rect(double x1,double y1,double x2,double y2){if(!vector_authoring)return 0;auto world=ps_vector_scene_world();if(!world)return 0;double l=std::min(x1,x2),t=std::min(y1,y2),r=std::max(x1,x2),b=std::max(y1,y2);auto camera=vector_editor_camera();size_t count=0;char error[512]{};if(!ps_vector_scene_projected_query(l,t,r,b,camera.x,camera.y,nullptr,0,&count,error,sizeof error))return 0;std::vector<size_t> indices(count);if(count&&!ps_vector_scene_projected_query(l,t,r,b,camera.x,camera.y,indices.data(),indices.size(),&count,error,sizeof error))return 0;vector_multi.clear();for(auto i:indices){PsVectorShapeInfo info{};if(ps_vector_world_shape(world,i,&info)){int token=vector_authoring->token(info.id);if(token>0)vector_multi.push_back(token);}}vector_selected=vector_multi.empty()?0:vector_multi.back();vector_nodes_enabled=false;return int(vector_multi.size());}
extern "C" bool bsl_shell_vector_selection_replace(const int* tokens,int count){
 try{if(count<0||(count&&!tokens)||(!vector_authoring&&count))return false;std::vector<int> next;std::set<int> seen;next.reserve(size_t(count));for(int i=0;i<count;++i){char identity[1024]{};if(!bsl_shell_terrain_shape_identity(tokens[i],identity,sizeof identity)||!seen.insert(tokens[i]).second)return false;next.push_back(tokens[i]);}vector_multi.swap(next);vector_selected=vector_multi.empty()?0:vector_multi.back();vector_nodes_enabled=false;vector_node_shape.clear();vector_node_contour.clear();vector_node_id.clear();vector_node_drag={};return true;}catch(...){return false;}
}
extern "C" bool bsl_shell_vector_is_selected(int id){return std::find(vector_multi.begin(),vector_multi.end(),id)!=vector_multi.end();}
extern "C" void bsl_shell_terrain_move_cancel(){terrain_move={};vector_move={};vector_node_drag={};vector_affine={};}
extern "C" bool bsl_shell_terrain_move_active(){double a,b,c,d;return terrain_move.active||vector_move.active||vector_node_drag.active||vector_affine.active||bsl_shell_marquee_preview(&a,&b,&c,&d);}
extern "C" int bsl_shell_vector_insert_at(double x,double y){auto* selected=vector_selected_shape();if(!selected)return 0;try{auto shift=vector_projected_offset(*selected);x-=shift.x;y-=shift.y;std::string shape=selected->id,contour,node;if(vector_authoring->insert_nearest(shape,{x,y},contour,node)){vector_nodes_enabled=true;vector_node_shape=shape;vector_node_contour=contour;vector_node_id=node;vector_node_drag={};bsl_shell_note("terrain",vector_authoring->draft().valid()?"Point inserted. Undo is available.":"Invalid contour draft; adjust the point or undo before saving.",vector_authoring->draft().valid()?0:1);return 2;}}catch(const std::exception& e){bsl_shell_note("terrain",e.what(),2);}return 1;}
extern "C" int bsl_shell_vector_remove_at(double x,double y,double radius){auto* selected=vector_selected_shape();if(!selected)return 0;try{if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(radius)||radius<=0)throw std::runtime_error("Invalid point selection");auto shift=vector_projected_offset(*selected);x-=shift.x;y-=shift.y;double best=radius*radius;std::string contour,node,shape=selected->id;for(const auto& c:selected->contours)for(const auto& n:c.nodes){auto p=vector_to_world(selected->transform,n.position);double dx=p.x-x,dy=p.y-y,d=dx*dx+dy*dy;if(d<=best){best=d;contour=c.id;node=n.id;}}if(node.empty())throw std::runtime_error("No point near the cursor");if(vector_authoring->erase_node(shape,contour,node)){vector_nodes_enabled=true;vector_node_shape.clear();vector_node_contour.clear();vector_node_id.clear();vector_node_drag={};bsl_shell_note("terrain","Point removed. Undo is available.",0);return 2;}}catch(const std::exception& e){bsl_shell_note("terrain",e.what(),2);}return 1;}
extern "C" const char* bsl_shell_vector_capture_one(int token){
 static std::string snapshot;snapshot.clear();try{if(!vector_authoring||!vector_authoring->draft().valid()||bsl_shell_terrain_move_active()||bsl_shell_group_drag_active())throw std::runtime_error("Finish gestures and fix terrain before capture");auto id=vector_authoring->identity(token);for(const auto& shape:vector_authoring->draft().current().shapes)if(!id.empty()&&shape.id==id){snapshot=ps::vector_terrain::encode(ps::vector_terrain::Document{{shape}});return snapshot.c_str();}throw std::runtime_error("Terrain member is unavailable");}catch(const std::exception& e){bsl_shell_note("prefab",e.what(),2);return nullptr;}
}
extern "C" const char* bsl_shell_vector_capture(){
 static std::string snapshot;snapshot.clear();
 try{
  if(!vector_authoring||!vector_selected_shape())throw std::runtime_error("Select vector terrain first");
  if(bsl_shell_terrain_move_active()||!vector_authoring->draft().valid())throw std::runtime_error("Finish the gesture and repair terrain errors before capture");
  std::set<std::string> selected;for(int token:vector_multi){auto id=vector_authoring->identity(token);if(id.empty())throw std::runtime_error("A selected terrain shape is unavailable");selected.insert(id);}if(selected.empty())selected.insert(vector_authoring->identity(vector_selected));
  ps::vector_terrain::Document copy;for(const auto& shape:vector_authoring->draft().current().shapes)if(selected.count(shape.id))copy.shapes.push_back(shape);
  if(copy.shapes.size()!=selected.size()||copy.shapes.empty())throw std::runtime_error("Terrain selection changed during capture");
  snapshot=ps::vector_terrain::encode(copy);return snapshot.c_str();
 }catch(const std::exception& e){bsl_shell_note("prefab",e.what(),2);return nullptr;}
}
extern "C" int bsl_shell_vector_selected_id(){return vector_selected_shape()?vector_selected:0;}
extern "C" uint64_t bsl_shell_vector_revision(){return vector_authoring?vector_authoring->revision():0;}
extern "C" bool bsl_shell_vector_knife(int id,uint64_t revision,double x1,double y1,double x2,double y2){try{if(!vector_authoring||id!=vector_selected||!vector_selected_shape()||vector_authoring->revision()!=revision)throw std::runtime_error("Selection changed; knife cancelled");auto shift=vector_projected_offset(*vector_selected_shape());x1-=shift.x;y1-=shift.y;x2-=shift.x;y2-=shift.y;auto shape=vector_authoring->identity(id),copy=vector_new_shape_id();if(vector_authoring->knife(shape,copy,{x1,y1},{x2,y2})){vector_nodes_enabled=false;vector_node_shape.clear();vector_node_contour.clear();vector_node_id.clear();vector_node_drag={};bsl_shell_note("terrain","Shape split. Undo restores the original curves.",0);return true;}}catch(const std::exception& e){bsl_shell_note("terrain",e.what(),2);}return false;}
extern "C" bool bsl_shell_vector_affine_begin(double x,double y,double radius,int grid){vector_affine={};auto shape=vector_selected_shape();if(!vector_affine_enabled||!shape||vector_multi.size()>1)return false;auto shift=vector_projected_offset(*shape);x-=shift.x;y-=shift.y;std::array<ps::vector_terrain::Point,4> frame;if(!vector_shape_frame(*shape,frame)||!vector_quad_valid(frame))return false;for(int i=0;i<4;i++)if(std::hypot(x-frame[i].x,y-frame[i].y)<=radius){vector_affine.active=true;vector_affine.corner=i;vector_affine.grid=std::max(1,grid);vector_affine.revision=vector_authoring->revision();vector_affine.x=x;vector_affine.y=y;vector_affine.frame=frame;vector_affine.id=shape->id;return true;}return false;}
extern "C" int bsl_shell_vector_affine_update(double x,double y,bool held){if(!vector_affine.active)return 0;auto* selected=vector_selected_shape();if(!selected)return 0;auto shift=vector_projected_offset(*selected);x-=shift.x;y-=shift.y;try{if(!vector_authoring||vector_authoring->revision()!=vector_affine.revision)throw std::runtime_error("Shape changed; transform cancelled");auto start=vector_affine.frame[vector_affine.corner];auto snapped=vector_drag_target(start,x-vector_affine.x,y-vector_affine.y,shift,vector_affine.grid);vector_affine.dx=snapped.x-start.x;vector_affine.dy=snapped.y-start.y;if(held)return -1;auto drag=vector_affine;vector_affine={};if(drag.dx==0&&drag.dy==0)return 1;auto target=drag.frame;target[drag.corner].x+=drag.dx;target[drag.corner].y+=drag.dy;if(!vector_quad_valid(target))throw std::runtime_error("Deformation would fold or collapse the frame");auto document=vector_authoring->draft().current();for(auto& shape:document.shapes)if(shape.id==drag.id){auto map=[&](ps::vector_terrain::Point local){auto p=vector_to_world(shape.transform,local);double u,v;if(!vector_quad_uv(drag.frame,p,u,v))throw std::runtime_error("Could not map a shape point into the frame");return vector_to_local(shape.transform,vector_quad_point(target,u,v));};for(auto& contour:shape.contours){for(auto& node:contour.nodes){auto old=node.position,position=map(old),in=map({old.x+node.in.x,old.y+node.in.y}),out=map({old.x+node.out.x,old.y+node.out.y});node.position=position;node.in={in.x-position.x,in.y-position.y};node.out={out.x-position.x,out.y-position.y};}for(auto& sample:contour.samples)sample=map(sample);}shape.frame.clear();for(auto p:target)shape.frame.push_back(vector_to_local(shape.transform,p));break;}if(!vector_authoring->replace(std::move(document)))return 1;bsl_shell_note("terrain","Shape deformed. Undo is available.",0);return 1;}catch(const std::exception& e){vector_affine={};bsl_shell_note("terrain",e.what(),2);return 1;}}
extern "C" bool bsl_shell_vector_node_begin(double x,double y,double radius,int grid){return vector_node_begin(x,y,radius,grid);}
extern "C" int bsl_shell_vector_node_update(double x,double y,bool held){return vector_node_update(x,y,held);}
extern "C" bool bsl_shell_vector_nodes_enabled(){return vector_authoring&&vector_nodes_enabled;}
extern "C" void bsl_shell_terrain_move_begin(double x,double y,int grid){
 if(vector_authoring){vector_move_begin(x,y,grid);return;}
 terrain_move={};if(!active||!field.shape(selected)||!std::isfinite(x)||!std::isfinite(y))return;try{commit();terrain_move.shape=selected;terrain_move.x=x;terrain_move.y=y;terrain_move.grid=std::max(cell::step,grid);auto anchor=std::find_if(field.doc.strokes.begin(),field.doc.strokes.end(),[](const auto& stroke){return stroke.shape==terrain_move.shape&&!stroke.erase;});
 if(anchor==field.doc.strokes.end())return;
 terrain_move.anchor_x=anchor->x-origin;
 terrain_move.anchor_y=anchor->y-origin;
 terrain_move.baseline=field.doc;terrain_move.encoded=cell::encode(field.doc);terrain_move.active=true;}catch(const std::exception& e){terrain_move={};bsl_shell_note("terrain",e.what(),2);}
}
extern "C" int bsl_shell_terrain_move_update(double x,double y,bool held){
 if(vector_authoring)return vector_move_update(x,y,held);
 if(!terrain_move.active)return 0;try{if(!active||!std::isfinite(x)||!std::isfinite(y)||!field.shape(terrain_move.shape))throw std::runtime_error("Terrain changed during drag; move cancelled");double dx=x-terrain_move.x,dy=y-terrain_move.y;if(std::abs(dx)<.5&&std::abs(dy)<.5){terrain_move.dx=terrain_move.dy=0;}
 else{
  terrain_move.dx=terrain_drag_delta(terrain_move.anchor_x,dx,terrain_move.grid);
  terrain_move.dy=terrain_drag_delta(terrain_move.anchor_y,dy,terrain_move.grid);
 }
 terrain_move.moved=terrain_move.dx!=0||terrain_move.dy!=0;if(held)return 0;if(!terrain_move.moved){terrain_move={};return 0;}if(cell::encode(field.doc)!=terrain_move.encoded)throw std::runtime_error("Terrain changed during drag; move cancelled");
  cell::Field next;next.doc=terrain_move.baseline;for(auto& stroke:next.doc.strokes)if(stroke.shape==terrain_move.shape){stroke.x+=terrain_move.dx;stroke.u+=terrain_move.dx;stroke.y+=terrain_move.dy;stroke.v+=terrain_move.dy;}cell::validate(next.doc);next.rebuild();auto history=undo_stack;history.push_back(terrain_move.baseline);if(history.size()>64)history.erase(history.begin());install_document(std::move(next));undo_stack.swap(history);redo_stack.clear();dirty=true;terrain_move={};bsl_shell_note("terrain","Terrain shape moved. Undo is available.",0);return 1;
 }catch(const std::exception& e){terrain_move={};bsl_shell_note("terrain",e.what(),2);return -1;}
}
extern "C" int bsl_shell_terrain_shape_count(){if(vector_authoring)return int(std::min<size_t>(vector_authoring->draft().current().shapes.size(),INT_MAX));return active?static_cast<int>(field.doc.shapes.size()):0;}
extern "C" bool bsl_shell_terrain_shape_info(int index,int* id,char* label,int capacity){
 if(vector_authoring){const auto& shapes=vector_authoring->draft().current().shapes;if(index<0||size_t(index)>=shapes.size()||!id||!label||capacity<1)return false;const auto& shape=shapes[index];*id=vector_authoring->token(shape.id);snprintf(label,size_t(capacity),"%s / %s",shape.name.c_str(),shape.id.c_str());return *id>0;}
 if(!active||index<0||index>=static_cast<int>(field.doc.shapes.size())||!id||!label||capacity<1)return false;const auto& shape=field.doc.shapes[index];const auto* definition=material(shape.material);*id=shape.id;snprintf(label,static_cast<size_t>(capacity),"Shape %d / %s",shape.id,definition?definition->name.c_str():shape.material.c_str());return true;
}
extern "C" bool bsl_shell_terrain_shape_identity(int token,char* identity,int capacity){
 if(!vector_authoring||!identity||capacity<1)return false;const auto id=vector_authoring->identity(token);if(id.empty())return false;const auto& shapes=vector_authoring->draft().current().shapes;if(std::none_of(shapes.begin(),shapes.end(),[&](const auto& shape){return shape.id==id;}))return false;if(id.size()>=size_t(capacity))return false;std::memcpy(identity,id.c_str(),id.size()+1);return true;
}
extern "C" bool bsl_shell_vector_shape_position(int token,double* x,double* y){if(!vector_authoring||!x||!y)return false;auto id=vector_authoring->identity(token);for(const auto& shape:vector_authoring->draft().current().shapes)if(!id.empty()&&shape.id==id){*x=shape.transform.position.x;*y=shape.transform.position.y;return true;}return false;}
extern "C" bool bsl_shell_vector_selection_hit(double x,double y){int token=0;double z=0;return vector_probe(x,y,token,z)&&std::find(vector_multi.begin(),vector_multi.end(),token)!=vector_multi.end();}
extern "C" bool bsl_shell_vector_selection_token(int index,int* token){if(!token||index<0||size_t(index)>=vector_multi.size())return false;*token=vector_multi[size_t(index)];char id[1024]{};return bsl_shell_terrain_shape_identity(*token,id,sizeof id);}
extern "C" int bsl_shell_vector_selection_count(){return vector_multi.size()>size_t(INT_MAX)?INT_MAX:int(vector_multi.size());}
extern "C" bool bsl_shell_vector_selection_identity(int index,char* identity,int capacity){if(index<0||size_t(index)>=vector_multi.size())return false;return bsl_shell_terrain_shape_identity(vector_multi[size_t(index)],identity,capacity);}
extern "C" bool bsl_shell_vector_rename(int id,const char* name){try{if(!vector_authoring||id!=vector_selected||!name)throw std::runtime_error("Select a vector shape first");return vector_authoring->set_name(vector_authoring->identity(id),name);}catch(const std::exception& e){bsl_shell_note("terrain",e.what(),2);return false;}}
extern "C" bool bsl_shell_terrain_select(int id){if(vector_authoring){auto name=vector_authoring->identity(id);for(const auto& shape:vector_authoring->draft().current().shapes)if(shape.id==name){vector_selected=id;vector_multi.assign(1,id);return true;}return false;}if(!active||!field.shape(id))return false;selected=id;return true;}
extern "C" const char* bsl_shell_material_name(int index){
 if((!active&&!vector_authoring)||index<0||index>=int(cell_materials.size()))return "";const auto& m=cell_materials[index];static thread_local std::string label;label=m.texture;if(label.rfind("images/textures/",0)==0)label.erase(0,16);else if(label.rfind("textures/",0)==0)label.erase(0,9);else return m.name.c_str();if(m.name.find('/')==std::string::npos&&!m.name.empty()&&m.name!=label)label+=" ["+m.name+"]";return label.c_str();
}
namespace {std::vector<image_t*> shell_thumbs,shell_retired_thumbs;}
extern "C" void bsl_shell_terrain_thumbs_clear(){shell_retired_thumbs.insert(shell_retired_thumbs.end(),shell_thumbs.begin(),shell_thumbs.end());shell_thumbs.clear();}
extern "C" void* bsl_shell_material_image(int index){
 if((!active&&!vector_authoring)||index<0||index>=(int)textures.size())return nullptr;
 if(shell_thumbs.size()!=textures.size()){bsl_shell_terrain_thumbs_clear();shell_thumbs.resize(textures.size(),nullptr);}
 if(!shell_thumbs[index]){
  if(std::count_if(shell_thumbs.begin(),shell_thumbs.end(),[](auto* p){return p!=nullptr;})>=128){bsl_shell_terrain_thumbs_clear();shell_thumbs.resize(textures.size(),nullptr);}
  try{
   Texture temporary;const Texture* source=&textures[index];if(source->w==0){auto image=cell::load_material_images({cell_materials[index]},[](const std::string& path){auto* resolved=asset_read_path(path.c_str());return resolved?al_fopen(resolved,"rb"):nullptr;});temporary=std::move(image.front());source=&temporary;}
   const auto& t=*source;auto* p=image_create_ex(64,64,IC_DEFAULT);if(!p)return nullptr;
   auto* lock=al_lock_bitmap(IMAGE2BITMAP(p),ALLEGRO_PIXEL_FORMAT_ABGR_8888_LE,ALLEGRO_LOCK_WRITEONLY);if(!lock){image_destroy(p);return nullptr;}
   double factor=64./std::max(t.w,t.h);int w=std::max(1,int(t.w*factor)),h=std::max(1,int(t.h*factor)),ox=(64-w)/2,oy=(64-h)/2;
   for(int y=0;y<64;++y){auto* row=(Pixel*)((char*)lock->data+y*lock->pitch);for(int x=0;x<64;++x)row[x]=(x>=ox&&y>=oy&&x<ox+w&&y<oy+h)?t.pixels[std::min(t.h-1,(y-oy)*t.h/h)*t.w+std::min(t.w-1,(x-ox)*t.w/w)]:Pixel{0,0,0,0};}
   al_unlock_bitmap(IMAGE2BITMAP(p));shell_thumbs[index]=p;
  }catch(const std::exception& e){bsl_shell_note("material",e.what(),1);return nullptr;}

 }return IMAGE2BITMAP(shell_thumbs[index]);
}

extern "C" int bsl_shell_paint_action(void){return shell_paint_action;}

extern "C" void bsl_shell_terrain_thumbs_collect(){for(auto* p:shell_retired_thumbs)if(p)image_destroy(p);shell_retired_thumbs.clear();}

extern "C" bool bsl_shell_terrain_preview_fixture(){
 if(!std::getenv("BSL_SHELL_CHECK")||!active)return false;
 auto old_preview=preview;bool old_pending=pending,old_tool=tool;double old_ax=ax,old_ay=ay,old_curve=curve;int old_brush=brush,old_mode=mode;
 auto document=cell::encode(field.doc);auto counters=bake_stats;
 tool=true;pending=true;ax=-96;ay=-64;mode=0;curve=.5;update_preview(96,-64);
 bsl_shell_terrain_command("curve",.8);bsl_shell_terrain_command("mode_set",1);bsl_shell_terrain_command("brush",16);
 bool okay=preview.valid&&!preview.lines.empty()&&preview.stroke.mode==1&&preview.stroke.size==16&&std::abs(preview.stroke.curve-.8)<.001&&cell::encode(field.doc)==document&&bake_stats.uploads==counters.uploads&&bake_stats.masks==counters.masks;
 bool cancelled=bsl_cell_cancel_line();okay=okay&&cancelled&&!pending&&!preview.valid&&!bsl_cell_cancel_line()&&cell::encode(field.doc)==document;
 preview=std::move(old_preview);pending=old_pending;tool=old_tool;ax=old_ax;ay=old_ay;curve=old_curve;brush=old_brush;mode=old_mode;return okay;
}
