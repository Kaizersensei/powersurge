// Vector tools operate on local coordinates; publication remains the draft owner's responsibility. Signed: President.
#include "tools.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace ps::vector_terrain {
namespace {
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
Node node(const std::string& id,Point p){return {id,p,{},{},false};}
bool finite(Point p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::abs(p.x)<=1e9&&std::abs(p.y)<=1e9;}
double distance_squared(Point p,Point a,Point b){double x=b.x-a.x,y=b.y-a.y,length=x*x+y*y;if(length==0)return (p.x-a.x)*(p.x-a.x)+(p.y-a.y)*(p.y-a.y);double t=std::clamp(((p.x-a.x)*x+(p.y-a.y)*y)/length,0.,1.);double dx=p.x-a.x-t*x,dy=p.y-a.y-t*y;return dx*dx+dy*dy;}
}
Shape make_template(Template kind,const std::string& id,const std::string& material,double width,double height){
 require(!id.empty()&&!material.empty()&&std::isfinite(width)&&std::isfinite(height)&&width>0&&height>0&&width<=1e9&&height<=1e9,"Invalid terrain template dimensions or identity");if(kind==Template::Circle)height=width;double x=width*.5,y=height*.5;Shape shape;shape.id=id;shape.material=material;shape.name=kind==Template::Triangle?"Triangle":kind==Template::Rectangle?"Rectangle":kind==Template::Ellipse?"Ellipse":"Circle";Contour c;c.id="contour-1";
 if(kind==Template::Triangle)c.nodes={node("point-1",{0,-y}),node("point-2",{x,y}),node("point-3",{-x,y})};
 else if(kind==Template::Rectangle)c.nodes={node("point-1",{-x,-y}),node("point-2",{x,-y}),node("point-3",{x,y}),node("point-4",{-x,y})};
 else {constexpr double k=.5522847498307936;c.nodes={node("point-1",{x,0}),node("point-2",{0,y}),node("point-3",{-x,0}),node("point-4",{0,-y})};for(auto& n:c.nodes)n.curve=true;c.nodes[0].in={0,-k*y};c.nodes[0].out={0,k*y};c.nodes[1].in={k*x,0};c.nodes[1].out={-k*x,0};c.nodes[2].in={0,k*y};c.nodes[2].out={0,-k*y};c.nodes[3].in={-k*x,0};c.nodes[3].out={k*x,0};}
 shape.contours.push_back(std::move(c));validate(Document{{shape}});return shape;
}
Contour line_path(const std::string& id,Point end,double width,int mode,double curvature){
 require(!id.empty()&&finite(end)&&std::hypot(end.x,end.y)>1e-9&&std::isfinite(width)&&width>0&&mode>=0&&mode<=2&&std::isfinite(curvature)&&curvature>=0&&curvature<=1,"Invalid line settings");Contour c;c.id=id;c.closed=false;c.width=width;c.nodes={node(id+"-point-1",{0,0}),node(id+"-point-2",end)};if(mode&&curvature>0){double sign=mode==1?-1:1,offset=curvature*.5;Point control{end.x*.5-sign*end.y*offset,end.y*.5+sign*end.x*offset};c.nodes[0].curve=c.nodes[1].curve=true;c.nodes[0].out={control.x*2/3,control.y*2/3};c.nodes[1].in={(control.x-end.x)*2/3,(control.y-end.y)*2/3};}return c;
}
Contour freehand_path(const std::string& id,const std::vector<Point>& samples,double width,double tolerance,double smoothness){
 require(!id.empty()&&samples.size()>=2&&std::isfinite(width)&&width>0&&std::isfinite(tolerance)&&tolerance>=0&&std::isfinite(smoothness)&&smoothness>=0&&smoothness<=1,"Invalid freehand path settings");std::vector<Point> unique;unique.reserve(samples.size());for(auto p:samples){require(finite(p),"Invalid freehand sample");if(unique.empty()||p.x!=unique.back().x||p.y!=unique.back().y)unique.push_back(p);}require(unique.size()>=2,"Freehand path requires two distinct samples");std::vector<unsigned char> keep(unique.size(),0);keep.front()=keep.back()=1;
 if(tolerance==0)std::fill(keep.begin(),keep.end(),1);else {std::vector<std::pair<size_t,size_t>> pending{{0,unique.size()-1}};double limit=tolerance*tolerance;while(!pending.empty()){auto segment=pending.back();pending.pop_back();double greatest=0;size_t index=0;for(size_t i=segment.first+1;i<segment.second;++i){double d=distance_squared(unique[i],unique[segment.first],unique[segment.second]);if(d>greatest){greatest=d;index=i;}}if(greatest>limit){keep[index]=1;pending.emplace_back(segment.first,index);pending.emplace_back(index,segment.second);}}}
 Contour c;c.id=id;c.closed=false;c.width=width;c.samples=samples;for(size_t i=0;i<unique.size();++i)if(keep[i])c.nodes.push_back(node(id+"-point-"+std::to_string(c.nodes.size()+1),unique[i]));
 if(smoothness>0)for(size_t i=1;i+1<c.nodes.size();++i){auto& n=c.nodes[i];auto a=c.nodes[i-1].position,b=c.nodes[i+1].position;double dx=b.x-a.x,dy=b.y-a.y,length=std::hypot(dx,dy);if(length<=1e-12)continue;double before=std::hypot(n.position.x-a.x,n.position.y-a.y)*smoothness/3.,after=std::hypot(b.x-n.position.x,b.y-n.position.y)*smoothness/3.;n.curve=true;n.in={-dx/length*before,-dy/length*before};n.out={dx/length*after,dy/length*after};}
 return c;
}
Contour resimplify(const Contour& source,double tolerance,double smoothness){require(!source.closed&&!source.hole&&!source.samples.empty(),"Only sampled open paths can be regenerated");return freehand_path(source.id,source.samples,source.width,tolerance,smoothness);}
}
