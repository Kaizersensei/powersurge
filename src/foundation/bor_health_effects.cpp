// Existing BOR health is the effect target; no duplicate stat store. Signed: Atlas.
#include "bor_health_effects.hpp"
#include "bor_health_effects_check.h"
#include <cstdio>
#include <climits>
#include <stdexcept>
namespace bsl {
void BorHealthEffects::bind(const std::string& owner,BorActor& actor){
 if(owner.empty()||owner.size()>256||owner.find('\0')!=std::string::npos)throw std::invalid_argument("invalid effect owner");
 for(const auto& binding:actors_)if(binding.second==&actor&&binding.first!=owner)throw std::invalid_argument("actor already bound to another owner");
 auto existing=actors_.find(owner);if(existing!=actors_.end()&&existing->second!=&actor)throw std::invalid_argument("unbind old actor before replacement");
 actors_[owner]=&actor;
}
void BorHealthEffects::unbind(const std::string& owner) noexcept{actors_.erase(owner);}
void BorHealthEffects::retire_actor(const BorActor* actor) noexcept{
 if(!actor)return;
 for(auto it=actors_.begin();it!=actors_.end();)if(it->second==actor)it=actors_.erase(it);else ++it;
}
bool BorHealthEffects::can_apply(const std::string& owner,const EffectDef& e) const noexcept{
 auto found=actors_.find(owner);if(found==actors_.end())return false;const auto& a=*found->second;
 return a.model&&a.state!=BOR_DEAD&&e.amount>0&&a.health>0&&a.health<bor_health_maximum(&a);
}
void BorHealthEffects::apply(const std::string& owner,const EffectDef& e) noexcept{
 auto& a=*actors_.find(owner)->second;
 bor_legacy_health_heal(&a,e.amount);
}
}

/* Explicit, in-memory adapter diagnostic; no live actor or save is touched. Signed: Effects-check. */
extern "C" int bsl_bor_health_effects_check(char* error,unsigned capacity){
 if(error&&capacity)error[0]='\0';
 try{
  int count=0;auto check=[&](bool ok,const char* message){++count;if(!ok)throw std::runtime_error(message);};
  BorModel model{};model.health=100;BorActor actor{};actor.model=&model;actor.health=40;actor.state=BOR_FREE;
  bsl::BorHealthEffects effects;const bsl::EffectDef heal{"effect:check",25},zero{"effect:zero",0},negative{"effect:negative",-1};
  check(!effects.can_apply("missing",heal),"unbound owner rejected");
  effects.bind("check",actor);
  check(effects.can_apply("check",heal),"living injured actor accepts healing");
  effects.apply("check",heal);check(actor.health==65&&actor.state==BOR_FREE,"normal heal retains state");
  actor.health=95;check(effects.can_apply("check",heal),"near-cap actor accepts healing");
  effects.apply("check",heal);check(actor.health==100,"healing clamps to capacity");
  check(!effects.can_apply("check",heal)&&actor.health==100,"full health rejected");
  actor.health=40;check(!effects.can_apply("check",zero)&&!effects.can_apply("check",negative),"nonpositive effects rejected");
  actor.health=0;check(!effects.can_apply("check",heal)&&actor.health==0,"zero health rejected");
  actor.health=40;actor.state=BOR_DEAD;check(!effects.can_apply("check",heal)&&actor.health==40&&actor.state==BOR_DEAD,"dead actor rejected without revival");
  actor.state=BOR_FREE;actor.model=nullptr;check(!effects.can_apply("check",heal),"missing model rejected");
  effects.unbind("check");check(!effects.can_apply("check",heal),"unbound actor rejected");
  /* A retained session may have a separate binding for the same actor. Signed: Retire. */
  actor.model=&model;actor.health=40;actor.state=BOR_FREE;
  BorActor other{};other.model=&model;other.health=40;other.state=BOR_FREE;
  bsl::BorHealthEffects retained;effects.bind("actor",actor);effects.bind("other",other);retained.bind("actor",actor);
  effects.retire_actor(nullptr);check(effects.can_apply("actor",heal)&&effects.can_apply("other",heal),"null retirement leaves bindings unchanged");
  effects.retire_actor(&actor);retained.retire_actor(&actor);
  check(!effects.can_apply("actor",heal)&&!retained.can_apply("actor",heal),"actor pointer retired from both effect sets");
  check(effects.can_apply("other",heal),"retirement preserves another actor binding");
  effects.retire_actor(&actor);check(effects.can_apply("other",heal),"repeated retirement is harmless");
  /* Legacy arithmetic only; this does not implement a general health policy. Signed: Contract. */
  BorActor damage_actor{};BorHitResult hit{};
  damage_actor.health=10;check(bor_legacy_health_resolve(&damage_actor,3,BOR_HEALTH_LEGACY_COMBAT,&hit)&&damage_actor.health==7&&hit.actual==3&&!hit.defeated,"combat nonlethal damage");
  damage_actor.health=4;check(bor_legacy_health_resolve(&damage_actor,9,BOR_HEALTH_LEGACY_COMBAT,&hit)&&damage_actor.health==0&&hit.actual==4&&hit.defeated,"combat clamps lethal damage to zero");
  damage_actor.health=4;check(bor_legacy_health_resolve(&damage_actor,9,BOR_HEALTH_LEGACY_LANDING,&hit)&&damage_actor.health==-5&&hit.actual==9&&hit.defeated,"landing preserves negative intermediate");
  damage_actor.health=0;check(bor_legacy_health_resolve(&damage_actor,1,BOR_HEALTH_LEGACY_COMBAT,&hit)&&damage_actor.health==0&&hit.actual==0&&!hit.defeated,"combat zero health is not defeated twice");
  damage_actor.health=0;check(bor_legacy_health_resolve(&damage_actor,1,BOR_HEALTH_LEGACY_LANDING,&hit)&&damage_actor.health==-1&&hit.actual==1&&!hit.defeated,"landing zero health is not defeated twice");
  damage_actor.health=1;check(bor_legacy_health_resolve(&damage_actor,INT64_MAX,BOR_HEALTH_LEGACY_LANDING,&hit)&&damage_actor.health==INT_MIN&&hit.actual==INT_MAX&&hit.defeated,"oversized landing damage saturates");
  damage_actor.health=10;check(bor_legacy_health_resolve(&damage_actor,INT64_MIN,BOR_HEALTH_LEGACY_COMBAT,&hit)&&damage_actor.health==INT_MAX&&hit.actual==0&&!hit.defeated,"oversized negative damage saturates");
  damage_actor.health=7;check(!bor_legacy_health_resolve(&damage_actor,1,static_cast<BorLegacyHealthOrigin>(99),&hit)&&damage_actor.health==7&&hit.actual==0&&!hit.defeated,"unknown origin rejected without mutation");
  return count;
 }catch(const std::exception& e){if(error&&capacity)std::snprintf(error,capacity,"%s",e.what());return -1;}
 catch(...){if(error&&capacity)std::snprintf(error,capacity,"%s","Unknown health effects check failure");return -1;}
}
