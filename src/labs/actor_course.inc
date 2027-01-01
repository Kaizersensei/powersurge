// Generated only in a lab-owned copy. Signed: President.
struct ActorCourse {
 enum Stage { setup, settle, switched, defeat, restore, reset, verify_reset, playing } stage=setup;
 BslCharacterDefinition roster[3]{};
 BslGameplayProbe entry{};
 uint64_t enemy=0;
 unsigned rewinds=0;
 int since=0;
} course;

extern "C" bool ps_lab_actor_course_check();
extern "C" bool ps_lab_actor_reset_edge(){
 return ps_lab_actor_course_check()&&course.stage==ActorCourse::Stage::verify_reset&&run.frames==course.since;
}

void prepare_actor_course(const fs::path& content){
 course=ActorCourse{};
 using Json=ps::authoring::Json;
 const auto scene=content/"levels/actor-course.lev";
 const auto terrain=content/"terrain/actor-course.json";
 const auto record=content/"database/records/level-actor-course.json";
 const auto manifest=content/"database/project.json";
 auto db=ps::authoring::parse(read(manifest));
 for(const auto& item:db.at("records"))
  if(item.at("id")=="level:actor-course")throw std::runtime_error("Actor course ID already in use");
 for(const auto& path:{scene,terrain,record})
  if(fs::exists(path))throw std::runtime_error("Actor course file already exists");
 write(scene,R"LEVEL(name "Actor control course"
author "PowerSurge"
version "0.1"
requires "0.6.1"
theme "themes/presentation.brk"
bgtheme "themes/template.bg"
spawn_point 4096 4096
setup "BSL Runtime Setup" "Default Camera" "BSL Pause and Quit"
players "None"
brick 0 0 0
brick 0 8192 8192
)LEVEL");
 Json ground={{"format","powersurge-vector-terrain"},{"version",1},{"shapes",Json::array({
  seed_shape("floor",4096,4148,{{-480,0},{960,0},{960,96},{-480,96}})})}};
 write(terrain,ground.dump(2)+"\n");
 auto data=ps::authoring::parse(read(content/"database/records/level-editor-base.json"));
 data["id"]="level:actor-course";data["scene"]="levels/actor-course.lev";
 data["name"]="Actor control course";data.erase("source_template");
 data["properties"].erase("background");
 data["properties"]["terrain"]["document"]="terrain/actor-course.json";
 write(record,data.dump(2)+"\n");
 db["records"].push_back({{"id","level:actor-course"},{"file","records/level-actor-course.json"}});
 write(manifest,db.dump(2)+"\n");
}

void actor_course_tick(){
 using Stage=ActorCourse;
 auto& c=course;
 auto finish=[](const char* reason){
  run.code=reason?1:0;run.completed=true;run.error=reason?reason:"";
  if(reason){
   PsBorActorDebug actors[64]{};
   int n=ps_bor_actor_debug_snapshot(actors,64);
   for(int i=0;i<n&&i<64;i++){
    const auto& a=actors[i];
    std::fprintf(stderr,"%s %.1f %.1f HP %d owner %d grounded %d state %s\n",a.model,a.x,a.y,a.health,a.controlled,a.grounded,a.state);
   }
  }
  run.result=ps::authoring::Json{{"passed",!reason},{"stage",int(course.stage)},
   {"enemy_bound",course.enemy!=0},{"frames",run.frames},{"character",course.entry.character},{"rewinds",course.rewinds},{"reset_verified",!reason&&course.stage==ActorCourse::Stage::verify_reset}}.dump();
  std::fprintf(stderr,"Actor course: %s\n",reason?reason:"passed");
  if(run.embedded)bsl_shell_note("Actors",reason?reason:"Actor course passed",reason?2:0);
  else engine_quit();
 };
 if(c.stage==Stage::playing)return;
 if(run.frames-c.since>720||std::chrono::steady_clock::now()-run.started>std::chrono::seconds(90)){finish("Timed out waiting for actor or checkpoint state");return;}
 const char* scene=bsl_engine_level_file();
 if(run.frames<12||!scene||std::string(scene).find("actor-course.lev")==std::string::npos||bsl_engine_editor())return;
 BslCheckpointProbe checkpoint{};
 bsl_host_checkpoint_probe(&checkpoint);
 if(!checkpoint.enabled)return;
 auto advance=[&](ActorCourse::Stage stage){c.stage=stage;c.since=run.frames;};
 if(c.stage==Stage::setup){
  for(unsigned i=0;i<3;i++){
   auto& d=c.roster[i];
   if(!bsl_host_character_at(i,&d)||d.actor||bsl_bor_event_spawn_character(d.id,4096+(i==2?-80:int(i)*80),4096)!=0){
    finish("Registry refused a roster placement");return;
   }
   if(!bsl_host_character_at(i,&d)||!d.actor){finish("Missing roster binding");return;}
  }
  // Same factory and spawn validation as the editor's Spawn Actor Template command.
  if(bsl_bor_event_spawn_actor("actor:red_grunt",4704,4096)!=0){
   finish("Registry refused the Red Grunt placement");return;
  }
  advance(Stage::settle);return;
 }
 PsBorActorDebug actors[64]{};
 const int count=ps_bor_actor_debug_snapshot(actors,64);
 auto body=[&](uint64_t id)->const PsBorActorDebug*{
  for(int i=0;i<count&&i<64;i++)if(actors[i].lifetime==id)return &actors[i];
  return nullptr;
 };
 BslGameplayProbe owner{};bsl_host_gameplay_probe(&owner);
 auto* active=body(owner.actor);
 if(!active)return;
 int controls=0;
 for(int i=0;i<count&&i<64;i++)if(actors[i].controlled)++controls;
 if(controls!=1||!active->controlled){finish("Expected exactly one controlled body");return;}
 if(checkpoint.failures){finish("Checkpoint recovery refused");return;}
 if(c.stage==Stage::settle){
  if(!checkpoint.captures||!active->grounded)return;
  for(const auto& d:c.roster){
   auto* actor=body(d.actor);
   if(!actor||!actor->grounded||!actor->placed)return;
   if(std::string(actor->model)!=d.model){finish("Registry model mismatch");return;}
  }
  for(int i=0;i<count&&i<64;i++){
   const auto& npc=actors[i];
   if(std::string(npc.template_id)!="actor:red_grunt")continue;
   if(c.enemy||npc.controlled||std::string(npc.model)!="red_grunt"||npc.health<=0){
    finish("Invalid enemy identity or control policy");return;
   }
   c.enemy=npc.lifetime;
  }
  if(!c.enemy){finish("Missing Red Grunt template binding");return;}
  if(!run.automatic){advance(Stage::playing);return;}
  if(bsl_bor_event_spawn_actor("actor:missing",4352,4096)==0||
     bsl_bor_event_spawn_actor("actor:red_grunt",4352,4180)==0||
     ps_bor_actor_debug_snapshot(nullptr,0)!=count){
   finish("Unknown or obstructed actor placement left a body");return;
  }
  c.entry=owner;
  if(count!=4||bsl_bor_event_spawn_character(owner.character,4096,4096)==0||
     ps_bor_actor_debug_snapshot(nullptr,0)!=count){finish("Unexpected actor count or duplicate spawn");return;}
  advance(Stage::switched);return;
 }
 const auto& alternate=c.roster[1];
 if(c.stage==Stage::switched){
  if(bsl_host_select_character(alternate.id)!=0)return;
  advance(Stage::defeat);return;
 }
 if(c.stage==Stage::defeat){
  if(owner.actor!=alternate.actor||owner.actor==c.entry.actor||owner.items!=c.entry.items||
     std::string(owner.player)!=c.entry.player){finish("Control transfer changed player ownership");return;}
  if(!ps_bor_course_defeat(owner.actor))return;
  advance(Stage::restore);return;
 }
 if(c.stage==Stage::restore){
  if(!checkpoint.rewinds)return;
  c.rewinds=checkpoint.rewinds;
  if(c.rewinds!=1||owner.actor!=c.entry.actor||owner.health!=c.entry.health||owner.items!=c.entry.items||
     !body(alternate.actor)||body(alternate.actor)->health!=alternate.health){finish("Entry rewind failed to restore roster");return;}
  advance(Stage::reset);return;
 }
 if(c.stage==Stage::reset&&run.frames-c.since>30){
  if(checkpoint.rewinds!=1||count!=4||owner.actor!=c.entry.actor){finish("Unexpected repeat rewind or extra body");return;}
  if(bsl_host_select_character(alternate.id)!=0)return;
  advance(Stage::verify_reset);
  return;
 }
 if(c.stage==Stage::verify_reset&&run.frames-c.since>1&&checkpoint.captures){
  if(owner.actor!=c.entry.actor||owner.health!=c.entry.health||owner.items!=c.entry.items||count!=4||
     checkpoint.rewinds!=0||!active->grounded){finish("Reset failed to rebind the initial player");return;}
  for(const auto& d:c.roster){
   auto* actor=body(d.actor);
   if(!actor||actor->health!=d.health){finish("Reset lost a roster body or its health");return;}
  }
  const auto* enemy=body(c.enemy);
  if(!enemy||enemy->controlled||std::string(enemy->template_id)!="actor:red_grunt"){
   finish("Reset lost enemy identity or transferred control");return;
  }
  finish(nullptr);
 }
}
