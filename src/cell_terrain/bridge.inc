#include "../walls/runtime.h"
/* Read-only edit/play safety guard; no second actor controller. Signed: President. */
#include "../cell_terrain/native.h"
bool bsl_cell_actors_clear(void) {
 obstaclemap_t* map=obstaclemap_create();bsl_cell_obstacles(map);ps_walls_obstacles(map);obstaclemap_build(map);
 bool clear=true;
 for(int i=0;i<64&&clear;i++)if(slots[i]&&slots[i]->placed&&slots[i]->a.health>0)
  clear=body_clear(slots[i],map,slots[i]->a.x,slots[i]->a.y);
 obstaclemap_destroy(map);return clear;
}

/* Plan every relocation before changing any actor; world queries include off-screen terrain. */
typedef struct EditorActorDestination { HostActor* actor; double x,y; bool moving,assigned; } EditorActorDestination;
static bool editor_destination_clear(EditorActorDestination* plan,int count,int index,const obstaclemap_t* map,double x,double y){
 HostActor* actor=plan[index].actor;if(!isfinite(x)||!isfinite(y)||fabs(x)>1e7||fabs(y)>1e7||!body_clear(actor,map,x,y))return false;
 if(!actor->a.model->soft_solid)return true;
 for(int i=0;i<count;i++)if(i!=index&&plan[i].actor->a.model->soft_solid&&(!plan[i].moving||plan[i].assigned)){
  HostActor* other=plan[i].actor;double ox=plan[i].x,oy=plan[i].y;
  if(fabs(x-ox)<actor->a.model->soft_radius+other->a.model->soft_radius-.01&&y>oy-other->a.model->soft_height+.5&&y-actor->a.model->soft_height<oy-.5)return false;
 }
 return true;
}
static bool editor_search_destination(EditorActorDestination* plan,int count,int index,double x,double y,double* out_x,double* out_y){
 struct checkpoint_terrain_t* query=level_checkpoint_terrain_create(v2d_new(x,y));if(!query)return false;
 const obstaclemap_t* map=level_checkpoint_terrain_map(query);bool found=false;
 for(int radius=0;radius<=192&&!found;radius+=8)for(int dy=-radius;dy<=radius&&!found;dy+=8)for(int dx=-radius;dx<=radius&&!found;dx+=8){
  if(radius&&abs(dx)!=radius&&abs(dy)!=radius)continue;
  double px=x+dx,py=y+dy;if(editor_destination_clear(plan,count,index,map,px,py)){*out_x=px;*out_y=py;found=true;}
 }
 level_checkpoint_terrain_destroy(query);return found;
}
bool bsl_vector_actors_clear(void) {
 EditorActorDestination plan[64];int count=0,moved=0;
 for(int i=0;i<64;i++)if(slots[i]&&slots[i]->placed&&slots[i]->a.health>0){HostActor* h=slots[i];struct checkpoint_terrain_t* query=level_checkpoint_terrain_create(v2d_new(h->a.x,h->a.y));if(!query)return false;bool clear=body_clear(h,level_checkpoint_terrain_map(query),h->a.x,h->a.y);level_checkpoint_terrain_destroy(query);plan[count++]=(EditorActorDestination){h,h->a.x,h->a.y,!clear,clear};}
 for(int i=0;i<count;i++)if(plan[i].moving){
  HostActor* h=plan[i].actor;bool attached=h->a.partner>=0||h->a.state==BOR_GRAB||h->a.state==BOR_GRABBED||h->a.state==BOR_LEDGE||h->a.state==BOR_CLIMB||h->a.state==BOR_POLE||h->a.state==BOR_LADDER||h->a.state==BOR_BARCLIMB;
  if(attached&&(!bor_animation(h->a.model,"idle")||h->a.action_id==UINT64_MAX||h->a.epoch==UINT64_MAX))return false;
  double x=0,y=0;v2d_t fallback=level_spawnpoint();
  if(!editor_search_destination(plan,count,i,h->a.x,h->a.y,&x,&y)&&!editor_search_destination(plan,count,i,h->a.spawn_x,h->a.spawn_y,&x,&y)&&!editor_search_destination(plan,count,i,fallback.x,fallback.y,&x,&y))return false;
  plan[i].x=x;plan[i].y=y;plan[i].assigned=true;++moved;
 }
 for(int i=0;i<count;i++)if(plan[i].moving){HostActor* h=plan[i].actor;bool attached=h->a.partner>=0||h->a.state==BOR_GRAB||h->a.state==BOR_GRABBED||h->a.state==BOR_LEDGE||h->a.state==BOR_CLIMB||h->a.state==BOR_POLE||h->a.state==BOR_LADDER||h->a.state==BOR_BARCLIMB;if(h->a.partner>=0)unlink_actor(h);if(attached){clear_intent(h);start(h,"idle",BOR_FREE);}}
 for(int i=0;i<count;i++)if(plan[i].moving){HostActor* h=plan[i].actor;BorVelocity velocity=motion_query(h);h->a.x=plan[i].x;h->a.y=plan[i].y;commit_pose(h);physicsactor_detach_from_ground(h->body);physicsactor_set_position(h->body,v2d_new(h->a.x,h->a.y-20));physicsactor_set_xsp(h->body,velocity.x);physicsactor_set_ysp(h->body,velocity.y);h->a.grounded=false;h->actor_support=0;h->ignored_support=0;h->contact_lifetime=0;h->surface_angle=0;render_frame(h);}
 if(moved){for(int i=0;i<count;i++)if(!plan[i].moving)for(int j=0;j<count;j++)if(plan[j].moving&&plan[i].actor->actor_support==plan[j].actor->lifetime){plan[i].actor->actor_support=0;plan[i].actor->a.grounded=false;physicsactor_detach_from_ground(plan[i].actor->body);break;}HostActor* player=hero();if(player)for(int i=0;i<count;i++)if(plan[i].actor==player&&plan[i].moving){checkpoint_rebase_camera(player);break;}bsl_shell_note("terrain","Actors moved to clear space after terrain edits.",0);}
 return true;
}
/* Test-only observation; the normal editor never reads actor state through this API. */
bool bsl_vector_test_actor_clear(double x,double y,bool* clear){if(!ps_lab_automatic()||!clear||!isfinite(x)||!isfinite(y))return false;HostActor* h=hero();if(!h||!h->placed||h->a.health<=0)return false;struct checkpoint_terrain_t* query=level_checkpoint_terrain_create(v2d_new(x,y));if(!query)return false;*clear=body_clear(h,level_checkpoint_terrain_map(query),x,y);level_checkpoint_terrain_destroy(query);return true;}
bool bsl_vector_test_actor_position(double* x,double* y,int* hp){if(!ps_lab_automatic()||!x||!y||!hp)return false;HostActor* h=hero();if(!h||!h->placed||h->a.health<=0)return false;*x=h->a.x;*y=h->a.y;*hp=h->a.health;return true;}

/* Test-only spawn override; never available to normal gameplay. */
bool bsl_vector_test_actor_spawn(double* x,double* y,bool update){if(!ps_lab_automatic()||!x||!y)return false;HostActor* h=hero();if(!h||!h->placed||h->a.health<=0)return false;if(update){if(!isfinite(*x)||!isfinite(*y)||fabs(*x)>1e7||fabs(*y)>1e7)return false;h->a.spawn_x=*x;h->a.spawn_y=*y;}else{*x=h->a.spawn_x;*y=h->a.spawn_y;}return true;}
