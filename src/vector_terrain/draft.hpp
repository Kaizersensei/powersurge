// Shared vector-terrain draft and last-valid snapshot. Signed: President.
#pragma once
#include "geometry.hpp"
#include <string>
#include <vector>
namespace ps::vector_terrain {
enum class ShapeOperation { Add, Carve };
struct DraftIssue { std::string shape,contour,other,code; };
class Draft {
public:
 explicit Draft(Document initial,double tolerance=.25);
 const Document& current()const{return current_;}
 const Document& published()const{return published_;}
 const std::vector<DraftIssue>& issues()const{return issues_;}
 bool valid()const{return issues_.empty();}
 bool edit(Document next);
 bool undo();
 bool redo();
 bool normalize_shape(const std::string& id);
 bool outline_path(const std::string& id);
 bool simplify_outline(const std::string& id,double tolerance);
 bool combine_shape(const std::string& id,const Shape& operand,ShapeOperation operation);
 bool knife_shape(const std::string& id,const std::string& new_id,Point start,Point end);
 std::string saveable()const;
private:
 std::vector<DraftIssue> inspect(const Document&)const;
 void apply(Document,std::vector<DraftIssue>);
 Document current_,published_;
 std::vector<Document> undo_,redo_;
 std::vector<DraftIssue> issues_;
 double tolerance_;
};
}
