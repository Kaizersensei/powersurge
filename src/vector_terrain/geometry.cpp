// Vector terrain geometry proof; rendering and collision integration are separate. Signed: President.
#include "geometry.hpp"
#include "../authoring/brightness.hpp"
#include <clipper2/clipper.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <stdexcept>
namespace ps::vector_terrain {
using Json=nlohmann::json;
using namespace Clipper2Lib;
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
bool finite(Point p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::abs(p.x)<=1e9&&std::abs(p.y)<=1e9;}
Json point(Point p){return Json::array({p.x,p.y});}
Point parse_point(const Json& j){require(j.is_array()&&j.size()==2&&j[0].is_number()&&j[1].is_number(),"Expected a coordinate pair");return {j[0].get<double>(),j[1].get<double>()};}
bool in_range(double value,double low,double high){return std::isfinite(value)&&value>=low&&value<=high;}
void validate_depth(const VisualDepth& depth){
 require(in_range(depth.pixels,0,1024)&&in_range(depth.angle_degrees,-180,180)&&
         in_range(depth.parallax.x,-1,1)&&in_range(depth.parallax.y,-1,1)&&
         depth.side_material.size()<=128,"Invalid terrain visual depth");
}
VisualDepth parse_depth(const Json& value){
 require(value.is_object(),"Terrain visual depth requires an object");
 VisualDepth depth;
 if(value.contains("pixels"))depth.pixels=value.at("pixels").get<double>();
 if(value.contains("angle_degrees"))depth.angle_degrees=value.at("angle_degrees").get<double>();
 if(value.contains("parallax"))depth.parallax=parse_point(value.at("parallax"));
 if(value.contains("side_material"))depth.side_material=value.at("side_material").get<std::string>();
 if(value.contains("rear_cap"))depth.rear_cap=value.at("rear_cap").get<bool>();
 validate_depth(depth);
 return depth;
}
Point apply(Point p,const Transform& t){double a=t.rotation*3.14159265358979323846/180.,x=p.x*t.scale_x,y=p.y*t.scale_y;return {t.position.x+x*std::cos(a)-y*std::sin(a),t.position.y+x*std::sin(a)+y*std::cos(a)};}
Point add(Point a,Point b){return {a.x+b.x,a.y+b.y};}
Point midpoint(Point a,Point b){return {(a.x+b.x)*.5,(a.y+b.y)*.5};}
double line_distance(Point p,Point a,Point b){double dx=b.x-a.x,dy=b.y-a.y,len2=dx*dx+dy*dy;if(len2<=1e-24)return std::hypot(p.x-a.x,p.y-a.y);double t=std::clamp(((p.x-a.x)*dx+(p.y-a.y)*dy)/len2,0.,1.);return std::hypot(p.x-(a.x+t*dx),p.y-(a.y+t*dy));}
void cubic(Point a,Point b,Point c,Point d,double tolerance,int depth,std::vector<Point>& out){if(depth>=24||(line_distance(b,a,d)<=tolerance&&line_distance(c,a,d)<=tolerance)){out.push_back(d);return;}auto ab=midpoint(a,b),bc=midpoint(b,c),cd=midpoint(c,d),abc=midpoint(ab,bc),bcd=midpoint(bc,cd),m=midpoint(abc,bcd);cubic(a,ab,abc,m,tolerance,depth+1,out);cubic(m,bcd,cd,d,tolerance,depth+1,out);}
PathsD native(const Region& r){PathsD out;for(const auto& ring:r.rings){PathD p;for(auto v:ring)p.push_back(PointD(v.x,v.y));out.push_back(std::move(p));}return out;}
Region region(const PathsD& paths){Region r;for(const auto& path:paths){Ring ring;for(auto p:path)ring.push_back({p.x,p.y});r.rings.push_back(std::move(ring));}return r;}
}
VisualDepth level_depth(const Document& document){
 if(document.shared_depth)return *document.shared_depth;
 const Shape* reference=nullptr;
 for(const auto& shape:document.shapes){
  if(!shape.visual_depth.pixels)continue;
  if(!reference || (shape.collision&&!reference->collision) ||
     (shape.collision==reference->collision&&shape.visual_depth.pixels>reference->visual_depth.pixels))
   reference=&shape;
 }
 return reference?reference->visual_depth:VisualDepth{};
}
VisualDepth& enable_shared_depth(Document& document){
 if(!document.shared_depth){
  const auto legacy=level_depth(document);
  const bool had_depth=legacy.pixels>0;
  document.shared_depth=legacy;
  for(auto& shape:document.shapes){
   if(had_depth&&shape.extrusion.mode==Extrusion::Level)
    shape.depth_enabled=shape.depth_enabled&&shape.visual_depth.pixels>0;
   shape.visual_depth={};
  }
 }
 return *document.shared_depth;
}
Point action_plane_offset(const Document& document,const Shape& shape){
 if(!shape.collision||document.action_plane_pixels==0)return {};
 const auto depth=level_depth(document);
 const double angle=depth.angle_degrees*3.14159265358979323846/180.;
 return {document.action_plane_pixels*std::cos(angle),document.action_plane_pixels*std::sin(angle)};
}
void validate(const Document& d){require(std::isfinite(d.action_plane_pixels)&&std::abs(d.action_plane_pixels)<=1e9,"Invalid action-plane pixel offset");require(finite(d.depth_origin),"Invalid level depth origin");if(d.shared_depth)validate_depth(*d.shared_depth);std::set<std::string> ids;for(const auto& s:d.shapes){validate_depth(s.visual_depth);require(s.extrusion.valid(),"Invalid shape extrusion");require(finite(action_plane_offset(d,s)),"Action plane outside supported coordinates");
 if(s.wall_z)require(in_range(*s.wall_z,0,1),"Wall Z must be between 0 and 1");require((s.hidden_faces&~all_face_bits)==0,"Invalid hidden terrain face");require(!s.id.empty()&&ids.insert(s.id).second,"Duplicate or empty shape ID");require(!s.material.empty(),"Material ID required");require(finite(s.transform.position)&&std::isfinite(s.transform.rotation)&&std::isfinite(s.transform.scale_x)&&std::isfinite(s.transform.scale_y)&&std::abs(s.transform.scale_x)>1e-9&&std::abs(s.transform.scale_y)>1e-9&&std::isfinite(s.z),"Invalid shape transform");require(s.frame.empty()||s.frame.size()==4,"Invalid deformation frame");for(auto p:s.frame)require(finite(p),"Invalid deformation frame point");require(in_range(s.opacity,0,1),"Terrain opacity must be between 0 and 1");require(ps::authoring::brightness_valid(s.brightness)&&s.route>=0&&s.route<=2&&s.blend_cells>=0&&std::isfinite(s.outline_width)&&s.outline_width>0,"Invalid shape properties");std::set<std::string> contours,nodes;for(const auto& c:s.contours){require(!c.id.empty()&&contours.insert(c.id).second,"Duplicate or empty contour ID");require(c.nodes.size()>=(c.closed?3u:2u)&&(!c.hole||c.closed)&&std::isfinite(c.width)&&c.width>0,"Invalid contour");for(const auto& n:c.nodes)require(!n.id.empty()&&nodes.insert(n.id).second&&finite(n.position)&&finite(n.in)&&finite(n.out),"Invalid or duplicate point");for(auto p:c.samples)require(finite(p),"Invalid brush sample");}}}
std::string encode(const Document& d){validate(d);const bool has_depth_layers=d.action_plane_pixels!=0||std::any_of(d.shapes.begin(),d.shapes.end(),[](const auto& shape){return shape.extrusion.mode!=Extrusion::Level||shape.depth_step!=0||shape.action_step!=0||shape.wall_z.has_value();});
 const bool has_face_masks=std::any_of(d.shapes.begin(),d.shapes.end(),[](const auto& shape){return shape.hidden_faces!=0;});
 Json root={{"format","powersurge-vector-terrain"},{"version",has_depth_layers?3:(d.shared_depth||has_face_masks?2:1)},{"shapes",Json::array()}};if(d.depth_origin.x||d.depth_origin.y)root["depth_origin"]=point(d.depth_origin);if(d.action_plane_pixels)root["action_plane_pixels"]=d.action_plane_pixels;
 auto depth_json=[](const VisualDepth& depth){return Json{{"pixels",depth.pixels},{"angle_degrees",depth.angle_degrees},{"parallax",point(depth.parallax)},{"side_material",depth.side_material},{"rear_cap",depth.rear_cap}};};
 if(d.shared_depth)root["visual_depth"]=depth_json(*d.shared_depth);
 for(const auto& s:d.shapes){Json j={{"id",s.id},{"name",s.name},{"material",s.material},{"position",point(s.transform.position)},{"rotation",s.transform.rotation},{"scale",Json::array({s.transform.scale_x,s.transform.scale_y})},{"collision",s.collision},{"route",s.route},{"z",s.z},{"brightness_factor",s.brightness},{"opacity",s.opacity},{"blend",s.blend},{"blend_cells",s.blend_cells},{"filled",s.filled},{"outline_width",s.outline_width},{"contours",Json::array()}};const auto& depth=s.visual_depth;if(!s.depth_enabled)j["depth_enabled"]=false;
 if(s.extrusion.mode==Extrusion::Pixels)j["depth_pixels"]=s.extrusion.value;
 if(s.extrusion.mode==Extrusion::Steps)j["depth_steps"]=int(s.extrusion.value);
 if(s.depth_step)j["depth_step"]=s.depth_step;
 if(s.action_step)j["action_step"]=s.action_step;
 if(s.wall_z)j["wall_z"]=*s.wall_z;
 if(s.hidden_faces){
  j["hidden_faces"]=Json::array();
  for(size_t face=0;face<face_group_ids.size();++face)
   if(s.hidden_faces&face_bit(FaceGroup(face)))j["hidden_faces"].push_back(face_group_ids[face]);
 }
 if(!d.shared_depth&&(depth.pixels||depth.angle_degrees!=VisualDepth::default_angle_degrees||depth.parallax.x||depth.parallax.y||!depth.side_material.empty()||depth.rear_cap))j["visual_depth"]=depth_json(depth);if(!s.frame.empty()){j["frame"]=Json::array();for(auto p:s.frame)j["frame"].push_back(point(p));}for(const auto& c:s.contours){Json k={{"id",c.id},{"closed",c.closed},{"hole",c.hole},{"width",c.width},{"nodes",Json::array()},{"samples",Json::array()}};for(const auto& n:c.nodes)k["nodes"].push_back({{"id",n.id},{"position",point(n.position)},{"curve",n.curve},{"in",point(n.in)},{"out",point(n.out)}});for(auto p:c.samples)k["samples"].push_back(point(p));j["contours"].push_back(std::move(k));}root["shapes"].push_back(std::move(j));}return root.dump(2)+"\n";}
Document decode(const std::string& source){auto root=Json::parse(source);const int version=root.value("version",0);require(root.value("format","")=="powersurge-vector-terrain"&&(version>=1&&version<=3)&&root.contains("shapes")&&root["shapes"].is_array(),"Unsupported vector terrain document");Document d;if(root.contains("action_plane_pixels")){require(root["action_plane_pixels"].is_number(),"Action-plane offset must be numeric");d.action_plane_pixels=root["action_plane_pixels"].get<double>();}if(root.contains("depth_origin"))d.depth_origin=parse_point(root.at("depth_origin"));if(root.contains("visual_depth"))d.shared_depth=parse_depth(root.at("visual_depth"));for(const auto& j:root.at("shapes")){Shape s;s.id=j.at("id");s.name=j.at("name");s.material=j.at("material");s.transform.position=parse_point(j.at("position"));s.transform.rotation=j.at("rotation");auto scale=parse_point(j.at("scale"));s.transform.scale_x=scale.x;s.transform.scale_y=scale.y;s.collision=j.at("collision");s.route=j.at("route");s.z=j.value("z",Shape::default_z);s.brightness=ps::authoring::brightness_read(j);s.opacity=j.value("opacity",1.);s.blend=j.at("blend");s.blend_cells=j.at("blend_cells");s.filled=j.at("filled");s.outline_width=j.at("outline_width");s.depth_enabled=j.value("depth_enabled",true);
 s.extrusion=Extrusion::read(j);
 if(j.contains("depth_step")){
  const auto& value=j.at("depth_step");
  require(value.is_number_integer(),"Depth step must be an integer");
  const auto number=value.get<double>();
  require(in_range(number,std::numeric_limits<int>::min(),std::numeric_limits<int>::max()),"Depth step is out of range");
  s.depth_step=int(number);
 }
 if(j.contains("action_step")){
  const auto& value=j.at("action_step");
  require(value.is_number_integer(),"Action plane depth must be an integer");
  const auto number=value.get<double>();
  require(in_range(number,std::numeric_limits<int>::min(),std::numeric_limits<int>::max()),"Action plane depth is out of range");
  s.action_step=int(number);
 }
 if(j.contains("wall_z"))s.wall_z=j.at("wall_z").get<double>();if(j.contains("hidden_faces")){
 const auto& faces=j.at("hidden_faces");
 require(faces.is_array()&&faces.size()<=face_group_ids.size(),"Invalid hidden face list");
 for(const auto& value:faces){
  require(value.is_string(),"Expected a terrain face name");
  const auto name=value.get<std::string>();
  auto found=std::find(face_group_ids.begin(),face_group_ids.end(),name);
  require(found!=face_group_ids.end(),"Unknown hidden terrain face");
  const auto bit=face_bit(FaceGroup(found-face_group_ids.begin()));
  require(!(s.hidden_faces&bit),"Duplicate hidden terrain face");
  s.hidden_faces|=bit;
 }}if(!d.shared_depth&&j.contains("visual_depth"))s.visual_depth=parse_depth(j.at("visual_depth"));if(j.contains("frame")){require(j["frame"].is_array(),"Invalid deformation frame");for(const auto& p:j["frame"])s.frame.push_back(parse_point(p));}for(const auto& k:j.at("contours")){Contour c;c.id=k.at("id");c.closed=k.at("closed");c.hole=k.at("hole");c.width=k.at("width");for(const auto& n:k.at("nodes"))c.nodes.push_back({n.at("id"),parse_point(n.at("position")),parse_point(n.at("in")),parse_point(n.at("out")),n.at("curve")});for(const auto& p:k.at("samples"))c.samples.push_back(parse_point(p));s.contours.push_back(std::move(c));}d.shapes.push_back(std::move(s));}validate(d);return d;}
std::vector<Point> flatten(const Contour& c,const Transform& t,double tolerance){require(std::isfinite(tolerance)&&tolerance>0,"Invalid curve tolerance");std::vector<Point> out;if(c.nodes.empty())return out;out.push_back(apply(c.nodes.front().position,t));size_t segments=c.closed?c.nodes.size():c.nodes.size()-1;for(size_t i=0;i<segments;i++){const auto& a=c.nodes[i];const auto& b=c.nodes[(i+1)%c.nodes.size()];auto start=apply(a.position,t),end=apply(b.position,t);if(a.curve||b.curve)cubic(start,apply(add(a.position,a.curve?a.out:Point{}),t),apply(add(b.position,b.curve?b.in:Point{}),t),end,tolerance,0,out);else out.push_back(end);}if(c.closed&&!out.empty())out.pop_back();return out;}
Region normalize(const Shape& s,double tolerance){
 validate(Document{{s}});PathsD outer,holes,strokes;
 double local_tolerance=tolerance/std::max(std::abs(s.transform.scale_x),std::abs(s.transform.scale_y));
 for(const auto& c:s.contours){auto points=flatten(c,Transform{},local_tolerance);PathD local;for(auto v:points)local.push_back(PointD(v.x,v.y));
  if(c.closed&&s.filled){PathD world;for(auto v:points){auto p=apply(v,s.transform);require(finite(p),"Transformed geometry outside supported coordinates");world.push_back(PointD(p.x,p.y));}(c.hole?holes:outer).push_back(std::move(world));}
  else {auto outlines=InflatePaths(PathsD{local},(c.closed?s.outline_width:c.width)*.5,JoinType::Round,c.closed?EndType::Joined:EndType::Round,2,3,local_tolerance);for(auto& path:outlines){PathD world;for(auto v:path){auto p=apply({v.x,v.y},s.transform);require(finite(p),"Transformed geometry outside supported coordinates");world.push_back(PointD(p.x,p.y));}strokes.push_back(std::move(world));}}
 }
 auto fill=Union(outer,FillRule::EvenOdd,3);if(!holes.empty())fill=Difference(fill,Union(holes,FillRule::EvenOdd,3),FillRule::NonZero,3);if(!strokes.empty())fill=Union(fill,strokes,FillRule::NonZero,3);return region(fill);
}
std::vector<TopologyIssue> inspect_topology(const Shape& shape,double tolerance){
 validate(Document{{shape}});require(std::isfinite(tolerance)&&tolerance>0,"Invalid curve tolerance");
 struct Loop {std::string id;bool hole;Path64 points;};struct Segment {size_t loop,index;Point64 a,b;int64_t left,right,top,bottom;};
 std::vector<Loop> loops;std::vector<Segment> segments;std::vector<TopologyIssue> issues;
 auto report=[&](size_t a,size_t b,const char* code){issues.push_back({loops[a].id,loops[b].id,code});};
 for(const auto& contour:shape.contours){if(!contour.closed)continue;Loop loop{contour.id,contour.hole,{}};for(auto p:flatten(contour,shape.transform,tolerance)){require(finite(p),"Transformed geometry outside supported coordinates");loop.points.push_back(Point64(std::llround(p.x*1000),std::llround(p.y*1000)));}loops.push_back(std::move(loop));size_t li=loops.size()-1;auto& points=loops.back().points;long double area=0;bool zero=false;for(size_t i=0;i<points.size();++i){auto a=points[i],b=points[(i+1)%points.size()];if(a.x==b.x&&a.y==b.y)zero=true;area+=(long double)a.x*b.y-(long double)a.y*b.x;segments.push_back({li,i,a,b,std::min(a.x,b.x),std::max(a.x,b.x),std::min(a.y,b.y),std::max(a.y,b.y)});}if(zero)report(li,li,"zero_length_edge");if(std::abs(area)<1e-9)report(li,li,"zero_area");}
 std::sort(segments.begin(),segments.end(),[](const auto& a,const auto& b){return a.left<b.left;});std::set<std::pair<size_t,size_t>> crossing;
 auto orient=[](Point64 a,Point64 b,Point64 c){return CrossProductSign(a,b,c);};
 auto between=[](int64_t a,int64_t b,int64_t c){return c>=std::min(a,b)&&c<=std::max(a,b);};
 auto intersects=[&](Point64 a,Point64 b,Point64 c,Point64 d){auto x=orient(a,b,c),y=orient(a,b,d),z=orient(c,d,a),w=orient(c,d,b);if(((x>0&&y<0)||(x<0&&y>0))&&((z>0&&w<0)||(z<0&&w>0)))return true;return (x==0&&between(a.x,b.x,c.x)&&between(a.y,b.y,c.y))||(y==0&&between(a.x,b.x,d.x)&&between(a.y,b.y,d.y))||(z==0&&between(c.x,d.x,a.x)&&between(c.y,d.y,a.y))||(w==0&&between(c.x,d.x,b.x)&&between(c.y,d.y,b.y));};
 for(size_t i=0;i<segments.size();++i)for(size_t j=i+1;j<segments.size()&&segments[j].left<=segments[i].right;++j){const auto& a=segments[i];const auto& b=segments[j];if(a.bottom<b.top||b.bottom<a.top)continue;if(a.loop==b.loop){auto n=loops[a.loop].points.size();if((a.index+1)%n==b.index||(b.index+1)%n==a.index)continue;}if(intersects(a.a,a.b,b.a,b.b))crossing.insert(std::minmax(a.loop,b.loop));}
 for(auto pair:crossing)report(pair.first,pair.second,pair.first==pair.second?"self_intersection":"contours_touch_or_intersect");
 for(size_t i=0;i<loops.size();++i){int containers=0;for(size_t j=0;j<loops.size();++j){if(i==j||loops[i].points.empty()||loops[j].points.empty())continue;auto relation=PointInPolygon(loops[i].points.front(),loops[j].points);if(relation==PointInPolygonResult::IsInside){if(!loops[i].hole&&!loops[j].hole)report(i,j,"nested_outer_contours");if(loops[i].hole&&loops[j].hole)report(i,j,"nested_holes");if(loops[i].hole&&!loops[j].hole)++containers;}}if(loops[i].hole&&containers!=1)report(i,i,"hole_requires_one_outer");}
 return issues;
}
Region coverage(const Shape& s,double tolerance){auto issues=inspect_topology(s,tolerance);if(!issues.empty())throw std::runtime_error("Invalid contour topology: "+issues.front().code);return normalize(s,tolerance);}
Region unite(const Region& a,const Region& b){return region(Union(native(a),native(b),FillRule::NonZero,3));}
Region unite(const std::vector<const Region*>& regions){
 ClipperD clipper(3);
 for(const auto* item:regions)clipper.AddSubject(native(*item));
 PathsD result;
 require(clipper.Execute(ClipType::Union,FillRule::NonZero,result),"Could not join terrain outlines");
 return region(result);
}
Region subtract(const Region& a,const Region& b){return region(Difference(native(a),native(b),FillRule::NonZero,3));}
Region intersect(const Region& a,const Region& b){return region(Intersect(native(a),native(b),FillRule::NonZero,3));}
std::vector<Triangle> triangulate(const Region& region_data){
 if(region_data.rings.empty())return {};
 // Clipper triangulates on a 0.001-pixel integer grid. Compare areas on that same grid,
 // translating each ring to its first point to avoid cancellation at distant coordinates.
 auto grid=[](double v){return std::llround(v*1000.);};
 auto twice_area=[&](const Ring& ring){require(ring.size()>=3,"Invalid triangulation contour");for(auto p:ring)require(finite(p),"Invalid triangulation coordinate");int64_t ox=grid(ring.front().x),oy=grid(ring.front().y);long double area=0;for(size_t i=0;i<ring.size();++i){auto a=ring[i],b=ring[(i+1)%ring.size()];long double ax=grid(a.x)-ox,ay=grid(a.y)-oy,bx=grid(b.x)-ox,by=grid(b.y)-oy;area+=ax*by-ay*bx;}return area;};
 long double expected=0;for(const auto& ring:region_data.rings)expected+=twice_area(ring);
 PathsD result;auto status=Triangulate(native(region_data),3,result,true);require(status==TriangulateResult::success,"Vector triangulation failed; terrain retained");std::vector<Triangle> triangles;long double actual=0;
 for(const auto& path:result){require(path.size()==3,"Triangulator returned a non-triangle");Triangle t{{{path[0].x,path[0].y},{path[1].x,path[1].y},{path[2].x,path[2].y}}};Ring ring{t[0],t[1],t[2]};auto twice=twice_area(ring);require(std::abs(twice)>0,"Degenerate triangle produced");actual+=std::abs(twice);triangles.push_back(t);}
 require(std::abs(actual-std::abs(expected))<=std::max((long double)2000,std::abs(expected)*1e-7L),"Triangulation area mismatch; terrain retained");return triangles;
}
}
