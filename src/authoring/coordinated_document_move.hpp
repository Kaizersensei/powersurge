// Coordinated level-document participant; editor-thread use only. Signed: President.
#pragma once
#include "documents.hpp"
#include "../editor_shell/group_move.hpp"
#include "../editor_shell/history_order.h"
#include <memory>
#include <stdexcept>
#include <string>
namespace ps::authoring {
class CoordinatedDocumentMove final:public ps::editor::SceneMoveParticipant {
 enum class State { Prepared,Applied,Undone,Aborted,Poisoned };
 Workspace* owner_;std::weak_ptr<const WorkspaceLifetime> lifetime_;std::shared_ptr<Document> document_;
 std::string before_,after_;uint64_t before_order_=0,order_=0;State state_=State::Prepared;
public:
 // The coordinator validates the replacement and its dependencies before preparing this participant.
 CoordinatedDocumentMove(Workspace& owner,std::shared_ptr<Document> document,std::string after,uint64_t order):owner_(&owner),lifetime_(owner.lifetime_token()),document_(std::move(document)),after_(std::move(after)),order_(order){
  if(!document_)throw std::runtime_error("A document participant is required");owner_->verify_source(*document_);before_=document_->source;before_order_=document_->history_applied_order;
  if(before_==after_||after_.size()>1024*1024||!order_||order_!=bsl_editor_history_current()||order_<=before_order_)throw std::runtime_error("Invalid coordinated document move");
 }
 bool valid(std::string& error)const override{
  auto lifetime=lifetime_.lock();if(!lifetime||!lifetime->alive){error="Document workspace is no longer available";return false;}
  if(state_==State::Aborted||state_==State::Poisoned){error="Document move is no longer usable";return false;}
  try{owner_->verify_source(*document_);}catch(const std::exception& e){error=e.what();return false;}
  if(state_==State::Prepared){if(document_->source!=before_||document_->history_applied_order!=before_order_||bsl_editor_history_current()!=order_){error="Document changed after movement was prepared";return false;}}
  else if(state_==State::Applied){if(document_->source!=after_||document_->history_applied_order!=order_||document_->undo.empty()||!document_->undo.back().coordinated||document_->undo.back().step_order!=order_){error="Document undo history changed";return false;}}
  else if(state_==State::Undone){if(document_->source!=before_||document_->history_applied_order!=before_order_||document_->redo.empty()||!document_->redo.back().coordinated||document_->redo.back().step_order!=order_||document_->redo.back().applied_order!=order_||document_->redo.back().expected_parent!=before_order_){error="Document redo history changed";return false;}}
  return true;
 }
 int apply(bool forward,std::string& error)override{
  error.clear();if(!valid(error))return state_==State::Poisoned?-1:0;if((forward&&state_==State::Applied)||(!forward&&state_!=State::Applied)){error="Document move is not in the requested state";return 0;}
  try{bool changed=state_==State::Prepared?owner_->edit_coordinated(*document_,before_,after_,order_):forward?owner_->redo_coordinated(*document_,order_,before_):owner_->undo_coordinated(*document_,order_,after_);if(!changed){error="Document history refused the coordinated move";return 0;}state_=forward?State::Applied:State::Undone;return 1;}
  catch(const std::exception& e){state_=State::Poisoned;error=e.what();return -1;}catch(...){state_=State::Poisoned;error="Unexpected document move failure";return -1;}
 }
 bool abort_uncommitted(std::string& error)override{
  error.clear();if(state_==State::Aborted)return true;
  if(state_==State::Prepared){state_=State::Aborted;return true;}
  if(state_==State::Undone)return abort_after_rollback(error);
  error="Document move still contains committed or uncertain changes";return false;
 }
 bool can_retire_undone(std::string& error)const override{
  error.clear();if(state_==State::Aborted)return true;if(state_!=State::Undone){error="Only an undone document move can be retired";return false;}
  auto lifetime=lifetime_.lock();if(!lifetime||!lifetime->alive)return true;
  try{if(owner_->can_discard_coordinated_branch(*document_,order_))return true;error="Applied document history cannot be retired";return false;}catch(const std::exception& e){error=e.what();return false;}catch(...){error="Unexpected document history preflight failure";return false;}
 }
 bool retire_undone(std::string& error)override{
  if(!can_retire_undone(error))return false;error.clear();if(state_==State::Aborted)return true;
  auto lifetime=lifetime_.lock();if(!lifetime||!lifetime->alive){state_=State::Aborted;return true;}
  try{if(!owner_->discard_coordinated_branch(*document_,order_)){error="Applied document history cannot be retired";return false;}state_=State::Aborted;return true;}catch(const std::exception& e){error=e.what();return false;}catch(...){error="Unexpected document history retirement failure";return false;}
 }
 bool can_release_history(std::string& error)const override{
  error.clear();if(state_==State::Poisoned){error="Document move has an incomplete rollback";return false;}
  auto lifetime=lifetime_.lock();if(!lifetime||!lifetime->alive)return true;
  try{return owner_->can_clear_coordinated_history(*document_);}catch(const std::exception& e){error=e.what();return false;}catch(...){error="Unexpected document history release preflight failure";return false;}
 }
 bool release_history(std::string& error)override{
  if(!can_release_history(error))return false;
  auto lifetime=lifetime_.lock();if(!lifetime||!lifetime->alive){state_=State::Aborted;return true;}
  try{owner_->clear_coordinated_history(*document_);state_=State::Aborted;return true;}catch(const std::exception& e){error=e.what();return false;}catch(...){error="Unexpected document history release failure";return false;}
 }
 // Only the owning coordinator may call this after rolling back an uncommitted move.
 bool abort_after_rollback(std::string& error){
  error.clear();if(state_!=State::Undone){error="Document move has not been rolled back";return false;}if(!valid(error))return false;try{if(!owner_->discard_coordinated_redo(*document_,order_,before_)){error="Coordinated redo could not be discarded";return false;}state_=State::Aborted;return true;}catch(const std::exception& e){error=e.what();return false;}
 }
};
}
