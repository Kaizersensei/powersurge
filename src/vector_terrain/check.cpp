// In-engine vector geometry checks; no project or file mutation. Signed: President.
#include "geometry.hpp"
#include "material_context.hpp"
#include "draft.hpp"
#include "authoring.hpp"
#include "../editor_shell/group_move.hpp"
#include "../editor_shell/history_order.h"
#include "tools.hpp"
#include "collision.hpp"
#include "world.hpp"
#include "visual.hpp"
#include "../lighting/render_util.hpp"
#include "../environment/world_grade.h"
#include "../environment/scene_props.h"
#include "../environment/canvas_effect.h"
#include "api.h"
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <allegro5/allegro_opengl.h>
#include <nlohmann/json.hpp>
#include <stdexcept>
namespace {
using namespace ps::vector_terrain;
bool inside(const Region& r,double x,double y){bool hit=false;for(const auto& ring:r.rings){if(ring.empty())continue;for(size_t i=0,j=ring.size()-1;i<ring.size();j=i++){auto a=ring[i],b=ring[j];if((a.y>y)!=(b.y>y)&&x<(b.x-a.x)*(y-a.y)/(b.y-a.y)+a.x)hit=!hit;}}return hit;}
Node node(const char* id,double x,double y){return {id,{x,y},{},{},false};}
struct CheckSceneMove final:ps::editor::SceneMoveParticipant {
 bool moved=false,fail_reverse=false,fail_cleanup=false;int cleanups=0;
 bool abort_uncommitted(std::string& error)override{++cleanups;if(fail_cleanup){error="fixture cleanup failure";return false;}return true;}
 bool valid(std::string&)const override{return true;}
 int apply(bool forward,std::string& error)override{
  if(!forward&&fail_reverse){error="fixture rollback failure";return -1;}
  if(moved==forward){error="fixture state mismatch";return 0;}
  moved=forward;return 1;
 }
};
struct CheckCoordinatedOwner final:ps::editor::SceneMoveParticipant {
 int id;std::vector<int>* trace;bool moved=false;int fail_forward=0,fail_reverse=0;
 CheckCoordinatedOwner(int owner,std::vector<int>& events):id(owner),trace(&events){}
 bool valid(std::string&)const override{return true;}
 int apply(bool forward,std::string& error)override{trace->push_back(forward?id:-id);int failure=forward?fail_forward:fail_reverse;if(failure){error="fixture owner failure";return failure>0?0:-1;}if(moved==forward){error="fixture owner state mismatch";return 0;}moved=forward;return 1;}
};
Point cubic_point(const Node& a,const Node& b,double t){double u=1-t;Point p1{a.position.x+(a.curve?a.out.x:0),a.position.y+(a.curve?a.out.y:0)},p2{b.position.x+(b.curve?b.in.x:0),b.position.y+(b.curve?b.in.y:0)};return {u*u*u*a.position.x+3*u*u*t*p1.x+3*u*t*t*p2.x+t*t*t*b.position.x,u*u*u*a.position.y+3*u*u*t*p1.y+3*u*t*t*p2.y+t*t*t*b.position.y};}
}
// Shader and framebuffer state use the same guard as the surface lighting study.
extern "C" int ps_vector_depth_check(int lighting,double metrics[4],char* error,unsigned capacity){
 int checks=0;
 try{
  auto check=[&](bool ok,const char* why){if(!ok)throw std::runtime_error(why);++checks;};
  Shape shape;
  shape.id="depth-floor";shape.name="Depth floor";shape.material="material:stone";
  Contour outline;outline.id="outer";
  outline.nodes={node("a",8,8),node("b",64,8),node("c",64,56),node("d",8,56)};
  Contour hole;hole.id="hole";hole.hole=true;
  hole.nodes={node("e",20,20),node("f",52,20),node("g",52,44),node("h",20,44)};
  shape.contours={outline,hole};
  Document base{{shape},{64,64}};
  check(encode(decode(encode(base)))==encode(base),"Legacy omitted-depth document did not round-trip");
  auto defaults=base;
  defaults.shapes[0].visual_depth.pixels=24;
  auto encoded_defaults=nlohmann::json::parse(encode(defaults));
  auto& depth_record=encoded_defaults.at("shapes").at(0).at("visual_depth");
  check(depth_record.at("angle_degrees")==-135,"Default terrain direction was not saved as -135 degrees");
  depth_record.erase("angle_degrees");
  defaults=decode(encoded_defaults.dump());
  check(defaults.shapes[0].visual_depth.angle_degrees==-135,"Omitted direction did not project toward upper left");
  Document raised=base;
  raised.shapes[0].visual_depth={24,0,{.5,.25},"",false};
  const auto saved=encode(raised);
  check(encode(decode(saved))==saved&&decode(saved).depth_origin.x==64,"Visual depth and projection anchor did not round-trip");
  auto shared=raised;
  auto extra=shape;extra.id="shared-depth-disabled";extra.transform.position={100,0};
  shared.shapes.push_back(extra);
  auto& projection=enable_shared_depth(shared);
  check(projection.pixels==24&&shared.shapes[0].depth_enabled&&!shared.shapes[1].depth_enabled,
        "Adopting shared depth did not preserve legacy participation");
  auto shared_source=nlohmann::json::parse(encode(shared));
  check(shared_source.at("version")==2&&shared_source.contains("visual_depth")&&!shared_source["shapes"][0].contains("visual_depth")&&
        !shared_source["shapes"][1]["depth_enabled"].get<bool>(),
        "Shared depth serialization emitted shape definitions");
  Document invalid=raised;invalid.shapes[0].visual_depth.parallax.y=2;
  bool refused=false;try{encode(invalid);}catch(const std::exception&){refused=true;}
  check(refused,"Out-of-range parallax was accepted");
  const auto flat_region=coverage(base.shapes[0],.25),raised_region=coverage(raised.shapes[0],.25);
  check(sample_collision(prepare_collision(base.shapes[0],flat_region),0,0).cells==
        sample_collision(prepare_collision(raised.shapes[0],raised_region),0,0).cells,
        "Visual depth changed terrain collision bytes");
  using WorldPtr=std::unique_ptr<PsVectorWorld,decltype(&ps_vector_world_destroy)>;
  auto make_world=[&](const Document& doc){
   char message[512]{};
   WorldPtr world(ps_vector_world_create(.25,message,sizeof message),ps_vector_world_destroy);
   const auto encoded=encode(doc);
   if(!world||!ps_vector_world_publish(world.get(),encoded.data(),encoded.size(),message,sizeof message))
    throw std::runtime_error(message);
   return world;
  };
  auto flat=make_world(base),extruded=make_world(raised);
  constexpr auto materials=R"JSON({"version":1,"materials":[{"id":"material:stone","name":"Stone","texture":"images/textures/material_types/architecture/cobblestone/cobblestone_generic.png","tint":[255,255,255],"shader":null,"physical_profile":null,"acoustic_profile":null,"feedback":{"impact":null,"footstep":null,"damage":null,"destruction":null},"reactions":[]}]})JSON";
  auto flat_view=Visuals::prepare(flat.get(),materials),depth_view=Visuals::prepare(extruded.get(),materials);
  check(flat_view->visible_shapes(flat.get(),65,8,90,56).empty()&&
        depth_view->visible_shapes(extruded.get(),65,8,90,56)==std::vector<size_t>{0},
        "Visible extrusion was culled with its off-screen front");
  const auto omitted_angle_world=make_world(defaults);
  const auto omitted_angle_view=Visuals::prepare(omitted_angle_world.get(),materials);
  const auto upper_left=omitted_angle_view->decoration_offset(0,{64,64});
  check(upper_left.x<0&&upper_left.y<0&&std::abs(upper_left.x-upper_left.y)<1e-10,
        "Rear plane did not move equally up and left at the depth origin");
  const auto rear=depth_view->decoration_offset(0,{64,64});
  const auto middle=depth_view->decoration_offset(.25,{64,64});
  const auto panned_rear=depth_view->decoration_offset(0,{80,80});
  const auto panned_middle=depth_view->decoration_offset(.25,{80,80});
  const auto capped=depth_view->decoration_offset(0,{256,64});
  check(rear.x==24&&rear.y==0&&middle.x==12&&middle.y==0,"Decoration Z did not interpolate the rear and front");
  check(panned_rear.x==32&&panned_rear.y==4&&panned_middle.x==16&&panned_middle.y==2&&capped.x==48,"Decorations did not share depth parallax and its cap");
  const auto front_stamp=depth_view->decoration_offset(.5,{80,64});
  const auto foreground_stamp=depth_view->decoration_offset(.8,{80,64});
  const auto flat_stamp=flat_view->decoration_offset(0,{80,64});
  check(!front_stamp.x&&!front_stamp.y&&!foreground_stamp.x&&!foreground_stamp.y&&
        !flat_stamp.x&&!flat_stamp.y,"Front, foreground or a flat level inherited a depth shift");
  auto shared_world=make_world(shared);
  auto shared_view=Visuals::prepare(shared_world.get(),materials);
  check(shared_view->visible_shapes(shared_world.get(),165,8,183,56).empty()&&
        shared_view->decoration_offset(.25,{80,80}).x==16,
        "Shape opt-out affected the shared decoration parallax");
  shared.shapes[1].depth_enabled=true;
  shared_world=make_world(shared);
  shared_view=Visuals::prepare(shared_world.get(),materials);
  check(shared_view->visible_shapes(shared_world.get(),165,8,183,56)==std::vector<size_t>{1},
        "Enabling a shape did not apply the level projection");
  auto make_target=[](){return std::unique_ptr<image_t,decltype(&image_destroy)>(image_create_ex(128,128,IC_DEFAULT),image_destroy);};
  auto front=make_target(),depth=make_target(),panned=make_target();
  check(front&&depth&&panned,"Could not create terrain depth test framebuffers");
  ps::lighting::detail::State render_state;
  auto draw=[&](image_t* target,const PsVectorWorld* world,const Visuals& visual,double camera_x){
   image_set_drawing_target(target);
   ALLEGRO_TRANSFORM identity;al_identity_transform(&identity);al_use_transform(&identity);
   al_set_clipping_rectangle(0,0,128,128);
   al_set_blender(ALLEGRO_ADD,ALLEGRO_ONE,ALLEGRO_INVERSE_ALPHA);
   shader_set_active(shader_get_default());
   al_clear_to_color(al_map_rgba(0,0,0,0));
   visual.draw(world,camera_x,64,128,128);
  };
  draw(front.get(),flat.get(),*flat_view,64);
  draw(depth.get(),extruded.get(),*depth_view,64);
  draw(panned.get(),extruded.get(),*depth_view,80);
  auto pixel=[](image_t* image,int x,int y){
   std::array<unsigned char,4> value{};
   al_unmap_rgba(al_get_pixel(IMAGE2BITMAP(image),x,y),&value[0],&value[1],&value[2],&value[3]);
   return value;
  };
  check(pixel(front.get(),12,12)==pixel(depth.get(),12,12)&&pixel(depth.get(),12,12)[3]>0,
        "Extrusion changed the front face");
  check(pixel(front.get(),74,12)[3]==0&&pixel(depth.get(),74,12)[3]>0,
        "Extrusion side was not drawn");
  check(pixel(depth.get(),95,12)[3]==0&&pixel(panned.get(),77,12)[3]>0&&pixel(panned.get(),90,12)[3]==0,
        "Rear face did not pan at the authored rate");
  check(pixel(front.get(),24,26)[3]==0&&pixel(depth.get(),24,26)[3]>0&&pixel(depth.get(),46,26)[3]==0,
        "Hole side winding failed or filled the whole hole");
  auto ledge=[&](const char* id,int x,float brightness){
   auto piece=shape;
   piece.id=id;
   piece.brightness=brightness;
   auto cap=outline;
   cap.nodes={node("a",x,56),node("b",x+48,56),node("c",x+48,96),node("d",x,96)};
   piece.contours={cap};
   piece.visual_depth.pixels=std::hypot(24.,24.);
   return piece;
  };
  auto left=ledge("left",16,1),right=ledge("right",64,.35f);
  right.visual_depth.pixels*=2;
  auto render_join=[&](image_t* image,const Document& document){
   auto world=make_world(document);
   auto visual=Visuals::prepare(world.get(),materials);
   draw(image,world.get(),*visual,64);
  };
  render_join(front.get(),Document{{left}});
  render_join(depth.get(),Document{{right}});
  const auto left_top=pixel(front.get(),50,44),left_front=pixel(front.get(),50,62);
  check(left_top[3]>0&&left_front[3]>0&&pixel(depth.get(),50,44)[3]>0&&
        pixel(depth.get(),50,44)!=left_top&&pixel(depth.get(),50,62)!=left_front,
        "Terrain overlap fixture does not distinguish the top, front and generated wall");
  render_join(depth.get(),Document{{left,right}});
  render_join(panned.get(),Document{{right,left}});
  check(pixel(depth.get(),50,44)==left_top&&pixel(panned.get(),50,44)==left_top,
        "A farther generated wall obscured the nearer top face");
  check(pixel(depth.get(),50,62)==left_front&&pixel(panned.get(),50,62)==left_front,
        "An adjoining extrusion obscured a front on the same Z layer");
  right.z=.75;
  render_join(depth.get(),Document{{left,right}});
  check(pixel(depth.get(),50,62)!=left_front,"An independent foreground Z layer did not retain its priority");
  if(metrics){
   std::unique_ptr<image_t,decltype(&image_destroy)> full(image_create_ex(1920,1080,IC_DEFAULT),image_destroy);
   check(bool(full),"Could not allocate the 1080p depth measurement buffer");
   {
    ps::lighting::detail::State sample_state;
    image_set_drawing_target(full.get());
    ALLEGRO_TRANSFORM identity;al_identity_transform(&identity);al_use_transform(&identity);
    shader_set_active(shader_get_default());
    al_set_clipping_rectangle(0,0,1920,1080);
    al_set_blender(ALLEGRO_ADD,ALLEGRO_ONE,ALLEGRO_INVERSE_ALPHA);
    std::array<std::array<std::array<double,12>,2>,2> samples{};
    const auto finish=reinterpret_cast<void (APIENTRY*)()>(al_get_opengl_proc_address("glFinish"));
    auto synchronize=[&]{
     if(finish)finish();
     else (void)al_get_pixel(IMAGE2BITMAP(full.get()),960,540);
    };
    for(int trial=-2;trial<12;++trial)for(int mode=0;mode<2;++mode){
     al_clear_to_color(al_map_rgba(0,0,0,0));synchronize();
     const double begin=al_get_time();
     if(mode==0)flat_view->draw(flat.get(),64,64,1920,1080);
     else depth_view->draw(extruded.get(),64,64,1920,1080);
     const double submitted=al_get_time();
     synchronize();
     if(trial>=0){
      samples[mode][0][trial]=(submitted-begin)*1000;
      samples[mode][1][trial]=(al_get_time()-begin)*1000;
     }
    }
    for(int mode=0;mode<2;++mode)for(int timer=0;timer<2;++timer){
     auto& values=samples[mode][timer];std::sort(values.begin(),values.end());
     metrics[mode*2+timer]=(values[5]+values[6])*.5;
    }
   }
  }
  if(lighting){
   check(shader_exists("__ps_vector_surface_v1"),"Registered vector PBR program did not compile");
   check(ps_scene_props_count()==2&&ps_scene_props_layers()==1&&shader_exists("__ps_visual_prop_v1"),
         "OBJ and cutout card did not reach their shared depth layer");
   image_set_drawing_target(panned.get());
   al_clear_to_color(al_map_rgba(0,0,0,0));
   ps_scene_props_draw(0,4120,4110,128,128);
   size_t visible=0;for(int y=0;y<128;y+=4)for(int x=0;x<128;x+=4)if(pixel(panned.get(),x,y)[3])++visible;
   check(visible>8,"Transformed static OBJ did not reach the framebuffer");
   check(shader_exists("__ps_canvas_tint_v1"),"A bound canvas tint never ran through the render queue");
   {
    ps::render::CanvasEffect tint("terrain","floor",1);
    check(bool(tint),"Terrain canvas binding could not activate");
    al_draw_bitmap(IMAGE2BITMAP(front.get()),0,0,0);
   }
   check(shader_get_active()==shader_get_default(),"Canvas effect leaked its shader");
   image_set_drawing_target(panned.get());
   al_clear_to_color(al_map_rgba(255,255,255,255));
   ps_world_grade_render();
   auto color=pixel(panned.get(),64,64);
   check(color[0]>=185&&color[0]<=190&&color[1]==color[0]&&color[2]==color[0]&&color[3]==255,
         "Forced -1 EV did not reach the world framebuffer in linear light");
   check(image_drawing_target()==panned.get()&&shader_get_active()==shader_get_default(),
         "World grade leaked its target or shader");
  }
  return checks;
 }catch(const std::exception& e){if(error&&capacity)std::snprintf(error,capacity,"%s",e.what());return -1;}
}

extern "C" int ps_vector_geometry_check(char* error,unsigned capacity){int checks=0;try{
 auto check=[&](bool ok,const char* why){if(!ok)throw std::runtime_error(why);++checks;};
 check(bsl_editor_history_choose(false,10,20,10,20)==2&&bsl_editor_history_choose(false,30,20,30,20)==1,"Undo history ordering failed");
 check(bsl_editor_history_choose(true,20,30,10,10)==1&&bsl_editor_history_choose(true,30,20,10,10)==2,"Redo history ordering failed");
 check(bsl_editor_history_choose(false,20,20,20,20)==1&&bsl_editor_history_choose(true,20,20,10,10)==1,"Shared group history was not routed to native ownership");
 check(bsl_editor_history_choose(true,10,0,0,20)==-1&&bsl_editor_history_choose(true,0,10,20,0)==-1,"Stale redo branch was accepted");
 check(bsl_editor_history_choose_level(false,10,20,30,10,20,30)==3&&bsl_editor_history_choose_level(false,40,20,30,40,20,30)==1,"Level history undo ordering failed");
 check(bsl_editor_history_choose_level(true,30,40,20,10,10,10)==3&&bsl_editor_history_choose_level(true,20,0,0,0,0,30)==-1,"Level history redo ordering or branch guard failed");
 {using ps::editor::CompositeSceneMove;std::vector<int> trace;auto first=std::make_unique<CheckCoordinatedOwner>(1,trace),second=std::make_unique<CheckCoordinatedOwner>(2,trace);auto* a=first.get();auto* b=second.get();std::vector<std::unique_ptr<ps::editor::SceneMoveParticipant>> owners;owners.push_back(std::move(first));owners.push_back(std::move(second));CompositeSceneMove composite(std::move(owners));std::string error;check(composite.apply(true,error)==1&&a->moved&&b->moved&&trace==std::vector<int>({1,2}),"Composite move did not apply owners in order");trace.clear();check(composite.apply(false,error)==1&&!a->moved&&!b->moved&&trace==std::vector<int>({-2,-1}),"Composite undo did not reverse owner order");trace.clear();b->fail_forward=1;check(composite.apply(true,error)==0&&!a->moved&&!b->moved&&trace==std::vector<int>({1,2,-1}),"Refused owner did not restore earlier owner");b->fail_forward=0;trace.clear();check(composite.apply(true,error)==1,"Composite retry after restored refusal failed");a->fail_reverse=1;trace.clear();check(composite.apply(false,error)==0&&a->moved&&b->moved&&trace==std::vector<int>({-2,-1,2}),"Refused undo did not restore later owner");a->fail_reverse=0;b->fail_reverse=0;check(composite.apply(false,error)==1,"Composite undo after restored refusal failed");b->fail_forward=1;a->fail_reverse=-1;check(composite.apply(true,error)==-1&&!composite.valid(error)&&composite.apply(true,error)==-1,"Incomplete rollback was not retained as a failure");}

 auto material=material_context({-64,-96},{0,0},32);check(material.world_m.x==-2&&material.altitude_m==3&&!material.boundary,"Signed material coordinates or absent boundary failed");auto surface=material_context({0,0},{0,64},32,MaterialBoundaryInput{{0,-5},16});check(surface.boundary&&surface.altitude_m==2&&surface.boundary->distance_m==.5&&surface.boundary->slope_degrees==0,"Upward boundary material context failed");auto wall=material_context({0,0},{0,0},32,MaterialBoundaryInput{{1,0},0});check(wall.boundary&&std::abs(wall.boundary->slope_degrees-90)<1e-9,"Wall slope context failed");auto underside=material_context({0,0},{0,0},32,MaterialBoundaryInput{{0,1},0});check(underside.boundary&&std::abs(underside.boundary->slope_degrees-180)<1e-9,"Underside slope context failed");bool bad_context=false;try{material_context({0,0},{0,0},32,MaterialBoundaryInput{{0,0},0});}catch(...){bad_context=true;}check(bad_context,"Invalid boundary normal accepted");

 for(auto kind:{Template::Triangle,Template::Rectangle,Template::Ellipse,Template::Circle}){auto shape=make_template(kind,"shape","material:stone",200,100);check(inspect_topology(shape,.25).empty(),"Template produced invalid topology");check(!coverage(shape,.25).rings.empty(),"Template produced no coverage");check(decode(encode(Document{{shape}})).shapes.size()==1,"Template did not round-trip");}
 Contour overshoot;overshoot.id="overshoot";overshoot.closed=false;overshoot.nodes={node("start",0,0),node("end",100,0)};overshoot.nodes[0].curve=true;overshoot.nodes[0].out={200,0};overshoot.nodes[1].curve=true;overshoot.nodes[1].in={100,0};auto flattened=flatten(overshoot,Transform{},.25);check(flattened.size()>2&&std::any_of(flattened.begin(),flattened.end(),[](Point p){return p.x>125;}),"Collinear overshoot was lost during flattening");Transform reflected;reflected.scale_x=-2;auto reflected_curve=flatten(overshoot,reflected,.25);check(std::any_of(reflected_curve.begin(),reflected_curve.end(),[](Point p){return p.x< -250;}),"Transformed curve overshoot was lost");
 auto original=make_template(Template::Rectangle,"ground","material:stone",100,100);original.transform.position={32000,-32000};original.transform.scale_x=-1;Draft draft(Document{{original}});auto baseline=draft.saveable();auto cutter=make_template(Template::Rectangle,"cutter","material:stone",20,20);cutter.transform.position=original.transform.position;
 {auto second=make_template(Template::Rectangle,"second","material:stone",32,32);second.transform.position={200,100};int publications=0;bool fail_publish=false;AuthoringSession grouped(Document{{original,second}},[&](const Document&){if(fail_publish)throw std::runtime_error("fixture publication failure");++publications;});auto before=grouped.saveable();auto plan=grouped.prepare_translation({"ground","second"},24,-8);check(grouped.saveable()==before&&publications==0,"Preparing terrain movement changed the draft or scene");bool bad_ids=false;try{grouped.prepare_translation({"ground","missing"},24,-8);}catch(...){bad_ids=true;}check(bad_ids&&grouped.saveable()==before,"Missing group member changed terrain");AuthoringSession foreign(Document{{original,second}},[](const Document&){});bool wrong_owner=false;try{foreign.commit_translation(plan);}catch(...){wrong_owner=true;}check(wrong_owner&&foreign.saveable()==before,"Prepared terrain movement crossed session ownership");auto plan_before=grouped.draft().history_id();check(grouped.commit_translation(plan)&&publications==1&&grouped.draft().current().shapes[0].transform.position.x==32024&&grouped.draft().current().shapes[1].transform.position.y==92,"Prepared terrain movement did not publish both shapes");auto plan_after=grouped.draft().history_id();check(!grouped.undo()&&grouped.undo_translation(plan_before,plan_after)&&grouped.saveable()==before&&!grouped.redo()&&grouped.redo_translation(plan_before,plan_after),"Coordinated terrain move was not protected as one undo step");bool stale=false;try{grouped.commit_translation(plan);}catch(...){stale=true;}check(stale,"Stale prepared terrain movement was accepted");auto failed_plan=grouped.prepare_translation({"ground","second"},8,0);auto failed_before=grouped.saveable();auto revision=grouped.revision();fail_publish=true;bool refused=false;try{grouped.commit_translation(failed_plan);}catch(...){refused=true;}check(refused&&grouped.revision()==revision&&grouped.saveable()==failed_before,"Failed terrain publication changed the draft");}
 {using ps::editor::GroupMove;using ps::editor::GroupMoveResult;AuthoringSession grouped(Document{{original}},[](const Document&){});auto before=grouped.saveable();std::string error;GroupMove first(&grouped,{"ground"},8,0,std::make_unique<CheckSceneMove>());check(first.apply(&grouped,true,error)==GroupMoveResult::Applied,"First group move failed");auto middle=grouped.saveable();GroupMove second(&grouped,{"ground"},8,0,std::make_unique<CheckSceneMove>());check(second.apply(&grouped,true,error)==GroupMoveResult::Applied,"Second group move failed");check(second.apply(&grouped,false,error)==GroupMoveResult::Applied&&grouped.saveable()==middle,"Second group undo failed");check(first.apply(&grouped,false,error)==GroupMoveResult::Applied&&grouped.saveable()==before,"Earlier group undo rejected its restored history state");check(first.apply(&grouped,true,error)==GroupMoveResult::Applied&&second.apply(&grouped,true,error)==GroupMoveResult::Applied,"Consecutive group redo failed");check(second.apply(&grouped,false,error)==GroupMoveResult::Applied&&first.apply(&grouped,false,error)==GroupMoveResult::Applied,"Consecutive undo after redo failed");check(grouped.move("ground",4,0)&&grouped.undo()&&grouped.saveable()==before,"History branch fixture failed");check(first.apply(&grouped,true,error)==GroupMoveResult::Refused&&grouped.saveable()==before,"Group redo accepted a different history branch with identical content");}
 {using ps::editor::GroupMove;using ps::editor::GroupMoveResult;AuthoringSession grouped(Document{{original}},[](const Document&){});std::string error;GroupMove move(&grouped,{"ground"},8,0,std::make_unique<CheckSceneMove>());check(move.apply(&grouped,true,error)==GroupMoveResult::Applied,"History guard fixture failed");auto changed=grouped.saveable();check(!grouped.undo()&&grouped.saveable()==changed,"Terrain-only undo split a group move");bool was_dirty=grouped.dirty();check(grouped.clear_coordinated_history()&&grouped.saveable()==changed&&grouped.dirty()==was_dirty&&!grouped.undo(),"History clearing changed terrain or dirty state");check(move.apply(&grouped,false,error)==GroupMoveResult::Refused,"Discarded group history could still undo");}

 {using ps::editor::GroupMove;using ps::editor::GroupMoveResult;AuthoringSession grouped(Document{{original}},[](const Document&){});auto order=bsl_editor_history_next();auto scene=std::make_unique<CheckSceneMove>();GroupMove shared(&grouped,{"ground"},8,0,std::move(scene),order);std::string error;check(shared.shared_order()==order&&shared.apply(&grouped,true,error)==GroupMoveResult::Applied&&grouped.history_applied_order()==order,"Coordinated terrain did not use shared history order");check(shared.apply(&grouped,false,error)==GroupMoveResult::Applied&&shared.apply(&grouped,true,error)==GroupMoveResult::Applied&&grouped.history_applied_order()==order,"Coordinated terrain undo/redo lost shared history order");AuthoringSession stale(Document{{original}},[](const Document&){});auto stale_order=bsl_editor_history_next();auto stale_scene=std::make_unique<CheckSceneMove>();auto* probe=stale_scene.get();GroupMove stale_move(&stale,{"ground"},8,0,std::move(stale_scene),stale_order);bsl_editor_history_next();check(stale_move.apply(&stale,true,error)==GroupMoveResult::Refused&&!probe->moved&&stale.history_applied_order()==0,"Stale coordinated order changed scene or terrain");}
 {using ps::editor::GroupMove;using ps::editor::GroupMoveResult;AuthoringSession grouped(Document{{original}},[](const Document&){});auto order=bsl_editor_history_next();auto scene=std::make_unique<CheckSceneMove>();GroupMove move(&grouped,{"ground"},8,0,std::move(scene),order);std::string error;check(move.apply(&grouped,true,error)==GroupMoveResult::Applied&&!move.can_retire_undone(error,&grouped)&&move.apply(&grouped,false,error)==GroupMoveResult::Applied&&grouped.draft().coordinated_redo(),"Terrain retirement setup failed");check(move.can_retire_undone(error,&grouped)&&move.retire_undone(error,&grouped)&&!grouped.draft().redo_target_id(),"Retiring an undone group left terrain redo history");Draft branch(Document{{original}});auto one=branch.current();one.shapes[0].transform.position.x+=1;check(branch.edit(one),"Terrain redo ancestor setup failed");auto ancestor=branch.history_id();auto two=branch.current();two.shapes[0].transform.position.x+=1;check(branch.edit(two,true),"Terrain coordinated redo setup failed");auto target=branch.history_id();check(branch.undo(true)&&branch.undo()&&branch.discard_coordinated_redo(target)&&branch.redo_target_id()==ancestor,"Terrain retirement discarded an ancestor or retained a dependent step");}
 {using ps::editor::GroupMove;using ps::editor::GroupMoveResult;bool fail_publish=false;AuthoringSession grouped(Document{{original}},[&](const Document&){if(fail_publish)throw std::runtime_error("fixture terrain publication failure");});auto before=grouped.saveable();auto scene=std::make_unique<CheckSceneMove>();auto* probe=scene.get();GroupMove move(&grouped,{"ground"},8,-4,std::move(scene));std::string error;check(move.apply(&grouped,true,error)==GroupMoveResult::Applied&&probe->moved&&grouped.draft().current().shapes[0].transform.position.x==32008,"Coordinated move did not apply both participants");check(move.apply(&grouped,false,error)==GroupMoveResult::Applied&&!probe->moved&&grouped.saveable()==before,"Coordinated undo did not restore both participants");check(move.apply(&grouped,true,error)==GroupMoveResult::Applied&&probe->moved,"Coordinated redo failed");check(grouped.move("ground",1,0),"Stale history setup failed");check(move.apply(&grouped,false,error)==GroupMoveResult::Refused&&probe->moved,"Stale terrain history changed the scene participant");AuthoringSession failure(Document{{original}},[&](const Document&){if(fail_publish)throw std::runtime_error("fixture terrain publication failure");});auto failed_scene=std::make_unique<CheckSceneMove>();auto* failed_probe=failed_scene.get();GroupMove failed(&failure,{"ground"},8,0,std::move(failed_scene));fail_publish=true;check(failed.apply(&failure,true,error)==GroupMoveResult::Refused&&!failed_probe->moved&&failed_probe->cleanups==1&&failure.saveable()==before&&failed.apply(&failure,true,error)==GroupMoveResult::Refused,"Terrain failure did not restore the scene participant");fail_publish=false;AuthoringSession cleanup_failure(Document{{original}},[&](const Document&){if(fail_publish)throw std::runtime_error("fixture terrain publication failure");});auto cleanup_scene=std::make_unique<CheckSceneMove>();cleanup_scene->fail_cleanup=true;GroupMove cleanup_broken(&cleanup_failure,{"ground"},8,0,std::move(cleanup_scene));fail_publish=true;check(cleanup_broken.apply(&cleanup_failure,true,error)==GroupMoveResult::Incomplete&&cleanup_broken.apply(&cleanup_failure,true,error)==GroupMoveResult::Incomplete,"Failed initial cleanup was not retained as incomplete");fail_publish=false;AuthoringSession damaged(Document{{original}},[&](const Document&){if(fail_publish)throw std::runtime_error("fixture terrain publication failure");});auto bad_scene=std::make_unique<CheckSceneMove>();auto* bad_probe=bad_scene.get();bad_probe->fail_reverse=true;GroupMove broken(&damaged,{"ground"},8,0,std::move(bad_scene));fail_publish=true;check(broken.apply(&damaged,true,error)==GroupMoveResult::Incomplete&&bad_probe->moved&&broken.apply(&damaged,true,error)==GroupMoveResult::Incomplete,"Incomplete rollback was not retained as a failure");}
 check(draft.combine_shape("ground",cutter,ShapeOperation::Carve),"Carve produced no change");auto carved=coverage(draft.current().shapes[0],.25);check(!inside(carved,32000,-32000)&&inside(carved,32040,-31960),"Carve did not produce a hole");auto solid=draft.current().shapes[0];solid.route=1;auto prepared=prepare_collision(solid,.25);auto chunk=sample_collision(prepared,500,-500);check(chunk.shape_id=="ground"&&chunk.route==1,"Collision identity or route changed");check(chunk.cells[0]==0&&chunk.cells[20*collision_cells+20]==1,"Chunk sampling lost a hole or solid area");auto neighbor=sample_collision(prepared,499,-500);check(neighbor.cells[20*collision_cells+31]==1&&chunk.cells[20*collision_cells]==1,"Collision coverage broke at a chunk boundary");auto other=solid;other.id="other";other.route=2;auto overlap=sample_collision(prepare_collision(other,.25),500,-500);check(overlap.shape_id=="other"&&overlap.route==2&&overlap.cells==chunk.cells,"Overlapping shapes lost independent collision");other.collision=false;auto disabled=sample_collision(prepare_collision(other,.25),500,-500);check(std::none_of(disabled.cells.begin(),disabled.cells.end(),[](auto value){return value!=0;}),"Non-solid shape produced collision");other.collision=true;other.transform.position={-32000,-32000};auto distant=sample_collision(prepare_collision(other,.25),-500,-500);check(distant.cells[0]==0&&distant.cells[20*collision_cells+20]==1,"Distant negative-world collision sampling failed");auto triangles=triangulate(carved);check(!triangles.empty(),"Carved terrain produced no mesh");for(const auto& triangle:triangles){Region piece{{Ring{triangle[0],triangle[1],triangle[2]}}};check(subtract(piece,carved).rings.empty(),"Triangle escaped terrain or filled a hole");}check(draft.current().shapes[0].id=="ground"&&draft.current().shapes[0].transform.scale_x==-1,"Carve changed identity or transform");check(draft.undo()&&draft.saveable()==baseline,"Carve undo lost original geometry");check(draft.redo()&&!inside(coverage(draft.current().shapes[0],.25),32000,-32000),"Carve redo failed");check(draft.combine_shape("ground",cutter,ShapeOperation::Add)&&inside(coverage(draft.current().shapes[0],.25),32000,-32000),"Union did not fill carved area");
 World world;auto first=draft.current().shapes[0];auto second=first;second.id="other";second.route=2;Document world_doc{{first,second}};world.publish(world_doc);check(world.built()==2&&world.collision_at(500,-500).size()==2,"World lost independent overlapping collision");auto retained=world.shapes()[0];world.publish(world_doc);check(world.built()==0&&world.reused()==2&&world.shapes()[0]==retained,"Unchanged shapes were not reused");world_doc.shapes[1].collision=false;world.publish(world_doc);check(world.built()==1&&world.reused()==1&&world.collision_at(500,-500).size()==1,"Incremental collision update failed");auto revision=world.revision();auto before_world=encode(world.document());auto bad_world=world_doc;bad_world.shapes[0].contours[0].nodes={node("a",0,0),node("b",100,100),node("c",0,100),node("d",100,0)};bool stage_refused=false;try{world.publish(bad_world);}catch(...){stage_refused=true;}check(stage_refused&&world.revision()==revision&&encode(world.document())==before_world&&world.shapes()[0]==retained,"Failed world staging changed published terrain");
 char api_error[256]{};auto* api=ps_vector_world_create(.25,api_error,sizeof api_error);check(api!=nullptr,"C world creation failed");auto encoded=encode(world_doc);check(ps_vector_world_publish(api,encoded.data(),encoded.size(),api_error,sizeof api_error)&&ps_vector_world_shape_count(api)==2,"C publication failed");PsVectorShapeInfo info{};PsVectorTriangle triangle{};check(ps_vector_world_shape(api,0,&info)&&info.triangles&&ps_vector_world_triangle(api,0,0,&triangle),"C mesh access failed");double contour_x=0,contour_y=0;check(ps_vector_world_contour_count(api,0)>0&&ps_vector_world_contour_points(api,0,0)>=3&&ps_vector_world_contour_point(api,0,0,0,&contour_x,&contour_y)&&!ps_vector_world_contour_point(api,0,0,999999,&contour_x,&contour_y),"C contour access failed");uint8_t cells[PS_VECTOR_COLLISION_BYTES]{};check(ps_vector_world_collision(api,0,500,-500,cells,sizeof cells,api_error,sizeof api_error)&&cells[20*32+20],"C collision access failed");auto api_revision=ps_vector_world_revision(api);check(!ps_vector_world_publish(api,"{",1,api_error,sizeof api_error)&&api_error[0]&&ps_vector_world_revision(api)==api_revision,"C failed publication changed world");check(!ps_vector_world_collision(api,0,500,-500,cells,1,api_error,sizeof api_error)&&api_error[0],"C accepted undersized collision output");auto* clone=ps_vector_world_clone(api,api_error,sizeof api_error);check(clone&&ps_vector_world_revision(clone)==api_revision&&ps_vector_world_shape_count(clone)==2,"Vector clone failed");auto single=encode(Document{{world_doc.shapes[0]}});check(ps_vector_world_publish(clone,single.data(),single.size(),api_error,sizeof api_error)&&ps_vector_world_shape_count(clone)==1&&ps_vector_world_shape_count(api)==2&&ps_vector_world_revision(api)==api_revision,"Clone publication changed source world");ps_vector_world_destroy(clone);ps_vector_world_destroy(api);
 World indexed;Document spread;for(int i=0;i<80;++i){auto item=make_template(Template::Rectangle,"indexed-"+std::to_string(i),"material:stone",20,20);item.transform.position={double(i*100-4000),double((i%3)*100-100)};spread.shapes.push_back(std::move(item));}indexed.publish(spread);auto found=indexed.query(-3110,-110,-3090,-90);check(found.size()==1&&found[0]==9,"Spatial query missed signed coordinate or returned extra shape");check(indexed.query(-3990,-90,3900,110).size()>30,"Spatial query lost visible shapes");auto old_index=indexed.query(-3110,-110,-3090,-90);try{indexed.publish(bad_world);}catch(...){}check(indexed.query(-3110,-110,-3090,-90)==old_index,"Failed publish changed spatial index");
 auto* indexed_api=ps_vector_world_create(.25,api_error,sizeof api_error);auto spread_json=encode(spread);check(indexed_api&&ps_vector_world_publish(indexed_api,spread_json.data(),spread_json.size(),api_error,sizeof api_error),"Spatial API setup failed");size_t required=0;check(ps_vector_world_query(indexed_api,-3110,-110,-3090,-90,nullptr,0,&required,api_error,sizeof api_error)&&required==1,"Spatial API count failed");size_t indices[1]={999};check(ps_vector_world_query(indexed_api,-3110,-110,-3090,-90,indices,1,&required,api_error,sizeof api_error)&&indices[0]==9,"Spatial API result failed");indices[0]=999;check(!ps_vector_world_query(indexed_api,-4000,-200,4000,200,indices,1,&required,api_error,sizeof api_error)&&required>1&&indices[0]==999,"Spatial API wrote to undersized buffer");ps_vector_world_destroy(indexed_api);
 int authoring_publications=0;bool reject_publish=false;AuthoringSession authoring(Document{{original}},[&](const Document&){if(reject_publish)throw std::runtime_error("injected publication failure");++authoring_publications;});int ground_token=authoring.token("ground");check(ground_token>0&&authoring.identity(ground_token)=="ground"&&!authoring.dirty(),"Vector session initial identity failed");check(authoring.move("ground",12,-8)&&authoring_publications==1&&authoring.dirty(),"Vector move did not publish");authoring.mark_saved();check(!authoring.dirty()&&authoring.undo()&&authoring.dirty()&&authoring.redo()&&!authoring.dirty(),"Vector session undo or save tracking failed");check(authoring.add(Template::Circle,"new-shape","material:stone",1,2,20,20),"Vector template creation failed");int added_token=authoring.token("new-shape");check(added_token!=ground_token&&authoring.erase("new-shape")&&authoring.undo()&&authoring.token("new-shape")==added_token,"Vector identity changed through erase and undo");check(authoring.set_outline_width("ground",10)&&authoring.set_fill("ground",false),"Hollow shape settings did not publish");auto hollow=authoring.draft().current().shapes[0];auto hollow_region=coverage(hollow,.25);check(!inside(hollow_region,hollow.transform.position.x,hollow.transform.position.y),"Hollow shape filled its interior");check(authoring.set_collision("ground",false)&&!prepare_collision(authoring.draft().current().shapes[0],.25).solid,"Collision opt-out failed");check(authoring.set_material("ground","material:wood")&&authoring.draft().current().shapes[0].material=="material:wood","Vector material edit failed");Shape open;open.id="open";open.material="material:stone";Contour open_contour;open_contour.id="open-contour";open_contour.closed=false;open_contour.nodes={node("a",0,0),node("b",20,0)};open.contours.push_back(open_contour);AuthoringSession open_authoring(Document{{open}},[](const Document&){});bool fill_refused=false;try{open_authoring.set_fill("open",false);}catch(...){fill_refused=true;}check(fill_refused&&open_authoring.draft().current().shapes[0].filled,"Fill was applied to an open-only path");
 auto before_authoring=encode(authoring.draft().current());reject_publish=true;bool publication_refused=false;try{authoring.move("ground",2,0);}catch(...){publication_refused=true;}check(publication_refused&&encode(authoring.draft().current())==before_authoring,"Failed publication changed authoring draft");reject_publish=false;auto invalid_authoring=authoring.draft().current();invalid_authoring.shapes[0].contours[0].nodes={node("a",0,0),node("b",100,100),node("c",0,100),node("d",100,0)};int before_invalid=authoring_publications;check(authoring.replace(invalid_authoring)&&!authoring.draft().valid()&&authoring_publications==before_invalid,"Invalid vector draft changed runtime");check(authoring.undo()&&authoring.draft().valid(),"Undo did not recover invalid vector draft");
 AuthoringSession hole_session(Document{{original}},[](const Document&){});auto outer_before=hole_session.draft().current().shapes[0].contours[0];check(hole_session.add_hole("ground",Template::Circle,32000,-32000,20,20),"Template hole was not added");auto holed=hole_session.draft().current().shapes[0];check(holed.id=="ground"&&holed.contours.size()==2&&holed.contours[1].hole&&holed.contours[1].nodes[0].curve&&holed.contours[0].nodes[0].position.x==outer_before.nodes[0].position.x,"Hole discarded parent geometry or curve handles");check(!inside(coverage(holed,.25),32000,-32000)&&inside(coverage(holed,.25),32040,-31960),"Parent-owned hole geometry failed");auto hole_snapshot=encode(hole_session.draft().current());bool invalid_hole=false;try{hole_session.add_hole("ground",Template::Rectangle,32050,-32000,40,40);}catch(...){invalid_hole=true;}check(invalid_hole&&encode(hole_session.draft().current())==hole_snapshot,"Boundary-crossing hole changed the draft");check(hole_session.undo()&&hole_session.draft().current().shapes[0].contours.size()==1&&hole_session.redo()&&hole_session.draft().current().shapes[0].contours.size()==2,"Hole undo or redo failed");check(hole_session.move("ground",50,0)&&!inside(coverage(hole_session.draft().current().shapes[0],.25),32050,-32000),"Hole did not move with its parent");
 AuthoringSession properties(Document{{original}},[](const Document&){});check(properties.set_name("ground","Hill")&&properties.draft().current().shapes[0].name=="Hill"&&properties.draft().current().shapes[0].id=="ground","Shape rename changed identity");check(properties.set_transform("ground",30,-2,1.5)&&properties.draft().current().shapes[0].transform.rotation==30&&properties.undo()&&properties.draft().current().shapes[0].transform.rotation==original.transform.rotation,"Shape transform undo failed");bool zero_scale=false;try{properties.set_transform("ground",0,0,1);}catch(...){zero_scale=true;}check(zero_scale,"Zero shape scale accepted");
 check(properties.set_route("ground",2)&&properties.set_z("ground",.75)&&properties.draft().current().shapes[0].route==2&&properties.draft().current().shapes[0].z==.75,"Vector route or order edit failed");check(properties.undo()&&properties.draft().current().shapes[0].z==original.z&&properties.draft().current().shapes[0].route==2&&properties.undo()&&properties.draft().current().shapes[0].route==original.route,"Vector route/order undo failed");bool bad_route=false;try{properties.set_route("ground",3);}catch(...){bad_route=true;}check(bad_route,"Invalid terrain route accepted");
 AuthoringSession carved_session(Document{{original}},[](const Document&){});auto before_carve=carved_session.saveable();check(carved_session.carve_template("ground",Template::Rectangle,32045,-32000,40,60)&&carved_session.draft().current().shapes[0].id=="ground","Boundary carve did not retain the shape");check(carved_session.undo()&&carved_session.saveable()==before_carve&&carved_session.redo(),"Boundary carve undo/redo failed");bool whole_refused=false;try{carved_session.carve_template("ground",Template::Rectangle,32000,-32000,1000,1000);}catch(...){whole_refused=true;}check(whole_refused,"Carve accepted whole-shape deletion");
 AuthoringSession clicked(Document{{original}},[](const Document&){});auto click_before=clicked.saveable();std::string clicked_contour,clicked_node;check(clicked.insert_nearest("ground",{32000,-32060},clicked_contour,clicked_node)&&clicked.draft().current().shapes[0].contours[0].nodes.size()==5,"Cursor point insertion failed");auto clicked_shape=clicked.draft().current().shapes[0];auto inserted_point=std::find_if(clicked_shape.contours[0].nodes.begin(),clicked_shape.contours[0].nodes.end(),[&](const Node& n){return n.id==clicked_node;});check(clicked_contour=="contour-1"&&inserted_point!=clicked_shape.contours[0].nodes.end()&&std::abs(inserted_point->position.y+60)<1e-8,"Inserted point did not use cursor position");check(clicked.undo()&&clicked.saveable()==click_before&&clicked.redo(),"Cursor insertion undo/redo failed");
 AuthoringSession knife(Document{{original}},[](const Document&){});auto knife_before=knife.saveable();bool short_cut=false;try{knife.knife("ground","cut-copy",{32000,-32010},{32000,-31990});}catch(...){short_cut=true;}check(short_cut&&knife.saveable()==knife_before,"Partial knife cut changed shape");check(knife.knife("ground","cut-copy",{32000,-32100},{32000,-31900})&&knife.draft().current().shapes.size()==2&&knife.draft().current().shapes[0].id=="ground"&&knife.draft().current().shapes[1].id=="cut-copy","Knife did not split shape into stable IDs");auto k0=coverage(knife.draft().current().shapes[0],.25),k1=coverage(knife.draft().current().shapes[1],.25);check(subtract(unite(k0,k1),coverage(original,.25)).rings.empty()&&subtract(coverage(original,.25),unite(k0,k1)).rings.empty(),"Knife changed covered area");check(knife.undo()&&knife.saveable()==knife_before&&knife.redo(),"Knife undo/redo failed");
 AuthoringSession holed_knife(Document{{original}},[](const Document&){});check(holed_knife.add_hole("ground",Template::Circle,32000,-32000,20,20),"Knife hole fixture failed");auto holed_before=holed_knife.saveable();check(holed_knife.knife("ground","holed-copy",{32000,-32100},{32000,-31900})&&holed_knife.draft().current().shapes.size()==2,"Knife failed across a hole");check(holed_knife.undo()&&holed_knife.saveable()==holed_before,"Knife on hole did not undo");
 AuthoringSession polygons(Document{{original}},[](const Document&){});std::vector<Point> polygon_points={{-200,-100},{-150,-110},{-130,-70},{-190,-50}};check(polygons.add_polygon("polygon","material:stone",polygon_points,true,12,true),"Multipoint shape was not added");auto polygon_shape=polygons.draft().current().shapes.back();check(polygon_shape.contours[0].closed&&polygon_shape.contours[0].nodes.size()==4&&inside(coverage(polygon_shape,.25),-170,-80),"Multipoint shape did not close correctly");std::vector<Point> hole_points={{31990,-32010},{32010,-32010},{32010,-31990},{31990,-31990}};check(polygons.add_polygon_hole("ground",hole_points)&&!inside(coverage(polygons.draft().current().shapes[0],.25),32000,-32000),"Multipoint parent hole failed");auto polygons_before=encode(polygons.draft().current());bool too_few=false,crossed=false;try{polygons.add_polygon("bad","material:stone",{{0,0},{1,1}},true,10,true);}catch(...){too_few=true;}try{polygons.add_polygon("bad","material:stone",{{0,0},{20,20},{0,20},{20,0}},true,10,true);}catch(...){crossed=true;}check(too_few&&crossed&&encode(polygons.draft().current())==polygons_before,"Invalid multipoint closure changed the draft");check(polygons.undo()&&polygons.draft().current().shapes[0].contours.size()==1&&polygons.redo()&&polygons.draft().current().shapes[0].contours.size()==2,"Multipoint hole undo or redo failed");
 auto over=line_path("line",{100,0},12,1,.5),under=line_path("line",{100,0},12,2,.5);auto over_points=flatten(over,Transform{},.1),under_points=flatten(under,Transform{},.1);check(!over.closed&&std::any_of(over_points.begin(),over_points.end(),[](Point p){return p.y< -1;})&&std::any_of(under_points.begin(),under_points.end(),[](Point p){return p.y>1;}),"Line over/under curvature failed");AuthoringSession paths(Document{},[](const Document&){});check(paths.add_line("line","material:stone",{-100,10},{0,10},12,1,.5,true),"Line authoring failed");auto line_shape=paths.draft().current().shapes[0];check(!line_shape.contours[0].closed&&line_shape.contours[0].width==12&&!coverage(line_shape,.25).rings.empty(),"Open line geometry failed");std::vector<Point> raw_path={{-20,0},{-10,3},{0,0},{10,8}};check(paths.add_freehand("free","material:stone",raw_path,9,.75,.3,false),"Freehand authoring failed");auto free_shape=paths.draft().current().shapes[1];auto original_path=paths.saveable();auto path_region=coverage(free_shape,.25);check(paths.outline_path("free")&&paths.draft().current().shapes[1].contours.front().closed,"Sampled path outline failed");auto outline_region=coverage(paths.draft().current().shapes[1],.25);check(subtract(path_region,outline_region).rings.empty()&&subtract(outline_region,path_region).rings.empty(),"Path outline changed coverage");check(paths.undo()&&paths.saveable()==original_path&&paths.redo()&&paths.undo(),"Path outline undo/redo lost samples");check(free_shape.contours[0].samples.size()==raw_path.size()&&free_shape.transform.position.x==-20&&!free_shape.collision,"Freehand samples or collision setting were lost");check(paths.set_path_width("free",15)&&paths.draft().current().shapes[1].contours[0].width==15&&paths.undo()&&paths.draft().current().shapes[1].contours[0].width==9,"Open path width undo failed");auto roundtrip=decode(paths.saveable());check(roundtrip.shapes[1].contours[0].samples.size()==raw_path.size(),"Freehand samples did not round-trip");
 std::vector<Point> drawn;for(int i=0;i<=100;++i)drawn.push_back({double(i),20*std::sin(double(i)*.04)});AuthoringSession smooth_freehand(Document{},[](const Document&){});check(smooth_freehand.add_closed_freehand("smooth","material:stone",drawn,12,.75,.3,true),"Closed freehand authoring failed");auto smooth_shape=smooth_freehand.draft().current().shapes[0];check(smooth_shape.contours.front().closed&&inspect_topology(smooth_shape,.25).empty(),"Simplified freehand produced invalid geometry");check(smooth_shape.contours.front().nodes.size()<drawn.size(),"Freehand retained excessive outline points");check(std::any_of(smooth_shape.contours.front().nodes.begin(),smooth_shape.contours.front().nodes.end(),[](const Node& n){return n.curve;}),"Freehand curve fitting was not applied");check(smooth_freehand.undo()&&smooth_freehand.draft().current().shapes.empty()&&smooth_freehand.redo(),"Closed freehand creation was not one undo step");
 int node_publications=0;AuthoringSession nodes(Document{{original}},[&](const Document&){++node_publications;});check(nodes.move_node("ground","contour-1","point-1",{32045,-32045}),"Transformed node move failed");auto moved_node=nodes.draft().current().shapes[0].contours[0].nodes[0];check(std::abs(moved_node.position.x+45)<.001&&std::abs(moved_node.position.y+45)<.001,"Node move ignored parent transform");check(nodes.set_node_curve("ground","contour-1","point-1",true)&&nodes.move_handle("ground","contour-1","point-1",false,{32030,-32030}),"Node curve handle edit failed");auto curved_node=nodes.draft().current().shapes[0].contours[0].nodes[0];check(curved_node.curve&&std::abs(curved_node.out.x-15)<.001&&std::abs(curved_node.out.y-15)<.001,"Curve handle did not use parent-local coordinates");auto valid_node_snapshot=encode(nodes.draft().published());int prior_node_publications=node_publications;check(nodes.move_node("ground","contour-1","point-1",{31950,-31950})&&!nodes.draft().valid()&&encode(nodes.draft().published())==valid_node_snapshot&&node_publications==prior_node_publications,"Invalid node draft changed published terrain");bool invalid_node_save=false;try{nodes.saveable();}catch(...){invalid_node_save=true;}check(invalid_node_save&&nodes.undo()&&nodes.draft().valid(),"Invalid node draft save or recovery failed");
 AuthoringSession subdivision(Document{},[](const Document&){});check(subdivision.add_line("curve","material:stone",{0,0},{100,0},10,1,.5,true),"Curved line fixture failed");auto unsplit=subdivision.draft().current().shapes[0].contours[0];auto before_left=cubic_point(unsplit.nodes[0],unsplit.nodes[1],.25),before_right=cubic_point(unsplit.nodes[0],unsplit.nodes[1],.75);check(subdivision.insert_node("curve","path-1","path-1-point-1"),"Curved point insertion failed");auto split=subdivision.draft().current().shapes[0].contours[0];auto after_left=cubic_point(split.nodes[0],split.nodes[1],.5),after_right=cubic_point(split.nodes[1],split.nodes[2],.5);check(split.nodes.size()==3&&std::hypot(before_left.x-after_left.x,before_left.y-after_left.y)<1e-8&&std::hypot(before_right.x-after_right.x,before_right.y-after_right.y)<1e-8,"Point insertion changed the cubic curve");auto inserted=split.nodes[1].id;check(subdivision.erase_node("curve","path-1",inserted)&&subdivision.undo()&&subdivision.draft().current().shapes[0].contours[0].nodes.size()==3,"Point deletion undo failed");check(subdivision.redo(),"Point deletion redo failed");bool minimum_refused=false;try{subdivision.erase_node("curve","path-1","path-1-point-1");}catch(...){minimum_refused=true;}check(minimum_refused&&subdivision.draft().current().shapes[0].contours[0].nodes.size()==2,"Open contour minimum not protected");auto triangle_fixture=make_template(Template::Triangle,"triangle","material:stone",50,50);AuthoringSession closed_points(Document{{triangle_fixture}},[](const Document&){});bool closed_minimum=false;try{closed_points.erase_node("triangle","contour-1","point-1");}catch(...){closed_minimum=true;}check(closed_minimum&&closed_points.insert_node("triangle","contour-1","point-3")&&closed_points.draft().current().shapes[0].contours[0].nodes.size()==4,"Closed contour minimum or wrapping insertion failed");
 AuthoringSession sampled_nodes(Document{},[](const Document&){});check(sampled_nodes.add_freehand("sampled","material:stone",{{0,0},{10,4},{20,0}},8,0,0,true)&&sampled_nodes.insert_node("sampled","path-1","path-1-point-1")&&sampled_nodes.draft().current().shapes[0].contours[0].samples.size()==3,"Point insertion discarded freehand source samples");
 auto sampled_before=sampled_nodes.saveable();check(sampled_nodes.resimplify_path("sampled",0,0)&&sampled_nodes.draft().current().shapes[0].contours[0].samples.size()==3&&sampled_nodes.draft().current().shapes[0].id=="sampled","Freehand regeneration lost source or identity");check(sampled_nodes.undo()&&sampled_nodes.saveable()==sampled_before&&sampled_nodes.redo(),"Freehand regeneration undo/redo failed");bool invalid_smooth=false;try{sampled_nodes.resimplify_path("sampled",0,2);}catch(...){invalid_smooth=true;}check(invalid_smooth,"Invalid freehand smoothness accepted");
 auto sampled_count=sampled_nodes.draft().current().shapes.size();auto sampled_token=sampled_nodes.token("sampled");check(sampled_nodes.duplicate("sampled","sampled-copy",16,-8)&&sampled_nodes.draft().current().shapes.size()==sampled_count+1&&sampled_nodes.token("sampled-copy")!=sampled_token&&sampled_nodes.draft().current().shapes[1].contours[0].samples.size()==3&&sampled_nodes.draft().current().shapes[1].transform.position.x==sampled_nodes.draft().current().shapes[0].transform.position.x+16,"Shape duplication lost identity or samples");check(sampled_nodes.undo()&&sampled_nodes.draft().current().shapes.size()==sampled_count&&sampled_nodes.redo()&&sampled_nodes.draft().current().shapes[1].id=="sampled-copy","Shape duplication undo/redo failed");bool duplicate_refused=false;try{sampled_nodes.duplicate("sampled","sampled-copy",0,0);}catch(...){duplicate_refused=true;}check(duplicate_refused&&sampled_nodes.draft().current().shapes.size()==sampled_count+1,"Duplicate shape ID was accepted");
 World circle_world;AuthoringSession circle_publish(Document{},[&](const Document& d){circle_world.publish(d);});check(circle_publish.add(Template::Rectangle,"circle-parent","material:stone",4232,4032,64,64)&&circle_publish.add_hole("circle-parent",Template::Circle,4232,4032,32,32)&&!circle_world.shapes()[0]->triangles.empty(),"Circular hole publication failed on the triangulation grid");
 auto invalid=draft.current();invalid.shapes[0].contours[0].nodes={node("a",0,0),node("b",100,100),node("c",0,100),node("d",100,0)};auto published=encode(draft.published());check(draft.edit(invalid)&&!draft.valid()&&encode(draft.published())==published,"Invalid draft changed last-valid terrain");bool refused=false;try{draft.saveable();}catch(...){refused=true;}check(refused,"Invalid draft was saveable");check(draft.undo()&&draft.valid(),"Undo did not restore valid terrain");
 std::vector<Point> samples={{0,0},{10,0},{20,1},{30,20},{40,20},{50,20}};auto path=freehand_path("path",samples,16,2,.8);check(path.samples.size()==samples.size()&&path.nodes.size()<samples.size(),"Freehand samples or simplification failed");check(resimplify(path,0,0).nodes.size()==samples.size(),"Exact regeneration lost points");
 return checks;
 }catch(const std::exception& e){if(error&&capacity)std::snprintf(error,capacity,"%s",e.what());return -1;}}
