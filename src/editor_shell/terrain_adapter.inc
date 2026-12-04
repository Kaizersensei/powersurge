
static int shell_paint_action=0;
// UI-neutral access to the existing terrain owner/history. Signed: President.
extern "C" void bsl_shell_terrain_snapshot(BslShellState* out){
 out->paint_action=shell_paint_action;out->terrain=active||bool(vector_authoring);out->vector_terrain=bool(vector_authoring);out->terrain_dirty=vector_authoring?vector_authoring->dirty():dirty;
 if(vector_authoring){out->material=vector_material;out->materials=int(cell_materials.size());out->vector_template=vector_template;out->vector_point_count=int(std::min<size_t>(vector_points.size(),INT_MAX));out->vector_pending=vector_pending;out->vector_hole=vector_hole;out->vector_nodes=vector_nodes_enabled;out->vector_invalid=!vector_authoring->draft().valid();out->vector_filled=vector_fill;out->vector_collision=vector_collision;out->vector_outline_width=float(vector_width);out->vector_path_width=float(vector_path_width);out->mode=vector_line_mode;out->curve=float(vector_line_curve);auto id=vector_authoring->identity(vector_selected);for(const auto& shape:vector_authoring->draft().current().shapes)if(shape.id==id){out->selected_shape=vector_selected;if(!out->selection){out->selected_x=float(shape.transform.position.x);out->selected_y=float(shape.transform.position.y);if(shape.id==vector_node_shape)for(const auto& contour:shape.contours)if(contour.id==vector_node_contour)for(const auto& node:contour.nodes)if(node.id==vector_node_id){out->vector_node_selected=true;out->vector_node_curve=node.curve;out->vector_node_can_insert=contour.closed||size_t(&node-contour.nodes.data())+1<contour.nodes.size();out->vector_node_can_delete=contour.nodes.size()>(contour.closed?3u:2u);}if(out->tool==0){out->vector_filled=shape.filled;out->vector_collision=shape.collision;out->vector_outline_width=float(shape.outline_width);out->vector_open=!shape.contours.empty()&&std::all_of(shape.contours.begin(),shape.contours.end(),[](const auto& c){return !c.closed;});if(out->vector_open)out->vector_path_width=float(shape.contours.front().width);out->material=material_index(shape.material);}snprintf(out->definition,sizeof out->definition,"%s",shape.id.c_str());}break;}return;}
 if(!active)return;
 const auto& s=chosen();out->selected_shape=selected;out->preset=s.preset=="round";
 out->mode=mode;out->curve=curve;out->blend=s.blend;out->blend_cells=s.blend_cells;
 out->material=material_index(s.material);out->materials=static_cast<int>(cell_materials.size());
 auto bevel=selected_bevel();out->bevel_override=s.bevel.has_value();out->bevel_enabled=bevel.enabled;out->bevel_profile=bevel.profile=="round"?1:bevel.profile=="concave"?2:0;out->bevel_contact=bevel.contact=="continuous"?1:bevel.contact=="soft_seam"?2:0;out->bevel_width=bevel.width_m;out->bevel_depth=bevel.depth_m;out->bevel_smoothness=bevel.smoothness;

 snprintf(out->message,sizeof out->message,"%s",message.c_str());
}
extern "C" void bsl_shell_terrain_tool(bool enabled){
 if(vector_authoring){tool=enabled;if(enabled){vector_nodes_enabled=false;vector_node_drag={};}else{vector_pending=false;vector_points.clear();}return;}
 if(drag)try{commit();}catch(const std::exception& e){bsl_shell_note("terrain",e.what(),2);return;}tool=enabled&&active;pending=false;preview.valid=false;
}
extern "C" void bsl_shell_terrain_command(const char* id,double value){
 if(vector_authoring){try{
  if(!strcmp(id,"undo")){vector_pending=false;vector_points.clear();vector_authoring->undo();}else if(!strcmp(id,"redo")){vector_pending=false;vector_points.clear();vector_authoring->redo();}
  else if(!strcmp(id,"material")){if(!std::isfinite(value)||value<0||value>=double(cell_materials.size())||std::floor(value)!=value)throw std::runtime_error("Invalid vector material");vector_material=int(value);}
  else if(!strcmp(id,"vector.nodes")){vector_nodes_enabled=value!=0;vector_node_drag={};}
  else if(!strcmp(id,"vector.node_insert")){if(vector_node_shape.empty()||vector_node_contour.empty()||vector_node_id.empty())throw std::runtime_error("Select a point first");vector_authoring->insert_node(vector_node_shape,vector_node_contour,vector_node_id);}
  else if(!strcmp(id,"vector.node_delete")){if(vector_node_shape.empty()||vector_node_contour.empty()||vector_node_id.empty())throw std::runtime_error("Select a point first");if(vector_authoring->erase_node(vector_node_shape,vector_node_contour,vector_node_id)){vector_node_shape.clear();vector_node_contour.clear();vector_node_id.clear();}}
  else if(!strcmp(id,"vector.node_curve")){if(vector_node_shape.empty()||vector_node_contour.empty()||vector_node_id.empty())throw std::runtime_error("Select a point first");vector_authoring->set_node_curve(vector_node_shape,vector_node_contour,vector_node_id,value!=0);}
  else if(!strcmp(id,"vector.hole")){vector_hole=value!=0;if(vector_hole&&vector_template>4)vector_template=1;vector_pending=false;vector_points.clear();}
  else if(!strcmp(id,"vector.default_path_width")){if(!std::isfinite(value)||value<=0)throw std::runtime_error("Path width must be positive");vector_path_width=value;}
  else if(!strcmp(id,"vector.path_width"))vector_authoring->set_path_width(vector_authoring->identity(vector_selected),value);
  else if(!strcmp(id,"vector.line_mode")){if(!std::isfinite(value)||value<0||value>2||std::floor(value)!=value)throw std::runtime_error("Invalid line mode");vector_line_mode=int(value);}
  else if(!strcmp(id,"vector.line_curve")){if(!std::isfinite(value)||value<0||value>1)throw std::runtime_error("Invalid line curvature");vector_line_curve=value;}
  else if(!strcmp(id,"vector.default_fill"))vector_fill=value!=0;
  else if(!strcmp(id,"vector.default_collision"))vector_collision=value!=0;
  else if(!strcmp(id,"vector.default_width")){if(!std::isfinite(value)||value<=0)throw std::runtime_error("Outline width must be positive");vector_width=value;}
  else if(!strcmp(id,"vector.fill"))vector_authoring->set_fill(vector_authoring->identity(vector_selected),value!=0);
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
extern "C" void bsl_shell_terrain_deselect(){if(vector_authoring){vector_selected=0;vector_nodes_enabled=false;vector_node_shape.clear();vector_node_contour.clear();vector_node_id.clear();vector_node_drag={};}}
extern "C" bool bsl_shell_terrain_pick(double x,double y){
 if(vector_authoring){bool picked=vector_pick(x,y);if(!picked)vector_selected=0;return picked;}
 if(!active)return false;
 const auto* s=field.sample(x-origin,y-origin);if(!s)return false;selected=s->id;return true;
}
extern "C" void bsl_shell_terrain_move_cancel(){terrain_move={};vector_move={};vector_node_drag={};}
extern "C" bool bsl_shell_terrain_move_active(){return terrain_move.active||vector_move.active||vector_node_drag.active;}
extern "C" bool bsl_shell_vector_node_begin(double x,double y,double radius,int grid){return vector_node_begin(x,y,radius,grid);}
extern "C" int bsl_shell_vector_node_update(double x,double y,bool held){return vector_node_update(x,y,held);}
extern "C" bool bsl_shell_vector_nodes_enabled(){return vector_authoring&&vector_nodes_enabled;}
extern "C" void bsl_shell_terrain_move_begin(double x,double y,int grid){
 if(vector_authoring){vector_move_begin(x,y,grid);return;}
 terrain_move={};if(!active||!field.shape(selected)||!std::isfinite(x)||!std::isfinite(y))return;try{commit();terrain_move.shape=selected;terrain_move.x=x;terrain_move.y=y;terrain_move.grid=std::max(cell::step,grid);terrain_move.baseline=field.doc;terrain_move.encoded=cell::encode(field.doc);terrain_move.active=true;}catch(const std::exception& e){terrain_move={};bsl_shell_note("terrain",e.what(),2);}
}
extern "C" int bsl_shell_terrain_move_update(double x,double y,bool held){
 if(vector_authoring)return vector_move_update(x,y,held);
 if(!terrain_move.active)return 0;try{if(!active||!std::isfinite(x)||!std::isfinite(y)||!field.shape(terrain_move.shape))throw std::runtime_error("Terrain changed during drag; move cancelled");double dx=x-terrain_move.x,dy=y-terrain_move.y;terrain_move.dx=std::round(dx/terrain_move.grid)*terrain_move.grid;terrain_move.dy=std::round(dy/terrain_move.grid)*terrain_move.grid;terrain_move.moved=terrain_move.dx!=0||terrain_move.dy!=0;if(held)return 0;if(!terrain_move.moved){terrain_move={};return 0;}if(cell::encode(field.doc)!=terrain_move.encoded)throw std::runtime_error("Terrain changed during drag; move cancelled");
  cell::Field next;next.doc=terrain_move.baseline;for(auto& stroke:next.doc.strokes)if(stroke.shape==terrain_move.shape){stroke.x+=terrain_move.dx;stroke.u+=terrain_move.dx;stroke.y+=terrain_move.dy;stroke.v+=terrain_move.dy;}cell::validate(next.doc);next.rebuild();auto history=undo_stack;history.push_back(terrain_move.baseline);if(history.size()>64)history.erase(history.begin());install_document(std::move(next));undo_stack.swap(history);redo_stack.clear();dirty=true;terrain_move={};bsl_shell_note("terrain","Terrain shape moved. Undo is available.",0);return 1;
 }catch(const std::exception& e){terrain_move={};bsl_shell_note("terrain",e.what(),2);return -1;}
}
extern "C" int bsl_shell_terrain_shape_count(){if(vector_authoring)return int(std::min<size_t>(vector_authoring->draft().current().shapes.size(),INT_MAX));return active?static_cast<int>(field.doc.shapes.size()):0;}
extern "C" bool bsl_shell_terrain_shape_info(int index,int* id,char* label,int capacity){
 if(vector_authoring){const auto& shapes=vector_authoring->draft().current().shapes;if(index<0||size_t(index)>=shapes.size()||!id||!label||capacity<1)return false;const auto& shape=shapes[index];*id=vector_authoring->token(shape.id);snprintf(label,size_t(capacity),"%s / %s",shape.name.c_str(),shape.id.c_str());return *id>0;}
 if(!active||index<0||index>=static_cast<int>(field.doc.shapes.size())||!id||!label||capacity<1)return false;const auto& shape=field.doc.shapes[index];const auto* definition=material(shape.material);*id=shape.id;snprintf(label,static_cast<size_t>(capacity),"Shape %d / %s",shape.id,definition?definition->name.c_str():shape.material.c_str());return true;
}
extern "C" bool bsl_shell_terrain_select(int id){if(vector_authoring){auto name=vector_authoring->identity(id);for(const auto& shape:vector_authoring->draft().current().shapes)if(shape.id==name){vector_selected=id;return true;}return false;}if(!active||!field.shape(id))return false;selected=id;return true;}
extern "C" const char* bsl_shell_material_name(int index){return (active||bool(vector_authoring))&&index>=0&&index<(int)cell_materials.size()?cell_materials[index].name.c_str():"";}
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
