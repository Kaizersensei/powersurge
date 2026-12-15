// Preflighted prefab placement translations for shared level-document history. Signed: President.
#pragma once
#include "documents.hpp"
#include "world_records.hpp"
#include "coordinated_document_move.hpp"
#include <cmath>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
namespace ps::authoring {
struct PreparedPrefabGroupTranslation {
 std::string source;
 std::vector<std::pair<std::shared_ptr<Document>,std::string>> definitions;
};
inline PreparedPrefabGroupTranslation prepare_prefab_group_translation(Workspace& workspace,const std::shared_ptr<Document>& document,const std::vector<std::string>& ids,double dx,double dy,const std::map<std::string,std::string>& expected_definitions={}){
 if(!document||!std::isfinite(dx)||!std::isfinite(dy)||(dx==0&&dy==0))throw std::runtime_error("A level and non-zero finite movement are required");
 workspace.verify_source(*document);auto next=parse(document->source);level_translate_prefab_group(next,ids,dx,dy);
 std::set<std::string> placement_ids(ids.begin(),ids.end()),definitions;
 for(const auto& row:next.at("properties").at("prefab_placements"))if(placement_ids.count(prefab_text(row,"id")))definitions.insert(prefab_text(row,"prefab"));
 if(!expected_definitions.empty()&&definitions.size()!=expected_definitions.size())throw std::runtime_error("Prefab definitions changed during group movement");
 PreparedPrefabGroupTranslation result;
 for(const auto& reference:definitions){auto definition=workspace.open(reference);workspace.verify_source(*definition);if(definition->dirty()||definition->recovery)throw std::runtime_error("Save or resolve prefab definition drafts first");if(!expected_definitions.empty()){auto expected=expected_definitions.find(reference);if(expected==expected_definitions.end()||expected->second!=definition->baseline)throw std::runtime_error("Prefab definition changed during group movement");}workspace.preflight_prefab_placement(*document,next,parse(definition->baseline));result.definitions.emplace_back(definition,definition->baseline);}
 result.source=next.dump(2)+'\n';return result;
}
// Captures the authored draft and definition versions at the start of a gesture.
class PrefabGroupMovePlan {
 Workspace* owner_;std::weak_ptr<const WorkspaceLifetime> lifetime_;std::shared_ptr<Document> document_;
 std::string source_;std::vector<std::string> ids_;std::map<std::string,std::string> definitions_;
public:
 PrefabGroupMovePlan(Workspace& owner,std::shared_ptr<Document> document,std::vector<std::string> ids):owner_(&owner),lifetime_(owner.lifetime_token()),document_(std::move(document)),ids_(std::move(ids)){
  if(!document_||ids_.empty())throw std::runtime_error("A level and prefab selection are required");
  owner_->verify_source(*document_);if(document_->recovery&&!document_->dirty())throw std::runtime_error("Resolve the level recovery draft first");source_=document_->source;
  std::set<std::string> wanted(ids_.begin(),ids_.end());if(wanted.size()!=ids_.size()||wanted.count(""))throw std::runtime_error("Invalid prefab group selection");
  auto level=parse(source_);const auto& rows=level.at("properties").at("prefab_placements");if(!rows.is_array())throw std::runtime_error("Invalid prefab placement list");
  for(const auto& row:rows){auto id=prefab_text(row,"id");if(!wanted.erase(id))continue;auto reference=prefab_text(row,"prefab");auto definition=owner_->open(reference);owner_->verify_source(*definition);if(definition->dirty()||definition->recovery)throw std::runtime_error("Save or resolve prefab definition drafts first");definitions_.emplace(reference,definition->baseline);}
  if(!wanted.empty())throw std::runtime_error("A prefab group member is unavailable");
 }
 bool valid(std::string& error)const{
  error.clear();auto lifetime=lifetime_.lock();if(!lifetime||!lifetime->alive){error="Prefab workspace is no longer available";return false;}
  try{owner_->verify_source(*document_);if(document_->source!=source_){error="Level draft changed during group movement";return false;}for(const auto& entry:definitions_){auto definition=owner_->open(entry.first);owner_->verify_source(*definition);if(definition->dirty()||definition->recovery||definition->baseline!=entry.second){error="A prefab definition changed during group movement";return false;}}return true;}catch(const std::exception& e){error=e.what();return false;}
 }
 PreparedPrefabGroupTranslation prepare(double dx,double dy)const{
  std::string error;if(!valid(error))throw std::runtime_error(error);return prepare_prefab_group_translation(*owner_,document_,ids_,dx,dy,definitions_);
 }
 const std::string& source()const{return source_;}
 const std::vector<std::string>& ids()const{return ids_;}
};
class PrefabGroupMove final:public ps::editor::SceneMoveParticipant {
 Workspace* owner_;std::weak_ptr<const WorkspaceLifetime> lifetime_;
 std::vector<std::pair<std::shared_ptr<Document>,std::string>> definitions_;
 CoordinatedDocumentMove document_;
public:
 PrefabGroupMove(Workspace& owner,std::shared_ptr<Document> document,PreparedPrefabGroupTranslation prepared,uint64_t order):owner_(&owner),lifetime_(owner.lifetime_token()),definitions_(std::move(prepared.definitions)),document_(owner,std::move(document),std::move(prepared.source),order){}
 bool valid(std::string& error)const override{
  if(!document_.valid(error))return false;auto lifetime=lifetime_.lock();if(!lifetime||!lifetime->alive){error="Prefab workspace is no longer available";return false;}
  try{for(const auto& entry:definitions_){owner_->verify_source(*entry.first);if(entry.first->dirty()||entry.first->recovery||entry.first->baseline!=entry.second){error="A prefab definition changed during the group move";return false;}}return true;}catch(const std::exception& e){error=e.what();return false;}
 }
 int apply(bool forward,std::string& error)override{if(!valid(error))return 0;return document_.apply(forward,error);}
 bool abort_uncommitted(std::string& error)override{return document_.abort_uncommitted(error);}
 bool can_retire_undone(std::string& error)const override{return document_.can_retire_undone(error);}
 bool retire_undone(std::string& error)override{return document_.retire_undone(error);}
 bool can_release_history(std::string& error)const override{return document_.can_release_history(error);}
 bool release_history(std::string& error)override{return document_.release_history(error);}
};
}
