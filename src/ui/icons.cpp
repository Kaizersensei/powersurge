// The original sheet is sampled in-place; no raster resizing or generated replacement art. Signed: President.
#include "icons.hpp"
#include "imgui_internal.h"
#include "../editor_shell/shell.h"
#include <allegro5/allegro.h>
#include <allegro5/allegro_image.h>
extern "C" {
#include "../core/asset.h"
}
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
namespace {
using Json=nlohmann::json;
struct Tile {int column,row;std::string meaning;};
ALLEGRO_BITMAP* atlas=nullptr;std::string project;std::map<std::string,Tile> tiles;std::map<std::string,std::string> buttons,bindings;
bool refresh=false;int cell=32,columns=0,rows=0;float maximum=32,gap=6;
void require(bool condition,const char* why){if(!condition)throw std::runtime_error(why);}
int integer(const Json& j,const char* key,int lo,int hi){auto& n=j.at(key);require(n.is_number_integer()&&n.get<double>()>=lo&&n.get<double>()<=hi,"Invalid icon catalog integer");return n.get<int>();}
std::string content(const char* name,size_t limit){auto* f=al_fopen(asset_path(name),"rb");require(f,"Missing icon asset");struct Close {ALLEGRO_FILE* f;~Close(){al_fclose(f);}} close{f};auto size=al_fsize(f);require(size>0&&size<=int64_t(limit),"Icon asset exceeds limit");std::string s(size_t(size),'\0');require(al_fread(f,s.data(),s.size())==s.size(),"Cannot read icon asset");return s;}
void load(){
 auto j=Json::parse(content("ui/helper-icons.json",256*1024));require(integer(j,"format",1,1)==1&&integer(j,"cell_px",32,32)==32,"Unsupported icon catalog");cell=32;columns=integer(j,"columns",1,128);maximum=float(integer(j,"max_display_px",1,32));gap=float(integer(j,"gap_px",0,16));
 auto path=j.at("image").get<std::string>();require(path.rfind("images/ui/",0)==0&&path.find("..")==path.npos&&path.find('\\')==path.npos&&path.size()<256&&path.size()>4&&path.substr(path.size()-4)==".png","Unsafe icon image path");
 auto png=content(path.c_str(),8*1024*1024);const unsigned char signature[]={137,80,78,71,13,10,26,10};require(png.size()>=26&&!memcmp(png.data(),signature,8),"Icon atlas must be PNG");auto number=[&](int offset){unsigned n=0;for(int i=0;i<4;i++)n=(n<<8)|static_cast<unsigned char>(png[offset+i]);return n;};auto width=number(16),height=number(20);require(width==unsigned(columns*cell)&&height>=32&&height%32==0&&width<=2048&&height<=2048,"Icon atlas grid/dimensions mismatch");rows=int(height)/cell;
 auto definitions=j.at("icons");require(definitions.is_object()&&!definitions.empty()&&definitions.size()<=1024,"Invalid icon definitions");std::set<std::pair<int,int>> occupied;
 for(auto it=definitions.begin();it!=definitions.end();++it){Tile t{integer(it.value(),"column",0,columns-1),integer(it.value(),"row",0,rows-1),it.value().at("meaning").get<std::string>()};require(!it.key().empty()&&it.key().size()<=128&&!t.meaning.empty()&&t.meaning.size()<=128&&occupied.emplace(t.column,t.row).second,"Invalid/duplicate icon cell");tiles.emplace(it.key(),std::move(t));}
 auto aliases=[&](const char* key,std::map<std::string,std::string>& target){auto& values=j.at(key);require(values.is_object()&&values.size()<=2048,"Invalid icon bindings");for(auto it=values.begin();it!=values.end();++it){auto id=it.value().get<std::string>();require(it.key().size()<=256&&tiles.count(id),"Unknown icon binding");target[it.key()]=id;}};aliases("buttons",buttons);aliases("bindings",bindings);
 struct Flags {int flags=al_get_new_bitmap_flags();Flags(){al_set_new_bitmap_flags(ALLEGRO_VIDEO_BITMAP);}~Flags(){al_set_new_bitmap_flags(flags);}} flags;
 // ImGui's Allegro backend uses straight-alpha blending; retain source RGB at translucent edges.
 atlas=al_load_bitmap_flags(asset_path(path.c_str()),ALLEGRO_NO_PREMULTIPLIED_ALPHA);require(atlas&&al_get_bitmap_width(atlas)==int(width)&&al_get_bitmap_height(atlas)==int(height),"Cannot decode icon atlas");
 if(j.contains("reserved")){auto& reserved=j.at("reserved");require(reserved.is_object()&&reserved.size()<=1024,"Invalid reserved icon cells");auto* lock=al_lock_bitmap(atlas,ALLEGRO_PIXEL_FORMAT_ANY,ALLEGRO_LOCK_READONLY);require(lock,"Cannot inspect reserved icon cells");try{for(auto it=reserved.begin();it!=reserved.end();++it){Tile t{integer(it.value(),"column",0,columns-1),integer(it.value(),"row",0,rows-1),it.value().at("meaning").get<std::string>()};require(!it.key().empty()&&it.key().size()<=128&&!t.meaning.empty()&&t.meaning.size()<=128&&occupied.emplace(t.column,t.row).second&&!tiles.count(it.key()),"Invalid/duplicate reserved icon cell");bool visible=false;for(int y=0;y<cell&&!visible;y++)for(int x=0;x<cell&&!visible;x++){float r,g,b,a;al_unmap_rgba_f(al_get_pixel(atlas,t.column*cell+x,t.row*cell+y),&r,&g,&b,&a);visible=a>0;}if(visible)tiles.emplace(it.key(),std::move(t));}}catch(...){al_unlock_bitmap(atlas);throw;}al_unlock_bitmap(atlas);}

}
const Tile* find(const char* key){if(!atlas||!key)return nullptr;auto alias=bindings.find(key);auto it=tiles.find(alias==bindings.end()?key:alias->second);return it==tiles.end()?nullptr:&it->second;}
std::string visible_label(const char* text){std::string s=text?text:"";return s.substr(0,s.find("##"));}
std::string button_key(const char* label,const char* key){if(key)return key;auto found=buttons.find(visible_label(label));return found==buttons.end()?std::string{}:found->second;}
float side(float requested=0){return std::floor(std::max(1.f,std::min({float(cell),maximum,requested>0?requested:ImGui::GetFontSize()})));}
float prefix(const char* key){return find(key)?side()+gap:0;}
void raster(const Tile& tile,ImVec2 a,float s,ImDrawList* draw){
 const float w=float(al_get_bitmap_width(atlas)),h=float(al_get_bitmap_height(atlas));ImVec2 uv0(tile.column*cell/w,tile.row*cell/h),uv1((tile.column+1)*cell/w,(tile.row+1)*cell/h);
 a.x=std::round(a.x);a.y=std::round(a.y);draw->AddImage((ImTextureID)(intptr_t)atlas,a,ImVec2(a.x+s,a.y+s),uv0,uv1,ImGui::GetColorU32(ImVec4(1,1,1,1)));
}
void item_content(const char* label,const Tile& tile,ImVec2 alignment,bool framed){
 if(!ImGui::IsItemVisible())return;auto lo=ImGui::GetItemRectMin(),hi=ImGui::GetItemRectMax();auto text=visible_label(label);auto dimensions=ImGui::CalcTextSize(text.c_str());const float s=side(std::min(ImGui::GetFontSize(),hi.y-lo.y)),padding=framed?ImGui::GetStyle().FramePadding.x:0;
 float available=std::max(0.f,hi.x-lo.x-2*padding),combined=s+gap+dimensions.x;float x=lo.x+padding+std::max(0.f,(available-combined)*alignment.x);
 auto* draw=ImGui::GetWindowDrawList();draw->PushClipRect(lo,hi,true);raster(tile,ImVec2(x,lo.y+std::max(0.f,(hi.y-lo.y-s)*alignment.y)),s,draw);draw->AddText(ImVec2(x+s+gap,lo.y+std::max(0.f,(hi.y-lo.y-dimensions.y)*alignment.y)),ImGui::GetColorU32(ImGuiCol_Text),text.c_str());draw->PopClipRect();
}
}
namespace ps::ui {
void icons_clear(){if(atlas)al_destroy_bitmap(atlas);atlas=nullptr;tiles.clear();buttons.clear();bindings.clear();project.clear();}
void icons_refresh(){refresh=true;}
void icons_begin(){const char* root=asset_gamedir();std::string next=root?root:"";if(next==project&&!refresh)return;icons_clear();refresh=false;project=next;try{load();}catch(const std::exception& e){if(atlas)al_destroy_bitmap(atlas);atlas=nullptr;tiles.clear();buttons.clear();bindings.clear();bsl_shell_note("icons",e.what(),1);}}
bool icon_available(const char* key){return find(key)!=nullptr;}
float icon_space(const char* key){return prefix(key);}
bool icon_at(const char* key,ImVec2 position,float size,ImDrawList* draw){auto* tile=find(key);if(!tile)return false;raster(*tile,position,side(size),draw?draw:ImGui::GetWindowDrawList());return true;}
bool icon_inline(const char* key,float size){auto* tile=find(key);if(!tile)return false;auto s=side(size);auto p=ImGui::GetCursorScreenPos();raster(*tile,p,s,ImGui::GetWindowDrawList());ImGui::Dummy(ImVec2(s,s));return true;}
bool icon_button(const char* label,const ImVec2& requested,const char* key){
 if(ImGui::GetCurrentWindow()->SkipItems)return ImGui::Button(label,requested);
 auto id=button_key(label,key);auto* tile=find(id.c_str());if(!tile)return ImGui::Button(label,requested);
 auto size=requested;auto text=visible_label(label);if(size.x==0)size.x=ImGui::CalcTextSize(text.c_str()).x+prefix(id.c_str())+2*ImGui::GetStyle().FramePadding.x;
 ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(0,0,0,0));bool clicked=ImGui::Button(label,size);ImGui::PopStyleColor();item_content(label,*tile,ImGui::GetStyle().ButtonTextAlign,true);return clicked;
}
bool icon_selectable(const char* label,bool selected,ImGuiSelectableFlags flags,const ImVec2& size,const char* key){
 if(ImGui::GetCurrentWindow()->SkipItems)return ImGui::Selectable(label,selected,flags,size);
 auto* tile=find(key);if(!tile)return ImGui::Selectable(label,selected,flags,size);
 ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(0,0,0,0));bool clicked=ImGui::Selectable(label,selected,flags,size);ImGui::PopStyleColor();item_content(label,*tile,ImVec2(0,.5f),false);return clicked;
}
void icon_legend(bool* open){
 if(!*open)return;auto viewport=ImGui::GetIO().DisplaySize;ImGui::SetNextWindowSize(ImVec2(std::min(900.f,viewport.x),std::min(650.f,viewport.y)),ImGuiCond_Appearing);ImGui::Begin("UI icon legend",open,ImGuiWindowFlags_NoSavedSettings);
 ImGui::TextWrapped("Original32px cells; nearest sampling, never enlarged. Text labels remain alongside icons. Grid coordinates below are one-based.");
 if(!atlas)ImGui::TextWrapped("Icon library unavailable; controls retain their text labels.");
 if(ImGui::BeginTable("Helper icons",ImGui::GetContentRegionAvail().x>=600?2:1)){
  // Source order helps the artist compare this view directly with the sheet.
  for(int row=0;row<rows;row++)for(int col=0;col<columns;col++)for(auto& entry:tiles)if(entry.second.row==row&&entry.second.column==col){ImGui::TableNextColumn();icon_inline(entry.first.c_str(),32);ImGui::SameLine();ImGui::TextWrapped("%s [%d,%d]",entry.second.meaning.c_str(),row+1,col+1);}
  ImGui::EndTable();
 }ImGui::End();
}
int icons_check(char* error,unsigned capacity){
 int count=0;try{auto check=[&](bool okay,const char* why){require(okay,why);++count;};check(atlas&&tiles.size()>=30,"Helper icon atlas missing/incomplete");check(!(al_get_bitmap_flags(atlas)&(ALLEGRO_MIN_LINEAR|ALLEGRO_MAG_LINEAR)),"Helper icons use linear sampling");check(side(200)<=32&&side(32)<=32&&side(16)==16,"Helper icons can exceed source size");check(!icon_available("unknown-test-icon"),"Unknown icon did not fall back to text");
  auto* lock=al_lock_bitmap(atlas,ALLEGRO_PIXEL_FORMAT_ANY,ALLEGRO_LOCK_READONLY);require(lock,"Cannot inspect icon raster");struct Unlock {ALLEGRO_BITMAP* b;~Unlock(){al_unlock_bitmap(b);}} unlock{atlas};
  for(auto& entry:tiles){int nonempty=0;for(int y=0;y<cell;y++)for(int x=0;x<cell;x++){float red,green,blue,alpha;al_unmap_rgba_f(al_get_pixel(atlas,entry.second.column*cell+x,entry.second.row*cell+y),&red,&green,&blue,&alpha);nonempty+=alpha>0;}check(nonempty>0,"Registered icon cell is empty");}
  check(icon_available("command.save")&&icon_available("section.Backgrounds")&&icon_available("object.BOR Ladder")&&icon_available("dialogue.confirm"),"Known UI bindings are missing");
  return count;
 }catch(const std::exception& e){if(error&&capacity)std::snprintf(error,capacity,"%s",e.what());return -1;}
}
}
