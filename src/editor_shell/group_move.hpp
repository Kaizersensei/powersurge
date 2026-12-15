// Coordinates scene and terrain move participants without owning their documents. Signed: President.
#pragma once
#include "../vector_terrain/authoring.hpp"
#include "history_order.h"
#include <cmath>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace ps::editor {
class SceneMoveParticipant {
public:
 virtual ~SceneMoveParticipant()=default;
 virtual bool valid(std::string& error)const=0;
 // 1 means applied, 0 means refused/restored, -1 means restoration failed.
 virtual int apply(bool forward,std::string& error)=0;
 // Called only when an initial move is abandoned after any applied changes were restored.
 virtual bool abort_uncommitted(std::string&){return true;}
 // A discarded redo node must retire its dependent owner histories.
 virtual bool can_retire_undone(std::string&)const{return true;}
 virtual bool retire_undone(std::string&){return true;}
 // Editor shutdown releases history without changing the current scene state.
 virtual bool can_release_history(std::string&)const{return true;}
 virtual bool release_history(std::string&){return true;}
};
// Combines owners without allowing a failed later owner to strand earlier changes.
class CompositeSceneMove final:public SceneMoveParticipant {
 std::vector<std::unique_ptr<SceneMoveParticipant>> parts_;
 bool poisoned_=false,aborted_=false,applied_=false;
public:
 explicit CompositeSceneMove(std::vector<std::unique_ptr<SceneMoveParticipant>> parts):parts_(std::move(parts)){
  if(parts_.empty())throw std::runtime_error("A coordinated move needs at least one participant");
  for(const auto& part:parts_)if(!part)throw std::runtime_error("A coordinated move participant is missing");
 }
 bool valid(std::string& error)const override{
  if(poisoned_){error="A previous coordinated rollback was incomplete";return false;}
  if(aborted_){error="Coordinated move was abandoned";return false;}
  for(const auto& part:parts_)if(!part->valid(error))return false;
  return true;
 }
 int apply(bool forward,std::string& error)override{
  error.clear();if(!valid(error))return poisoned_?-1:0;
  const size_t count=parts_.size();size_t completed=0;int result=1;std::string cause;
  for(;completed<count;++completed){size_t index=forward?completed:count-1-completed;try{result=parts_[index]->apply(forward,cause);}catch(const std::exception& e){cause=e.what();result=-1;}catch(...){cause="Unexpected participant failure";result=-1;}if(result!=1)break;}
  if(completed==count){applied_=forward;return 1;}
  bool incomplete=result!=0;std::string rollback_error;
  while(completed){--completed;size_t index=forward?completed:count-1-completed;std::string detail;int restored=0;try{restored=parts_[index]->apply(!forward,detail);}catch(...){restored=-1;}if(restored!=1){incomplete=true;if(rollback_error.empty())rollback_error=detail;}}
  if(incomplete){poisoned_=true;error="Coordinated move failed and rollback may be incomplete";if(!cause.empty())error+=": "+cause;if(!rollback_error.empty())error+="; "+rollback_error;return -1;}
  error="Coordinated move was refused; previous participants were restored";if(!cause.empty())error+=": "+cause;return 0;
 }
 bool abort_uncommitted(std::string& error)override{
  error.clear();if(poisoned_){error="A previous coordinated rollback was incomplete";return false;}if(aborted_)return true;if(applied_){error="Restore the coordinated move before abandoning it";return false;}
  bool okay=true;std::string first_error;
  for(auto it=parts_.rbegin();it!=parts_.rend();++it){std::string detail;try{if(!(*it)->abort_uncommitted(detail)){okay=false;if(first_error.empty())first_error=detail;}}catch(const std::exception& e){okay=false;if(first_error.empty())first_error=e.what();}catch(...){okay=false;if(first_error.empty())first_error="Unexpected participant cleanup failure";}}
  if(!okay){poisoned_=true;error="Coordinated move cleanup failed";if(!first_error.empty())error+=": "+first_error;return false;}aborted_=true;return true;
 }

 bool can_retire_undone(std::string& error)const override{
  error.clear();if(poisoned_){error="A previous coordinated rollback was incomplete";return false;}if(aborted_)return true;if(applied_){error="Cannot retire an applied coordinated move";return false;}
  for(const auto& part:parts_)if(!part->can_retire_undone(error))return false;return true;
 }
 bool retire_undone(std::string& error)override{
  if(!can_retire_undone(error))return false;
  error.clear();if(poisoned_){error="A previous coordinated rollback was incomplete";return false;}if(aborted_)return true;if(applied_){error="Cannot retire an applied coordinated move";return false;}
  bool okay=true;std::string first_error;
  for(auto it=parts_.rbegin();it!=parts_.rend();++it){std::string detail;try{if(!(*it)->retire_undone(detail)){okay=false;if(first_error.empty())first_error=detail;}}catch(const std::exception& e){okay=false;if(first_error.empty())first_error=e.what();}catch(...){okay=false;if(first_error.empty())first_error="Unexpected participant retirement failure";}}
  if(!okay){poisoned_=true;error="Coordinated history retirement failed";if(!first_error.empty())error+=": "+first_error;return false;}aborted_=true;return true;
 }

 bool can_release_history(std::string& error)const override{
  error.clear();if(poisoned_){error="Coordinated move has an incomplete rollback";return false;}
  for(const auto& part:parts_)if(!part->can_release_history(error))return false;return true;
 }
 bool release_history(std::string& error)override{
  if(!can_release_history(error))return false;
  for(auto& part:parts_)if(!part->release_history(error)){poisoned_=true;return false;}aborted_=true;return true;
 }

};
enum class GroupMoveResult { Refused=0, Applied=1, Incomplete=-1 };
class GroupMove {
 enum class State { Prepared,Applied,Undone,Aborted,Poisoned };
 std::unique_ptr<SceneMoveParticipant> scene_;
 std::optional<ps::vector_terrain::PreparedTranslation> terrain_;
 std::string before_,after_;
 uint64_t expected_revision_=0,before_history_=0,after_history_=0,shared_order_=0;
 State state_=State::Prepared;
public:
 GroupMove(ps::vector_terrain::AuthoringSession* session,const std::vector<std::string>& terrain_ids,double dx,double dy,std::unique_ptr<SceneMoveParticipant> scene,uint64_t shared_order=0):scene_(std::move(scene)),shared_order_(shared_order){
  if(!scene_||!std::isfinite(dx)||!std::isfinite(dy)||(dx==0&&dy==0))throw std::runtime_error("A scene participant and non-zero finite movement are required");
  if(shared_order_&&shared_order_!=bsl_editor_history_current())throw std::runtime_error("Stale coordinated history reservation");
  if(!terrain_ids.empty()){
   if(!session)throw std::runtime_error("Terrain authoring is unavailable");
   before_=session->saveable();
   terrain_.emplace(session->prepare_translation(terrain_ids,dx,dy));
   after_=terrain_->target_snapshot();
   if(before_==after_)throw std::runtime_error("Terrain movement is too small to change the selected shapes");
   expected_revision_=session->revision();
   before_history_=session->draft().history_id();
   if(shared_order_&&shared_order_<=session->history_applied_order())throw std::runtime_error("Coordinated history precedes terrain state");
  }
 }
 uint64_t shared_order()const{return shared_order_;}
 bool can_release_history(std::string& error)const{
  error.clear();if(state_==State::Poisoned){error="Group move has an incomplete rollback";return false;}
  try{return scene_->can_release_history(error);}catch(const std::exception& e){error=e.what();return false;}catch(...){error="Unexpected group history release preflight failure";return false;}
 }
 bool release_history(std::string& error){
  if(!can_release_history(error))return false;
  try{if(!scene_->release_history(error)){state_=State::Poisoned;return false;}}catch(const std::exception& e){state_=State::Poisoned;error=e.what();return false;}catch(...){state_=State::Poisoned;error="Unexpected group history release failure";return false;}
  state_=State::Aborted;return true;
 }
 bool abort_uncommitted(std::string& error){
  error.clear();if(state_==State::Aborted)return true;if(state_!=State::Prepared){error="Only an uncommitted group move can be abandoned";return false;}
  try{if(!scene_->abort_uncommitted(error)){state_=State::Poisoned;return false;}}catch(const std::exception& e){state_=State::Poisoned;error=e.what();return false;}catch(...){state_=State::Poisoned;error="Unexpected group move cleanup failure";return false;}
  state_=State::Aborted;return true;
 }

 bool can_retire_undone(std::string& error,ps::vector_terrain::AuthoringSession* session=nullptr)const{
  error.clear();if(state_==State::Aborted)return true;if(state_!=State::Undone){error="Only an undone group move can be retired";return false;}
  try{if(terrain_&&(!session||!session->owns_translation(*terrain_)||!session->can_discard_translation_redo(after_history_))){error="Terrain history cannot be safely retired";return false;}return scene_->can_retire_undone(error);}catch(const std::exception& e){error=e.what();return false;}catch(...){error="Unexpected group history preflight failure";return false;}
 }
 bool retire_undone(std::string& error,ps::vector_terrain::AuthoringSession* session=nullptr){
  if(!can_retire_undone(error,session))return false;error.clear();if(state_==State::Aborted)return true;
  try{if(!scene_->retire_undone(error)){state_=State::Poisoned;return false;}if(terrain_&&!session->discard_translation_redo(after_history_)){state_=State::Poisoned;error="Terrain history retirement failed";return false;}}catch(const std::exception& e){state_=State::Poisoned;error=e.what();return false;}catch(...){state_=State::Poisoned;error="Unexpected group history retirement failure";return false;}
  state_=State::Aborted;return true;
 }
 // An initial refusal may have rolled participants back into temporary redo states.
 GroupMoveResult refuse_after_initial_cleanup(std::string& error){
  if(state_!=State::Prepared)return GroupMoveResult::Refused;
  std::string cause=error,cleanup_error;
  if(!abort_uncommitted(cleanup_error)){error="Group move was restored but cleanup failed";if(!cause.empty())error+=": "+cause;if(!cleanup_error.empty())error+="; "+cleanup_error;return GroupMoveResult::Incomplete;}
  error=cause;return GroupMoveResult::Refused;
 }
 GroupMoveResult apply(ps::vector_terrain::AuthoringSession* session,bool forward,std::string& error){
  error.clear();
  if(state_==State::Poisoned){error="A previous group move rollback was incomplete";return GroupMoveResult::Incomplete;}
  if(state_==State::Aborted){error="Group move was abandoned";return GroupMoveResult::Refused;}
  if((forward&&state_==State::Applied)||(!forward&&state_!=State::Applied)){error="Group move is not in the requested state";return GroupMoveResult::Refused;}
  try{
   if(state_==State::Prepared&&shared_order_&&shared_order_!=bsl_editor_history_current()){error="Coordinated history reservation is stale";return GroupMoveResult::Refused;}
   if(terrain_){
    if(!session||!session->owns_translation(*terrain_)){error="Terrain session changed since the group move was prepared";return GroupMoveResult::Refused;}
    const auto& draft=session->draft();
    const auto& expected=state_==State::Applied?after_:before_;
    bool history_ok=state_==State::Prepared?(session->revision()==expected_revision_&&session->translation_valid(*terrain_)):state_==State::Applied?(draft.history_id()==after_history_&&draft.undo_target_id()==before_history_):(draft.history_id()==before_history_&&draft.redo_target_id()==after_history_);
    if(!history_ok||session->saveable()!=expected){error="Terrain history no longer matches the group move";return GroupMoveResult::Refused;}
   }
   if(!scene_->valid(error))return GroupMoveResult::Refused;
  }catch(const std::exception& e){error=e.what();return GroupMoveResult::Refused;}
  int scene_result=0;
  try{scene_result=scene_->apply(forward,error);}catch(...){state_=State::Poisoned;error="Scene move raised an unexpected error; inspect the level draft";return GroupMoveResult::Incomplete;}
  if(scene_result!=1){if(scene_result<0){state_=State::Poisoned;return GroupMoveResult::Incomplete;}return refuse_after_initial_cleanup(error);}
  try{
   if(terrain_){
    bool changed=state_==State::Prepared?session->commit_translation(*terrain_,shared_order_):forward?session->redo_translation(before_history_,after_history_):session->undo_translation(before_history_,after_history_);
    if(!changed)throw std::runtime_error("Terrain history could not apply the group move");
    if(state_==State::Prepared)after_history_=session->draft().history_id();
   }
  }catch(const std::exception& e){
   std::string cause=e.what(),rollback_error;int rollback=0;
   try{rollback=scene_->apply(!forward,rollback_error);}catch(...){rollback=-1;}
   if(rollback!=1){state_=State::Poisoned;error="Terrain move failed and scene rollback was incomplete: "+cause;if(!rollback_error.empty())error+="; "+rollback_error;return GroupMoveResult::Incomplete;}
   error="Terrain move failed; scene changes were restored: "+cause;return refuse_after_initial_cleanup(error);
  }catch(...){
   std::string rollback_error;int rollback=0;try{rollback=scene_->apply(!forward,rollback_error);}catch(...){rollback=-1;}
   if(rollback!=1){state_=State::Poisoned;error="Terrain move failed and scene rollback was incomplete";return GroupMoveResult::Incomplete;}
   error="Terrain move failed; scene changes were restored";return refuse_after_initial_cleanup(error);
  }
  state_=forward?State::Applied:State::Undone;
  return GroupMoveResult::Applied;
 }
};
}