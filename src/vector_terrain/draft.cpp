// Transactions preserve invalid drafts while published geometry remains valid. Signed: President.
#include "draft.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace ps::vector_terrain {
namespace {
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
Point local(Point p,const Transform& t){double a=t.rotation*3.14159265358979323846/180.,x=p.x-t.position.x,y=p.y-t.position.y;return {(x*std::cos(a)+y*std::sin(a))/t.scale_x,(-x*std::sin(a)+y*std::cos(a))/t.scale_y};}
long double area(const Ring& ring){long double result=0;for(size_t i=0;i<ring.size();++i){auto a=ring[i],b=ring[(i+1)%ring.size()];result+=(long double)a.x*b.y-(long double)a.y*b.x;}return result;}
void editable_area(const Shape& shape){require(shape.filled,"Boolean editing currently requires a filled shape");for(const auto& contour:shape.contours){require(contour.closed,"Open paths require a separate editing operation");require(contour.samples.empty(),"Brush provenance must be preserved; boolean editing is unavailable for this shape");}}
std::vector<Contour> contours_from(const Region& result,const Transform& transform){std::vector<Contour> contours;for(size_t i=0;i<result.rings.size();++i){const auto& ring=result.rings[i];require(ring.size()>=3&&area(ring)!=0,"Operation produced a degenerate contour");Contour c;c.id="result-"+std::to_string(i+1);c.hole=area(ring)<0;for(size_t j=0;j<ring.size();++j)c.nodes.push_back({c.id+"-point-"+std::to_string(j+1),local(ring[j],transform),{},{},false});contours.push_back(std::move(c));}return contours;}

}
Draft::Draft(Document initial,double tolerance):current_(std::move(initial)),tolerance_(tolerance){require(std::isfinite(tolerance_)&&tolerance_>0,"Invalid geometry tolerance");issues_=inspect(current_);require(issues_.empty(),"Initial terrain must have valid contours");published_=current_;}
std::vector<DraftIssue> Draft::inspect(const Document& d)const{validate(d);std::vector<DraftIssue> result;for(const auto& shape:d.shapes)for(const auto& issue:inspect_topology(shape,tolerance_))result.push_back({shape.id,issue.contour,issue.other,issue.code});return result;}
void Draft::apply(Document next,std::vector<DraftIssue> issues){if(issues.empty()){Document valid=next;published_=std::move(valid);}current_=std::move(next);issues_=std::move(issues);}
bool Draft::edit(Document next){auto diagnostics=inspect(next);if(encode(current_)==encode(next))return false;Document previous=current_;undo_.push_back(std::move(previous));try{apply(std::move(next),std::move(diagnostics));}catch(...){undo_.pop_back();throw;}redo_.clear();return true;}
bool Draft::undo(){if(undo_.empty())return false;Document next=undo_.back();auto diagnostics=inspect(next);Document previous=current_;redo_.push_back(std::move(previous));try{apply(std::move(next),std::move(diagnostics));}catch(...){redo_.pop_back();throw;}undo_.pop_back();return true;}
bool Draft::redo(){if(redo_.empty())return false;Document next=redo_.back();auto diagnostics=inspect(next);Document previous=current_;undo_.push_back(std::move(previous));try{apply(std::move(next),std::move(diagnostics));}catch(...){undo_.pop_back();throw;}redo_.pop_back();return true;}
bool Draft::normalize_shape(const std::string& id){Document next=current_;auto found=std::find_if(next.shapes.begin(),next.shapes.end(),[&](const Shape& s){return s.id==id;});require(found!=next.shapes.end(),"Unknown terrain shape");editable_area(*found);auto result=normalize(*found,tolerance_);require(!result.rings.empty(),"Normalization produced no terrain");found->contours=contours_from(result,found->transform);require(inspect_topology(*found,tolerance_).empty(),"Normalized shape still has invalid topology; draft preserved");return edit(std::move(next));}
bool Draft::combine_shape(const std::string& id,const Shape& operand,ShapeOperation operation){require(operation==ShapeOperation::Add||operation==ShapeOperation::Carve,"Unknown shape operation");Document next=current_;auto found=std::find_if(next.shapes.begin(),next.shapes.end(),[&](const Shape& s){return s.id==id;});require(found!=next.shapes.end(),"Unknown terrain shape");editable_area(*found);editable_area(operand);auto original=coverage(*found,tolerance_),tool=coverage(operand,tolerance_);auto result=operation==ShapeOperation::Add?unite(original,tool):subtract(original,tool);auto change=operation==ShapeOperation::Add?subtract(result,original):subtract(original,result);if(change.rings.empty())return false;found->contours=contours_from(result,found->transform);require(inspect_topology(*found,tolerance_).empty(),"Operation produced invalid topology; draft preserved");return edit(std::move(next));}
std::string Draft::saveable()const{require(valid(),"Invalid contours must be fixed before saving");return encode(current_);}
}
