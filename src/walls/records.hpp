// Parametric rectangular walls; authored level properties, derived geometry only. Signed: President.
#pragma once
#include "../projection_length.hpp"
#include <nlohmann/json.hpp>
#include "../authoring/brightness.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <cctype>
#include <set>
#include <string>
#include <vector>
#include <stdexcept>
namespace ps::walls {
using Json=nlohmann::json;
inline void require(bool okay,const std::string& why){if(!okay)throw std::runtime_error(why);}
struct Rect {int x=0,y=0,w=0,h=0;};
struct Hole {std::string id,name,kind;Rect rect;};
struct Wall {std::string id,name,source;Rect rect;int left=8,top=8,right=8,bottom=8,route=0,depth_step=0;double brightness=1.,opacity=1.,z=0;bool foreground=false,solid=false,tile_center=true,tile_edges=true;std::vector<Hole> holes;std::vector<Rect> cells; Extrusion extrusion{}; bool depth_enabled=false,rear_cap=false; int hidden_faces=0; double wall_z=0;};
struct Layout {std::vector<Wall> walls;};
struct Quad {double x,y,w,h,sx,sy,sw,sh;};
inline int number(const Json& j,const char* key,int lo,int hi){require(j.contains(key)&&j[key].is_number_integer(),std::string(key)+": integer required");double n=j[key].get<double>();require(n>=lo&&n<=hi,std::string(key)+": out of range");return int(n);}
inline bool flag(const Json& j,const char* key,bool fallback){if(!j.contains(key))return fallback;require(j[key].is_boolean(),std::string(key)+": boolean required");return j[key].get<bool>();}
inline std::string text(const Json& j,const char* key){require(j.contains(key)&&j[key].is_string(),std::string(key)+": text required");auto s=j[key].get<std::string>();require(!s.empty()&&s.size()<=512&&std::all_of(s.begin(),s.end(),[](unsigned char c){return c>=32&&c!=127;}),std::string(key)+": invalid text");return s;}
inline Rect rect(const Json& j){require(j.is_array()&&j.size()==4,"Rectangle requires x/y/width/height");for(auto& n:j)require(n.is_number_integer()&&n.get<double>()>=-1048576&&n.get<double>()<=1048576,"Rectangle requires bounded integer pixels");Rect r{j[0].get<int>(),j[1].get<int>(),j[2].get<int>(),j[3].get<int>()};require(r.w>=1&&r.h>=1&&r.w<=4096&&r.h<=4096,"Wall/opening size must be1..4096px");return r;}
inline bool source_path(const std::string& s){if(s.size()<11||s.size()>512||(s.rfind("walls/",0)!=0&&s.rfind("images/walls/",0)!=0)||s[s.size()-4]!='.'||std::tolower(static_cast<unsigned char>(s[s.size()-3]))!='p'||std::tolower(static_cast<unsigned char>(s[s.size()-2]))!='n'||std::tolower(static_cast<unsigned char>(s[s.size()-1]))!='g')return false;std::string part;for(unsigned char c:s){if(c=='/' ){if(part.empty()||part=="."||part=="..")return false;part.clear();}else{if(c<32||c==127||c=='\\'||c==':'||c=='|'||c==';')return false;part+=char(c);}}return !part.empty()&&part!="."&&part!="..";}
inline Layout decode(const Json& j){Layout out;if(j.is_null())return out;require(j.is_object()&&number(j,"version",1,1)==1&&j.contains("instances")&&j["instances"].is_array()&&j["instances"].size()<=128,"Wall layout requires version1 and <=128 instances");std::set<std::string> ids;size_t pixels=0;
 for(auto& v:j["instances"]){Wall w;w.id=text(v,"id");require(w.id.size()<=128&&ids.insert(w.id).second,"Duplicate/invalid wall ID");w.name=text(v,"name");w.source=text(v,"source");require(source_path(w.source),"Wall PNG must be below walls/ or images/walls/");w.rect=rect(v.at("rect"));if(v.contains("cells")){require(v["cells"].is_array()&&v["cells"].size()==9,"Explicit slicing requires nine source cells");for(auto& c:v["cells"])w.cells.push_back(rect(c));}auto& m=v.at("margins");require(m.is_array()&&m.size()==4,"Margins require left/top/right/bottom");Json n={{"l",m[0]},{"t",m[1]},{"r",m[2]},{"b",m[3]}};w.left=number(n,"l",0,4095);w.top=number(n,"t",0,4095);w.right=number(n,"r",0,4095);w.bottom=number(n,"b",0,4095);require(w.rect.w>=w.left+w.right&&w.rect.h>=w.top+w.bottom,"Wall smaller than fixed corner margins");w.solid=flag(v,"solid",false);w.foreground=flag(v,"foreground",false);w.tile_center=flag(v,"tile_center",true);w.tile_edges=flag(v,"tile_edges",true);w.brightness=ps::authoring::brightness_read(v);if(v.contains("opacity")){require(v["opacity"].is_number(),"Wall opacity must be numeric");w.opacity=v["opacity"].get<double>();require(std::isfinite(w.opacity)&&w.opacity>=0&&w.opacity<=1,"Wall opacity must be between 0 and 1");}w.route=v.contains("route")?number(v,"route",0,2):0;w.extrusion=Extrusion::read(v);
 w.depth_enabled=flag(v,"depth_enabled",w.extrusion.mode!=Extrusion::Level);
 w.hidden_faces=v.contains("hidden_faces")?number(v,"hidden_faces",0,15):0;
 w.depth_step=v.contains("depth_step")?number(v,"depth_step",std::numeric_limits<int>::min(),std::numeric_limits<int>::max()):0;if(v.contains("z")){require(v["z"].is_number(),"Z must be numeric");w.z=v["z"].get<double>();require(std::isfinite(w.z)&&std::abs(w.z)<=1000,"Z outside -1000..1000");}
 w.rear_cap=flag(v,"rear_cap",false);
 require(!v.contains("wall_z")||v["wall_z"].is_number(),"Wall side Z must be numeric");
 w.wall_z=v.value("wall_z",std::max(0.,w.z-.01));
 require(std::isfinite(w.wall_z)&&w.wall_z>=-1000&&w.wall_z<=1000,"Side Z outside -1000..1000");
 w.wall_z=std::min(w.wall_z,w.z-.0005);
 require(!v.contains("openings")||(v["openings"].is_array()&&v["openings"].size()<=16),"Wall supports <=16 openings");std::set<std::string> holes;if(v.contains("openings"))for(auto& h:v["openings"]){Hole hole{text(h,"id"),text(h,"name"),text(h,"kind"),rect(h.at("rect"))};require(holes.insert(hole.id).second&&(hole.kind=="door"||hole.kind=="window"),"Duplicate opening ID or unsupported kind");require(hole.rect.x>=0&&hole.rect.y>=0&&hole.rect.x+hole.rect.w<=w.rect.w&&hole.rect.y+hole.rect.h<=w.rect.h,"Opening must stay inside its wall");w.holes.push_back(std::move(hole));}
 if(w.solid){pixels+=size_t(w.rect.w)*w.rect.h;require(pixels<=16*1024*1024,"Wall collision area budget exceeded");}out.walls.push_back(std::move(w));}return out;}
inline std::vector<Rect> subtract(Rect a,Rect b){int l=std::max(a.x,b.x),t=std::max(a.y,b.y),r=std::min(a.x+a.w,b.x+b.w),d=std::min(a.y+a.h,b.y+b.h);if(l>=r||t>=d)return {a};std::vector<Rect> out;if(t>a.y)out.push_back({a.x,a.y,a.w,t-a.y});if(d<a.y+a.h)out.push_back({a.x,d,a.w,a.y+a.h-d});if(l>a.x)out.push_back({a.x,t,l-a.x,d-t});if(r<a.x+a.w)out.push_back({r,t,a.x+a.w-r,d-t});return out;}
inline std::vector<Rect> pieces(const Wall& w){std::vector<Rect> out{{0,0,w.rect.w,w.rect.h}};for(auto& h:w.holes){std::vector<Rect> next;for(auto a:out){auto parts=subtract(a,h.rect);next.insert(next.end(),parts.begin(),parts.end());require(next.size()<=2048,"Opening fragmentation budget exceeded");}out.swap(next);}return out;}
inline void validate_collision_work(const Layout& layout){size_t total=0;for(auto& w:layout.walls)if(w.solid)for(auto a:pieces(w)){total+=size_t((a.w+255)/256)*((a.h+255)/256);require(total<=4096,"Total wall collision piece budget exceeded");}}
inline void validate_image(const Wall& w,int width,int height){require(width>0&&height>0&&width<=4096&&height<=4096,"Wall PNG dimensions must be1..4096");if(w.cells.empty())require(w.left+w.right<width&&w.top+w.bottom<height,"Margins must leave at least one center pixel in PNG");else for(auto c:w.cells)require(c.x>=0&&c.y>=0&&c.x+c.w<=width&&c.y+c.h<=height,"Source cell outside PNG");}
inline std::vector<Quad> geometry(const Wall& w,int width,int height){validate_image(w,width,height);std::vector<Quad> out;auto visible=pieces(w);const int xs[]={0,w.left,width-w.right,width},ys[]={0,w.top,height-w.bottom,height};const int dx[]={0,w.left,w.rect.w-w.right,w.rect.w},dy[]={0,w.top,w.rect.h-w.bottom,w.rect.h};size_t work=0;
 for(int row=0;row<3;row++)for(int col=0;col<3;col++){Rect source=w.cells.empty()?Rect{xs[col],ys[row],xs[col+1]-xs[col],ys[row+1]-ys[row]}:w.cells[row*3+col];int sw=source.w,sh=source.h,dw=dx[col+1]-dx[col],dh=dy[row+1]-dy[row];if(!sw||!sh||!dw||!dh)continue;bool center=row==1&&col==1;bool tx=col==1&&(center?w.tile_center:w.tile_edges),ty=row==1&&(center?w.tile_center:w.tile_edges);int stepx=tx?sw:dw,stepy=ty?sh:dh;size_t count=size_t((dw+stepx-1)/stepx)*((dh+stepy-1)/stepy);require(count<=65536-work,"Wall tile-work budget exceeded");work+=count;
 for(int y=0;y<dh;y+=stepy)for(int x=0;x<dw;x+=stepx){Rect q{dx[col]+x,dy[row]+y,std::min(stepx,dw-x),std::min(stepy,dh-y)};double sx=double(sw)/stepx,sy=double(sh)/stepy;for(auto a:visible){int l=std::max(q.x,a.x),t=std::max(q.y,a.y),r=std::min(q.x+q.w,a.x+a.w),d=std::min(q.y+q.h,a.y+a.h);if(l<r&&t<d){require(out.size()<65536,"Wall output quad budget exceeded");out.push_back({double(w.rect.x+l),double(w.rect.y+t),double(r-l),double(d-t),source.x+(l-q.x)*sx,source.y+(t-q.y)*sy,(r-l)*sx,(d-t)*sy});}}}}
 return out;}
inline bool contains(const Wall& w,int x,int y){x-=w.rect.x;y-=w.rect.y;if(x<0||y<0||x>=w.rect.w||y>=w.rect.h)return false;for(auto& h:w.holes)if(x>=h.rect.x&&y>=h.rect.y&&x<h.rect.x+h.rect.w&&y<h.rect.y+h.rect.h)return false;return true;}
}
