// Derived non-roster actor templates. Signed: Mech.
#pragma once
#include <string>
#include <vector>
struct BslActorTemplateDef {std::string id,name,model,interaction;bool passive;};
// Shared by the event editor and the native registry. Signed: President.
inline const std::vector<BslActorTemplateDef>& compiled_actor_templates(){
 static const std::vector<BslActorTemplateDef> defs={
  {"actor:red_grunt","Red Grunt","red_grunt","",false}
 };
 return defs;
}
