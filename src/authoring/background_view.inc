// Transient viewport gestures; release commits one shared-document edit, never a second draft. Signed: President.
struct BackgroundPropertyRequest {
 bgtheme_t* theme;PsBackgroundInfo context;std::string project,composition,source,layer;Json overrides;bool reset=false,rollback=false;
};
std::optional<BackgroundPropertyRequest> background_property_pending;
struct BackgroundDrag {
 BackgroundPropertyRequest request;BgEditorView view;ImVec2 pointer;v2d_t position;Json original,overrides;std::string template_id,template_source;
};
std::optional<BackgroundDrag> background_drag;
bool background_context_matches(bgtheme_t* theme,const PsBackgroundInfo& expected){PsBackgroundInfo now{};return level_background()==theme&&ps_background_info(theme,&now)&&now.token==expected.token&&now.revision==expected.revision&&now.generation==expected.generation;}
BackgroundPropertyRequest background_property_request(const PsBackgroundInfo& info,const std::string& layer,const Json& overrides,bool reset=false){
 if(!workspace||!editing_current())throw std::runtime_error("Background authoring project changed");auto doc=workspace->open(info.composition);return {const_cast<bgtheme_t*>(level_background()),info,workspace->root().u8string(),info.composition,doc->source,layer,overrides,reset};
}
void background_property_tick(){
 if(!background_property_pending)return;auto request=std::move(*background_property_pending);background_property_pending.reset();
 try{if(!workspace||workspace->root().u8string()!=request.project||!editing_current()||!background_context_matches(request.theme,request.context))throw std::runtime_error("Background gesture level/project/revision changed");auto doc=workspace->open(request.composition);if(!request.rollback&&(doc->source!=request.source||doc->external))throw std::runtime_error("Background draft changed during gesture; previous request refused");char reason[512]="";int result=request.reset?ps_background_reset(request.theme,request.layer.c_str(),reason,sizeof reason):ps_background_authored_properties(request.theme,request.layer.c_str(),request.overrides.dump().c_str(),reason,sizeof reason);if(result)throw std::runtime_error(reason);
  // Only a completed/undone shared draft can become the displayed canonical definition.
  auto j=parse(doc->source);auto row=std::find_if(j["layers"].begin(),j["layers"].end(),[&](const Json& row){return row["id"]==request.layer;});if(!request.reset&&!request.rollback&&row!=j["layers"].end()&&row->at("overrides")==request.overrides)background_displayed[request.composition]=j.dump();
 }catch(const std::exception& e){background_preview_message=e.what();bsl_shell_note("background",e.what(),2);}
}
std::string background_selected(const PsBackgroundInfo& info){auto j=parse(workspace->open(info.composition)->source);auto& layers=j["layers"];int at=background_selection[info.composition];return at>=0&&at<int(layers.size())?layers[at]["id"].get<std::string>():std::string{};}
void background_cancel_drag(){
 if(!background_drag)return;auto drag=std::move(*background_drag);background_drag.reset();
 if(workspace&&workspace->root().u8string()==drag.request.project&&background_context_matches(drag.request.theme,drag.request.context)){
  drag.request.overrides=drag.original;drag.request.rollback=true;background_property_pending=std::move(drag.request);background_preview_message="Placement canceled; previous preview restored, shared drafts unchanged.";
 }
}
v2d_t background_native_point(const BgEditorView& view,ImVec2 point){return {(view.window_origin.x+point.x*view.window_factor.x)/view.zoom,(view.window_origin.y+point.y*view.window_factor.y)/view.zoom};}
ImVec2 background_window_point(const BgEditorView& view,float x,float y){return {(x*view.zoom-view.window_origin.x)/view.window_factor.x,(y*view.zoom-view.window_origin.y)/view.window_factor.y};}
void background_begin_drag(const PsBackgroundInfo& info,const BgEditorView& view,ImVec2 point,const std::string& layer){
 if(!background_is_current(info))throw std::runtime_error("Preview current drafts before arranging layers");BgEditorFlags flags{};auto* theme=const_cast<bgtheme_t*>(level_background());if(!background_editor_get_flags(theme,layer.c_str(),&flags)||flags.locked)throw std::runtime_error("Unlock this layer before moving it");auto live=ps::background::inspect(theme,layer);if(live["runtime"].contains("position"))throw std::runtime_error("Reset this layer's runtime override before dragging its authored position");
 auto doc=workspace->open(info.composition);auto j=parse(doc->source);auto row=std::find_if(j["layers"].begin(),j["layers"].end(),[&](const Json& value){return value["id"]==layer;});if(row==j["layers"].end())throw std::runtime_error("Layer no longer exists in draft");auto template_id=row->at("template").get<std::string>();auto definition=workspace->open(template_id);auto position=live["effective"]["position"];background_drag=BackgroundDrag{background_property_request(info,layer,row->at("overrides")),view,point,{position[0].get<float>(),position[1].get<float>()},row->at("overrides"),row->at("overrides"),template_id,definition->source};
}
void background_drag_to(ImVec2 point){
 auto& drag=*background_drag;auto native=background_native_point(drag.view,point),start=background_native_point(drag.view,drag.pointer);auto next=drag.original;if(std::hypot(point.x-drag.pointer.x,point.y-drag.pointer.y)>=3)next["position"]={drag.position.x+native.x-start.x,drag.position.y+native.y-start.y};if(next==drag.overrides)return;drag.overrides=std::move(next);auto request=drag.request;request.overrides=drag.overrides;background_property_pending=std::move(request);
}
void background_finish_drag(){
 if(background_drag->overrides==background_drag->original){background_cancel_drag();return;}
 auto drag=std::move(*background_drag);background_drag.reset();auto doc=workspace->open(drag.request.composition);if(doc->source!=drag.request.source||doc->external||workspace->open(drag.template_id)->source!=drag.template_source)throw std::runtime_error("Draft changed during placement; gesture discarded");auto j=parse(doc->source);for(auto& row:j["layers"])if(row["id"]==drag.request.layer)row["overrides"]=drag.overrides;workspace->finish_edits();workspace->edit(*doc,j.dump(2)+'\n');workspace->finish_edits();drag.request.source=doc->source;drag.request.overrides=drag.overrides;background_property_pending=std::move(drag.request);background_preview_message="Layer moved in shared draft. Save record to keep it.";
}
void background_view_controls(const PsBackgroundInfo& info){
 bool current=background_is_current(info);ImGui::SeparatorText("Viewport (editor only)");if(ImGui::Checkbox("Arrange layers in viewport",&background_arrange)){background_cancel_drag();if(background_arrange&&!current)background_queue();}
 auto id=background_selected(info);BgEditorFlags flags{};auto* theme=const_cast<bgtheme_t*>(level_background());if(!id.empty()&&background_editor_get_flags(theme,id.c_str(),&flags)){
  bool shown=!flags.hidden,changed=ImGui::Checkbox("Eye / shown",&shown);flags.hidden=!shown;ImGui::SameLine();changed|=ImGui::Checkbox("Solo",&flags.solo);ImGui::SameLine();changed|=ImGui::Checkbox("Lock",&flags.locked);if(changed){background_cancel_drag();background_editor_set_flags(theme,id.c_str(),&flags);}
  if(ps::ui::icon_button("Show / unlock all")){background_cancel_drag();background_editor_clear_flags(theme);}ImGui::SameLine();if(ps::ui::icon_button("Reset runtime layer")){background_cancel_drag();background_property_pending=background_property_request(info,id,Json::object(),true);background_preview_message="Runtime reset queued; definitions are unchanged.";}
 }
 ImGui::TextWrapped("Click/drag a layer to position it. Esc/right click cancels; Esc again exits arrangement. Middle drag pans; Ctrl+wheel zooms. Eye/solo/lock affect editing only. Reset removes runtime overrides and restarts this layer's phase.");
}
bool background_view_frame(bool enabled,bool canvas,bool focus,bool navigation,bool& handled){
 auto& io=ImGui::GetIO();BgEditorView view{};PsBackgroundInfo info{};bool active=enabled&&!level_is_readonly()&&background_arrange&&workspace&&editing_current()&&level_background_editor_view(&view)&&ps_background_info(level_background(),&info);
 if(!active||!focus||navigation){background_cancel_drag();return active;}
 auto* theme=const_cast<bgtheme_t*>(level_background());auto point=io.MousePos;
 if(background_drag){auto& d=*background_drag;auto doc=workspace->open(d.request.composition);bool same=background_context_matches(d.request.theme,d.request.context)&&doc->source==d.request.source&&!doc->external&&workspace->open(d.template_id)->source==d.template_source&&view.zoom==d.view.zoom&&view.camera.x==d.view.camera.x&&view.camera.y==d.view.camera.y&&view.size.x==d.view.size.x&&view.size.y==d.view.size.y&&view.window_origin.x==d.view.window_origin.x&&view.window_origin.y==d.view.window_origin.y&&view.window_factor.x==d.view.window_factor.x&&view.window_factor.y==d.view.window_factor.y;
  if(!same){background_cancel_drag();background_preview_message="View or draft changed; placement canceled. Preview again if necessary.";}
 }
 if(!io.WantTextInput&&(ImGui::IsKeyPressed(ImGuiKey_Escape,false)||(canvas&&ImGui::IsMouseClicked(ImGuiMouseButton_Right)))){if(background_drag)background_cancel_drag();else background_arrange=false;handled=true;return true;}
 if(background_drag){background_drag_to(point);if(ImGui::IsMouseReleased(ImGuiMouseButton_Left))background_finish_drag();else if(!ImGui::IsMouseDown(ImGuiMouseButton_Left))background_cancel_drag();}
 else if(canvas&&!io.WantTextInput&&ImGui::IsMouseClicked(ImGuiMouseButton_Left)){
  char id[129]="";if(background_is_current(info)&&background_editor_pick(theme,view.camera,view.size,background_native_point(view,point),id,sizeof id)){auto doc=workspace->open(info.composition);auto j=parse(doc->source);for(int n=0;n<int(j["layers"].size());++n)if(j["layers"][n]["id"]==id)background_selection[info.composition]=n;background_begin_drag(info,view,point,id);}else background_preview_message="No unlocked visible layer here, or preview is stale.";
 }
 if(!io.WantTextInput&&!ImGui::IsAnyItemActive()&&!ImGui::IsPopupOpen("",ImGuiPopupFlags_AnyPopupId)&&io.KeyCtrl){
  bool undo=ImGui::IsKeyPressed(ImGuiKey_Z,false)&&!io.KeyShift,redo=ImGui::IsKeyPressed(ImGuiKey_Y,false)||(io.KeyShift&&ImGui::IsKeyPressed(ImGuiKey_Z,false));
  if(undo||redo){background_cancel_drag();auto doc=workspace->open(info.composition);bool changed=undo?workspace->undo(*doc):workspace->redo(*doc);if(changed)background_queue();handled=true;}
  if(ImGui::IsKeyPressed(ImGuiKey_S,false)){background_cancel_drag();save(*workspace->open(info.composition));handled=true;}
 }
 auto id=background_selected(info);BgEditorRect rect{};if(!id.empty()&&background_editor_rect(theme,id.c_str(),view.camera,view.size,background_native_point(view,point),&rect)){
  auto a=background_window_point(view,rect.x,rect.y),b=background_window_point(view,rect.x+rect.width,rect.y+rect.height);auto* draw=ImGui::GetForegroundDrawList();draw->AddRect(a,b,IM_COL32(255,205,70,255),0.f,ImDrawFlags_None,2.f);draw->AddText(ImVec2(a.x,a.y-ImGui::GetTextLineHeight()),IM_COL32(255,205,70,255),id.c_str());
 }
 return true;
}
