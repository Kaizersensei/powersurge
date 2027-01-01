#include "../ui/icons.hpp"
#include "../labs/lab.h"
#include "../labs/portable.h"

// Shared native editor UI. Existing terrain/level providers own all writable content. Signed: President.
#include "shell.h"
#include "../vector_terrain/frame_metrics.h"
#include "../ui/widgets.hpp"
#include "../authoring/hub.h"
#include "../authoring/world_records.hpp"
#include "../vector_terrain/geometry.hpp"
#include "../authoring/project.h"
#include "../lighting/study.h"
#include "../bor/actor_debug.h"
#include "../bor/actor_operations.h"
#include "../foundation/gameplay_check.h"
#include "../foundation/progress_save_check.h"
#include "../foundation/bor_health_effects_check.h"
#include "../foundation/host_fault_debug.h"
extern "C" void ps_hub_native_close();
extern "C" void ps_hub_wall_maintain();
extern "C" void bsl_host_authoring_pause(bool);
#include "imgui.h"
#include "imgui_internal.h"
#include "backends/imgui_impl_allegro5.h"
extern "C" {
#include "../core/asset.h"
#include "../core/video.h"
#include "../core/image.h"
#include "../core/sprite.h"
#include "../core/animation.h"
#include "../scenes/level.h"
#include "../cell_terrain/native.h"
int bsl_cell_selection_check(char*,unsigned);
#include "../util/v2d.h"
}
#include <allegro5/allegro.h>
#include <allegro5/allegro_image.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <stdexcept>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace {
struct Command {std::string id;double value;uint64_t target;BslShellDrop drop{};};
uint64_t command_target=0;BslShellDrop command_drop{};bool command_has_drop=false;
struct Message {std::string category,text;int severity,count=1;double time;};
struct Region {float x,y,w,h;bool hit(float a,float b)const{return a>=x&&b>=y&&a<x+w&&b<y+h;}};
std::deque<Command> commands, priority_commands;std::deque<Message> log;
std::map<std::string,std::string> statuses,baselines;
std::vector<Region> regions;
bool test_injecting=false;
bool frame_open=false;
bool ready=false,visible=false,scene_level=false,editing=false,was_editing=false,blocked=false,keyboard=false,handled=false;
bool drawer=true,user_hidden=false,log_open=false,details=false,help=false,modal=false,focus=true,release_block=false,wait_release=false;
bool save_and_resume=false,save_and_reload=false,save_and_menu=false;
int save_transition_result=0; // 0 idle, 1 awaiting save, 2 saved, 3 failed
int last_severity=0;
bool game_ui_capture=false;
bool final_capture=false;
int previous_tool=-1;
int owner[8]={0},tool=0,tab=0,palette_kind=0,severity=0;
float actual_drawer_width=0;
float width=0,height=0,top=0,bottom=0,progress=0,scale=1,slide=.18f,base_size=24,drawer_fraction=.25f,log_fraction=.25f;
bool reduced=false,icon_legend_open=false,scene_tree_open=true,scene_hierarchy_view=true,terrain_guides=false;int icon_legend_draws=0;
char search[128]="",log_search[128]="";
std::string categories_by_palette[3],search_by_palette[3],last_by_palette[3];
float scroll_by_palette[3]={};bool restore_scroll_by_palette[3]={true,true,true},restore_choice_by_palette[3]={true,true,true};int previous_palette=-1;
uint64_t previous_selection=0;int previous_shape=0;
std::string settings_path,last_note="Ready",intent,lab_intent;
bool lab_modal=false,save_and_lab=false;
BslShellState state{};
bool view_keys=false,view_middle=false,view_dragging=false,view_sample=false;
float view_start_x=0,view_start_y=0,view_last_x=0,view_last_y=0;
bool palette_active=false,palette_released=false;
bool pick_locks[BSL_PICK_CATEGORY_COUNT]={};ALLEGRO_BITMAP* pick_lock_chest=nullptr;bool pick_lock_chest_attempted=false;std::string pick_lock_root;
BslShellDrop palette_pending{};
ImVec2 test_palette_row{};bool test_palette_visible=false;
bool view_canvas(float x,float y);


std::string raw_file(const char* name,bool& okay){
 okay=false;if(!name||!*name)return {};
 ALLEGRO_FILE* f=al_fopen(asset_path(name),"rb");if(!f)return {};
 auto n=al_fsize(f);std::string bytes;
 if(n>=0&&n<=16*1024*1024){bytes.resize(size_t(n));okay=al_fread(f,bytes.data(),bytes.size())==bytes.size();}
 al_fclose(f);return bytes;
}
bool hit(float x,float y){for(const auto& r:regions)if(r.hit(x,y))return true;return false;}
bool view_canvas(float x,float y){return x>=0&&y>=top&&x<width&&y<height-bottom&&!hit(x,y);}
bool contains(const char* value,const char* query){
 std::string a=value,b=query;for(auto& c:a)c=char(std::tolower((unsigned char)c));for(auto& c:b)c=char(std::tolower((unsigned char)c));return a.find(b)!=std::string::npos;
}
void submit(const char* id,double value=0){
 auto& queue=(!strncmp(id,"field.",6)||!strncmp(id,"reset.",6))?priority_commands:commands;
 queue.push_back({id,value,state.selection});
}
void performance_panel(){
 if(ImGui::CollapsingHeader("Portable storage")){
  ImGui::TextWrapped("Runtime data   %s",ps_portable_data());
  ImGui::TextWrapped("Editor settings   %s",settings_path.c_str());
  ImGui::TextWrapped("Lab snapshots live in userdata/PowerSurge-labs-v1. Retained runs can contain full content copies and unsaved recovery drafts.");
 }
 if(!ImGui::CollapsingHeader("Frame performance"))return;
 static double rows[5][PS_COLUMNS]{};
 static double refresh=0;
 if(ImGui::Button("Reset frame history")){ps_perf_reset();refresh=0;}
 if(ImGui::GetTime()>=refresh){
  ps_perf_snapshot(rows[0],rows[1],rows[2],rows[3],rows[4]);
  refresh=ImGui::GetTime()+.5;
 }
 const char* labels[]={"Managers","Collection","UI tick","Scene update","Collision rebuild","Render incl flip","Terrain submission","Flip wait","Frame interval","Input to flip","Terrain GPU","Obstacle map","Scripts","BOR","Particles","Ambience","Acoustics","Events","Timers skipped","Mesh uploads","Terrain draws","Vertices","Wall targets","Wall area","Mask reuse","Mask pixels built","Direct wall passes"};
 static_assert(sizeof(labels)/sizeof(*labels)==PS_COLUMNS);
 unsigned late=0,severe=0;
 ps_perf_overruns(&late,&severe);
 ImGui::Text("Intervals above 16.67 ms  %u     Above 33.33 ms  %u",late,severe);
 if(ImGui::Button("Copy frame CSV")){
  std::vector<double> samples(size_t(ps_perf_history(nullptr))*PS_COLUMNS);
  unsigned count=ps_perf_history(samples.data());
  std::string csv="Frame";
  for(auto label:labels){csv+=',';csv+=label;}
  csv+='\n';
  char number[64];
  for(unsigned i=0;i<count;++i){
   csv+=std::to_string(i+1);
   for(int j=0;j<PS_COLUMNS;++j){
    snprintf(number,sizeof number,",%.5f",samples[size_t(i)*PS_COLUMNS+j]);
    csv+=number;
   }
   csv+='\n';
  }
  al_set_clipboard_text(al_get_current_display(),csv.c_str());
 }
 ImGui::Text("powersurge.ini | terrain %s | collision %s",ps_terrain_renderer(),
             ps_collision_baseline()?"bitmap":"cached");
 ImGui::TextWrapped("Last 3600 frames. Times in ms. GPU samples arrive late. Zero GPU samples indicate unavailable timing or idle terrain.");
 if(ImGui::BeginTable("Frame timing",6,ImGuiTableFlags_RowBg|ImGuiTableFlags_ScrollX)){
  for(auto title:{"Stage","Last","Median","P95","P99","Max"})ImGui::TableSetupColumn(title,ImGuiTableColumnFlags_WidthFixed);
  ImGui::TableHeadersRow();
  for(int i=0;i<PS_COLUMNS;++i){
   ImGui::TableNextColumn();ImGui::TextUnformatted(labels[i]);
   for(auto& row:rows){ImGui::TableNextColumn();ImGui::Text(i<PS_TIMES?"%.2f":"%.0f",row[i]);}
  }
  ImGui::EndTable();
 }
}
void note(const char* category,const char* text,int severity){
 if(!text||!*text)return;
 double now=al_get_time();
 if(!log.empty()&&log.back().category==category&&log.back().text==text&&log.back().severity==severity){log.back().count++;log.back().time=now;}
 else {log.push_back({category,std::string(text).substr(0,4096),severity,1,now});while(log.size()>512)log.pop_front();}
 last_note=text;last_severity=severity;
}
float config_number(ALLEGRO_CONFIG* c,const char* key,float fallback){
 return ps::ui::appearance_number(c,key,fallback);
}
void init(){
 auto* display=al_get_current_display();if(!display)return;
 IMGUI_CHECKVERSION();ImGui::CreateContext();auto& io=ImGui::GetIO();
 io.IniFilename=nullptr;io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;io.ConfigInputTrickleEventQueue=false;
 ImGui::StyleColorsDark();auto& style=ImGui::GetStyle();style.WindowRounding=3;style.FrameRounding=3;style.WindowBorderSize=1;
 style.Colors[ImGuiCol_WindowBg]=ImVec4(.065f,.09f,.12f,.98f);style.Colors[ImGuiCol_ChildBg]=style.Colors[ImGuiCol_WindowBg];
 style.Colors[ImGuiCol_Button]=ImVec4(.12f,.25f,.30f,1);style.Colors[ImGuiCol_Header]=ImVec4(.16f,.35f,.40f,1);
 auto* cfg=al_load_config_file(asset_path("editor-ui.ini"));
 const char* font=cfg?al_get_config_value(cfg,"editor","font"):nullptr;
 base_size=std::clamp(config_number(cfg,"font_size",24),16.f,36.f);scale=std::clamp(config_number(cfg,"scale",1),.75f,2.f);slide=std::clamp(config_number(cfg,"slide_seconds",.18f),0.f,.5f);
 reduced=cfg&&al_get_config_value(cfg,"editor","reduced_motion")&&!strcmp(al_get_config_value(cfg,"editor","reduced_motion"),"true");
 if(!font)font="fonts/Roboto-Medium.ttf";
 bool font_ok=false;auto data=raw_file(font,font_ok);
 if(font_ok){void* owned=IM_ALLOC(data.size());memcpy(owned,data.data(),data.size());io.Fonts->AddFontFromMemoryTTF(owned,(int)data.size(),base_size);}
 else io.Fonts->AddFontDefault();
 drawer_fraction=std::clamp(config_number(cfg,"drawer_fraction",.25f),.15f,.25f);
 log_fraction=std::clamp(config_number(cfg,"log_fraction",.25f),.1f,1.f/3);
 style.WindowPadding=ImVec2(config_number(cfg,"padding",10),config_number(cfg,"padding",10));
 style.FramePadding=ImVec2(config_number(cfg,"frame_padding_x",8),config_number(cfg,"frame_padding_y",5));
 for(auto entry:{std::pair<const char*,ImGuiCol>("background",ImGuiCol_WindowBg),{"panel",ImGuiCol_FrameBg},{"accent",ImGuiCol_ButtonActive}}){
  const char* text=cfg?al_get_config_value(cfg,"colors",entry.first):nullptr;float r,g,b,a;
  if(text&&sscanf(text,"%f,%f,%f,%f",&r,&g,&b,&a)==4&&std::isfinite(r)&&std::isfinite(g)&&std::isfinite(b)&&std::isfinite(a))style.Colors[entry.second]=ImVec4(std::clamp(r,0.f,1.f),std::clamp(g,0.f,1.f),std::clamp(b,0.f,1.f),std::clamp(a,0.f,1.f));
 }
 if(cfg)al_destroy_config(cfg);else note("editor","Optional editor-ui.ini is absent; using default appearance.",1);
 if(ps_lab_active())settings_path=ps_lab_preferences();
 else {
  auto directory=std::filesystem::u8path(ps_portable_data())/"editor-shell";
  std::filesystem::create_directories(directory);
  settings_path=(directory/"preferences.ini").u8string();
 }
 auto* previous_files=al_get_new_file_interface();al_set_standard_file_interface();
 auto* prefs=al_load_config_file(settings_path.c_str());al_set_new_file_interface(previous_files);
 if(prefs){PsPrefabPalettePrefs remembered{};remembered.snap=true;auto copy_pref=[&](char* dst,size_t cap,const char* key){if(auto* v=al_get_config_value(prefs,"prefab_palette",key))snprintf(dst,cap,"%s",v);};copy_pref(remembered.project,sizeof remembered.project,"project");copy_pref(remembered.category,sizeof remembered.category,"category");copy_pref(remembered.filter,sizeof remembered.filter,"filter");copy_pref(remembered.last,sizeof remembered.last,"last");if(auto* v=al_get_config_value(prefs,"prefab_palette","scroll")){char* end=nullptr;float parsed=strtof(v,&end);if(end!=v&&!*end&&std::isfinite(parsed))remembered.scroll=parsed;}if(auto* v=al_get_config_value(prefs,"prefab_palette","snap"))remembered.snap=strcmp(v,"false")!=0;ps_hub_prefab_preferences_restore(&remembered);ps_hub_background_picker_restore(al_get_config_value(prefs,"palette","background_source"),al_get_config_value(prefs,"palette","background_filter"));if(auto* v=al_get_config_value(prefs,"palette","wall_texture"))ps_hub_wall_preference_restore(v);scale=std::clamp(config_number(prefs,"scale",scale),.75f,2.f);auto* d=al_get_config_value(prefs,"editor","drawer");if(d)drawer=strcmp(d,"hidden")!=0;user_hidden=!drawer;auto* motion=al_get_config_value(prefs,"editor","reduced_motion");if(motion)reduced=!strcmp(motion,"true");for(int i=0;i<3;i++){char key[32];snprintf(key,sizeof key,"category%d",i);if(auto* v=al_get_config_value(prefs,"palette",key))categories_by_palette[i]=std::string(v).substr(0,512);snprintf(key,sizeof key,"search%d",i);if(auto* v=al_get_config_value(prefs,"palette",key))search_by_palette[i]=std::string(v).substr(0,sizeof search-1);snprintf(key,sizeof key,"choice%d",i);if(auto* v=al_get_config_value(prefs,"palette",key))last_by_palette[i]=std::string(v).substr(0,1024);snprintf(key,sizeof key,"scroll%d",i);if(auto* v=al_get_config_value(prefs,"palette",key)){char* end=nullptr;float parsed=strtof(v,&end);if(end!=v&&!*end&&std::isfinite(parsed))scroll_by_palette[i]=std::clamp(parsed,0.f,10000000.f);}}al_destroy_config(prefs);}
 if(std::getenv("BSL_SHELL_CHECK")&&std::getenv("BSL_SHELL_SCALE"))scale=std::clamp(float(atof(std::getenv("BSL_SHELL_SCALE"))),.75f,2.f);
 if(!ImGui_ImplAllegro5_Init(display)){ImGui::DestroyContext();return;}
 ready=true;note("editor","Native editor shell ready.",0);ps_ui_init();
}
bool command_button(const char* label,const char* command,double value=0,bool enabled=true){
 auto icon_key=std::string("command.")+command;float icon_width=ps::ui::icon_space(icon_key.c_str());
 float available=std::max(1.f,ImGui::GetContentRegionAvail().x-2*ImGui::GetStyle().FramePadding.x-icon_width);
 std::istringstream words(label);std::string word,line,wrapped;
 while(words>>word){auto next=line.empty()?word:line+" "+word;if(!line.empty()&&ImGui::CalcTextSize(next.c_str()).x>available){wrapped+=line+"\\n";line=word;}else line=next;}
 wrapped+=line;auto caption=wrapped+"###command";ImGui::PushID(command);ImGui::BeginDisabled(!enabled);
 bool pressed=ps::ui::icon_button(caption.c_str(),ImVec2(std::min(ImGui::GetContentRegionAvail().x,ImGui::CalcTextSize(wrapped.c_str()).x+icon_width+2*ImGui::GetStyle().FramePadding.x),0),icon_key.c_str());
 if(pressed)submit(command,value);
 ImGui::EndDisabled();if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))ImGui::SetTooltip("%s",label);ImGui::PopID();return pressed;
}
void tool_button(const char* label,int value){
 bool highlighted=state.tool==value&&tab!=2&&!ps_hub_wall_open(); if(highlighted)ImGui::PushStyleColor(ImGuiCol_Button,value==0?ImVec4(.28f,.58f,.78f,1.f):ImVec4(.18f,.72f,.68f,1.f));
 ImGui::BeginDisabled(value==1&&!state.terrain);
 if(ps::ui::icon_button(label)){ps_hub_wall_detach();submit("tool",value);tool=value;tab=value==0?1:0;if(!user_hidden)drawer=true;if(value==1)palette_kind=2;else if(value==4)palette_kind=1;else palette_kind=0;}
 ImGui::EndDisabled();if(value==1&&!state.terrain&&ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))ImGui::SetTooltip("This level has no cell terrain attachment. Configure one through level properties.");
 if(highlighted)ImGui::PopStyleColor();
}
void want_depart(const char* target){
 if(!strcmp(target,"mainmenu")&&ps_hub_has_drafts()){note("navigation","Save or resolve database, wall and background drafts before returning to the main menu.",1);return;}
 if(state.terrain_dirty||state.placements_dirty||ps_hub_level_record_dirty()){intent=target;modal=true;}
 else submit(target);
}
void menu_item(const char* label,const char* shortcut,const char* id,double value=0,bool enabled=true){if(ImGui::MenuItem(label,ps::ui::shortcut(id)?ps::ui::shortcut(id):shortcut,false,enabled))submit(id,value);}
void menu(){
 if(!ImGui::BeginMainMenuBar())return;
 top=ImGui::GetWindowHeight();
 if(ImGui::BeginMenu("File")){
  const bool level_edit=editing&&!state.readonly&&!ps_hub_open();
  if(ImGui::MenuItem("New level...",nullptr,false,level_edit))ps_hub_level_files_request(true);
  if(ImGui::MenuItem("Open level...",nullptr,false,level_edit))ps_hub_level_files_request(false);
  menu_item("Save level","Ctrl+S","save",0,!state.readonly);
  menu_item("Refresh Assets",nullptr,"assets.refresh");
  if(ImGui::MenuItem("Reload level...","Ctrl+R"))want_depart("reload");
  if(ImGui::MenuItem("Return to main menu..."))want_depart("mainmenu");
  ImGui::EndMenu();
 }
 if(ImGui::BeginMenu("Database")){
  menu_item("Open database","F10","database");
  if(ImGui::BeginMenu("Jump to category")){for(int i=0;const char* category=ps_hub_category(i);++i)if(ImGui::MenuItem(category))ps_hub_open_category(category);ImGui::EndMenu();}
  ImGui::EndMenu();
 }
 if(ImGui::BeginMenu("Edit")){
  menu_item("Undo","Ctrl+Z","undo");menu_item("Redo","Ctrl+Y","redo");
  menu_item("Deselect",nullptr,"deselect");
  menu_item("Delete selected entity","Delete","delete",0,state.selection_kind==BSL_SELECTION_OBJECT);
  ImGui::EndMenu();
 }
 if(ImGui::BeginMenu("Level")){
  menu_item("Level properties",nullptr,"level");
  if(ImGui::MenuItem("Background layers")){ps_hub_wall_detach();drawer=true;user_hidden=false;tab=2;}
  menu_item("Go to spawn","Home","home");menu_item("Next teleporter","Page Up","door",1);menu_item("Previous teleporter","Page Down","door",-1);
  ImGui::EndMenu();
 }
 if(ImGui::BeginMenu("View")){
  ImGui::MenuItem("Scene tree",nullptr,&scene_tree_open);
  ImGui::MenuItem("Terrain stroke guides",nullptr,&terrain_guides);
  if(ImGui::IsItemHovered())ImGui::SetTooltip("Shows up to 256 strokes of the selected shape. Guides are not editable yet.");
  ImGui::Separator();
  if(ImGui::MenuItem("Right drawer",nullptr,drawer)){drawer=!drawer;user_hidden=!drawer;}
  ImGui::MenuItem("Diagnostic log","F8",&log_open);ImGui::MenuItem("Live diagnostics",nullptr,&details);
  if(ImGui::BeginMenu("Collision overlays")){
   const char* labels[]={"Actor body","Hurtboxes","Hitboxes","Origins","Ledge sensors","Soft contacts"};
   auto mask=bsl_shell_debug_get();for(int i=0;i<6;i++)if(ImGui::MenuItem(labels[i],nullptr,(mask&(1u<<i))!=0))bsl_shell_debug_set(mask^(1u<<i));
   bool solid=bsl_shape_collision_debug_get(false),preview=bsl_shape_collision_debug_get(true);if(ImGui::MenuItem("Shape collision masks",nullptr,solid))bsl_shape_collision_debug_set(false,!solid);if(ImGui::MenuItem("Include non-solid shape preview",nullptr,preview))bsl_shape_collision_debug_set(true,!preview);if(ImGui::IsItemHovered())ImGui::SetTooltip("Orange indicates hypothetical coverage; these shapes do not collide.");
   ImGui::EndMenu();
  }
  if(ImGui::BeginMenu("Interface scale")){for(float n:{.75f,1.f,1.25f,1.5f,2.f}){char text[32];snprintf(text,sizeof text,"%.0f%%",100*n);if(ImGui::MenuItem(text,nullptr,scale==n))scale=n;}ImGui::MenuItem("Reduced motion",nullptr,&reduced);ImGui::EndMenu();}
  ImGui::EndMenu();
 }
 if(ImGui::BeginMenu("Camera")){
  menu_item("Find selection",nullptr,"view.find");menu_item("Focus selection",nullptr,"view.focus");menu_item("Reset editor zoom (100%)",nullptr,"view.reset");
  if(ImGui::BeginMenu("Editor zoom")){float zoom=state.zoom;ImGui::SetNextItemWidth(130*scale);if(ImGui::InputFloat("Zoom factor",&zoom,.1f,1.f,"%.4f",ImGuiInputTextFlags_EnterReturnsTrue))submit("view.set",zoom);for(float preset:{.0625f,.1f,.25f,.5f,1.f,2.f,4.f,8.f}){char label[32];snprintf(label,sizeof label,"%.2f%%",preset*100);menu_item(label,nullptr,"view.set",preset);}ImGui::EndMenu();}
  ImGui::EndMenu();
 }
 if(ImGui::BeginMenu("Test")){
  PsLabTestInfo test{};ps_lab_test_info(&test);ImGui::BeginDisabled(test.pending);if(ImGui::MenuItem("Test saved source...",nullptr,false,!test.active))ps_hub_test_prompt(PS_TEST_LAUNCH);if(ImGui::MenuItem("Reload owned test...",nullptr,false,test.active))ps_hub_test_prompt(PS_TEST_RELOAD);if(ImGui::MenuItem("Stop owned test...",nullptr,false,test.active))ps_hub_test_prompt(PS_TEST_STOP);ImGui::EndDisabled();ImGui::Separator();
  if(ImGui::MenuItem("Actor control course...",nullptr,false,!test.active&&!test.pending)){
   lab_intent="actor-course";lab_modal=true;
  }
  if(ImGui::IsItemHovered())ImGui::SetTooltip("Stand still near both companions. F9 switches control. R resets the course.");
  if(ImGui::MenuItem("Resume gameplay","F12"))submit("resume");
  ImGui::EndMenu();
 }
 if(ImGui::BeginMenu("Help")){ImGui::MenuItem("Editor controls","F1",&help);ImGui::MenuItem("UI icon legend",nullptr,&icon_legend_open);if(ImGui::MenuItem("Reload UI icons"))ps::ui::icons_refresh();ImGui::EndMenu();}
 ImGui::EndMainMenuBar();
}
void editor_field_label(const char* label){float width=ImGui::GetContentRegionAvail().x;ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+std::max(1.f,width*.48f));ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(label);ImGui::PopTextWrapPos();ImGui::SameLine();ImGui::SetNextItemWidth(std::max(1.f,std::min(width*.5f,ImGui::GetContentRegionAvail().x)));}
void z_layer_label(){editor_field_label("Z-layer");if(ImGui::IsItemHovered())ImGui::SetTooltip("Simulates depth through layer sorting. Default value for actors is 0.5. When different level elements occupy the same Z-layer, priorities are: Actor > Terrain > Decoration.");}
ImVec2 material_combo_point{};bool material_preview_drawn=false;int material_preview_rows=0;
void material_picker(bool vector_shape=false,bool defaults=false){
 material_preview_drawn=false;material_preview_rows=0;
 int at=defaults?state.vector_default_material:state.material;float side=ImGui::GetFrameHeight();if(auto* bitmap=(ALLEGRO_BITMAP*)bsl_shell_palette_image(2,at)){ImGui::Image((ImTextureID)(intptr_t)bitmap,ImVec2(side,side));material_preview_drawn=true;ImGui::SameLine();}
 ImGui::SetNextItemWidth(-1);bool open=ImGui::BeginCombo("##material",bsl_shell_palette_name(2,at),ImGuiComboFlags_HeightLarge);
 if(!open){auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();material_combo_point=ImVec2((a.x+b.x)*.5f,(a.y+b.y)*.5f);if(ps::ui::wheel_selection(at,state.materials))submit(vector_shape&&!defaults?"terrain.vector.material":"terrain.material",at);return;}
 static char query[128]="";ImGui::SetNextItemWidth(-1);ImGui::InputTextWithHint("##material_search","Search materials",query,sizeof query);
 for(int i=0;i<state.materials;++i){const char* name=bsl_shell_palette_name(2,i);if(!contains(name,query))continue;ImGui::PushID(i);float thumb=44*scale,gap=thumb+ImGui::GetStyle().ItemSpacing.x,available=std::max(1.f,ImGui::GetContentRegionAvail().x-gap);auto start=ImGui::GetCursorScreenPos();float row=std::max(thumb,ImGui::CalcTextSize(name,nullptr,false,available).y);bool shown=ImGui::IsRectVisible(ImVec2(ImGui::GetContentRegionAvail().x,row));
  if(ImGui::Selectable("##material_option",i==at,0,ImVec2(0,row)))submit(vector_shape&&!defaults?"terrain.vector.material":"terrain.material",i);
  if(shown){auto* draw=ImGui::GetWindowDrawList();if(auto* bitmap=(ALLEGRO_BITMAP*)bsl_shell_palette_image(2,i)){++material_preview_rows;draw->AddImage((ImTextureID)(intptr_t)bitmap,start,ImVec2(start.x+thumb,start.y+thumb));}draw->AddText(ImGui::GetFont(),ImGui::GetFontSize(),ImVec2(start.x+gap,start.y),ImGui::GetColorU32(ImGuiCol_Text),name,nullptr,available);}
  if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",name);ImGui::PopID();
 }
 ImGui::EndCombo();
}
// Tool defaults and gestures live here. Selection properties stay in the drawer. Signed: President.
void vector_creation_options(){
  ImGui::BeginDisabled(state.readonly);
  int operation=!state.vector_hole?0:state.vector_union?3:state.vector_carve?2:1;const char* operations[]={"New shape","Add hole","Carve","Add area"};editor_field_label("Operation");if(ImGui::BeginCombo("##shape_operation",operations[operation])){for(int i=0;i<4;i++){ImGui::BeginDisabled(i>0&&state.selected_shape<=0);if(ImGui::Selectable(operations[i],operation==i))submit("terrain.vector.hole",i);ImGui::EndDisabled();}ImGui::EndCombo();}else if(ps::ui::wheel_selection(operation,state.selected_shape>0?4:1))submit("terrain.vector.hole",operation);if(state.vector_hole){ImGui::TextWrapped("Parent: %s.",*state.definition?state.definition:"Select a parent with Pick");if(state.vector_union)ImGui::TextWrapped("Add an area to the selected shape. This converts affected curves to straight segments; undo restores them. Open or sampled paths are not supported.");else if(state.vector_carve)ImGui::TextWrapped("Carving allows crossing boundaries and converts the target curves to straight segments. Undo restores the original shape. Open or sampled paths cannot be carved.");else ImGui::TextWrapped("The hole must fit inside the selected filled shape; its curves stay editable.");}
  const char* names[]={"Triangle","Rectangle","Ellipse","Circle","Multipoint","Line","Freehand"};editor_field_label("Shape");if(ImGui::BeginCombo("##shape_kind",names[state.vector_template])){for(int i=0;i<7;++i){ImGui::BeginDisabled(state.vector_hole&&i>4);if(ImGui::Selectable(names[i],state.vector_template==i))submit("terrain.vector.template",i);ImGui::EndDisabled();}ImGui::EndCombo();}else{int kind=state.vector_template;if(ps::ui::wheel_selection(kind,state.vector_hole?5:7))submit("terrain.vector.template",kind);}if(!state.vector_hole){
   ImGui::TextUnformatted("New shape material");
   material_picker(true,true);
   bool filled=state.vector_default_fill,collision=state.vector_default_collision;if(state.vector_template<=4&&ImGui::Checkbox("Filled##vector_default",&filled))submit("terrain.vector.default_fill",filled);if(ImGui::Checkbox("Solid collision##vector_default",&collision))submit("terrain.vector.default_collision",collision);if(state.vector_template<=4&&!filled){float outline=state.vector_default_width;editor_field_label("Outline width (px)");if(ImGui::InputFloat("##Outline_width_(px)##vector_default",&outline,1.0f,10.0f,"%.1f",ImGuiInputTextFlags_EnterReturnsTrue)&&outline>0)submit("terrain.vector.default_width",outline);}
   if(state.vector_template==6){float path_width=state.vector_default_path_width;editor_field_label("Stroke width (px)");if(ImGui::InputFloat("##Path_width_(px)##vector_default",&path_width,1.0f,10.0f,"%.1f",ImGuiInputTextFlags_EnterReturnsTrue)&&path_width>0)submit("terrain.vector.default_path_width",path_width);}
   if(state.vector_template==5){const char* modes[]={"Linear","Over","Under"};int mode=state.mode;editor_field_label("Line mode");if(ps::ui::combo("##vector_line_mode",&mode,modes,3))submit("terrain.vector.line_mode",mode);if(mode){float curve=state.curve;editor_field_label("Curvature");if(ImGui::InputFloat("##Curvature##vector_line",&curve,.01f,.1f,"%.2f",ImGuiInputTextFlags_EnterReturnsTrue)&&std::isfinite(curve)&&curve>=0&&curve<=1)submit("terrain.vector.line_curve",curve);}}}
   if(state.vector_template==4){ImGui::TextWrapped("Points: %d. Enter, Finish, or the first point closes the shape; Esc or right click cancels.",state.vector_point_count);command_button("Finish shape","terrain.vector.finish_polygon",0,state.vector_point_count>=3);command_button("Remove point","terrain.vector.remove_point",0,state.vector_point_count>0);}else if(state.vector_template==5)ImGui::TextWrapped(state.vector_pending?"Click the endpoint. Esc or right-click cancels.":"Click two points to draw a line.");else if(state.vector_template==6){ImGui::TextWrapped("Drag to draw a closed freehand shape. Each stroke is separate; Esc cancels an unfinished stroke.");if(state.vector_pending)command_button("Finish stroke","terrain.vector.finish_path",0,state.vector_point_count>=2);}else ImGui::TextWrapped(state.vector_pending?"Release to finish. Esc or right-click cancels.":state.vector_hole?(state.vector_union?"Drag an area to join to the selected shape.":state.vector_carve?"Drag across the selected shape to cut it.":"Drag inside the selected shape to make a hole."):"Drag from one corner to the other. Release to create the shape.");
  ImGui::EndDisabled();
}
void toolbar(){
 ImGui::SetNextWindowPos(ImVec2(0,top));ImGui::SetNextWindowSize(ImVec2(width,0));
 ImGui::Begin("##toolbar",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoSavedSettings);
 if(width>1100*scale){
  tool_button("Pick",0);ImGui::SameLine();ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(.58f,.39f,.68f,1));if(ImGui::Button("Deselect")){ps_hub_wall_detach();submit("deselect");tab=1;}ImGui::PopStyleColor();ImGui::SameLine(0,28*scale);tool_button("Terrain",1);ImGui::SameLine();tool_button("Objects",2);
  ImGui::SameLine();tool_button("Events",3);ImGui::SameLine();tool_button("Decoration",4);ImGui::SameLine();tool_button("Prefabs",5);
 }else{
  const char* names[]={"Pick","Terrain","Objects","Events","Decoration","Prefabs"};
  ImGui::SetNextItemWidth(std::min(width-20,480*scale));
  if(ImGui::BeginCombo("##active_tool",ps_hub_wall_open()?"Walls":names[state.tool])){
   for(int i=0;i<6;i++){ImGui::BeginDisabled(i==1&&!state.terrain);if(ImGui::Selectable(names[i],!ps_hub_wall_open()&&state.tool==i)){ps_hub_wall_detach();submit("tool",i);tab=i==0?1:0;}ImGui::EndDisabled();}
   ImGui::EndCombo();
  }else{const int tools[]={0,1,2,3,4,5};const int without_terrain[]={0,2,3,4,5};const int* available=state.terrain?tools:without_terrain;int count=state.terrain?6:5,at=0;for(int i=0;i<count;++i)if(available[i]==state.tool)at=i;if(ps::ui::wheel_selection(at,count)){ps_hub_wall_detach();submit("tool",available[at]);tab=available[at]==0?1:0;}}
  ImGui::SameLine();ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(.58f,.39f,.68f,1));if(ImGui::Button("Deselect")){ps_hub_wall_detach();submit("deselect");tab=1;}ImGui::PopStyleColor();
 }
 if(width>1100*scale)ImGui::SameLine();
 bool walls_active=ps_hub_wall_open();if(walls_active)ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(.18f,.72f,.68f,1.f));if(ps::ui::icon_button("Walls")){ps_hub_wall_toggle();tab=1;if(!user_hidden)drawer=true;}if(walls_active)ImGui::PopStyleColor();
 ImGui::SameLine();bool backgrounds_active=tab==2&&drawer;if(backgrounds_active)ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(.18f,.72f,.68f,1.f));bool backgrounds_clicked=ps::ui::icon_button("Backgrounds");if(backgrounds_active)ImGui::PopStyleColor();if(backgrounds_clicked){ps_hub_wall_detach();drawer=true;user_hidden=false;tab=2;}
 if(state.tool==1&&state.vector_terrain){
  ImGui::SameLine();int grid=state.grid;ImGui::SetNextItemWidth(std::min(130*scale,width*.3f));const char* sizes[]={"8 px","16 px","32 px","64 px","128 px"};int at=0;while(at<4&&(8<<at)<grid)at++;if(ps::ui::combo("##brush_grid",&at,sizes,5))submit("grid",8<<at);
 }else if(state.tool==1){
  int action=state.paint_action;const char* actions[]={"Paint","Erase","Line"};ImGui::SetNextItemWidth(std::min(130*scale,width*.3f));if(ps::ui::combo("##action",&action,actions,3))submit("terrain.action",action);
  ImGui::SameLine();int grid=state.grid;ImGui::SetNextItemWidth(std::min(130*scale,width*.3f));
  const char* sizes[]={"8 px","16 px","32 px","64 px","128 px"};int at=0;while(at<4&&(8<<at)<grid)at++;
  if(ps::ui::combo("##brush_grid",&at,sizes,5))submit("grid",8<<at);
  ImGui::SameLine();ImGui::SetNextItemWidth(std::min(150*scale,width*.32f));int mode=state.mode;const char* modes[]={"Linear","Over","Under"};if(ps::ui::combo("##smoothing",&mode,modes,3))submit("terrain.mode_set",mode);
  if(width>1200*scale){ImGui::SameLine();command_button("New shape","terrain.new_shape");}
 }
 if(width>1100*scale)ImGui::TextDisabled("Tool: %s",ps_hub_wall_open()?"Walls":state.tool==0?"Pick":state.tool==1?(state.vector_terrain?"Terrain (select Line for lines)":"Terrain (Shift + two clicks: line)"):state.tool==2?"Objects":state.tool==3?"Events":state.tool==4?"Decoration":"Prefabs");
 float display_z=state.status_z,display_brightness=state.status_brightness;double wall_brightness=1.0;bool has_z=state.status_z_available,has_brightness=state.status_brightness_available;bool mixed_z=state.status_z_mixed,mixed_brightness=state.status_brightness_mixed;
 if(ps_hub_wall_display_properties(&display_z,&wall_brightness)){display_brightness=(float)wall_brightness;has_z=has_brightness=true;mixed_z=mixed_brightness=false;}
 if(width>1100*scale&&ImGui::GetContentRegionAvail().x>400*scale)ImGui::SameLine();
 if(mixed_z)ImGui::TextUnformatted("Z-layer: [multiple values]");else if(has_z)ImGui::Text("Z-layer: %.2f",display_z);else ImGui::TextDisabled("Z-layer: --");
 ImGui::SameLine();if(mixed_brightness)ImGui::TextUnformatted("Brightness: [multiple values]");else if(has_brightness)ImGui::Text("Brightness: %.2f",display_brightness);else ImGui::TextDisabled("Brightness: --");
 if(state.tool==4||state.selection_kind==BSL_SELECTION_DECORATION){
  if(state.tool==4){
   int stamp_layer=state.decoration_depth_step;
   editor_field_label("Stamp layer step");
   if(ImGui::InputInt("##stamp_depth_step",&stamp_layer,1,4,ImGuiInputTextFlags_EnterReturnsTrue))
    submit("decoration.stamp_depth",stamp_layer);
  }
  bool depth_card=(state.decoration_orientation&16)!=0;
  if(ImGui::Checkbox("Face depth",&depth_card))submit("decoration.card");
  if(ImGui::IsItemHovered())ImGui::SetTooltip("Turn 90 degrees into the scene after flips and rotation. 32 px spans one level step.");
  int o=state.decoration_orientation;if(ImGui::GetContentRegionAvail().x>230*scale)ImGui::SameLine();ImGui::Text("Orientation: %d degrees%s%s",((o&12)>>2)*90,(o&1)?" | Flip H":"",(o&2)?" | Flip V":"");
 }
 if(state.tool==4){
  ImGui::TextUnformatted("Random:");ImGui::SameLine();ImGui::TextUnformatted("Flip H");ImGui::SameLine();bool flip_h=state.decoration_random_flip_h;if(ImGui::Checkbox("##random_decoration_flip_h",&flip_h))submit("decoration.random_flip_h",flip_h);
  ImGui::SameLine();ImGui::TextUnformatted("Flip V");ImGui::SameLine();bool flip_v=state.decoration_random_flip_v;if(ImGui::Checkbox("##random_decoration_flip_v",&flip_v))submit("decoration.random_flip_v",flip_v);
  ImGui::SameLine();ImGui::TextUnformatted("Rot.");ImGui::SameLine();bool rotation=state.decoration_random_rotation;if(ImGui::Checkbox("##random_decoration_rotation",&rotation))submit("decoration.random_rotation",rotation);
 }
 if(state.ready_kind>=0&&state.ready_index>=0)ImGui::TextWrapped("Ready: %s",bsl_shell_palette_name(state.ready_kind,state.ready_index));
 float total=ImGui::GetWindowPos().y+ImGui::GetWindowHeight();regions.push_back({0,0,width,total});top=total;
 ImGui::End();
}
void floating_tool_window(const char* title,void (*draw_controls)()){ImGui::SetNextWindowPos(ImVec2(std::min(width*.23f,320*scale)+16*scale,top+12*scale),ImGuiCond_FirstUseEver);ImGui::SetNextWindowSizeConstraints(ImVec2(std::min(220*scale,width*.5f),0),ImVec2(std::min(400*scale,width*.5f),std::max(60.f,height-top-bottom)));bool open=ImGui::Begin(title,nullptr,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoSavedSettings);auto p=ImGui::GetWindowPos(),z=ImGui::GetWindowSize();regions.push_back({p.x,p.y,z.x,z.y});if(open)draw_controls();ImGui::End();}
void wall_options_window(){if(!ps_hub_wall_open()||tab==2)return;floating_tool_window("Wall tools",ps_hub_wall_controls);}
void vector_pick_options(){
 ImGui::BeginDisabled(state.readonly);
 bool affine=state.vector_affine;if(ImGui::Checkbox("Transform bounds",&affine))submit("terrain.vector.affine",affine);
 if(affine)ImGui::TextWrapped("Drag a corner to deform the shape. The other three stay fixed.");
 bool nodes=state.vector_nodes;if(ImGui::Checkbox("Edit points",&nodes))submit("terrain.vector.nodes",nodes);
 if(nodes)ImGui::TextWrapped("Drag points and handles. Use the Inspector to change a selected point.");
 ImGui::EndDisabled();
}
void terrain_options_window(){
 if(!state.vector_terrain||ps_hub_wall_open()||ps_hub_wall_selected()||tab==2)return;
 if(state.tool==1)floating_tool_window("Shape tools",vector_creation_options);
 else if(state.tool==0&&state.selected_shape>0&&state.vector_selection_count<=1&&!state.mixed_scene_count&&!*state.name)
  floating_tool_window("Shape tools",vector_pick_options);
}
void palette_choice(int kind,int index){
 if(kind>=0&&kind<3&&index>=0)last_by_palette[kind]=bsl_shell_palette_name(kind,index);
 if(ps_hub_wall_open()||ps_hub_wall_selected())ps_hub_wall_detach();
 submit(kind==0?"palette.entity":kind==1?"palette.brick":"terrain.material",index);
 if(kind==2)submit("tool",1);
 note("placement",kind==2?(state.vector_terrain?"Material selected for the next shape.":"Material selected. Drag onto a terrain shape to assign it."):"Ready for placement. Click the level or drag this entry into it.",0);
}
void palette(){
 test_palette_visible=false;
 if(state.tool==5){ps_hub_prefab_palette(state.readonly);return;}
 if(state.tool==3){ImGui::TextUnformatted("Events");ImGui::TextWrapped("Click in the level to place an event anchor. Pick the anchor to configure its event definition. Additional event templates are planned.");return;}
 palette_kind=state.tool==1?2:state.tool==4?1:0;
 if(previous_palette!=palette_kind){if(previous_palette>=0)search_by_palette[previous_palette]=search;std::snprintf(search,sizeof search,"%s",search_by_palette[palette_kind].c_str());previous_palette=palette_kind;}
 auto& material_category=categories_by_palette[palette_kind];
 ImGui::TextUnformatted(palette_kind==2?"Terrain materials":palette_kind==1?"Decorations":"Objects");
 int count=bsl_shell_palette_count(palette_kind);
 if(restore_choice_by_palette[palette_kind]&&count>0&&(palette_kind!=2||state.selected_shape<=0)){
  restore_choice_by_palette[palette_kind]=false;const auto& saved=last_by_palette[palette_kind];
  if(!saved.empty())for(int i=0;i<count;++i)if(saved==bsl_shell_palette_name(palette_kind,i)){palette_choice(palette_kind,i);break;}
 }

 if(palette_kind==1||palette_kind==2){std::vector<std::string> categories;for(int i=0;i<count;++i){std::string name=bsl_shell_palette_name(palette_kind,i);for(size_t slash=name.find('/');slash!=std::string::npos;slash=name.find('/',slash+1))if(slash>0)categories.push_back(name.substr(0,slash));}std::sort(categories.begin(),categories.end());categories.erase(std::unique(categories.begin(),categories.end()),categories.end());if(count>0&&!material_category.empty()&&!std::binary_search(categories.begin(),categories.end(),material_category))material_category.clear();ImGui::SetNextItemWidth(-1);if(ImGui::BeginCombo("##material_category",material_category.empty()?"All folders":material_category.c_str())){if(ImGui::Selectable("All folders",material_category.empty()))material_category.clear();for(const auto& category:categories)if(ImGui::Selectable(category.c_str(),material_category==category))material_category=category;ImGui::EndCombo();}else{int folder=0;if(!material_category.empty()){auto it=std::find(categories.begin(),categories.end(),material_category);if(it!=categories.end())folder=int(it-categories.begin())+1;}if(ps::ui::wheel_selection(folder,int(categories.size())+1))material_category=folder?categories[folder-1]:std::string{};}}
 if(palette_kind==1&&count==0)ImGui::TextWrapped("No decoration images found. Add PNGs to the active project or bundled images/decoration folder, then use File > Refresh Assets.");
 ImGui::SetNextItemWidth(-1);ImGui::InputTextWithHint("##search","Search palette",search,sizeof search);search_by_palette[palette_kind]=search;
 ImGui::TextWrapped(palette_kind==2?(state.vector_terrain?"Select a material for new shapes.":"Select a material; drag onto terrain to assign it."):"Click to prepare placement. Drag an entry into the level to place it.");
 int visible_count=0;for(int i=0;i<count;++i){std::string name=bsl_shell_palette_name(palette_kind,i);if(contains(name.c_str(),search)&&((palette_kind!=1&&palette_kind!=2)||material_category.empty()||name.rfind(material_category+"/",0)==0))++visible_count;}ImGui::TextDisabled("%d / %d entries",visible_count,count);
 ImGui::PushID(palette_kind);ImGui::BeginChild("entries",ImVec2(0,0),ImGuiChildFlags_None);
 for(int i=0;i<count;i++){
  const char* name=bsl_shell_palette_name(palette_kind,i);if(!contains(name,search)||((palette_kind==1||palette_kind==2)&&!material_category.empty()&&std::string(name).rfind(material_category+"/",0)!=0))continue;ImGui::PushID(i);
  auto helper_key=std::string("object.")+name;bool helper=palette_kind==0&&ps::ui::icon_available(helper_key.c_str());
  auto* bitmap=palette_kind==1||palette_kind==2||helper?nullptr:(ALLEGRO_BITMAP*)bsl_shell_palette_image(palette_kind,i);
  float side=44*scale,gap=(bitmap||helper||palette_kind==1||palette_kind==2)?side+ImGui::GetStyle().ItemSpacing.x:0;
  float row_width=ImGui::GetContentRegionAvail().x,text_width=std::max(1.f,row_width-gap);
  ImVec2 size=ImGui::CalcTextSize(name,nullptr,false,text_width);ImVec2 start=ImGui::GetCursorScreenPos();
  if((palette_kind==1||palette_kind==2)&&ImGui::IsRectVisible(ImVec2(row_width,std::max(size.y,side))))bitmap=(ALLEGRO_BITMAP*)bsl_shell_palette_image(palette_kind,i);
  bool selected=palette_kind==2?state.material==i:state.ready_kind==palette_kind&&state.ready_index==i;
  if(ImGui::Selectable("##entry",selected,palette_kind==2?ImGuiSelectableFlags(0):ImGuiSelectableFlags(ImGuiSelectableFlags_SelectOnClick),ImVec2(0,std::max(size.y,side))))palette_choice(palette_kind,i);
  if(!strcmp(name,"BOR Pole")&&ImGui::IsItemVisible()){test_palette_row=ImVec2(start.x+10,start.y+side*.5f);test_palette_visible=true;}
  if(!(palette_kind==2&&state.vector_terrain)&&ImGui::BeginDragDropSource()){
   if(ps_hub_wall_open()||ps_hub_wall_selected())ps_hub_wall_detach();
   BslShellDrop payload{palette_kind,i,0,0};palette_pending=payload;palette_active=true;ImGui::SetDragDropPayload("PS_PALETTE",&payload,sizeof payload);
   ImGui::TextUnformatted(name);ImGui::TextUnformatted("Release over the level; Esc cancels");ImGui::EndDragDropSource();
  }
  if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",name);
  auto* draw=ImGui::GetWindowDrawList();if(helper){float pixels=std::min(32.f,side);ps::ui::icon_at(helper_key.c_str(),ImVec2(start.x+(side-pixels)*.5f,start.y+(side-pixels)*.5f),pixels,draw);}else if(bitmap)draw->AddImage((ImTextureID)(intptr_t)bitmap,start,ImVec2(start.x+side,start.y+side));
  draw->AddText(ImGui::GetFont(),ImGui::GetFontSize(),ImVec2(start.x+gap,start.y),ImGui::GetColorU32(ImGuiCol_Text),name,nullptr,text_width);
  ImGui::PopID();
 }
 if(restore_scroll_by_palette[palette_kind]){ImGui::SetScrollY(scroll_by_palette[palette_kind]);restore_scroll_by_palette[palette_kind]=false;}else scroll_by_palette[palette_kind]=ImGui::GetScrollY();
 ImGui::EndChild();ImGui::PopID();
}
void palette_drag(){
 if(!palette_active)return;
 auto mouse=ImGui::GetIO().MousePos;
 if(!editing||!focus||ImGui::IsKeyPressed(ImGuiKey_Escape,false)){
  palette_active=palette_released=false;ImGui::ClearDragDrop();note("placement","Placement cancelled.",0);return;
 }
 if(palette_released||ImGui::IsMouseReleased(ImGuiMouseButton_Left)){
  auto drop=palette_pending;palette_active=palette_released=false;
  if(view_canvas(mouse.x,mouse.y)&&!ImGui::IsPopupOpen("",ImGuiPopupFlags_AnyPopupId)&&!state.readonly)
   bsl_shell_request_drop(drop.kind,drop.index,mouse.x,mouse.y);
  else note("placement","Drop cancelled: release over the level canvas.",0);
  ImGui::ClearDragDrop();release_block=true;wait_release=true;
 }
}

#include "terrain_depth_ui.inc"

void properties(){
 if(state.tool==0&&ps_hub_prefab_inspector(state.readonly))return;
 if(state.tool==0&&state.vector_terrain&&!*state.name&&!state.selected_shape)terrain_depth_properties();
 if(state.tool==0&&state.mixed_scene_count>0){ImGui::Text("%d scene elements selected",state.mixed_scene_count+state.vector_selection_count);ImGui::TextDisabled("Terrain: %d | Objects and decorations: %d",state.vector_selection_count,state.mixed_scene_count);ImGui::TextWrapped("Mixed selection is available for inspection. Grouping and shared edits are still being connected.");return;}
 if(*state.name){
  ImGui::TextWrapped("%s",state.display_name);ImGui::TextDisabled("Placement %llx",(unsigned long long)state.selection);
  static uint64_t label_target=0;static int label_kind=0;static char label[128]{};
  if(label_target!=state.selection||label_kind!=state.selection_kind||ImGui::GetActiveID()!=ImGui::GetID("##placement_label")){label_target=state.selection;label_kind=state.selection_kind;snprintf(label,sizeof label,"%s",state.placement_label);}
  ImGui::BeginDisabled(state.readonly);editor_field_label("Name");if(ImGui::InputText("##placement_label",label,sizeof label,ImGuiInputTextFlags_EnterReturnsTrue))bsl_shell_rename_placement(state.selection,state.selection_kind,label);ImGui::EndDisabled();
  if(ImGui::IsItemHovered())ImGui::SetTooltip("Name this placement; leave empty to use its definition or asset name.");
  if(state.selection_kind==BSL_SELECTION_DECORATION){
   float x=state.selected_x,y=state.selected_y;ImGui::BeginDisabled(state.readonly);editor_field_label("Position X (px)");if(ImGui::InputFloat("##decoration_x",&x,1.0f,10.0f,"%.0f",ImGuiInputTextFlags_EnterReturnsTrue))bsl_shell_decoration_position(state.selection,x,y);editor_field_label("Position Y (px)");if(ImGui::InputFloat("##decoration_y",&y,1.0f,10.0f,"%.0f",ImGuiInputTextFlags_EnterReturnsTrue))bsl_shell_decoration_position(state.selection,x,y);ImGui::EndDisabled();
  }else ImGui::TextWrapped("Position: %.0f, %.0f px",state.selected_x,state.selected_y);
  ImGui::TextDisabled("Drag with Pick to move.");
  BslShellField f{};int fields=0;
  while(bsl_shell_field(fields++,&f)){
   double value=f.value;int action=ps::ui::instance_field(f,value);char command[64];
   if(action){snprintf(command,sizeof command,action==2?"reset.%d":"field.%d",f.index);submit(command,value);}
  }
  if(fields==1&&state.selection_kind==BSL_SELECTION_OBJECT)ImGui::TextWrapped("No editable instance fields are registered for this object.");
  if(state.selection_kind==BSL_SELECTION_DECORATION){float z=state.status_z;z_layer_label();if(ImGui::InputFloat("##decoration_z",&z,0.01f,0.1f,"%.2f",ImGuiInputTextFlags_EnterReturnsTrue)){if(std::isfinite(z)&&z>=0&&z<=1)submit("zlayer",z);else note("selection","Z-layer must be between 0 and 1.",1);}if(ImGui::IsItemHovered())ImGui::SetTooltip("Simulates depth through layer sorting. Default value for actors is 0.5. When different level elements occupy the same Z-layer, priorities are: Actor > Terrain > Decoration.");int step=state.decoration_depth_step;editor_field_label("Depth step");if(ImGui::InputInt("##decoration_depth",&step,1,4,ImGuiInputTextFlags_EnterReturnsTrue))submit("decoration.depth",step);double v=state.brightness;editor_field_label("Brightness");if(ImGui::InputDouble("##decoration_brightness",&v,.05,.25,"%.2f",ImGuiInputTextFlags_EnterReturnsTrue)&&std::isfinite(v)&&v>=0&&v<=std::numeric_limits<float>::max())submit("brightness",v);
   double opacity=state.opacity;
   editor_field_label("Opacity");
   if(ImGui::InputDouble("##decoration_opacity",&opacity,.05,.25,"%.2f",ImGuiInputTextFlags_EnterReturnsTrue)){
    if(std::isfinite(opacity)&&opacity>=0&&opacity<=1)submit("decoration.opacity",opacity);
    else note("selection","Opacity must be between 0 and 1.",1);
   }
  }
  if(!strcmp(state.name,"BSL Event Anchor")){
   ImGui::SeparatorText("Common event");
   if(ImGui::BeginCombo("##event","Choose registered event")){
    if(ImGui::Selectable("Unbound"))submit("event",-1);
    for(int i=0;i<bsl_shell_palette_count(3);i++)if(ImGui::Selectable(bsl_shell_palette_name(3,i)))submit("event",i);
    ImGui::EndCombo();
   }else{int at=0,count=bsl_shell_palette_count(3);for(int i=0;i<count;++i)if(!strcmp(state.definition,bsl_shell_palette_name(3,i)))at=i+1;if(ps::ui::wheel_selection(at,count+1))submit("event",at-1);}
  }
  command_button("Open database","database");
  if(*state.definition)ImGui::TextWrapped("Linked event: %s",state.definition);
  command_button("Edit linked definition","definition",0,!strcmp(state.name,"BSL Event Anchor")&&*state.definition);
  if((strcmp(state.name,"BSL Event Anchor")||!*state.definition)&&ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))ImGui::SetTooltip("%s",!strcmp(state.name,"BSL Event Anchor")?"Bind a registered common event first.":!strcmp(state.name,"BSL Teleporter")?"Teleporter definition editing is not bound to this workspace yet; local instance parameters remain editable above.":"No editable definition surface is registered for this object yet.");
  if(strstr(state.name,"BSL Physics"))ImGui::TextWrapped("Experimental physics lab. Shape/profile editing, attack forces and actor support are not bound.");
 }else if(state.vector_terrain&&state.selected_shape>0&&state.vector_selection_count>1){
  ImGui::Text("%d shapes selected",state.vector_selection_count);ImGui::TextDisabled("Common properties");ImGui::BeginDisabled(state.readonly);
  auto combo=[&](const char* label,const char* preview,bool mixed){if(mixed)ImGui::PushStyleColor(ImGuiCol_Text,ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));bool open=ImGui::BeginCombo(label,preview);if(mixed)ImGui::PopStyleColor();return open;};
  editor_field_label("Material");if(combo("##group_material",state.vector_mixed_material?"[multiple values]":bsl_shell_palette_name(2,state.material),state.vector_mixed_material)){for(int i=0;i<state.materials;++i)if(ImGui::Selectable(bsl_shell_palette_name(2,i)))submit("terrain.vector.group.material",i);ImGui::EndCombo();}else{int at=state.vector_mixed_material?-1:state.material;if(ps::ui::wheel_selection(at,state.materials))submit("terrain.vector.group.material",at);}
  editor_field_label("Fill");if(combo("##group_fill",state.vector_mixed_fill?"[multiple values]":state.vector_filled?"Filled":"Hollow",state.vector_mixed_fill)){if(ImGui::Selectable("Filled"))submit("terrain.vector.group.fill",1);if(ImGui::Selectable("Hollow"))submit("terrain.vector.group.fill",0);ImGui::EndCombo();}else{int at=state.vector_mixed_fill?-1:state.vector_filled?0:1;if(ps::ui::wheel_selection(at,2))submit("terrain.vector.group.fill",at==0); }
  editor_field_label("Collision");if(combo("##group_collision",state.vector_mixed_collision?"[multiple values]":state.vector_collision?"Enabled":"Disabled",state.vector_mixed_collision)){if(ImGui::Selectable("Enabled"))submit("terrain.vector.group.collision",1);if(ImGui::Selectable("Disabled"))submit("terrain.vector.group.collision",0);ImGui::EndCombo();}else{int at=state.vector_mixed_collision?-1:state.vector_collision?0:1;if(ps::ui::wheel_selection(at,2))submit("terrain.vector.group.collision",at==0); }
  if(state.vector_mixed_z){static char z_text[64]{};ImGui::TextDisabled("Z-layer: [multiple values]");z_layer_label();if(ImGui::InputTextWithHint("##group_mixed_z","[multiple values]",z_text,sizeof z_text,ImGuiInputTextFlags_EnterReturnsTrue)){char* end=nullptr;double value=strtod(z_text,&end);if(end!=z_text&&*end=='\0'&&std::isfinite(value))submit("terrain.vector.group.z",value);else note("terrain","Enter a Z-layer between 0 and 1.",1);z_text[0]=0;}}else{float z=state.vector_z;z_layer_label();if(ImGui::InputFloat("##group_z",&z,0.01f,0.1f,"%.2f",ImGuiInputTextFlags_EnterReturnsTrue))submit("terrain.vector.group.z",z);}
  editor_field_label("Brightness");if(state.vector_mixed_brightness)ImGui::TextDisabled("[multiple values]");float group_brightness=state.vector_brightness;if(ImGui::InputFloat("##group_brightness",&group_brightness,.05f,.25f,"%.2f",ImGuiInputTextFlags_EnterReturnsTrue)&&std::isfinite(group_brightness)&&group_brightness>=0)submit("terrain.vector.group.brightness",group_brightness);
  editor_field_label("Opacity");
  if(state.vector_mixed_opacity)ImGui::TextDisabled("[multiple values]");
  float group_opacity=state.vector_opacity;
  if(ImGui::InputFloat("##group_opacity",&group_opacity,.05f,.25f,"%.2f",ImGuiInputTextFlags_EnterReturnsTrue))
   submit("terrain.vector.group.opacity",group_opacity);
  ImGui::EndDisabled();
 }else if(state.vector_terrain&&state.selected_shape>0){
  ImGui::TextWrapped("Vector shape: %s",state.definition);
  ImGui::TextWrapped("Position: %.0f, %.0f px",state.selected_x,state.selected_y);
  ImGui::TextWrapped(state.readonly?"This level is read-only.":"Drag the shape with Pick. Undo and Save use the editor commands.");
  if(state.vector_invalid)ImGui::TextColored(ImVec4(1.f,.4f,.35f,1.f),"Invalid contour draft: fix it or undo before saving.");
  ImGui::BeginDisabled(state.readonly);command_button("Duplicate (+grid)","terrain.vector.duplicate",state.grid);ImGui::SameLine();command_button("Delete shape","terrain.vector.delete");ImGui::TextDisabled("Undo restores deleted shapes.");static int name_token=0;static char shape_name[256]{};if(name_token!=state.selected_shape||ImGui::GetActiveID()!=ImGui::GetID("##Name##vector_shape")){name_token=state.selected_shape;snprintf(shape_name,sizeof shape_name,"%s",state.vector_name);}editor_field_label("Name");if(ImGui::InputText("##Name##vector_shape",shape_name,sizeof shape_name,ImGuiInputTextFlags_EnterReturnsTrue)){if(bsl_shell_vector_rename(state.selected_shape,shape_name))submit("terrain.vector.mark");}float rotation=state.vector_rotation,scale_x=state.vector_scale_x,scale_y=state.vector_scale_y;editor_field_label("Rotation (degrees)");if(ImGui::InputFloat("##Rotation_(degrees)##vector_shape",&rotation,1.0f,15.0f,"%.2f",ImGuiInputTextFlags_EnterReturnsTrue))submit("terrain.vector.rotation",rotation);editor_field_label("Scale X");if(ImGui::InputFloat("##Scale_X##vector_shape",&scale_x,0.05f,0.25f,"%.3f",ImGuiInputTextFlags_EnterReturnsTrue))submit("terrain.vector.scale_x",scale_x);editor_field_label("Scale Y");if(ImGui::InputFloat("##Scale_Y##vector_shape",&scale_y,0.05f,0.25f,"%.3f",ImGuiInputTextFlags_EnterReturnsTrue))submit("terrain.vector.scale_y",scale_y);if(state.vector_nodes&&state.vector_node_selected){bool curve=state.vector_node_curve;if(ImGui::Checkbox("Curved selected point",&curve))submit("terrain.vector.node_curve",curve);command_button("Insert after point","terrain.vector.node_insert",0,state.vector_node_can_insert);command_button("Delete point","terrain.vector.node_delete",0,state.vector_node_can_delete);ImGui::TextDisabled("Deleting reconnects neighboring points.");}ImGui::TextUnformatted("Material");material_picker(true);bool filled=state.vector_filled,collision=state.vector_collision;if(!state.vector_open&&ImGui::Checkbox("Filled##vector_shape",&filled))submit("terrain.vector.fill",filled);if(ImGui::Checkbox("Solid collision##vector_shape",&collision))submit("terrain.vector.collision",collision);float z=state.vector_z;editor_field_label("Front Z");if(ImGui::InputFloat("##Visual_order##vector_shape",&z,0.01f,0.1f,"%.2f",ImGuiInputTextFlags_EnterReturnsTrue))submit("terrain.vector.z",z);float terrain_brightness=state.vector_brightness;editor_field_label("Brightness");if(ImGui::InputFloat("##Brightness##vector_shape",&terrain_brightness,.05f,.25f,"%.2f",ImGuiInputTextFlags_EnterReturnsTrue)&&std::isfinite(terrain_brightness)&&terrain_brightness>=0)submit("terrain.vector.brightness",terrain_brightness);
  float shape_opacity=state.vector_opacity;
  editor_field_label("Opacity");
  if(ImGui::InputFloat("##shape_opacity",&shape_opacity,.05f,.25f,"%.2f",ImGuiInputTextFlags_EnterReturnsTrue))
   submit("terrain.vector.opacity",shape_opacity);
  if(!state.vector_open&&!filled){float outline=state.vector_outline_width;editor_field_label("Outline width (px)");if(ImGui::InputFloat("##Outline_width_(px)##vector_shape",&outline,1.0f,10.0f,"%.1f",ImGuiInputTextFlags_EnterReturnsTrue)&&outline>0)submit("terrain.vector.width",outline);}ImGui::EndDisabled();
 }else if(state.terrain&&(state.tool==1||state.selected_shape>0)){
  ImGui::TextWrapped("Terrain shape %d",state.selected_shape);
  ImGui::TextUnformatted("Material");material_picker();
  command_button("New shape","terrain.new_shape");
  ImGui::TextWrapped("Brush shape");command_button(state.preset?"Round":"Square","terrain.preset");
  ImGui::TextWrapped("Blend with adjacent");bool blend=state.blend;if(ImGui::Checkbox("On",&blend))submit("terrain.blend");
  ImGui::TextWrapped("Blend width (cells)");ImGui::SetNextItemWidth(-1);int cells=state.blend_cells;if(ImGui::InputInt("##blendcells",&cells,1,2,ImGuiInputTextFlags_EnterReturnsTrue)&&cells>=0&&cells<=4){int delta=cells-state.blend_cells;for(int i=0;i<std::abs(delta);i++)submit(delta>0?"terrain.blend_more":"terrain.blend_less");}
  ImGui::TextWrapped("Curve");ImGui::SetNextItemWidth(-1);float curve=state.curve;if(ImGui::InputFloat("##curve",&curve,.01f,.1f,"%.2f",ImGuiInputTextFlags_EnterReturnsTrue)&&std::isfinite(curve)&&curve>=0&&curve<=1)submit("terrain.curve",curve);
  ImGui::TextWrapped("Material edits affect every region of this shape. New shape creates an independent association.");
  if(ImGui::CollapsingHeader("Bevel (visual only)")){
   ImGui::TextWrapped(state.bevel_override?"Shape override":"Inherited material defaults");bool enabled=state.bevel_enabled;if(ImGui::Checkbox("Enabled##bevel",&enabled))submit("terrain.bevel.enabled",enabled);
   if(state.bevel_override)command_button("Use material defaults","terrain.bevel.inherit");
   const char* profiles[]={"Linear","Round","Concave"};int profile=state.bevel_profile;ImGui::TextUnformatted("Profile");ImGui::SetNextItemWidth(-1);if(ps::ui::combo("##bevel_profile",&profile,profiles,3))submit("terrain.bevel.profile",profile);
   const char* contacts[]={"Separate","Continuous","Soft seam"};int contact=state.bevel_contact;ImGui::TextUnformatted("Contact");ImGui::SetNextItemWidth(-1);if(ps::ui::combo("##bevel_contact",&contact,contacts,3))submit("terrain.bevel.contact",contact);
   float w=state.bevel_width,d=state.bevel_depth,s=state.bevel_smoothness;ImGui::TextUnformatted("Width (m)");ImGui::SetNextItemWidth(-1);if(ImGui::InputFloat("##bevel_width",&w,.03125f,.25f,"%.3f",ImGuiInputTextFlags_EnterReturnsTrue)&&std::isfinite(w)&&w>=0&&w<=32)submit("terrain.bevel.width",w);ImGui::TextUnformatted("Depth (m)");ImGui::SetNextItemWidth(-1);if(ImGui::InputFloat("##bevel_depth",&d,.03125f,.25f,"%.3f",ImGuiInputTextFlags_EnterReturnsTrue)&&std::isfinite(d)&&d>=0&&d<=32)submit("terrain.bevel.depth",d);ImGui::TextUnformatted("Smoothness");ImGui::SetNextItemWidth(-1);if(ImGui::InputFloat("##bevel_smoothness",&s,.01f,.1f,"%.2f",ImGuiInputTextFlags_EnterReturnsTrue)&&std::isfinite(s)&&s>=0&&s<=1)submit("terrain.bevel.smoothness",s);
   ImGui::TextWrapped("Width/depth use32px per metre. Contact modes affect this shape only and accept any neighbor. Texture blending is independent. Static level lighting is used when available; otherwise the registered Bevel default light profile shades the edge. Collision is unchanged.");
  }
  command_button("Reload materials","terrain.reload_materials");
 }else ImGui::TextWrapped("Select an object in the scene, or choose a tool and a palette entry.");
}
void right_drawer(float dt){
 float target=drawer?1.f:0.f;progress=reduced||slide<=0?target:progress+std::clamp(target-progress,-dt/slide,dt/slide);
 if(std::abs(progress-target)<.002f)progress=target;
 float panel_width=width*drawer_fraction;float ease=1-(1-progress)*(1-progress)*(1-progress);float x=width-panel_width*ease;
 float h=std::max(1.f,height-top-bottom);float handle=22*scale;
 ImGui::SetNextWindowPos(ImVec2(std::min(width-handle,x-handle),top+h*.5f-25*scale));
 ImGui::SetNextWindowSize(ImVec2(handle,50*scale));
 ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
 ImGui::Begin("##handle",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollbar);
 if(ps::ui::icon_button(drawer?">":"<",ImVec2(-1,-1))){drawer=!drawer;user_hidden=!drawer;}
 auto hp=ImGui::GetWindowPos(),hs=ImGui::GetWindowSize();regions.push_back({hp.x,hp.y,hs.x,hs.y});ImGui::End();ImGui::PopStyleVar();
 if(progress==0)return;
 ImGui::SetNextWindowPos(ImVec2(x,top));ImGui::SetNextWindowSize(ImVec2(panel_width,h));
 ImGui::Begin("Inspector",nullptr,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
 actual_drawer_width=ImGui::GetWindowSize().x;regions.push_back({x,top,actual_drawer_width,h});
 if(tab==2)ps_hub_background_frame();
 else if(ps_hub_wall_selected())ps_hub_wall_frame();
 else if(ps_hub_wall_open())ImGui::TextWrapped("Pick a wall to inspect its properties.");
 else if(tab==0&&state.tool!=0)palette();
 else {auto identity=std::to_string(state.selection)+":"+std::to_string(state.selected_shape);ImGui::PushID(identity.c_str());properties();ImGui::PopID();}
 ImGui::End();
}
bool scene_category_header(const char* label,BslPickCategory category,ImGuiTreeNodeFlags flags=ImGuiTreeNodeFlags_None){
 ImGui::PushID(label);ImGui::PushID(int(category));bool open=ImGui::TreeNodeEx(label,flags|ImGuiTreeNodeFlags_NoTreePushOnOpen);float side=std::min(16.f,ImGui::GetFrameHeight());
 ImGui::SameLine(std::max(ImGui::GetCursorPosX(),ImGui::GetWindowContentRegionMax().x-side));
 auto root=std::string(asset_gamedir()?asset_gamedir():"");if(root!=pick_lock_root){if(pick_lock_chest)al_destroy_bitmap(pick_lock_chest);pick_lock_chest=nullptr;pick_lock_chest_attempted=false;pick_lock_root=std::move(root);}
 if(!pick_lock_chest_attempted){pick_lock_chest_attempted=true;const char* path=asset_read_path("images/ui/scene-lock-chest.png");if(path){int old=al_get_new_bitmap_flags();al_set_new_bitmap_flags(ALLEGRO_VIDEO_BITMAP);pick_lock_chest=al_load_bitmap(path);al_set_new_bitmap_flags(old);}}
 ImVec2 p=ImGui::GetCursorScreenPos();if(ImGui::InvisibleButton("##category_lock",ImVec2(side,side))){pick_locks[category]=!pick_locks[category];if(pick_locks[category])submit("pick.lock.changed",category);}
 if(pick_lock_chest){float left=pick_locks[category]?0.f:.5f;ImGui::GetWindowDrawList()->AddImage((ImTextureID)(intptr_t)pick_lock_chest,p,ImVec2(p.x+side,p.y+side),ImVec2(left,0),ImVec2(left+.5f,1));}
 else ImGui::GetWindowDrawList()->AddText(p,ImGui::GetColorU32(ImGuiCol_Text),pick_locks[category]?"X":"O");
 if(ImGui::IsItemHovered())ImGui::SetTooltip("%s %s for viewport picking and dragging",pick_locks[category]?"Unlock":"Lock",label);
 ImGui::PopID();ImGui::PopID();if(open)ImGui::TreePush(label);return open;
}
void scene_tree(){
 if(!scene_tree_open)return;float panel_width=std::min(300.f*scale,width*.22f),panel_height=std::max(80.f,height-top-bottom);ImGui::SetNextWindowPos(ImVec2(0,top));ImGui::SetNextWindowSize(ImVec2(panel_width,panel_height));
 ImGui::Begin("Scene tree",nullptr,ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoSavedSettings);auto position=ImGui::GetWindowPos(),size=ImGui::GetWindowSize();regions.push_back({position.x,position.y,size.x,size.y});
 bool& hierarchy_view=scene_hierarchy_view;ImGui::SetNextItemWidth(-1);if(ImGui::BeginCombo("##scene_tree_view",hierarchy_view?"Hierarchy":"Categories")){if(ImGui::Selectable("Hierarchy",hierarchy_view))hierarchy_view=true;if(ImGui::Selectable("Categories",!hierarchy_view))hierarchy_view=false;ImGui::EndCombo();}else{int at=hierarchy_view?0:1;if(ps::ui::wheel_selection(at,2))hierarchy_view=at==0;}if(hierarchy_view){ps_hub_scene_hierarchy(state.readonly);ImGui::End();return;}
 if(scene_category_header("Prefabs",BSL_PICK_PREFAB)){ps_hub_prefab_tree(state.readonly);ImGui::TreePop();}
 int count=bsl_shell_terrain_shape_count();if(scene_category_header("Terrain",BSL_PICK_TERRAIN,ImGuiTreeNodeFlags_DefaultOpen)){if(!count)ImGui::TextDisabled("No terrain shapes");for(int i=0;i<count;++i){int id=0;char label[256];if(!bsl_shell_terrain_shape_info(i,&id,label,sizeof label))continue;ImGui::PushID(id);bool selected=(state.tool==0||state.tool==1)&&(state.selected_shape==id||bsl_shell_vector_is_selected(id))&&!state.selection&&!ps_hub_wall_open();if(ImGui::Selectable(label,selected)){submit("scene.terrain",id);if(!user_hidden)drawer=true;tab=1;}if(ImGui::BeginPopupContextItem("##shape_context")){if(ImGui::MenuItem("Duplicate",nullptr,false,!state.readonly&&!state.mixed_scene_count&&state.vector_terrain)){submit("scene.terrain",id);submit("terrain.vector.duplicate",std::max(1,state.grid));if(!user_hidden)drawer=true;tab=1;}if(ImGui::MenuItem("Add selected terrain to prefab...",nullptr,false,!state.readonly&&!state.mixed_scene_count&&state.vector_terrain&&selected))ps_hub_prefab_capture_prompt();if(ImGui::MenuItem("Delete",nullptr,false,!state.readonly&&!state.mixed_scene_count&&state.vector_terrain)){submit("scene.terrain",id);submit("terrain.vector.delete");}ImGui::EndPopup();}ImGui::PopID();}ImGui::TreePop();}
 bsl_shell_scene_items_refresh();int items=bsl_shell_scene_items_count();for(int group=0;group<3;++group){if(scene_category_header(group==0?"Objects":group==1?"Decorations":"Legacy terrain",group==0?BSL_PICK_OBJECT:group==1?BSL_PICK_DECORATION:BSL_PICK_TERRAIN,ImGuiTreeNodeFlags_DefaultOpen)){for(int i=0;i<items;++i){int kind=0;bool selected=false;char label[256];if(!bsl_shell_scene_item_info(i,&kind,&selected,label,sizeof label)||kind!=group)continue;ImGui::PushID(i+1000000);if(ImGui::Selectable(label,selected)){submit("scene.item",i);if(!user_hidden)drawer=true;tab=1;}if(ImGui::BeginPopupContextItem("##item_context")){if(ImGui::MenuItem("Add selected decoration to prefab...",nullptr,false,!state.readonly&&!state.mixed_scene_count&&kind==1&&selected))ps_hub_prefab_capture_decoration_prompt();if(ImGui::MenuItem("Duplicate",nullptr,false,!state.readonly&&!state.mixed_scene_count)){submit("scene.item.duplicate",i);if(!user_hidden)drawer=true;tab=1;}if(ImGui::MenuItem("Delete",nullptr,false,!state.readonly&&!state.mixed_scene_count))submit("scene.item.delete",i);ImGui::EndPopup();}ImGui::PopID();}ImGui::TreePop();}}int walls=ps_hub_wall_tree_count();if(walls&&scene_category_header("Walls",BSL_PICK_WALL,ImGuiTreeNodeFlags_DefaultOpen)){for(int i=0;i<walls;++i){char label[256];bool selected=false;if(!ps_hub_wall_tree_info(i,label,sizeof label,&selected))continue;ImGui::PushID(i+2000000);if(ImGui::Selectable(label,selected)){if(ps_hub_wall_tree_action(i,0,state.grid)){if(!user_hidden)drawer=true;tab=1;}}if(ImGui::BeginPopupContextItem("##wall_context")){if(ImGui::MenuItem("Duplicate",nullptr,false,!state.readonly&&!state.mixed_scene_count)){if(ps_hub_wall_tree_action(i,1,state.grid)){if(!user_hidden)drawer=true;tab=1;}}if(ImGui::MenuItem("Delete",nullptr,false,!state.readonly&&!state.mixed_scene_count))ps_hub_wall_tree_action(i,2,state.grid);ImGui::EndPopup();}ImGui::PopID();}ImGui::TreePop();}ImGui::End();
}
void status_bar(){
 const float row=ImGui::GetFrameHeightWithSpacing();bottom=row;
 ImGui::SetNextWindowPos(ImVec2(0,height-row));ImGui::SetNextWindowSize(ImVec2(width,row));
 ImGui::Begin("##status",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollbar);
 if(ImGui::SmallButton(log_open?"Log v":"Log ^"))log_open=!log_open;
 ImGui::SameLine();ImGui::Text("%s%s%s%s",editing?"EDIT":"PLAY",state.terrain_dirty?" terrain*":"",state.placements_dirty?" placements*":"",ps_hub_level_record_dirty()?" level record*":"");
 if(width>1100*scale){ImGui::SameLine();ImGui::Text("| %.2f, %.2f m | grid %d | zoom %.2f%%",state.x,state.y,state.grid,state.zoom*100);}
 ImGui::SameLine();if(ps::ui::icon_inline(last_severity==2?"status.error":"status.info"))ImGui::SameLine();ImGui::TextColored(last_severity==2?ImVec4(1,.45f,.4f,1):ImVec4(.8f,.87f,.9f,1),"%s",last_note.c_str());if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",last_note.c_str());
 ImGui::End();regions.push_back({0,height-row,width,row});
 if(log_open){
  float h=std::min(height/3,std::max(1.f,height*log_fraction));bottom+=h;
  ImGui::SetNextWindowPos(ImVec2(0,height-bottom));ImGui::SetNextWindowSize(ImVec2(width,h));
  ImGui::Begin("Diagnostic log",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
  const char* filters[]={"All","Warnings + errors","Errors"};ImGui::SetNextItemWidth(std::min(230*scale,width*.3f));ps::ui::combo("##severity",&severity,filters,3);
  ImGui::SameLine();ImGui::SetNextItemWidth(std::min(230*scale,width*.3f));ImGui::InputTextWithHint("##logsearch","Category or message",log_search,sizeof log_search);
  ImGui::SameLine();if(ps::ui::icon_button("Copy")){std::string text;for(const auto& m:log)text+=m.category+": "+m.text+"\n";ImGui::SetClipboardText(text.c_str());}
  ImGui::BeginChild("messages");for(const auto& m:log)if(m.severity>=severity&&(contains(m.category.c_str(),log_search)||contains(m.text.c_str(),log_search))){ImGui::TextColored(m.severity==2?ImVec4(1,.45f,.4f,1):m.severity==1?ImVec4(1,.8f,.4f,1):ImVec4(.8f,.87f,.9f,1),"%.1f [%s] x%d",m.time,m.category.c_str(),m.count);ImGui::SameLine();ImGui::TextWrapped("%s",m.text.c_str());}
  ImGui::EndChild();ImGui::End();regions.push_back({0,height-bottom,width,h});
 }
}
void actor_diagnostics(){
 static uint64_t selected_lifetime=0;
 ImGui::SeparatorText("Live BOR adapter actors");
 ImGui::TextWrapped("Read-only snapshots of actors managed by the legacy BOR adapter; other actor systems are not listed.");
 int requested=std::max(0,ps_bor_actor_debug_snapshot(nullptr,0));
 int capacity=std::min(requested,4096);std::vector<PsBorActorDebug> actors(size_t(capacity),PsBorActorDebug{});
 int total=std::max(0,ps_bor_actor_debug_snapshot(actors.empty()?nullptr:actors.data(),capacity));
 actors.resize(size_t(std::min(total,capacity)));
 if(total>capacity)ImGui::TextDisabled("Showing %d of %d actors; the remainder is not displayed.",capacity,total);
 if(actors.empty())ImGui::TextDisabled("No live BOR adapter actors.");
 if(ImGui::BeginChild("##bor_actor_debug_list",ImVec2(0,ImGui::GetTextLineHeightWithSpacing()*6),ImGuiChildFlags_Borders)){
  for(const auto& actor:actors){char label[320];snprintf(label,sizeof label,"%s%s##bor-actor-%llu",actor.model[0]?actor.model:"(unnamed model)",actor.controlled?" [controlled]":"",(unsigned long long)actor.lifetime);if(ImGui::Selectable(label,selected_lifetime==actor.lifetime))selected_lifetime=actor.lifetime;}
 }ImGui::EndChild();
 if(selected_lifetime){auto found=std::find_if(actors.begin(),actors.end(),[](const PsBorActorDebug& actor){return actor.lifetime==selected_lifetime;});
  if(found==actors.end())ImGui::TextDisabled("Selected actor is no longer in the displayed live snapshot.");
  else{const auto& actor=*found;ImGui::Text("Lifetime: %llu",(unsigned long long)actor.lifetime);ImGui::TextWrapped("Model: %s",actor.model[0]?actor.model:"(unnamed)");ImGui::TextWrapped("Template: %s",actor.template_id[0]?actor.template_id:"(none)");ImGui::Text("Health: %d",actor.health);if(actor.has_health_maximum){ImGui::Text("Model initial HP: %d | BOR health capacity: %d",actor.initial_health,actor.health_maximum);}else ImGui::TextDisabled("Model initial HP and BOR health capacity: unavailable");ImGui::Text("Legacy training dummy: %s",actor.legacy_training_dummy?"yes":"no");ImGui::TextWrapped("Legacy adapter state: %s",actor.state[0]?actor.state:"(unknown)");if(actor.health<=0&&strcmp(actor.state,"dead")!=0){ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(1.f,.7f,.25f,1.f));ImGui::TextWrapped("BOR adapter health/state may be inconsistent: health is zero or lower but state is not dead.");ImGui::PopStyleColor();}ImGui::TextWrapped("Animation: %s | Frame: %d",actor.animation[0]?actor.animation:"(none)",actor.frame);ImGui::TextWrapped("Position: %.2f, %.2f | Adapter velocity (cached): %.2f, %.2f",actor.x,actor.y,actor.vx,actor.vy);ImGui::TextWrapped("Controlled: %s | Placed: %s | Suspended: %s",actor.controlled?"yes":"no",actor.placed?"yes":"no",actor.suspended?"yes":"no");ImGui::TextWrapped("Grounded: %s | Visible: %s | Platform body attached: %s",actor.grounded?"yes":"no",actor.visible?"yes":"no",actor.has_platform_body?"yes":"no");}
 }
}
void dialogs(){
 if(editing)ps_hub_level_files_frame();
 if(lab_modal){ImGui::OpenPopup("Replace current level?");lab_modal=false;}
 if(ImGui::BeginPopupModal("Replace current level?",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
  ImGui::TextWrapped("Starting this laboratory replaces the current level in this instance and starts a disposable gameplay session.");
  bool level_record_pending=ps_hub_level_record_dirty();if(state.terrain_dirty||state.placements_dirty||level_record_pending||ps_hub_has_drafts()){
   ImGui::TextWrapped("The current level or authoring workspace has unsaved edits. Saved test workspaces will be retained when changing labs.");if(level_record_pending)ImGui::TextWrapped("The level record, including prefab placements, must be saved or its recovery resolved before replacing this level.");if(ps_hub_has_drafts())ImGui::TextWrapped("Any remaining database drafts must be saved or resolved in the database before starting a lab.");
   if(ps::ui::icon_button("Save and start lab")){save_transition_result=1;submit("save");save_and_lab=true;ImGui::CloseCurrentPopup();}
   ImGui::SameLine();ImGui::BeginDisabled(level_record_pending||ps_hub_has_drafts());
   if(ps::ui::icon_button("Discard edits and start")){submit(("lab."+lab_intent).c_str());ImGui::CloseCurrentPopup();}ImGui::EndDisabled();
  }else if(ps::ui::icon_button("Replace level and start")){submit(("lab."+lab_intent).c_str());ImGui::CloseCurrentPopup();}
  ImGui::SameLine();if(ps::ui::icon_button("Cancel")){lab_intent.clear();save_and_lab=false;ImGui::CloseCurrentPopup();}
  ImGui::EndPopup();
 }

 if(help){ImGui::SetNextWindowSize(ImVec2(std::min(width,700*scale),0),ImGuiCond_Appearing);ImGui::Begin("Editor controls",&help);
  ImGui::TextWrapped("Choose Pick, Terrain or Objects from the tool row. Select mode never paints. Palette searches placeable runtime objects; Properties edits supported fields. View > Collision overlays > Shape collision masks shows solid sampled cells and active mask bounds; Include non-solid shape preview adds orange hypothetical coverage.");
  ImGui::TextWrapped("Level > Background layers edits or attaches a composition in this drawer. Database > Backgrounds / Background Layers creates records from an owner level or a PNG below images/background. Legacy .bg paths remain valid. Arrange layers: click/drag, release to commit one undo step; Esc/right click cancels. Eye/solo/lock are editor-only. Reset runtime layer clears overrides at the next update. Ctrl+Z/Y undo/redo; Ctrl+S saves the composition. Preview drafts applies shared background/template drafts; Save records separately. Undo/recovery can make a preview stale. Terrain: cyan outlines mark every region of the selected shape. In Pick, drag a selected group member to move the selection; Esc or right click cancels. Shift-click inserts a point, Ctrl-click removes a nearby point, and Alt-drag cuts a shape. Knife cuts convert curves to straight segments; undo restores them. Choose Line to draw a line. Esc or right click cancels unfinished placement. Middle click samples the active tool; middle drag pans. Ctrl + wheel zooms this editor view (6.25%%-800%%); Camera finds or focuses the selection. G changes the grid/brush.");
  ImGui::TextWrapped("F10 opens the database; Database > Jump to category opens a specific section. Some controls are unavailable until their runtime systems are connected. Numeric fields can be typed or adjusted with their step buttons; hold Ctrl for the larger step. Hover a supported dropdown and use the mouse wheel, or focus it and use the arrow keys.");
  ImGui::TextWrapped("File saves level edits, refreshes project assets, reloads the level or returns to the main menu. Save or resolve unsaved changes before changing levels. The editor uses assets in this project folder.");
  ImGui::TextWrapped("Test > Resume gameplay returns to the level. Available focused tests may replace the current level after confirmation; preserve changes before running them.");
  ImGui::TextWrapped("Prefabs: use the scene-tree capture menu to copy selected terrain or decoration into a new or existing prefab. Choose Prefabs on the toolbar and select a saved definition or drag it into the level; move linked composites with Pick. Pick a composite to inspect its name, position and member lock; locking members does not prevent moving the whole placement. Unlock members to edit a private working copy. Ctrl+Z and Ctrl+Y or Ctrl+Shift+Z order current-level record, vector terrain and scene edits together. Other database documents keep their own history. Update base stages changes to the shared definition. Creating a separate definition and applying it to the placement are two steps. Save the relevant definition or level and reload the level to apply changes. Instance recoveries can be inspected or explicitly discarded from the Prefabs tree.");
  ps::ui::command_help();
  auto hp=ImGui::GetWindowPos(),hs=ImGui::GetWindowSize();regions.push_back({hp.x,hp.y,hs.x,hs.y});ImGui::End();
 }
 if(details){ImGui::SetNextWindowSize(ImVec2(std::min(width,760*scale),height*.5f),ImGuiCond_Appearing);ImGui::Begin("Live diagnostics",&details);
  performance_panel();
  ImGui::TextWrapped("Scene: %s",state.level);ImGui::Text("Tool %d | selected %llx",state.tool,(unsigned long long)state.selection);
  actor_diagnostics();
  if(ImGui::CollapsingHeader("Host fault counters")){
   BslHostFaultSnapshot faults{};bsl_host_fault_snapshot(&faults);
   ImGui::Text("Caught boundary exceptions: %llu",(unsigned long long)faults.boundary_faults);
   ImGui::Text("During recovery (subset): %llu",(unsigned long long)faults.nested_recovery_faults);
   ImGui::Text("Caught recovery-step exceptions: %llu",(unsigned long long)faults.recovery_step_exceptions);
   ImGui::TextWrapped("Process-lifetime counts. These do not report all failures or prove recovery succeeded.");
  }
  if(ImGui::CollapsingHeader("BORController bindings (partial)")){
   ImGui::TextWrapped("Selected binding names and argument counts. This manually maintained reference is incomplete and may lag the runtime; it does not execute commands.");
   for(unsigned i=0;i<256;++i){PsBorOperation operation{};if(!ps_bor_operation_at(i,&operation))break;ImGui::Bullet();ImGui::SameLine();ImGui::TextWrapped("%s (%u arguments): %s",operation.name,operation.arity,operation.description);}
  }
  if(ImGui::CollapsingHeader("Legacy roster checks")){
   ImGui::TextWrapped("Runs isolated in-memory legacy PlayerRoster checks. It does not alter game progress or write files.");
   static std::string roster_result;
   if(ImGui::Button("Run legacy roster checks")){char error[512]{};int count=bsl_gameplay_roster_check(error,sizeof error);error[sizeof error-1]=0;roster_result=count>0?"Passed "+std::to_string(count)+" checks.":std::string("Check failed: ")+(error[0]?error:"No diagnostic was returned.");}
   if(!roster_result.empty())ImGui::TextWrapped("%s",roster_result.c_str());
  }
  if(ImGui::CollapsingHeader("Progress codec checks")){
   ImGui::TextWrapped("Runs isolated in-memory save format checks. It does not read or write save files or change the current session.");
   static std::string codec_result;
   if(ImGui::Button("Run progress codec checks")){char error[512]{};int count=bsl_progress_codec_check(error,sizeof error);error[sizeof error-1]=0;codec_result=count>0?"Passed "+std::to_string(count)+" checks.":std::string("Check failed: ")+(error[0]?error:"No diagnostic was returned.");}
   if(!codec_result.empty())ImGui::TextWrapped("%s",codec_result.c_str());
  }
  if(ImGui::CollapsingHeader("Legacy health checks")){
   ImGui::TextWrapped("Checks legacy item healing and damage arithmetic with isolated actors. It does not change the current session or save files.");
   static std::string health_effect_result;
   if(ImGui::Button("Run legacy health checks")){char error[512]{};int count=bsl_bor_health_effects_check(error,sizeof error);error[sizeof error-1]=0;health_effect_result=count>0?"Passed "+std::to_string(count)+" checks.":std::string("Check failed: ")+(error[0]?error:"No diagnostic was returned.");}
   if(!health_effect_result.empty())ImGui::TextWrapped("%s",health_effect_result.c_str());
  }
  for(const auto& entry:statuses){ImGui::SeparatorText(entry.first.c_str());ImGui::TextWrapped("%s",entry.second.c_str());}auto hp=ImGui::GetWindowPos(),hs=ImGui::GetWindowSize();regions.push_back({hp.x,hp.y,hs.x,hs.y});ImGui::End();
 }
 if(modal){ImGui::OpenPopup("Unsaved level edits");modal=false;}
 if(ImGui::BeginPopupModal("Unsaved level edits",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
  ImGui::TextWrapped("The level contains unsaved terrain, scene placements or a level-record draft.");if(ps_hub_level_record_dirty())ImGui::TextWrapped("Continuing without saving keeps the level-record draft; the running scene uses saved placements until a reload.");
  if(ps::ui::icon_button("Save and continue")){save_transition_result=1;submit("save");save_and_reload=intent=="reload";save_and_resume=intent=="resume";save_and_menu=intent=="mainmenu";ImGui::CloseCurrentPopup();}
  ImGui::SameLine();if(ps::ui::icon_button("Continue without saving")){submit(intent.c_str(),intent=="mainmenu"?1:0);ImGui::CloseCurrentPopup();}
  ImGui::SameLine();if(ps::ui::icon_button("Cancel"))ImGui::CloseCurrentPopup();ImGui::EndPopup();
 }
}
void test_tick();
}
extern "C" bool bsl_shell_present(){return ready;}
extern "C" void bsl_shell_status(const char* category,const char* text){if(text)statuses[category]=std::string(text).substr(0,16384);}
extern "C" void bsl_shell_note(const char* category,const char* text,int severity){note(category,text,severity);}
extern "C" void bsl_shell_save_completed(bool success){if(save_transition_result==1)save_transition_result=success?2:3;}
extern "C" void bsl_shell_show_inspector(){tab=1;if(!user_hidden)drawer=true;}
extern "C" void bsl_shell_submit(const char* id,double value){submit(id,value);}
extern "C" bool bsl_shell_pop(char* id,int capacity,double* value){auto& queue=priority_commands.empty()?commands:priority_commands;
 if(queue.empty())return false;
 auto c=std::move(queue.front());queue.pop_front();snprintf(id,capacity,"%s",c.id.c_str());*value=c.value;command_target=c.target;command_drop=c.drop;command_has_drop=c.id=="palette.drop"||c.id=="view.sample";return true;}
extern "C" bool bsl_shell_pick_locked(BslPickCategory category){return category>=0&&category<BSL_PICK_CATEGORY_COUNT&&pick_locks[category];}
extern "C" bool bsl_shell_pick_lock_test_set(BslPickCategory category,bool locked){if(!ps_lab_automatic()||!std::getenv("BSL_SHELL_CHECK")||category<0||category>=BSL_PICK_CATEGORY_COUNT)return false;pick_locks[category]=locked;return true;}
extern "C" void bsl_shell_request_drop(int kind,int index,float x,float y){commands.push_back({"palette.drop",double(index),state.selection,{kind,index,x,y}});}
extern "C" bool bsl_shell_drop_payload(BslShellDrop* out){if(!command_has_drop||!out)return false;*out=command_drop;return true;}
extern "C" uint64_t bsl_shell_command_target(){return command_target;}
extern "C" bool bsl_shell_terrain_guides(){return terrain_guides;}
extern "C" void bsl_shell_detach(){ps_hub_wall_detach();ps_lighting_study_detach();ps_ui_detach();visible=false;commands.clear();priority_commands.clear();previous_selection=0;previous_shape=0;previous_tool=-1;editing=was_editing=false;view_middle=view_dragging=palette_active=palette_released=false;view_keys=false;regions.clear();}
extern "C" bool bsl_shell_keyboard(){if(ps_lab_automatic())return true;if(!ready||!visible)return false;if(ps_hub_open()||ps_project_ui_open()||ps_lighting_study_captures())return true;if(std::getenv("BSL_SHELL_CHECK")&&!editing)return true;return editing?(keyboard||handled||blocked):game_ui_capture;}
extern "C" bool bsl_shell_block_editor(){return blocked||handled||view_middle||ps_project_ui_open();}
extern "C" bool bsl_shell_navigation_keyboard(){return view_keys;}
extern "C" bool bsl_shell_file_capture(const char* path){bool ok;auto bytes=raw_file(path,ok);if(ok)baselines[path]=std::move(bytes);return ok;}
extern "C" bool bsl_shell_file_unchanged(const char* path){bool ok;auto bytes=raw_file(path,ok);auto found=baselines.find(path);return ok&&found!=baselines.end()&&found->second==bytes;}
extern "C" void bsl_shell_event(ALLEGRO_EVENT* e){
 if(!ready)return;
 // Owned automatic scenarios supply their input; desktop activity must not mix into it.
 // Explicit native focus checks set test_injecting and still exercise these paths. Signed: President.
 if(ps_lab_automatic()&&!test_injecting&&((e->type>=ALLEGRO_EVENT_JOYSTICK_AXIS&&e->type<=ALLEGRO_EVENT_MOUSE_WARPED)||e->type==ALLEGRO_EVENT_DISPLAY_SWITCH_OUT||e->type==ALLEGRO_EVENT_DISPLAY_SWITCH_IN))return;
 ImGui_ImplAllegro5_ProcessEvent(e);
 if(editing&&focus&&!ps_hub_open()&&!ps_project_ui_open()){
  const bool popup=ImGui::IsPopupOpen("",ImGuiPopupFlags_AnyPopupId);
  if(e->type==ALLEGRO_EVENT_MOUSE_BUTTON_DOWN&&e->mouse.button==3&&!popup){
   view_middle=true;view_dragging=false;view_sample=view_canvas(e->mouse.x,e->mouse.y);
   view_start_x=view_last_x=e->mouse.x;view_start_y=view_last_y=e->mouse.y;
  }
  if(e->type==ALLEGRO_EVENT_MOUSE_AXES&&view_middle){
   float x=e->mouse.x,y=e->mouse.y;
   if(!view_dragging&&std::hypot(x-view_start_x,y-view_start_y)>=6){view_dragging=true;submit("cancel");}
   if(view_dragging){
    if(commands.size()>=2 && commands.back().id=="view.pan_y" && commands[commands.size()-2].id=="view.pan_x"){
     commands[commands.size()-2].value+=x-view_last_x;
     commands.back().value+=y-view_last_y;
    }else{submit("view.pan_x",x-view_last_x);submit("view.pan_y",y-view_last_y);}
   }
   view_last_x=x;view_last_y=y;
  }
  if(e->type==ALLEGRO_EVENT_MOUSE_BUTTON_UP&&e->mouse.button==3&&view_middle){
   if(!view_dragging&&view_sample&&view_canvas(e->mouse.x,e->mouse.y)){if(ps_hub_wall_open())ps_hub_wall_sample(view_start_x,view_start_y);else if(!ps_hub_background_arranging())commands.push_back({"view.sample",0,state.selection,{-1,0,view_start_x,view_start_y}});}
   view_middle=view_dragging=false;release_block=true;
  }
  if(e->type==ALLEGRO_EVENT_MOUSE_AXES&&e->mouse.dz&&!popup&&view_canvas(e->mouse.x,e->mouse.y)){
   ALLEGRO_KEYBOARD_STATE keys;al_get_keyboard_state(&keys);
   if(al_key_down(&keys,ALLEGRO_KEY_LCTRL)||al_key_down(&keys,ALLEGRO_KEY_RCTRL))submit("view.zoom",e->mouse.dz);
  }
  if(e->type==ALLEGRO_EVENT_MOUSE_BUTTON_UP&&e->mouse.button==1&&palette_active)palette_released=true;
 }

 if(e->type==ALLEGRO_EVENT_DISPLAY_SWITCH_OUT){view_middle=view_dragging=palette_active=palette_released=false;focus=false;wait_release=true;submit("cancel");for(auto& o:owner)o=0;}
 if(e->type==ALLEGRO_EVENT_DISPLAY_SWITCH_IN)focus=true;
 if(e->type==ALLEGRO_EVENT_MOUSE_BUTTON_DOWN&&e->mouse.button<8)owner[e->mouse.button]=visible&&(hit(e->mouse.x,e->mouse.y)||ImGui::GetIO().WantCaptureMouse)?1:2;
 if(e->type==ALLEGRO_EVENT_MOUSE_BUTTON_UP&&e->mouse.button<8){if(owner[e->mouse.button]==1)release_block=true;owner[e->mouse.button]=0;}
}
extern "C" void bsl_shell_settings_save(){
 if(!ready||settings_path.empty())return;
 auto* cfg=al_create_config();char text[32];snprintf(text,sizeof text,"%.3f",scale);al_set_config_value(cfg,"editor","scale",text);al_set_config_value(cfg,"editor","drawer",drawer?"visible":"hidden");
 al_set_config_value(cfg,"editor","reduced_motion",reduced?"true":"false");al_set_config_value(cfg,"palette","wall_texture",ps_hub_wall_preference());al_set_config_value(cfg,"palette","background_source",ps_hub_background_picker_source());al_set_config_value(cfg,"palette","background_filter",ps_hub_background_picker_filter());PsPrefabPalettePrefs remembered{};ps_hub_prefab_preferences(&remembered);al_set_config_value(cfg,"prefab_palette","project",remembered.project);al_set_config_value(cfg,"prefab_palette","category",remembered.category);al_set_config_value(cfg,"prefab_palette","filter",remembered.filter);al_set_config_value(cfg,"prefab_palette","last",remembered.last);snprintf(text,sizeof text,"%.1f",remembered.scroll);al_set_config_value(cfg,"prefab_palette","scroll",text);al_set_config_value(cfg,"prefab_palette","snap",remembered.snap?"true":"false");
 if(previous_palette>=0&&previous_palette<3)search_by_palette[previous_palette]=search;
 for(int i=0;i<3;i++){char key[32];snprintf(key,sizeof key,"category%d",i);al_set_config_value(cfg,"palette",key,categories_by_palette[i].c_str());snprintf(key,sizeof key,"search%d",i);al_set_config_value(cfg,"palette",key,search_by_palette[i].c_str());snprintf(key,sizeof key,"choice%d",i);al_set_config_value(cfg,"palette",key,last_by_palette[i].c_str());snprintf(key,sizeof key,"scroll%d",i);snprintf(text,sizeof text,"%.1f",scroll_by_palette[i]);al_set_config_value(cfg,"palette",key,text);}

 auto temp=std::filesystem::u8path(settings_path+".tmp");auto* previous=al_get_new_file_interface();al_set_standard_file_interface();bool saved=al_save_config_file(temp.u8string().c_str(),cfg);al_set_new_file_interface(previous);
 if(saved){std::error_code error;std::filesystem::rename(temp,std::filesystem::u8path(settings_path),error);if(error){
#ifdef _WIN32
 MoveFileExW(temp.c_str(),std::filesystem::u8path(settings_path).c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
#endif
 }}
 al_destroy_config(cfg);
}
extern "C" void bsl_shell_tick(bool is_level){
 if(frame_open){ImGui::EndFrame();frame_open=false;ps_ui_frame(false);}ps_hub_wall_thumbs_collect();
 scene_level=is_level;if(!scene_level){visible=false;commands.clear();priority_commands.clear();return;}
 if(!ready)init();if(!ready)return;
 bsl_shell_snapshot(&state);editing=state.editing;if(state.presentation&&!editing&&!ps_hub_open()&&!ps_project_ui_open()){visible=false;return;}
 static std::string terrain_notice;
 if(state.terrain&&*state.message&&terrain_notice!=state.message){terrain_notice=state.message;if(terrain_notice.rfind("F12 edits",0)!=0)note("terrain",state.message,terrain_notice.find("refus")!=std::string::npos||terrain_notice.find("failed")!=std::string::npos||terrain_notice.find("overlaps")!=std::string::npos?2:0);}visible=true;handled=false;
 if(editing&&!was_editing){tool=0;tab=1;submit("tool",0);}
 bool reset_focus=!editing&&was_editing;if(reset_focus)bsl_shell_settings_save();was_editing=editing;
 ps::ui::icons_begin();auto& io=ImGui::GetIO();ImGui_ImplAllegro5_SetDisplay(al_get_current_display());ImGui_ImplAllegro5_NewFrame();ps_ui_input();
 ImGui::GetStyle().FontScaleMain=scale;io.MouseDrawCursor=editing||log_open||details||help||icon_legend_open||std::getenv("PS_UI_PILOT")||ps_ui_menu_active()||ps_hub_open()||ps_project_ui_open()||ps_lighting_study_visible();
 ImGui::NewFrame();frame_open=true;ps_ui_frame(true);if(reset_focus){ImGui::ClearActiveID();ImGui::SetWindowFocus(nullptr);keyboard=false;}
 width=io.DisplaySize.x;height=io.DisplaySize.y;regions.clear();
 keyboard=io.WantCaptureKeyboard;ALLEGRO_MOUSE_STATE mouse;al_get_mouse_state(&mouse);
 // Graphite. A release outside the display can leave a panel or pan owning
 // the canvas. Allow the queued up event a frame before cancelling a lost drag.
 static unsigned missing_up=0;
 if(!editing||!focus||ps_lab_automatic())missing_up=0;
 else{
  unsigned released=0;
  for(unsigned button=1;button<8;++button){
   unsigned bit=1u<<(button-1);
   if(!owner[button]||(mouse.buttons&bit))continue;
   released|=bit;
   if(!(missing_up&bit))continue;
   owner[button]=0;
   if(button==3)view_middle=view_dragging=view_sample=false;
   if(button==1&&palette_active){
    palette_active=palette_released=false;
    ImGui::ClearDragDrop();
   }
   if(button<=ImGuiMouseButton_COUNT&&io.MouseDown[button-1])
    io.AddMouseButtonEvent(int(button-1),false);
   release_block=true;
  }
  missing_up=released;
 }
 ALLEGRO_KEYBOARD_STATE held_keys;al_get_keyboard_state(&held_keys);bool held_key=false;for(int k=1;k<ALLEGRO_KEY_MAX;k++)held_key|=al_key_down(&held_keys,k);
 if(io.WantTextInput&&held_key)wait_release=true;
 if(wait_release&&mouse.buttons==0&&!held_key){wait_release=false;release_block=true;}
 if(editing||ps_hub_open())menu();
 if(editing&&!ps_hub_open()){
  if(!user_hidden&&((state.selection&&state.selection!=previous_selection)||state.selected_shape!=previous_shape)){drawer=true;tab=1;}
  previous_selection=state.selection;previous_shape=state.selected_shape;
  if(previous_tool!=state.tool){if(!user_hidden){drawer=true;tab=state.tool==0?1:0;}palette_kind=state.tool==1?2:state.tool==4?1:0;previous_tool=state.tool;}
  toolbar();
 }
 if(!io.WantTextInput&&ps::ui::pressed("database")){ps_hub_toggle();handled=true;}
 status_bar();if(editing&&!ps_hub_open()){right_drawer(std::min(.1f,io.DeltaTime));scene_tree();terrain_options_window();wall_options_window();ps_hub_prefab_capture_frame();}if(!ps_hub_open())dialogs();
 if(icon_legend_open){ps::ui::icon_legend(&icon_legend_open);++icon_legend_draws;}ps_hub_frame();ps_project_ui();ps_lighting_study_frame(editing);bsl_host_authoring_pause(ps_hub_open()||ps_lighting_study_visible());if(ps_project_ui_open()){view_middle=view_dragging=palette_active=palette_released=false;}
 if(editing&&!ps_hub_open()&&!ps_project_ui_open()){ps_hub_prefab_draft_preview();ps_hub_prefab_outline();}
 bool prefab_handled=false;bool prefab_capture=ps_hub_prefab_place_view(editing&&!state.readonly&&!ps_hub_open()&&!ps_project_ui_open()&&!help&&!details&&!icon_legend_open,view_canvas(io.MousePos.x,io.MousePos.y)&&(ps_hub_prefab_palette_drag_active()||(!io.WantCaptureMouse&&owner[1]!=1&&!ImGui::IsAnyItemActive()))&&!ImGui::IsPopupOpen("",ImGuiPopupFlags_AnyPopupId),focus,view_middle||io.MouseWheel!=0,&prefab_handled);if(prefab_handled){handled=true;wait_release=true;}
 bool wall_handled=false;bool wall_capture=ps_hub_wall_view(editing&&!prefab_capture&&!ps_hub_open()&&!ps_project_ui_open()&&!help&&!details&&!icon_legend_open&&view_canvas(io.MousePos.x,io.MousePos.y)&&!io.WantCaptureMouse&&owner[1]!=1&&!ImGui::IsAnyItemActive(),focus,view_middle||io.MouseWheel!=0,&wall_handled);handled|=wall_handled;if(editing&&!ps_hub_open())ps_hub_wall_maintain();
 bool background_handled=false;bool background_capture=ps_hub_background_view(editing&&!prefab_capture&&!ps_hub_wall_open()&&!ps_hub_open()&&!ps_project_ui_open()&&tab==2&&drawer&&!help&&!details&&!icon_legend_open&&!ImGui::IsPopupOpen("",ImGuiPopupFlags_AnyPopupId),view_canvas(io.MousePos.x,io.MousePos.y)&&!io.WantCaptureMouse&&owner[1]!=1&&!ImGui::IsAnyItemActive(),focus,view_middle||io.MouseWheel!=0,&background_handled);handled|=background_handled;
 view_keys=editing&&!prefab_capture&&!ps_hub_open()&&focus&&!io.WantTextInput&&!ImGui::IsPopupOpen("",ImGuiPopupFlags_AnyPopupId)&&!help&&!details&&!icon_legend_open&&!ImGui::IsAnyItemActive();
 if(editing&&!prefab_capture&&!ps_hub_open()&&!wall_capture&&!io.WantTextInput&&!ImGui::IsPopupOpen("",ImGuiPopupFlags_AnyPopupId)){
  if(!handled&&focus&&!background_capture&&!ps_project_ui_open()&&!ps_hub_wall_open()&&!ps_lighting_study_captures()&&!help&&!details&&!icon_legend_open&&!ImGui::IsAnyItemActive()&&(state.tool==4||(state.tool==0&&state.selection_kind==BSL_SELECTION_DECORATION))&&ps::ui::pressed("decoration.rotate")){submit("decoration.rotate");handled=true;}
  if(!handled&&!background_capture&&!help&&!details&&!icon_legend_open&&(ImGui::IsKeyPressed(ImGuiKey_Escape,false)||(view_canvas(io.MousePos.x,io.MousePos.y)&&ImGui::IsMouseClicked(ImGuiMouseButton_Right)))&&bsl_shell_knife_cancel()){handled=true;wait_release=true;}
  if(!handled&&!background_capture&&!help&&!details&&!icon_legend_open&&(ImGui::IsKeyPressed(ImGuiKey_Escape,false)||(view_canvas(io.MousePos.x,io.MousePos.y)&&ImGui::IsMouseClicked(ImGuiMouseButton_Right)))&&(bsl_shell_decoration_drag_active()||bsl_shell_group_drag_active())){submit("cancel");handled=true;wait_release=true;}
  if(!handled&&!background_capture&&!help&&!details&&!icon_legend_open&&(ImGui::IsKeyPressed(ImGuiKey_Escape,false)||(view_canvas(io.MousePos.x,io.MousePos.y)&&ImGui::IsMouseClicked(ImGuiMouseButton_Right)))&&bsl_shell_terrain_move_active()){submit("cancel");handled=true;wait_release=true;}
  if(!handled&&!background_capture&&!help&&!details&&!icon_legend_open&&(ImGui::IsKeyPressed(ImGuiKey_Escape,false)||(view_canvas(io.MousePos.x,io.MousePos.y)&&ImGui::IsMouseClicked(ImGuiMouseButton_Right)))&&bsl_cell_cancel_line()){handled=true;wait_release=true;}
  if(!handled&&ps::ui::pressed("resume")){submit("resume");handled=true;}
  if(!io.KeyCtrl&&ps::ui::pressed("tools")){submit("tool",state.tool==1?2:1);handled=true;}
  const ImGuiKey overlays[]={ImGuiKey_F3,ImGuiKey_F4,ImGuiKey_F5,ImGuiKey_None,ImGuiKey_F2,ImGuiKey_F7};for(int i=0;i<6;i++)if(i!=3&&ImGui::IsKeyPressed(overlays[i],false)){bsl_shell_debug_set(bsl_shell_debug_get()^(1u<<i));handled=true;}
  if(io.KeyCtrl&&ImGui::IsKeyPressed(ImGuiKey_F6,false)){bsl_shell_debug_set(bsl_shell_debug_get()^8u);handled=true;}
  if(ps::ui::pressed("help")){help=!help;handled=true;}
  if(!background_capture&&ps::ui::pressed("save")){submit("save");handled=true;}
  if(!background_capture&&ps::ui::pressed("terrain.reload_materials")){submit("terrain.reload_materials");handled=true;}else if(!background_capture&&ps::ui::pressed("reload")){want_depart("reload");handled=true;}
  if(!background_capture&&ps::ui::pressed("undo")){submit("undo");handled=true;}
  if(!background_capture&&ps::ui::pressed("redo")){submit("redo");handled=true;}
  if(!background_capture&&ps::ui::pressed("delete")){submit("delete");handled=true;}
  if(ps::ui::pressed("events")){submit("tool",3);handled=true;}
  if(ps::ui::pressed("inspect")){if(ps_hub_wall_open())ps_hub_wall_toggle();submit("tool",0);handled=true;}
  if(ps::ui::pressed("palette")){drawer=true;user_hidden=false;tab=0;submit("tool",2);handled=true;}
  if(ps::ui::pressed("home")){submit("home");handled=true;}
  if(ps::ui::pressed("door.next")){submit("door",1);handled=true;}
  if(ps::ui::pressed("door.previous")){submit("door",-1);handled=true;}
 }
 if(!io.WantTextInput&&ImGui::IsKeyPressed(ImGuiKey_Escape,false)&&(help||details||icon_legend_open)){help=details=icon_legend_open=false;handled=true;wait_release=true;}
 if(!io.WantTextInput&&!ImGui::IsPopupOpen("",ImGuiPopupFlags_AnyPopupId)&&ps::ui::pressed("log")){log_open=!log_open;handled=true;}
 if(editing&&!prefab_capture&&!ps_hub_open()&&!wall_capture)palette_drag();
 if(editing&&!ps_hub_open()&&view_canvas(mouse.x,mouse.y)&&!io.WantCaptureMouse&&!ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow)&&!ImGui::IsPopupOpen("",ImGuiPopupFlags_AnyPopupId)&&!palette_active&&
    (ImGui::IsMouseClicked(ImGuiMouseButton_Left)||ImGui::IsMouseClicked(ImGuiMouseButton_Middle))){
  ImGui::ClearActiveID();ImGui::SetWindowFocus(nullptr);keyboard=false;
 }
 bool world=false,ui=false;for(int o:owner){world|=o==2;ui|=o==1;}
 if(world&&hit(mouse.x,mouse.y)&&(mouse.buttons&3)&&!view_middle){submit("cancel");wait_release=true;}
 blocked=prefab_capture||wall_capture||background_capture||ps_hub_open()||!focus||wait_release||release_block||ui||(!world&&(hit(mouse.x,mouse.y)||io.WantCaptureMouse));
 game_ui_capture=(keyboard&&((!ps_ui_enabled()&&!ps_ui_menu_active())||io.WantTextInput||ImGui::IsAnyItemActive()))||handled||ui||release_block||wait_release||!focus;
 release_block=false;
 if(save_and_lab&&save_transition_result>=2){if(save_transition_result==2&&!state.terrain_dirty&&!state.placements_dirty&&!ps_hub_has_drafts()&&!ps_hub_level_record_dirty())submit(("lab."+lab_intent).c_str());else note("save","Lab was not started: some edits could not be saved or resolved.",2);save_and_lab=false;save_transition_result=0;}
 if((save_and_resume||save_and_reload||save_and_menu)&&save_transition_result>=2){if(save_transition_result==2&&!state.terrain_dirty&&!state.placements_dirty&&!ps_hub_level_record_dirty()&&(!save_and_menu||!ps_hub_has_drafts()))submit(save_and_menu?"mainmenu":save_and_reload?"reload":"resume");else note("save","Save incomplete; remaining edits are retained.",2);save_and_resume=save_and_reload=save_and_menu=false;save_transition_result=0;}
 test_tick();
}
extern "C" void bsl_shell_render(){
 if(!ready||!visible||!frame_open)return;
 ps_lighting_study_render();if(!ps_hub_open())ps_ui_tools();
 if(editing&&state.vector_terrain&&state.tool==0&&state.selected_shape>0&&!state.selection&&!state.readonly&&!ps_hub_open()&&!ps_project_ui_open()){auto& io=ImGui::GetIO();if(view_canvas(io.MousePos.x,io.MousePos.y)&&!io.WantCaptureMouse&&!ImGui::IsPopupOpen("",ImGuiPopupFlags_AnyPopupId)){const char* icon=(io.KeyAlt||bsl_shell_knife_active())?"cursor.knife":io.KeyCtrl?"cursor.remove":io.KeyShift?"cursor.insert":nullptr;const char* text=(io.KeyAlt||bsl_shell_knife_active())?"K":io.KeyCtrl?"-":"+";if(icon){auto* draw=ImGui::GetForegroundDrawList();ImVec2 pos(io.MousePos.x+14,io.MousePos.y+14);if(!ps::ui::icon_at(icon,pos,24,draw)){draw->AddRectFilled(pos,ImVec2(pos.x+20,pos.y+20),IM_COL32(18,42,52,240),3);draw->AddRect(pos,ImVec2(pos.x+20,pos.y+20),IM_COL32(90,220,220,255),3);draw->AddText(ImVec2(pos.x+5,pos.y+1),IM_COL32(255,255,255,255),text);}}}}
 ImGui::Render();frame_open=false;ps_ui_frame(false);
 ImGui_ImplAllegro5_RenderDrawData(ImGui::GetDrawData());ps::ui::rendered();ps_hub_wall_thumbs_collect();
 bsl_shell_terrain_thumbs_collect();
 const char* report=std::getenv("BSL_SHELL_SCREENSHOT");static int frame=0;
 if(report&&editing&&(++frame==60||final_capture)){auto* previous=al_get_new_file_interface();al_set_standard_file_interface();al_save_bitmap(report,al_get_backbuffer(al_get_current_display()));al_set_new_file_interface(previous);if(final_capture){std::ofstream marker(std::filesystem::u8path(std::string(report)+".ready"));marker<<"rendered";final_capture=false;}}
}
extern "C" void bsl_shell_shutdown(){if(!ready)return;if(frame_open){ImGui::EndFrame();frame_open=false;ps_ui_frame(false);}ps_lighting_study_detach();ps_hub_wall_detach();ps_hub_wall_thumbs_collect();ps_hub_shutdown();ps_project_ui_reset();ps_ui_shutdown();ps::ui::icons_clear();if(pick_lock_chest){al_destroy_bitmap(pick_lock_chest);pick_lock_chest=nullptr;}pick_lock_chest_attempted=false;pick_lock_root.clear();bsl_shell_settings_save();bsl_shell_terrain_thumbs_collect();ImGui_ImplAllegro5_Shutdown();ImGui::DestroyContext();ready=false;}
namespace {
void test_pointer(int type,float x,float y,int button=0){
 test_injecting=true;ALLEGRO_EVENT event{};event.type=type;event.mouse.display=al_get_current_display();event.mouse.x=(int)x;event.mouse.y=(int)y;event.mouse.button=button;bsl_shell_event(&event);test_injecting=false;
}
} // namespace
extern "C" void bsl_shell_wall_focus(){drawer=true;user_hidden=false;tab=1;}
extern "C" void bsl_shell_wall_test_show(){if(!ps_lab_automatic())return;ps_hub_wall_toggle();drawer=true;user_hidden=false;tab=1;}
extern "C" void bsl_shell_wall_test_pointer(int type,float x,float y){if(!ps_lab_automatic())return;test_pointer(type==0?ALLEGRO_EVENT_MOUSE_AXES:type==1?ALLEGRO_EVENT_MOUSE_BUTTON_DOWN:ALLEGRO_EVENT_MOUSE_BUTTON_UP,x,y,type?1:0);}
namespace {
void test_view_capture(const char* report,const char* suffix){
 auto* shot=video_take_snapshot();if(!shot)throw std::runtime_error("View capture failed");
 auto* previous=al_get_new_file_interface();al_set_standard_file_interface();
 bool saved=al_save_bitmap((std::string(report)+suffix).c_str(),IMAGE2BITMAP(shot));
 al_set_new_file_interface(previous);image_destroy(shot);if(!saved)throw std::runtime_error("View capture write failed");
}
void test_tick(){
 const char* report=std::getenv("BSL_SHELL_CHECK");if(!report)return;
 static int step=0,frames=0,checks=0,drag_phase=0;static bool done=false;
 static bool passed=true;static std::string error;static int old_material=0,old_decoration_orientation=0;
 static unsigned long long generation=0;
 if(generation!=ps_lab_generation()){generation=ps_lab_generation();step=frames=checks=drag_phase=0;done=false;passed=true;error.clear();old_material=0;}
 if(done)return;++frames;
 {std::ofstream trace(std::filesystem::u8path(std::string(report)+".progress"));trace<<step<<" "<<state.tool<<" "<<state.material<<" "<<state.terrain_dirty<<" "<<state.placements_dirty;}

 try{
  if(step==2&&frames==3)ps::ui::native_capture((std::string(report)+".icons.png").c_str());
  if(ImGui::GetCurrentContext()->ErrorCountCurrentFrame)throw std::runtime_error("ImGui reported a layout/input error");
  auto check=[&](bool value,const char* why){if(!value)throw std::runtime_error(why);checks++;};
  if(step==0&&frames>15){bsl_cell_editor_open();step++;}
  else if(step==1&&editing&&frames>30){
   check(state.tool==0,"F12 entry is not Pick");
   check(ImGui::GetIO().Fonts!=nullptr,"font atlas missing");
   check(bsl_shell_palette_count(0)>0,"entity palette empty");
   for(auto* name:{"BOR Bar","BOR Bar Curve","BOR Bar Peak","BOR Bar Straight","BOR Ladder","BOR Moving Ledge","BOR Pole","BSL Alternate Michio","BSL Arcade Michio","BSL Event Anchor","BSL Permanent Checkpoint","BSL Pickup","BSL Progress Gate","BSL Sequence Exit","BSL Teleporter","BSL Temporary Checkpoint"}){auto missing=std::string("Missing custom editor icon: ")+name;check(sprite_animation_exists(name,0),missing.c_str());auto* frame=animation_image(sprite_get_animation(name,0),0);check(image_width(frame)==32&&image_height(frame)==32,"Custom marker is not a32px square");}
   check(bsl_shell_palette_count(2)>0,"material palette empty");
   check(actual_drawer_width<=width/4+.1f&&actual_drawer_width>0,"inspector width exceeds quarter");
   check(ImGui::GetIO().MouseDrawCursor,"editor pointer is not enabled");
   bool any=false;for(const auto& r:regions)if(r.hit(width-20,top+20))any=true;check(any,"drawer missing input region");
   check(bsl_shell_native_fixture(0),"actual placement/move/parameter transaction failed");
   check(bsl_shell_native_fixture(11),"Decoration rotation did not respect placement and pick modes or undo/redo");
   check(ps::ui::icon_available("object.BOR Pole")&&ps::ui::icon_available("command.save"),"Helper icons unavailable to editor");icon_legend_open=true;icon_legend_draws=0;ps::ui::icons_refresh();
   old_material=state.material;submit("tool",4);step=12;frames=0;
  }else if(step==12&&frames>8){
   check(state.tool==4&&state.ready_kind==1&&state.ready_index>=0,"Decoration placement fixture is unavailable");old_decoration_orientation=state.decoration_orientation;scene_hierarchy_view=false;ps::ui::native_key(ImGuiKey_R,true);step=13;frames=0;
  }else if(step==13&&frames>3){
   ps::ui::native_key(ImGuiKey_R,false);check(pick_lock_chest!=nullptr,"Category lock sprite did not load");scene_hierarchy_view=true;check(state.decoration_orientation==((old_decoration_orientation&3)|((old_decoration_orientation+4)&12)),"R did not rotate the ready decoration");submit("tool",1);step=2;frames=0;
  }else if(step==2&&frames>8){
   check(icon_legend_draws>0,"Helper icon legend did not render");icon_legend_open=false;check(std::filesystem::is_regular_file(std::filesystem::u8path(std::string(report)+".icons.png")),"Helper icon legend capture missing");
   check(state.tool==1,"terrain menu did not activate tool");char selection_error[256]="";int selection_checks=bsl_cell_selection_check(selection_error,sizeof selection_error);check(selection_checks>0,selection_error);checks+=selection_checks;
   check(bsl_shell_view_fixture(),"editor zoom limits/inverse mapping/anchor/pan changed gameplay camera");
   check(bsl_shell_terrain_preview_fixture(),"toolbar preview did not refresh without painting/uploading");
   submit("view.set",.2);
   submit("terrain.mode_set",2);submit("terrain.curve",.7);submit("grid",16);
   submit("terrain.material",(old_material+1)%state.materials);step++;frames=0;
  }else if(step==3&&frames>8){
   check(std::abs(state.zoom-.2f)<.001,"wide editor zoom not applied");test_view_capture(report,".wide.png");submit("view.set",8);submit("view.pan_x",3.5);submit("view.pan_y",-646.5);
   check(state.mode==2&&std::abs(state.curve-.7)<.01,"line controls did not reach terrain");
   check(state.grid==16,"brush/grid command failed");check(state.material!=old_material,"material selection failed");
   check(state.terrain_dirty,"authoring edit did not mark terrain dirty");submit("undo");step++;frames=0;
  }else if(step==4&&frames>8){
   check(std::abs(state.zoom-8)<.001,"close editor zoom not applied");test_view_capture(report,".close.png");submit("view.pan_x",-3.5);submit("view.pan_y",646.5);submit("view.reset");
   check(state.material==old_material,"contextual terrain undo failed");submit("redo");step++;frames=0;
  }else if(step==5&&frames>8){
   check(state.material!=old_material,"contextual terrain redo failed");test_view_capture(report,".selection.png");
   submit("terrain.material",old_material);submit("tool",2);step++;frames=0;
  }else if(step==6&&frames>8){
   check(state.tool==2,"Objects command did not leave terrain");
   int index=-1;for(int i=0;i<bsl_shell_palette_count(0);++i)if(!strcmp(bsl_shell_palette_name(0,i),"BOR Pole")){index=i;break;}
   check(index>=0,"drop fixture palette entry missing");
   if(drag_phase==0){
    check(bsl_shell_native_fixture(6),"cannot record pre-drop count");
    strcpy(search,"BOR Pole");drawer=true;user_hidden=false;tab=0;drag_phase++;frames=0;
   }else if(drag_phase==1&&test_palette_visible){
    test_pointer(ALLEGRO_EVENT_MOUSE_AXES,test_palette_row.x,test_palette_row.y);
    test_pointer(ALLEGRO_EVENT_MOUSE_BUTTON_DOWN,test_palette_row.x,test_palette_row.y,1);drag_phase++;frames=0;
   }else if(drag_phase==2){
    test_pointer(ALLEGRO_EVENT_MOUSE_AXES,width*.35f,height*.4f);drag_phase++;frames=0;
   }else if(drag_phase==3){
    if(!palette_active){auto& g=*ImGui::GetCurrentContext();std::fprintf(stderr,"Palette debug: focus%d tab%d tool%d owner%d active%u hovered%s mouse%.1f,%.1f down%d row%.1f,%.1f\n",int(focus),tab,state.tool,owner[1],unsigned(g.ActiveId),g.HoveredWindow?g.HoveredWindow->Name:"none",g.IO.MousePos.x,g.IO.MousePos.y,int(g.IO.MouseDown[0]),test_palette_row.x,test_palette_row.y);}
    check(palette_active,"real palette drag did not arm");
    test_pointer(ALLEGRO_EVENT_MOUSE_BUTTON_UP,width*.35f,height*.4f,1);drag_phase++;frames=0;
   }else if(drag_phase==4){
    check(!palette_active,"palette release was not consumed");search[0]=0;step++;frames=0;
   }
  }else if(step==7&&frames>8){
   check(bsl_shell_native_fixture(7),"palette release did not create exactly one instance");
   check(state.tool==2&&state.ready_kind==0&&state.ready_index>=0,"palette selection was not armed for placement");
   check(!strcmp(state.name,"BOR Pole"),"palette drop did not place/select an instance");
   check(bsl_shell_native_fixture(5),"drop placement undo/redo failed");submit("tool",0);
   auto before=state.selection;drawer=false;user_hidden=true;
   note("test","Repeated diagnostic",1);note("test","Repeated diagnostic",1);
   check(log.back().count==2,"diagnostic repeats are not coalesced");
   check(log.size()<=512,"diagnostic ring unbounded");
   check(state.selection==before,"hiding drawer changed selection");
   drawer=true;user_hidden=false;tab=0;
   // Save through real protected owners, in the disposable runtime only.
   check(bsl_shell_native_fixture(8),"Cannot place/bind event anchor for inspector handoff");bsl_shell_snapshot(&state);submit("definition");step=70;frames=0;
  }else if(step==70&&frames>8){
   check(ps_hub_open(),"Inspector did not open integrated database");check(bsl_shell_native_fixture(9),"Inspector lost record/level/placement context");ps::ui::native_capture((std::string(report)+".definition.png").c_str());step=73;frames=0;
  }else if(step==73&&frames>8){
   ps_hub_native_close();check(bsl_shell_native_fixture(10),"Cannot unbind test anchor");bsl_shell_snapshot(&state);submit("definition");step=71;frames=0;
  }else if(step==71&&frames>8){
   check(!ps_hub_open(),"Unbound anchor opened an unrelated definition");check(editing,"Database navigation left the level editor");check(ps_hub_native_level_save_fixture(0),"Cannot prepare level-record save fixture");submit("save");step=8;frames=0;
  }else if(step==8&&frames>8){
   check(!state.terrain_dirty&&!state.placements_dirty,"Save all did not clear both documents");check(ps_hub_native_level_save_fixture(1),"Level save missed the current record or saved an unrelated draft");
   check(bsl_shell_file_unchanged(state.level),"saved level baseline did not refresh");
   check(bsl_shell_native_fixture(1),"saved placement/parameters failed round trip");
   check(bsl_shell_native_fixture(2),"failed level save changed its original or cleared dirty state");
   check(bsl_shell_native_fixture(3),"external level edit was not refused safely");
   submit("save");
   test_injecting=true;ALLEGRO_EVENT pointer{};pointer.type=ALLEGRO_EVENT_MOUSE_BUTTON_DOWN;pointer.mouse.display=al_get_current_display();pointer.mouse.button=1;pointer.mouse.x=15;pointer.mouse.y=10;bsl_shell_event(&pointer);
   check(owner[1]==1,"UI press was not captured");
   pointer.type=ALLEGRO_EVENT_MOUSE_AXES;pointer.mouse.x=(int)(width*.5f);pointer.mouse.y=(int)(height*.5f);bsl_shell_event(&pointer);
   check(owner[1]==1,"UI drag lost ownership outside its panel");
   pointer.type=ALLEGRO_EVENT_MOUSE_BUTTON_UP;bsl_shell_event(&pointer);check(release_block&&owner[1]==0,"UI release leaked to the canvas");
   ALLEGRO_EVENT focus_event{};focus_event.display.source=al_get_current_display();focus_event.type=ALLEGRO_EVENT_DISPLAY_SWITCH_OUT;bsl_shell_event(&focus_event);check(wait_release&&!focus,"focus loss did not cancel captures");focus_event.type=ALLEGRO_EVENT_DISPLAY_SWITCH_IN;bsl_shell_event(&focus_event);test_injecting=false;

   const unsigned original=bsl_shell_debug_get();bsl_shell_debug_set(original^2u);check(bsl_shell_debug_get()==(original^2u),"independent overlay command failed");bsl_shell_debug_set(original);
   log_open=true;step++;frames=0;
  }else if(step==9&&frames>75){
   check(state.tool==0,"capture changed selected tool");
   submit("resume");step++;frames=0;
  }else if(step==10&&frames>15){
   check(!editing,"resume from editor failed");
   check(std::filesystem::is_regular_file(std::filesystem::u8path(settings_path)),"machine-local UI preferences were not saved");
   if(std::getenv("BSL_PHYSICS_LAB"))check(bsl_shell_native_fixture(4),"physics props did not reconstruct after editor resume");
   bsl_cell_editor_open();step++;frames=0;
  }else if(step==11&&frames>10){
   check(editing&&state.tool==0,"re-entry did not restore neutral selection");
   done=true;
  }
 }catch(const std::exception& e){passed=false;error=e.what();done=true;}
 if(done){
  final_capture=true;
  std::ofstream out(std::filesystem::u8path(report));
  out<<"{\"passed\":"<<(passed?"true":"false")<<",\"checks\":"<<checks<<",\"error\":\""<<error<<"\",\"width\":"<<width<<",\"height\":"<<height<<",\"signed\":\"President\"}\n";
 }
}
}

extern "C" bool ps_editor_depth_ui_check(bool open){
 if(!ps_lab_automatic())return false;
 if(open){
  bsl_cell_editor_open();
  drawer=true;
  user_hidden=false;
  tab=1;
  depth_inspector_drawn=false;
  depth_inspector_probe=true;
  return true;
 }
 depth_inspector_probe=false;
 return depth_inspector_drawn;
}

extern "C" int ps_editor_bevel_ui_check(int phase){
 if(!ps_lab_automatic()||!ready)return -1;auto& io=ImGui::GetIO();
 if(phase==0){bsl_cell_editor_open();drawer=true;user_hidden=false;tab=1;bsl_shell_submit("tool",0);bsl_shell_submit("view.set",.65);return 1;}
 if(phase==1){if(!editing||!material_preview_drawn)return -1;io.AddMousePosEvent(material_combo_point.x,material_combo_point.y);return 1;}
 if(phase==2){io.AddMouseWheelEvent(0,-1);return 1;}
 if(phase==3)return state.material==1&&material_preview_drawn?1:-1;
 if(phase==4){io.AddMouseWheelEvent(0,1);return 1;}
 if(phase==5){if(state.material!=0)return -1;io.AddMouseButtonEvent(0,true);return 1;}
 if(phase==6){io.AddMouseButtonEvent(0,false);return 1;}
 if(phase==7)return material_preview_rows>0?1:-1;
 if(phase==8){io.AddKeyEvent(ImGuiKey_Escape,true);return 1;}
 if(phase==9){io.AddKeyEvent(ImGuiKey_Escape,false);return editing?1:-1;}
 return -1;
}

extern "C" void bsl_shell_background_open(){ps_hub_wall_detach();drawer=true;user_hidden=false;tab=2;progress=1;}
