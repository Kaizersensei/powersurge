// Shared vector-terrain draft and last-valid snapshot. Signed: President.
#pragma once
#include "geometry.hpp"
#include <cstdint>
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
 uint64_t history_id()const{return history_id_;}
 uint64_t undo_target_id()const{return undo_.empty()?0:undo_.back().id;}
 uint64_t redo_target_id()const{return redo_.empty()?0:redo_.back().id;}
 bool edit(Document next,bool coordinated=false);
 bool undo(bool coordinated=false);
 bool redo(bool coordinated=false);
 bool coordinated_undo()const{return !undo_.empty()&&undo_.back().coordinated;}
 bool coordinated_redo()const{return !redo_.empty()&&redo_.back().coordinated;}
 bool can_discard_coordinated_redo(uint64_t target)const;
 bool discard_coordinated_redo(uint64_t target);
 bool has_coordinated_history()const;
 void clear_history();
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
 struct HistoryState {Document document;uint64_t id;bool coordinated;};
 std::vector<HistoryState> undo_,redo_;
 uint64_t history_id_=1,next_history_id_=2;
 std::vector<DraftIssue> issues_;
 double tolerance_;
};
}
