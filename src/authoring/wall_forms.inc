// Shared level document, dedicated Wall Tool surface. No parallel writable draft. Signed: President.
struct WallPreview {std::string root,scene,level,source;unsigned long long revision;Json walls;};
int wall_test_resize_before=0;bool wall_test_thumb_visible=false;
bool wall_snap_enabled=true;
bool wall_window=false,wall_tool_active=false,wall_has_selection=false;
std::string wall_inspected_source;
int wall_selected=0,wall_operation=0,wall_hole_kind=0;std::string wall_status,wall_texture,wall_preferred_texture;std::vector<std::string> wall_images;void wall_remember_texture(const std::string& value){wall_texture=value;wall_preferred_texture=value;}std::optional<WallPreview> wall_pending;std::string wall_displayed;unsigned long long wall_display_revision=0;
bool wall_auto=false;double wall_auto_since=0;
void wall_auto_mark(){wall_pending.reset();if(!wall_auto)wall_auto_since=al_get_time();wall_auto=true;}
std::vector<ALLEGRO_BITMAP*> wall_retired_thumbs;
std::map<std::string,ALLEGRO_BITMAP*> wall_list_thumbs;
void wall_retire_list(){for(auto& item:wall_list_thumbs)if(item.second)wall_retired_thumbs.push_back(item.second);wall_list_thumbs.clear();}
ALLEGRO_BITMAP* wall_list_image(const std::string& name){
 auto existing=wall_list_thumbs.find(name);if(existing!=wall_list_thumbs.end())return existing->second;
 if(wall_list_thumbs.size()>=128)wall_retire_list();ALLEGRO_BITMAP* bitmap=nullptr;
 try{auto path=ps::walls::checked_source(workspace->root(),name);auto* previous=al_get_new_file_interface();al_set_standard_file_interface();auto* raw=al_fopen(path.u8string().c_str(),"rb");al_set_new_file_interface(previous);std::unique_ptr<ALLEGRO_FILE,decltype(&al_fclose)> file(raw,al_fclose);char reason[512]="";std::unique_ptr<image_t,decltype(&image_destroy)> checked(image_try_load_owned_png_file(raw,16*1024*1024,true,reason,sizeof reason),image_destroy);if(!checked)throw std::runtime_error(reason);if(!al_fseek(raw,0,ALLEGRO_SEEK_SET))throw std::runtime_error("Cannot rewind wall image");int flags=al_get_new_bitmap_flags();al_set_new_bitmap_flags(ALLEGRO_VIDEO_BITMAP);bitmap=al_load_bitmap_flags_f(raw,".png",ALLEGRO_NO_PREMULTIPLIED_ALPHA);al_set_new_bitmap_flags(flags);}catch(const std::exception& e){bsl_shell_note("wall assets",e.what(),1);}
 wall_list_thumbs.emplace(name,bitmap);return bitmap;
}
bool wall_image_row(const std::string& name,bool selected){
 ImGui::PushID(name.c_str());auto pos=ImGui::GetCursorScreenPos();float height=std::max(40.f,ImGui::GetTextLineHeight()+8.f);bool clicked=ImGui::Selectable("##wall_image",selected,0,ImVec2(0,height));bool visible=ImGui::IsItemVisible();if(selected)ImGui::SetItemDefaultFocus();auto end=ImGui::GetItemRectMax();if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",name.c_str());
 if(visible){auto* draw=ImGui::GetWindowDrawList();auto* bitmap=wall_list_image(name);float side=height-4.f;if(bitmap){float w=float(al_get_bitmap_width(bitmap)),h=float(al_get_bitmap_height(bitmap)),scale=side/std::max(w,h);ImVec2 a{pos.x+(side-w*scale)*.5f,pos.y+2.f+(side-h*scale)*.5f};draw->AddImage((ImTextureID)(intptr_t)bitmap,a,{a.x+w*scale,a.y+h*scale});}draw->PushClipRect(pos,end,true);draw->AddText({pos.x+side+6.f,pos.y+(height-ImGui::GetTextLineHeight())*.5f},ImGui::GetColorU32(ImGuiCol_Text),name.c_str());draw->PopClipRect();}
 ImGui::PopID();return clicked;
}

ALLEGRO_BITMAP* wall_thumb=nullptr;std::string wall_thumb_source,wall_thumb_root;bool wall_refresh_thumb=false;int wall_draws=0;
void wall_retire_thumb(){if(wall_thumb){wall_retired_thumbs.push_back(wall_thumb);wall_thumb=nullptr;}}
struct WallGesture {std::string root,level,source;BgEditorView view;ImVec2 first,last;int operation,selected,handle,grid;bool snap;ps::walls::Rect original;};std::optional<WallGesture> wall_gesture;
std::string wall_id(){static uint64_t serial=0;return "wall-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+"-"+std::to_string(++serial);}
std::shared_ptr<Document> wall_document(){attach();if(!editing_current())throw std::runtime_error("Wall Tool must edit the mounted level project");auto* level=world_snapshot().levels.by_scene(level_file());if(!level)throw std::runtime_error("Register this level before authoring walls");return workspace->open(level->id);}
Json wall_layout(const Json& level){auto j=level.at("properties").value("walls",Json(nullptr));return j.is_null()?Json{{"version",1},{"instances",Json::array()}}:j;}
void wall_edit(const std::shared_ptr<Document>& d,const Json& layout,const std::string& group={}){ps::walls::decode(layout);auto j=parse(d->source);j["properties"]["walls"]=layout;workspace->edit(*d,j.dump(2)+'\n',group);}
void wall_scan(){wall_images.clear();if(!workspace)return;auto found=ps::assets::pngs(workspace->root(),{"walls","images/walls"});for(auto& name:found)if(ps::walls::source_path(name))wall_images.push_back(std::move(name));if(!wall_preferred_texture.empty()&&std::find(wall_images.begin(),wall_images.end(),wall_preferred_texture)!=wall_images.end())wall_texture=wall_preferred_texture;else if(!wall_images.empty()&&std::find(wall_images.begin(),wall_images.end(),wall_texture)==wall_images.end())wall_texture=wall_images.front();else if(wall_images.empty())wall_texture.clear();wall_refresh_thumb=true;}
std::optional<ps::walls::presets::Snapshot> wall_patch_cache;
ps::walls::presets::Store wall_patch_store(){return ps::walls::presets::Store(workspace->root(),[](const fs::path& path){auto* prev=al_get_new_file_interface();al_set_standard_file_interface();auto* raw=al_fopen(path.u8string().c_str(),"rb");al_set_new_file_interface(prev);std::unique_ptr<ALLEGRO_FILE,decltype(&al_fclose)> file(raw,al_fclose);char error[512]="";std::unique_ptr<image_t,decltype(&image_destroy)> image(image_try_load_owned_png_file(raw,16*1024*1024,true,error,sizeof error),image_destroy);if(!image)throw std::runtime_error(error);return std::make_pair(image_width(image.get()),image_height(image.get()));});}
ps::walls::presets::Snapshot& wall_patch_for(const std::string& source){if(!wall_patch_cache||wall_patch_cache->root!=workspace->root()||wall_patch_cache->source!=source)wall_patch_cache=wall_patch_store().load(source);return *wall_patch_cache;}
Json wall_new(float x,float y,int w=256,int h=192){Json result={{"id",wall_id()},{"name","Wall"},{"source",wall_texture},{"rect",{int(x),int(y),w,h}},{"margins",{8,8,8,8}},{"solid",false},{"route",0},{"z",0},{"brightness_factor",1.0},{"opacity",1.0},{"tile_center",true},{"tile_edges",true},{"openings",Json::array()}};return wall_patch_store().apply(wall_patch_for(wall_texture),result);}
void wall_queue(){wall_auto=false;auto d=wall_document();workspace->verify_source(*d);workspace->validate(*d);auto j=wall_layout(parse(d->source));wall_pending=WallPreview{workspace->root().u8string(),level_file(),d->id,d->source,ps_walls_revision(),j};wall_status="Preview queued; save remains separate.";}
void wall_tick(){
 const auto& preview_source=wall_has_selection&&!wall_inspected_source.empty()?wall_inspected_source:wall_texture;
 if(wall_refresh_thumb||wall_thumb_source!=preview_source){
  wall_refresh_thumb=false;
  wall_retire_thumb();
  wall_thumb_source=preview_source;
  if(workspace&&!preview_source.empty())try{auto file=ps::walls::checked_source(workspace->root(),preview_source);auto* prev=al_get_new_file_interface();al_set_standard_file_interface();auto* raw=al_fopen(file.u8string().c_str(),"rb");al_set_new_file_interface(prev);std::unique_ptr<ALLEGRO_FILE,decltype(&al_fclose)> owned(raw,al_fclose);char reason[512]="";std::unique_ptr<image_t,decltype(&image_destroy)> checked(image_try_load_owned_png_file(raw,16*1024*1024,true,reason,sizeof reason),image_destroy);if(!checked)throw std::runtime_error(reason);al_fseek(raw,0,ALLEGRO_SEEK_SET);int flags=al_get_new_bitmap_flags();al_set_new_bitmap_flags(ALLEGRO_VIDEO_BITMAP);wall_thumb=al_load_bitmap_flags_f(raw,".png",ALLEGRO_NO_PREMULTIPLIED_ALPHA);al_set_new_bitmap_flags(flags);if(!wall_thumb)throw std::runtime_error("Wall thumbnail unavailable");wall_thumb_root=workspace->root().u8string();}catch(const std::exception& e){wall_status=e.what();}}
 if(!bsl_cell_editor_active()){wall_auto=false;wall_pending.reset();return;}
 if(wall_auto&&(!ImGui::IsAnyItemActive()||al_get_time()-wall_auto_since>=.1)){wall_auto=false;try{wall_queue();}catch(const std::exception& e){wall_pending.reset();wall_status=std::string("Draft invalid or changed; previous preview retained: ")+e.what();bsl_shell_note("walls",wall_status.c_str(),1);}}
 if(!wall_pending)return;auto request=std::move(*wall_pending);wall_pending.reset();try{if(!workspace||workspace->root().u8string()!=request.root||!editing_current()||request.scene!=level_file())throw std::runtime_error("Wall preview level/project changed");auto d=workspace->open(request.level);if(d->source!=request.source||d->external)throw std::runtime_error("Wall draft changed after preview request");workspace->verify_source(*d);workspace->validate(*d);ps::walls::preview(request.walls,request.revision,[&]{workspace->verify_source(*d);if(d->source!=request.source)throw std::runtime_error("Wall draft changed during staging");});wall_displayed=request.walls.dump();wall_display_revision=ps_walls_revision();wall_status="Preview applied. Save level record to keep it.";}catch(const std::exception& e){wall_status=e.what();bsl_shell_note("walls",e.what(),2);}}
ImVec2 wall_world(const BgEditorView& v,ImVec2 p){return {(v.window_origin.x+p.x*v.window_factor.x)/v.zoom+v.camera.x-v.size.x*.5f,(v.window_origin.y+p.y*v.window_factor.y)/v.zoom+v.camera.y-v.size.y*.5f};}
ImVec2 wall_screen(const BgEditorView& v,ImVec2 p){return {((p.x-v.camera.x+v.size.x*.5f)*v.zoom-v.window_origin.x)/v.window_factor.x,((p.y-v.camera.y+v.size.y*.5f)*v.zoom-v.window_origin.y)/v.window_factor.y};}
ImVec2 wall_snap(ImVec2 p,int grid){return {std::round(p.x/grid)*grid,std::round(p.y/grid)*grid};}
// Corner/edge handles use a fixed opposite anchor; all changes remain one shared undo edit.
ps::walls::Rect wall_resize_rect(ps::walls::Rect r,int handle,ImVec2 delta,int grid,bool snap,int min_width,int min_height){
 int dx=int(std::lround(snap?std::round(delta.x/grid)*grid:delta.x));int dy=int(std::lround(snap?std::round(delta.y/grid)*grid:delta.y));
 if(dx==0 && dy==0)return r;
 int l=r.x,t=r.y,right=r.x+r.w,bottom=r.y+r.h;
 if(handle==0||handle==3||handle==5)l=std::min(l+dx,right-min_width);
 if(handle==2||handle==4||handle==7)right=std::max(right+dx,l+min_width);
 if(handle==0||handle==1||handle==2)t=std::min(t+dy,bottom-min_height);
 if(handle==5||handle==6||handle==7)bottom=std::max(bottom+dy,t+min_height);
 return {l,t,right-l,bottom-t};
}
// Graphite. Only the displayed front moves. Edits and collisions stay in world space.
ps::walls::Rect wall_display_rect(const BgEditorView& view,const ps::walls::Wall& wall){
 auto r=wall.rect;
 auto shift=ps_vector_scene_depth_offset(wall.depth_step,view.camera.x,view.camera.y);
 r.x+=int(std::lround(shift.x));
 r.y+=int(std::lround(shift.y));
 return r;
}
std::array<ImVec2,8> wall_handle_points(const BgEditorView& view,const ps::walls::Rect& r){auto a=wall_screen(view,{float(r.x),float(r.y)}),b=wall_screen(view,{float(r.x+r.w),float(r.y+r.h)});float x=(a.x+b.x)*.5f,y=(a.y+b.y)*.5f;return {{{a.x,a.y},{x,a.y},{b.x,a.y},{a.x,y},{b.x,y},{a.x,b.y},{x,b.y},{b.x,b.y}}};}
void wall_gesture_finish(){if(!wall_gesture)return;auto gesture=*wall_gesture;wall_gesture.reset();auto d=wall_document();if(workspace->root().u8string()!=gesture.root||d->id!=gesture.level||d->source!=gesture.source)throw std::runtime_error("Wall draft changed during gesture; nothing committed");auto layout=wall_layout(parse(d->source));auto& rows=layout["instances"];int grid=std::max(1,gesture.grid);auto a=wall_world(gesture.view,gesture.first),b=wall_world(gesture.view,gesture.last);
 if(gesture.operation==2&&gesture.selected>=0&&gesture.selected<int(rows.size())){
  const auto shift=ps_vector_scene_depth_offset(rows[gesture.selected].value("depth_step",0),gesture.view.camera.x,gesture.view.camera.y);
  a.x-=float(shift.x);a.y-=float(shift.y);b.x-=float(shift.x);b.y-=float(shift.y);
 }if(gesture.snap){a=wall_snap(a,grid);b=wall_snap(b,grid);}
 if(gesture.operation==1){if(std::abs(a.x-b.x)<16||std::abs(a.y-b.y)<16){wall_status="Drag at least 16 px in both directions.";return;}rows.push_back(wall_new(std::min(a.x,b.x),std::min(a.y,b.y),int(std::abs(b.x-a.x)),int(std::abs(b.y-a.y))));wall_selected=int(rows.size())-1;wall_has_selection=true;wall_inspected_source=wall_texture;wall_operation=0;}
 else if(gesture.selected>=0&&gesture.selected<int(rows.size())){auto& wall=rows[gesture.selected];if(gesture.operation==0){auto raw_a=wall_world(gesture.view,gesture.first),raw_b=wall_world(gesture.view,gesture.last);ImVec2 delta{raw_b.x-raw_a.x,raw_b.y-raw_a.y};if(gesture.snap)delta=wall_snap(delta,grid);if(std::lround(delta.x)==0&&std::lround(delta.y)==0)return;wall["rect"][0]=gesture.original.x+int(std::lround(delta.x));wall["rect"][1]=gesture.original.y+int(std::lround(delta.y));}else if(gesture.operation==3){auto raw_a=wall_world(gesture.view,gesture.first),raw_b=wall_world(gesture.view,gesture.last);auto decoded=ps::walls::decode(layout);auto selected=decoded.walls.at(gesture.selected);auto next=wall_resize_rect(gesture.original,gesture.handle,{raw_b.x-raw_a.x,raw_b.y-raw_a.y},grid,gesture.snap,std::max(16,selected.left+selected.right),std::max(16,selected.top+selected.bottom));if(next.x==gesture.original.x&&next.y==gesture.original.y&&next.w==gesture.original.w&&next.h==gesture.original.h)return;int shift_x=gesture.original.x-next.x,shift_y=gesture.original.y-next.y;if(wall.contains("openings"))for(auto& hole:wall["openings"]){hole["rect"][0]=hole["rect"][0].get<int>()+shift_x;hole["rect"][1]=hole["rect"][1].get<int>()+shift_y;}wall["rect"]={next.x,next.y,next.w,next.h};}else{if(a.x==b.x||a.y==b.y)return;if(!wall.contains("openings"))wall["openings"]=Json::array();wall["openings"].push_back({{"id",wall_id()},{"name",wall_hole_kind?"Window":"Door"},{"kind",wall_hole_kind?"window":"door"},{"rect",{int(std::min(a.x,b.x))-wall["rect"][0].get<int>(),int(std::min(a.y,b.y))-wall["rect"][1].get<int>(),int(std::abs(a.x-b.x)),int(std::abs(a.y-b.y))}}});wall_operation=0;}}
 wall_edit(d,layout);workspace->finish_edits();wall_queue();}
void wall_select_for_pick(int index){
 wall_window=true;
 wall_tool_active=false;
 wall_status.clear();
 wall_has_selection=true;
 wall_selected=index;
 wall_inspected_source.clear();
 wall_operation=0;
 wall_gesture.reset();
}
bool wall_view(bool canvas,bool focus,bool navigation,bool& handled){handled=false;if(!wall_window||ps_hub_open()||!bsl_cell_editor_active()){
  wall_gesture.reset();
  if(!bsl_cell_editor_active())wall_window=wall_tool_active=wall_has_selection=false;
  return false;
 }
 if(!wall_tool_active&&!wall_has_selection)return false;
 auto& io=ImGui::GetIO();if(!focus||navigation||ImGui::IsPopupOpen("",ImGuiPopupFlags_AnyPopupId)){wall_gesture.reset();return wall_tool_active;}if(!io.WantTextInput&&(wall_tool_active||wall_gesture)){if(ImGui::IsKeyPressed(ImGuiKey_Escape,false)||(canvas&&ImGui::IsMouseClicked(ImGuiMouseButton_Right))){if(wall_gesture)wall_gesture.reset();else if(wall_operation)wall_operation=0;else {wall_window=false;wall_tool_active=false;wall_has_selection=false;}handled=true;return true;}if(ImGui::IsKeyPressed(ImGuiKey_F12,false)){wall_window=false;wall_has_selection=false;wall_tool_active=false;return false;}if(io.KeyCtrl&&ImGui::IsKeyPressed(ImGuiKey_S,false)){save(*wall_document());handled=true;}if(io.KeyCtrl&&(ImGui::IsKeyPressed(ImGuiKey_Z,false)||ImGui::IsKeyPressed(ImGuiKey_Y,false))){auto d=wall_document();if(ImGui::IsKeyPressed(ImGuiKey_Z,false))workspace->undo(*d);else workspace->redo(*d);wall_queue();handled=true;}}
 BgEditorView view{};if(!level_background_editor_view(&view))return wall_tool_active;auto d=wall_document();auto layout=wall_layout(parse(d->source));auto decoded=ps::walls::decode(layout);if(wall_selected>=int(decoded.walls.size()))wall_has_selection=false;
 wall_selected=std::clamp(wall_selected,0,std::max(0,int(decoded.walls.size())-1));
 if(wall_tool_active&&canvas&&ImGui::IsMouseClicked(ImGuiMouseButton_Middle)){auto p=wall_world(view,io.MousePos);for(int i=int(decoded.walls.size())-1;i>=0;--i)if(auto r=wall_display_rect(view,decoded.walls[i]);ps::walls::contains(decoded.walls[i],int(std::floor(p.x))-r.x+decoded.walls[i].rect.x,int(std::floor(p.y))-r.y+decoded.walls[i].rect.y)){wall_remember_texture(decoded.walls[i].source);wall_refresh_thumb=true;break;}}
 if(canvas&&ImGui::IsMouseClicked(ImGuiMouseButton_Left)){
  int handle=-1;
  if(wall_has_selection&&wall_operation==0&&!bsl_shell_pick_locked(BSL_PICK_WALL)&&!decoded.walls.empty()){
   auto handles=wall_handle_points(view,wall_display_rect(view,decoded.walls[wall_selected]));
   for(int i=0;i<8;i++){
    if(std::abs(io.MousePos.x-handles[i].x)<=7&&std::abs(io.MousePos.y-handles[i].y)<=7){handle=i;break;}
   }
  }
  // Body clicks use the same overlap ordering as other Pick targets.
  if(!wall_tool_active&&handle<0)return false;
  if(wall_operation==0&&handle<0){
   if(bsl_shell_pick_locked(BSL_PICK_WALL))return true;
   auto p=wall_world(view,io.MousePos);
   int hit=-1;
   for(int i=int(decoded.walls.size())-1;i>=0;--i){
    auto r=wall_display_rect(view,decoded.walls[i]);
    if(p.x>=r.x&&p.y>=r.y&&p.x<r.x+r.w&&p.y<r.y+r.h){hit=i;break;}
   }
   if(hit<0)return true;
   wall_selected=hit;
   wall_has_selection=true;
   wall_inspected_source=decoded.walls[hit].source;
  }
  if(wall_operation==2&&!wall_has_selection){wall_status="Select a wall before drawing an opening.";return true;}
  if(wall_operation==1&&wall_texture.empty()){wall_status="Add a PNG to images/walls/ and refresh assets.";return true;}
  BslShellState state{};bsl_shell_snapshot(&state);
  ps::walls::Rect original{};
  if(wall_has_selection)original=decoded.walls[wall_selected].rect;
  wall_gesture=WallGesture{workspace->root().u8string(),d->id,d->source,view,io.MousePos,io.MousePos,
   handle>=0?3:wall_operation,wall_selected,handle,std::max(1,state.grid),wall_snap_enabled,original};
 }
 auto* draw=ImGui::GetBackgroundDrawList();if(wall_has_selection&&!decoded.walls.empty()){auto w=decoded.walls[wall_selected];if(wall_gesture&&(wall_gesture->operation==0||wall_gesture->operation==3)){auto a=wall_world(view,wall_gesture->first),b=wall_world(view,io.MousePos);ImVec2 delta{b.x-a.x,b.y-a.y};if(wall_gesture->operation==3){w.rect=wall_resize_rect(wall_gesture->original,wall_gesture->handle,delta,wall_gesture->grid,wall_gesture->snap,std::max(16,w.left+w.right),std::max(16,w.top+w.bottom));for(auto& hole:w.holes){hole.rect.x+=wall_gesture->original.x-w.rect.x;hole.rect.y+=wall_gesture->original.y-w.rect.y;}}else {if(wall_gesture->snap)delta=wall_snap(delta,wall_gesture->grid);w.rect.x=wall_gesture->original.x+int(std::lround(delta.x));w.rect.y=wall_gesture->original.y+int(std::lround(delta.y));}}w.rect=wall_display_rect(view,w);auto a=wall_screen(view,{float(w.rect.x),float(w.rect.y)}),b=wall_screen(view,{float(w.rect.x+w.rect.w),float(w.rect.y+w.rect.h)});draw->AddRect(a,b,IM_COL32(255,192,70,255),0.f,2.f,ImDrawFlags_None);if(wall_operation==0)for(auto point:wall_handle_points(view,w.rect)){draw->AddRectFilled({point.x-4,point.y-4},{point.x+4,point.y+4},IM_COL32(255,225,100,255));draw->AddRect({point.x-4,point.y-4},{point.x+4,point.y+4},IM_COL32(30,35,40,255));}for(auto& h:w.holes){auto c=wall_screen(view,{float(w.rect.x+h.rect.x),float(w.rect.y+h.rect.y)}),e=wall_screen(view,{float(w.rect.x+h.rect.x+h.rect.w),float(w.rect.y+h.rect.y+h.rect.h)});draw->AddRect(c,e,IM_COL32(70,210,245,255),0.f,2.f,ImDrawFlags_None);}}
 const bool owns_drag=wall_gesture.has_value();
 if(wall_gesture&&!canvas&&ImGui::IsMouseReleased(ImGuiMouseButton_Left)){wall_gesture.reset();handled=true;return true;}
 if(wall_gesture){if(wall_gesture->view.camera.x!=view.camera.x||wall_gesture->view.camera.y!=view.camera.y||wall_gesture->view.zoom!=view.zoom||wall_gesture->view.window_factor.x!=view.window_factor.x||wall_gesture->view.window_factor.y!=view.window_factor.y){wall_gesture.reset();return true;}wall_gesture->last=io.MousePos;if(wall_gesture->operation==1||wall_gesture->operation==2){auto a=wall_gesture->first,b=io.MousePos;draw->AddRect({std::min(a.x,b.x),std::min(a.y,b.y)},{std::max(a.x,b.x),std::max(a.y,b.y)},IM_COL32(255,225,100,255),0.f,2.f,ImDrawFlags_None);}if(ImGui::IsMouseReleased(ImGuiMouseButton_Left)){wall_gesture_finish();handled=true;}}
 return wall_tool_active||owns_drag;}
struct WallFormId {explicit WallFormId(int i){ImGui::PushID(i);}explicit WallFormId(const char* id){ImGui::PushID(id);}~WallFormId(){ImGui::PopID();}};
void wall_form_shape(const Json& layout){
 ps::walls::require(layout.is_object()&&layout.contains("version")&&layout.contains("instances")&&layout["instances"].is_array(),"Malformed wall layout; use shared level Source data or Undo.");
 auto rectangle=[](const Json& a){ps::walls::require(a.is_array()&&a.size()==4,"Four integer rectangle values required");for(auto& n:a)ps::walls::require(n.is_number_integer()&&n.get<double>()>=-2147483648.&&n.get<double>()<=2147483647.,"Bounded integer required");};
 for(auto& w:layout["instances"]){for(auto* k:{"id","name","source"})ps::walls::require(w.contains(k)&&w[k].is_string(),"Wall text field is malformed");rectangle(w.at("rect"));rectangle(w.at("margins"));for(auto* k:{"solid","foreground","tile_center","tile_edges"})if(w.contains(k))ps::walls::require(w[k].is_boolean(),"Wall flag is malformed");(void)brightness_read(w);if(w.contains("opacity")){ps::walls::require(w["opacity"].is_number(),"Wall opacity must be numeric");double opacity=w["opacity"].get<double>();ps::walls::require(std::isfinite(opacity)&&opacity>=0&&opacity<=1,"Wall opacity must be between 0 and 1");}if(w.contains("route"))ps::walls::require(w["route"].is_number_integer()&&w["route"].get<double>()>=-2147483648.&&w["route"].get<double>()<=2147483647.,"Wall integer malformed");if(w.contains("z"))ps::walls::require(w["z"].is_number(),"Wall Z malformed");if(w.contains("cells")){ps::walls::require(w["cells"].is_array()&&w["cells"].size()==9,"Nine source cells required");for(auto& c:w["cells"])rectangle(c);}if(w.contains("openings")){ps::walls::require(w["openings"].is_array(),"Openings array required");for(auto& h:w["openings"]){for(auto* k:{"id","name","kind"})ps::walls::require(h.contains(k)&&h[k].is_string(),"Opening text field malformed");rectangle(h.at("rect"));}}}
}
void wall_maintain(){if(!workspace)return;if(!ImGui::IsAnyItemActive())workspace->finish_edits();auto now=ImGui::GetTime();if(now-last_poll>.75){last_poll=now;workspace->poll();workspace->checkpoint();}}
void wall_field_label(const char* label){float width=ImGui::GetContentRegionAvail().x;ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+std::max(1.f,width*.48f));ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(label);ImGui::PopTextWrapPos();ImGui::SameLine();ImGui::SetNextItemWidth(std::max(1.f,std::min(width*.5f,ImGui::GetContentRegionAvail().x)));}
// Pick owns the selection. Only an explicit tool request owns canvas operations. Signed: President.
void wall_canvas_controls(){
 if(!wall_tool_active||ps_hub_open()||!bsl_cell_editor_active())return;
 ImGui::Checkbox("Snap to grid",&wall_snap_enabled);
 const char* operations[]={"Select / move","Draw rectangle","Draw opening"};
 wall_field_label("Canvas tool");
 if(ps::ui::combo("##wall_canvas_tool",&wall_operation,operations,3))wall_gesture.reset();
 if(wall_operation==1){
  ImGui::TextUnformatted("New wall texture");
 if(auto* next_preview=wall_texture.empty()?nullptr:wall_list_image(wall_texture)){float side=std::min(48.f,ImGui::GetContentRegionAvail().x*.25f),tw=float(al_get_bitmap_width(next_preview)),th=float(al_get_bitmap_height(next_preview)),factor=side/std::max(tw,th);ImGui::Image((ImTextureID)(intptr_t)next_preview,ImVec2(tw*factor,th*factor));ImGui::SameLine();}
 ImGui::SetNextItemWidth(-1);if(ImGui::BeginCombo("##new_wall_texture",wall_texture.empty()?"Add PNGs to images/walls/":wall_texture.c_str())){for(auto& name:wall_images)if(wall_image_row(name,name==wall_texture)){wall_remember_texture(name);wall_refresh_thumb=true;}ImGui::EndCombo();}else{int at=int(std::find(wall_images.begin(),wall_images.end(),wall_texture)-wall_images.begin());if(ps::ui::wheel_selection(at,int(wall_images.size()))){wall_remember_texture(wall_images[at]);wall_refresh_thumb=true;}}
  ImGui::TextWrapped("Drag to draw a wall. Release to place it.");
 }else if(wall_operation==2){
  const char* kinds[]={"Door","Window"};
  wall_field_label("Opening kind");
  ps::ui::combo("##wall_opening_kind",&wall_hole_kind,kinds,2);
  ImGui::TextWrapped("Drag inside the selected wall to cut an opening.");
 }else ImGui::TextWrapped("Drag a wall to move it. Drag a handle to resize.");
 if(!wall_status.empty())ImGui::TextWrapped("%s",wall_status.c_str());
 ImGui::Separator();
 if(ps::ui::icon_button("Back to Pick"))ps_hub_wall_toggle();
}
void wall_form(){if(!wall_window||!wall_has_selection||ps_hub_open())return;if(!bsl_cell_editor_active()){wall_window=wall_tool_active=wall_has_selection=false;wall_gesture.reset();return;}ImGui::TextUnformatted("Wall");++wall_draws;
 guarded([&]{auto d=wall_document();auto j=parse(d->source);auto layout=wall_layout(j),before=layout;wall_form_shape(layout);auto& rows=layout["instances"];ImGui::TextWrapped("%s%s | rectangles | collision optional",j.value("name",d->id).c_str(),d->dirty()?" *":"");
 if(d->recovery&&ps::ui::icon_button("Recover shared draft")){workspace->recover(*d);wall_auto_mark();}if(d->external)ImGui::TextWrapped("External edit detected: resolve the shared level record in Database before preview/save.");
 if(!wall_display_revision){
  wall_display_revision=ps_walls_revision();
  wall_displayed=ps::walls::loaded_document();
  if(!wall_tool_active)wall_status.clear();
 }
 bool current=wall_display_revision==ps_walls_revision()&&wall_displayed==before.dump();ImGui::TextDisabled("%s",current?"Preview current":"Draft differs from preview");if(!wall_tool_active&&!wall_status.empty())ImGui::TextWrapped("%s",wall_status.c_str());
 const char* kinds[]={"Door","Window"};
 if(rows.empty()||wall_selected>=int(rows.size())){wall_has_selection=false;if(layout!=before){wall_edit(d,layout);wall_auto_mark();}return;}
 auto& w=rows[wall_selected];WallFormId wall_level_scope(d->id.c_str());auto wall_identity=w.at("id").get<std::string>();WallFormId wall_identity_scope(wall_identity.c_str());std::string name=w.value("name","");wall_field_label("Name");if(input("##wall_name",name))w["name"]=name;int bounds[4];for(int i=0;i<4;i++)bounds[i]=w["rect"][i].get<int>();ImGui::TextUnformatted("Position / size in pixels (world origin4096,4096)");wall_field_label("Position");if(ImGui::InputInt2("##wall_position",bounds)) {w["rect"][0]=bounds[0];w["rect"][1]=bounds[1];}wall_field_label("Size");if(ImGui::InputInt2("##wall_size",bounds+2)){w["rect"][2]=bounds[2];w["rect"][3]=bounds[3];}
 auto source=w.value("source","");wall_inspected_source=source;wall_field_label("Texture");if(ImGui::BeginCombo("##wall_texture",source.c_str())){for(auto& image:wall_images)if(wall_image_row(image,source==image)){w["source"]=image;wall_refresh_thumb=true;}ImGui::EndCombo();}else{int at=int(std::find(wall_images.begin(),wall_images.end(),source)-wall_images.begin());if(ps::ui::wheel_selection(at,int(wall_images.size()))){w["source"]=wall_images[at];wall_refresh_thumb=true;}}
 
 if(ps::ui::icon_button("Save patch for texture")){if(ps_lab_active()&&!ps_lab_retain_project(workspace->root().u8string().c_str(),"Saved wall patch retained"))throw std::runtime_error("Cannot retain project for patch save");auto& snapshot=wall_patch_for(w.value("source",std::string{}));snapshot=wall_patch_store().save(snapshot,w);wall_status="Patch saved for this texture; existing walls remain unchanged.";}ImGui::SameLine();if(ps::ui::icon_button("Apply saved patch")){auto& snapshot=wall_patch_for(w.value("source",std::string{}));if(!snapshot.exists)wall_status="No saved patch for this texture.";else{w=wall_patch_store().apply(snapshot,w);wall_status="Patch applied to selected wall; save the level to keep it.";}}if(ps::ui::icon_button("Reload patch settings")){wall_patch_cache.reset();wall_patch_for(w.value("source",std::string{}));wall_status="Patch settings reloaded from disk.";}
 if(ImGui::CollapsingHeader("Nine source cells",ImGuiTreeNodeFlags_DefaultOpen)){
 int margins[4];for(int i=0;i<4;i++)margins[i]=w["margins"][i].get<int>();wall_field_label("L / T / R / B");if(ImGui::InputInt4("##wall_margins",margins))for(int i=0;i<4;i++)w["margins"][i]=margins[i];ImGui::TextWrapped("Edge distances define the source cells and frame thickness.");
 if(w.contains("cells")){ImGui::TextWrapped("This wall uses older independent source cells.");if(ps::ui::icon_button("Use edge slicing"))w.erase("cells");}

 wall_test_thumb_visible=wall_thumb&&wall_thumb_source==w.value("source","");if(wall_test_thumb_visible){float width=float(al_get_bitmap_width(wall_thumb)),height=float(al_get_bitmap_height(wall_thumb));float scale=std::min(3.f,std::max(.01f,ImGui::GetContentRegionAvail().x/width));auto origin=ImGui::GetCursorScreenPos();ImGui::Image((ImTextureID)(intptr_t)wall_thumb,ImVec2(width*scale,height*scale));auto* draw=ImGui::GetWindowDrawList();if(w.contains("cells")){for(auto& c:w["cells"]){ImVec2 a{origin.x+c[0].get<int>()*scale,origin.y+c[1].get<int>()*scale};draw->AddRect(a,{a.x+c[2].get<int>()*scale,a.y+c[3].get<int>()*scale},IM_COL32(255,200,60,230));}}else{for(float x:{float(margins[0]),width-margins[2]})draw->AddLine({origin.x+x*scale,origin.y},{origin.x+x*scale,origin.y+height*scale},IM_COL32(255,200,60,255));for(float y:{float(margins[1]),height-margins[3]})draw->AddLine({origin.x,origin.y+y*scale},{origin.x+width*scale,origin.y+y*scale},IM_COL32(255,200,60,255));}}}
 for(auto pair:{std::pair<const char*,const char*>{"Tile center","tile_center"},{"Tile edges","tile_edges"},{"Solid collision (optional)","solid"}}){bool value=w.value(pair.second,pair.second==std::string("tile_center")||pair.second==std::string("tile_edges"));if(ImGui::Checkbox(pair.first,&value))w[pair.second]=value;}
 bool extrude=w.value("depth_enabled",w.contains("depth_pixels")||w.contains("depth_steps"));
 if(ImGui::Checkbox("Project depth",&extrude))w["depth_enabled"]=extrude;
 if(ImGui::IsItemHovered())ImGui::SetTooltip("Visual only. Uses the level angle and parallax. Solid walls keep their original collision footprint.");
 if(extrude){
  int unit=w.contains("depth_pixels")?1:w.contains("depth_steps")?2:0;
  wall_field_label("Thickness");
  if(ImGui::Combo("##wall_units",&unit,"Level\0Pixels\0Steps\0")){
   w.erase("depth_pixels");w.erase("depth_steps");
   if(unit==1)w["depth_pixels"]=32.;
   if(unit==2)w["depth_steps"]=1;
  }
  if(unit==1){
   double px=w.value("depth_pixels",32.);
   wall_field_label("Depth (px)");
   if(ImGui::InputDouble("##wall_px",&px,1,16,"%.1f",ImGuiInputTextFlags_EnterReturnsTrue)&&std::isfinite(px))
    w["depth_pixels"]=std::clamp(px,0.,1024.);
  }else if(unit==2){
   int steps=w.value("depth_steps",1);
   wall_field_label("Depth steps");
   if(ImGui::InputInt("##wall_steps",&steps,1,4,ImGuiInputTextFlags_EnterReturnsTrue))
    w["depth_steps"]=std::clamp(steps,0,32);
  }
  if(unit==2)ImGui::TextDisabled("One step uses the level depth.");
  bool rear=w.value("rear_cap",false);
  if(ImGui::Checkbox("Draw rear face",&rear))w["rear_cap"]=rear;
  const double front=w.value("z",0.);
  bool custom=w.contains("wall_z");
  if(ImGui::Checkbox("Set side Z",&custom)){
   if(custom)w["wall_z"]=std::max(0.,front-.01);
   else w.erase("wall_z");
  }
  if(custom){
   double side=w.value("wall_z",std::max(0.,front-.01));
   wall_field_label("Side Z");
   if(ImGui::InputDouble("##wall_side_z",&side,.01,.1,"%.3f",ImGuiInputTextFlags_EnterReturnsTrue)&&std::isfinite(side))
    w["wall_z"]=std::clamp(side,0.,std::max(0.,front-.0005));
   if(side>=front)ImGui::TextDisabled("Sides sort behind the front.");
  }
  int hidden=w.value("hidden_faces",0);
  const char* labels[]={"Front","Top","Left","Right"};
  for(int face=0;face<4;++face){
   if(face%2)ImGui::SameLine();
   bool show=!(hidden&(1<<face));
   if(ImGui::Checkbox(labels[face],&show))w["hidden_faces"]=(hidden^=1<<face);
  }
 }
 int depth_step=w.value("depth_step",0);wall_field_label("Layer step");if(ImGui::InputInt("##wall_depth",&depth_step,1,4,ImGuiInputTextFlags_EnterReturnsTrue))w["depth_step"]=depth_step;if(ImGui::IsItemHovered())ImGui::SetTooltip("Higher steps move farther behind within this Z layer. Collision stays at the authored position.");
 double brightness=brightness_read(w);wall_field_label("Brightness");if(ImGui::InputDouble("##wall_brightness",&brightness,.05,.25,"%.2f",ImGuiInputTextFlags_EnterReturnsTrue)&&brightness_valid(brightness))brightness_write(w,brightness);double opacity=w.value("opacity",1.0);wall_field_label("Opacity");if(ImGui::InputDouble("##wall_opacity",&opacity,.05,.25,"%.2f",ImGuiInputTextFlags_EnterReturnsTrue)){if(std::isfinite(opacity)&&opacity>=0&&opacity<=1)w["opacity"]=opacity;else wall_status="Opacity must be between 0 and 1.";}double z=w.value("z",0.);wall_field_label("Z-layer");if(ImGui::IsItemHovered())ImGui::SetTooltip("Simulates depth through layer sorting. Default value for actors is 0.5. When different level elements occupy the same Z-layer, priorities are: Actor > Terrain > Decoration.");if(ImGui::InputDouble("##wall_z",&z,0.01,0.1,"%.2f",ImGuiInputTextFlags_EnterReturnsTrue)){if(std::isfinite(z)&&z>=0&&z<=1)w["z"]=z;else wall_status="Z-layer must be between 0 and 1.";}
 if(!w.contains("openings"))w["openings"]=Json::array();if(ImGui::CollapsingHeader("Doors / windows",ImGuiTreeNodeFlags_DefaultOpen)){auto& holes=w["openings"];int remove=-1;for(int i=0;i<int(holes.size());i++){WallFormId scope(i);auto& h=holes[i];std::string n=h.value("name","");wall_field_label("Opening name");if(input("##opening_name",n))h["name"]=n;int kind=h.value("kind","")=="window"?1:0;wall_field_label("Kind");if(ps::ui::combo("##opening_kind",&kind,kinds,2))h["kind"]=kinds[kind]==std::string("Door")?"door":"window";int a[4];for(int k=0;k<4;k++)a[k]=h["rect"][k].get<int>();wall_field_label("Local X/Y/W/H");if(ImGui::InputInt4("##opening_rect",a))for(int k=0;k<4;k++)h["rect"][k]=a[k];if(ps::ui::icon_button("Remove opening"))remove=i;}if(remove>=0)holes.erase(holes.begin()+remove);ImGui::BeginDisabled(holes.size()>=16);if(ps::ui::icon_button("Add opening")){int width=std::max(1,std::min(32,bounds[2])),height=std::max(1,std::min(64,bounds[3]));holes.push_back({{"id",wall_id()},{"name","Door"},{"kind","door"},{"rect",{0,std::max(0,bounds[3]-height),width,height}}});}ImGui::EndDisabled();}
 if(ps::ui::icon_button("Duplicate wall")){auto copy=w;copy["id"]=wall_id();copy["name"]=w.value("name","")+" copy";copy["rect"][0]=w["rect"][0].get<int>()+32;rows.push_back(copy);wall_selected=int(rows.size())-1;}ImGui::SameLine();if(ps::ui::icon_button("Delete wall")){rows.erase(rows.begin()+wall_selected);wall_has_selection=false;}
 if(layout!=before){auto updated=parse(d->source);updated["properties"]["walls"]=layout;workspace->edit(*d,updated.dump(2)+'\n',"walls/"+std::to_string(ImGui::GetActiveID()));wall_auto_mark();}if(!d->error.empty())ImGui::TextWrapped("%s",d->error.c_str());
 });if(!message.empty())ImGui::TextWrapped("%s",message.c_str());}
