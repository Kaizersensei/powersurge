
/* Native level adapter: reuse placement actions, fields, selection and protected writers. Signed: President. */
#include <float.h>
static uint64_t shell_level_generation=0;
static int shell_tool=0;
bool bsl_shell_mode_is_prefab(void){return shell_tool==5;}
static bool shell_level_dirty=false;
static bool shell_terrain_picked=true,shell_last_terrain_move=false;
static BslGroupGesture* shell_group_drag=NULL;static double shell_group_dx=0,shell_group_dy=0;
bool bsl_shell_group_drag_active(void){return shell_group_drag!=NULL;}
bool bsl_shell_group_drag_cancel(void){if(!shell_group_drag)return false;bsl_shell_group_gesture_destroy(shell_group_drag);shell_group_drag=NULL;shell_group_dx=shell_group_dy=0;return true;}
bool bsl_shell_group_drag_preview(double* x,double* y){if(!shell_group_drag||!x||!y)return false;*x=shell_group_dx;*y=shell_group_dy;return true;}
static bool shell_marquee_drag=false;static v2d_t shell_marquee_start,shell_marquee_end;
bool bsl_shell_marquee_preview(double* x1,double* y1,double* x2,double* y2){if(!shell_marquee_drag||!x1||!y1||!x2||!y2)return false;*x1=shell_marquee_start.x;*y1=shell_marquee_start.y;*x2=shell_marquee_end.x;*y2=shell_marquee_end.y;return true;}
static bool shell_knife_drag=false;static int shell_knife_target=0;static uint64_t shell_knife_revision=0;static v2d_t shell_knife_start;
bool bsl_shell_knife_active(void){return shell_knife_drag;}
bool bsl_shell_knife_cancel(void){if(!shell_knife_drag)return false;shell_knife_drag=false;bsl_shell_note("terrain","Knife cancelled.",0);return true;}
bool bsl_shell_knife_preview(double* x1,double* y1,double* x2,double* y2){if(!shell_knife_drag||!x1||!y1||!x2||!y2)return false;*x1=shell_knife_start.x;*y1=shell_knife_start.y;*x2=editor_cursor.world_position.x;*y2=editor_cursor.world_position.y;return true;}
static uint64_t shell_brick=0;
static void shell_mark_dirty(void){shell_level_dirty=true;shell_last_terrain_move=false;}
static char shell_level_message[512]="";
extern const char* bsl_shell_material_name(int);
extern void* bsl_shell_material_image(int);
static brick_t* shell_selected_brick(void){
 iterator_t* it=brickmanager_retrieve_all_bricks(brick_manager);brick_t* result=NULL;
 while(iterator_has_next(it)){brick_t* b=iterator_next(it);if(brick_is_alive(b)&&brick_placement_id(b)==shell_brick){result=b;break;}}iterator_destroy(it);return result;
}
bool bsl_shell_capture_decoration_id(uint64_t id,BslPrefabDecorationCapture* out){
 if(!out)return false;memset(out,0,sizeof *out);brick_t* brick=bsl_brick_by_uid(id);
 if(!editor_is_enabled()||shell_tool!=0||bsl_shell_decoration_drag_active()||bsl_shell_group_drag_active()||!brick||brick_role_preview(brick_id(brick))!=BRR_DECORATION||brick_has_movement_path(brick))return false;
 v2d_t position=brick_spawnpoint(brick),world=brick_position(brick);if(position.x!=world.x||position.y!=world.y)return false;
 const char* path=brick_decoration_path(brick_id(brick));if(!path||!*path||strlen(path)>=sizeof out->source)return false;
 const char* name=bsl_label_get(brick_placement_id(brick),2);if(strlen(name)>=sizeof out->name)return false;
 str_cpy(out->source,path,sizeof out->source);str_cpy(out->name,name,sizeof out->name);out->z=brick_zindex(brick);out->depth_step=brick_depth_step(brick);out->brightness=brick_brightness(brick);out->opacity=brick_opacity(brick);out->x=position.x;out->y=position.y;
 brickflip_t flip=brick_flip(brick);out->flip_x=(flip&BRF_HFLIP)!=0;out->flip_y=(flip&BRF_VFLIP)!=0;out->depth_card=(flip&BRF_DEPTH_CARD)!=0;out->quarter_turns=(flip&BRF_ROT_MASK)>>2;const image_t* image=brick_image_preview(brick_id(brick));if(!image)return false;out->image_width=image_width(image);out->image_height=image_height(image);return true;
}
bool bsl_shell_capture_decoration(BslPrefabDecorationCapture* out){return bsl_shell_capture_decoration_id(shell_brick,out);}
/* Capture authored placement data only; runtime state and runtime Z are not definitions. */
int bsl_shell_capture_entity(uint64_t id,BslPrefabEntityCapture* out,BslPrefabEntityField* fields,int capacity){
 if(!out||!id||capacity<0||(!fields&&capacity)||!editor_is_enabled()||shell_tool!=0||bsl_inspect_drag.id||bsl_shell_group_drag_active()||bsl_shell_terrain_move_active()||bsl_shell_decoration_drag_active())return -1;
 surgescript_object_t* object=bsl_inspect_drag_object(id);if(!object||surgescript_object_is_killed(object)||!entity_info_exists(object)||!entity_info_is_persistent(object)||surgescript_object_has_tag(object,"detached")||entity_info_id(object)!=id)return -1;
 const char* type=surgescript_object_name(object);const char* label=bsl_label_get(id,1);const char* event=bsl_event_definition(id);if(!type||!*type||strlen(type)>=sizeof out->script_class||strlen(label)>=sizeof out->name||strlen(event)>=sizeof out->event||(*event&&!bsl_event_is_anchor(object)))return -1;
 v2d_t position=entity_info_spawnpoint(object);if(!isfinite(position.x)||!isfinite(position.y))return -1;
 int count=0;for(int i=0;i<bsl_instance_count;i++)if(bsl_instance_values[i].id==id&&bsl_instance_values[i].present){if(strcmp(bsl_instance_values[i].name,type)||!isfinite(bsl_instance_values[i].value)||(bsl_instance_values[i].boolean&&bsl_instance_values[i].value!=0&&bsl_instance_values[i].value!=1))return -1;int known=bsl_instance_field(type,bsl_instance_values[i].key);if(known>=0&&(bsl_instance_fields[known].boolean!=bsl_instance_values[i].boolean||bsl_instance_values[i].value<bsl_instance_fields[known].minimum||bsl_instance_values[i].value>bsl_instance_fields[known].maximum))return -1;count++;}
 if(fields&&capacity<count)return -1;
 BslPrefabEntityCapture result={0};result.source_id=id;result.x=position.x;result.y=position.y;result.fields=count;str_cpy(result.script_class,type,sizeof result.script_class);str_cpy(result.name,label,sizeof result.name);str_cpy(result.event,event,sizeof result.event);
 if(fields){int n=0;for(int i=0;i<bsl_instance_count;i++)if(bsl_instance_values[i].id==id&&bsl_instance_values[i].present){BslPrefabEntityField* field=&fields[n++];memset(field,0,sizeof *field);str_cpy(field->key,bsl_instance_values[i].key,sizeof field->key);field->boolean=bsl_instance_values[i].boolean;field->value=bsl_instance_values[i].value;field->known=bsl_instance_field(type,field->key)>=0;}}
 *out=result;return count;
}
/* Preflight only: authoring metadata is not a reservation or proof of a successful spawn. */
bool bsl_shell_prefab_class_available(const char* script_class){
 return editor_is_enabled()&&!readonly&&script_class&&*script_class&&editor_ssobj_index(script_class)>=0;
}
bool bsl_shell_prefab_parameter_allowed(const char* script_class,const char* key,bool boolean,double value){
 if(!bsl_shell_prefab_class_available(script_class)||!key||!isfinite(value))return false;
 int index=bsl_instance_field(script_class,key);
 if(index<0)return false;
 const bsl_instance_field_t* field=&bsl_instance_fields[index];
 return field->boolean==boolean&&value>=field->minimum&&value<=field->maximum&&(!boolean||value==0||value==1);
}
bool bsl_shell_prefab_event_allowed(const char* script_class,const char* event){
 return bsl_shell_prefab_class_available(script_class)&&!strcmp(script_class,"BSL Event Anchor")&&event&&*event&&bsl_host_event_exists(event);
}
bool bsl_shell_prefab_identity_available(uint64_t identity){
 if(!editor_is_enabled()||readonly||!identity||bsl_level_instance_id_reserved(identity)||level_get_entity_by_id(x64_to_str(identity,NULL,0)))return false;
 for(int i=0;i<bsl_instance_count;i++)if(bsl_instance_values[i].id==identity)return false;
 for(int i=0;i<bsl_label_count;i++)if(bsl_labels[i].id==identity)return false;
 for(int i=0;i<bsl_event_count;i++)if(bsl_event_bindings[i].id==identity)return false;
 return true;
}
typedef struct {uint64_t id;int kind;} ShellMixedItem;
static ShellMixedItem* shell_mixed=NULL;static size_t shell_mixed_count=0,shell_mixed_capacity=0;
static void shell_mixed_clear(void){shell_mixed_count=0;}
static bool shell_mixed_has(uint64_t id,int kind){for(size_t i=0;i<shell_mixed_count;i++)if(shell_mixed[i].id==id&&shell_mixed[i].kind==kind)return true;return false;}
static bool shell_mixed_add(uint64_t id,int kind){if(!id||shell_mixed_has(id,kind))return true;if(shell_mixed_count==shell_mixed_capacity){size_t capacity=shell_mixed_capacity?shell_mixed_capacity*2:32;if(capacity<shell_mixed_capacity||capacity>SIZE_MAX/sizeof *shell_mixed)return false;void* next=realloc(shell_mixed,capacity*sizeof *shell_mixed);if(!next)return false;shell_mixed=next;shell_mixed_capacity=capacity;}shell_mixed[shell_mixed_count++]=(ShellMixedItem){id,kind};return true;}
typedef struct {float left,top,right,bottom;bool okay,draw;} ShellMixedQuery;
int bsl_shell_mixed_selection_count(void){return shell_mixed_count>INT_MAX?INT_MAX:(int)shell_mixed_count;}
bool bsl_shell_mixed_selection_identity(int index,int* kind,uint64_t* identity){if(index<0||(size_t)index>=shell_mixed_count||!kind||!identity)return false;*kind=shell_mixed[index].kind;*identity=shell_mixed[index].id;return *identity!=0;}
static void shell_mixed_outline(v2d_t p,v2d_t size){if(shell_group_drag)p=v2d_add(p,v2d_new((float)shell_group_dx,(float)shell_group_dy));v2d_t a=editor_world2screen(p),b=editor_world2screen(v2d_add(p,size));color_t c=color_rgb(90,220,240);image_line((int)a.x,(int)a.y,(int)b.x,(int)a.y,c);image_line((int)b.x,(int)a.y,(int)b.x,(int)b.y,c);image_line((int)b.x,(int)b.y,(int)a.x,(int)b.y,c);image_line((int)a.x,(int)b.y,(int)a.x,(int)a.y,c);}
static bool shell_mixed_object_visit(surgescript_object_t* object,void* context){ShellMixedQuery* q=context;if(!surgescript_object_has_tag(object,"entity")||!entity_info_exists(object)||!entity_info_is_persistent(object)||surgescript_object_has_tag(object,"detached")||surgescript_object_is_killed(object))return true;uint64_t id=entity_info_id(object);if(!id||(q->draw&&!shell_mixed_has(id,BSL_SELECTION_OBJECT)))return true;const char* name=surgescript_object_name(object);const animation_t* anim=sprite_animation_exists(name,0)?sprite_get_animation(name,0):sprite_get_animation(NULL,0);const image_t* image=animation_image(anim,0);v2d_t p=v2d_subtract(scripting_util_world_position(object),animation_hot_spot(anim)),size=v2d_new(image_width(image),image_height(image));if(q->draw)shell_mixed_outline(p,size);else if(p.x<=q->right&&p.x+size.x>=q->left&&p.y<=q->bottom&&p.y+size.y>=q->top&&!shell_mixed_add(id,BSL_SELECTION_OBJECT))q->okay=false;return true;}
static bool shell_mixed_select_rect(v2d_t a,v2d_t b){shell_mixed_clear();ShellMixedQuery q={min(a.x,b.x),min(a.y,b.y),max(a.x,b.x),max(a.y,b.y),true,false};if(!bsl_shell_pick_locked(BSL_PICK_OBJECT))surgescript_object_traverse_tree_ex(level_ssobject(),&q,shell_mixed_object_visit);iterator_t* it=brickmanager_retrieve_all_bricks(brick_manager);while(iterator_has_next(it)){brick_t* brick=iterator_next(it);if(bsl_shell_pick_locked(BSL_PICK_DECORATION)||!brick_is_alive(brick)||brick_role_preview(brick_id(brick))!=BRR_DECORATION)continue;v2d_t p,size;brick_decoration_bounds(brick,editor_camera,&p,&size);if(p.x<=q.right&&p.x+size.x>=q.left&&p.y<=q.bottom&&p.y+size.y>=q.top&&!shell_mixed_add(brick_placement_id(brick),BSL_SELECTION_DECORATION))q.okay=false;}iterator_destroy(it);if(!q.okay)shell_mixed_clear();return q.okay;}
static int shell_select_terrain_rect(v2d_t a,v2d_t b){
 if(bsl_shell_pick_locked(BSL_PICK_TERRAIN)){bsl_shell_terrain_deselect();return 0;}
 return bsl_shell_vector_select_rect(a.x,a.y,b.x,b.y);
}
static bool shell_mixed_hit(v2d_t at){
 if(bsl_shell_vector_selection_hit(at.x,at.y))return true;
 for(size_t i=0;i<shell_mixed_count;i++){
  v2d_t p,size;if(shell_mixed[i].kind==BSL_SELECTION_OBJECT){surgescript_object_t* object=bsl_inspect_drag_object(shell_mixed[i].id);if(!object)continue;const char* name=surgescript_object_name(object);const animation_t* anim=sprite_animation_exists(name,0)?sprite_get_animation(name,0):sprite_get_animation(NULL,0);const image_t* image=animation_image(anim,0);p=v2d_subtract(scripting_util_world_position(object),animation_hot_spot(anim));size=v2d_new(image_width(image),image_height(image));}
  else{brick_t* brick=bsl_brick_by_uid(shell_mixed[i].id);if(!brick)continue;brick_decoration_bounds(brick,editor_camera,&p,&size);}
  if(at.x>=p.x&&at.x<=p.x+size.x&&at.y>=p.y&&at.y<=p.y+size.y)return true;
 }return false;
}
static void shell_mixed_draw(void){if(!shell_mixed_count)return;ShellMixedQuery q={0,0,0,0,true,true};surgescript_object_traverse_tree_ex(level_ssobject(),&q,shell_mixed_object_visit);iterator_t* it=brickmanager_retrieve_all_bricks(brick_manager);while(iterator_has_next(it)){brick_t* brick=iterator_next(it);if(brick_is_alive(brick)&&shell_mixed_has(brick_placement_id(brick),BSL_SELECTION_DECORATION)){v2d_t p,size;brick_decoration_bounds(brick,editor_camera,&p,&size);shell_mixed_outline(p,size);}}iterator_destroy(it);}
static void bsl_shell_selection_outline(void){
 shell_mixed_draw();
 v2d_t p,size;surgescript_object_t* object=bsl_inspect_object();brick_t* brick=shell_selected_brick();
 if(object){const char* name=surgescript_object_name(object);const animation_t* anim=sprite_animation_exists(name,0)?sprite_get_animation(name,0):sprite_get_animation(NULL,0);const image_t* image=animation_image(anim,0);p=v2d_subtract(scripting_util_world_position(object),animation_hot_spot(anim));size=v2d_new(image_width(image),image_height(image));}
 else if(brick){brick_decoration_bounds(brick,editor_camera,&p,&size);}else return;
 v2d_t a=editor_world2screen(p),b=editor_world2screen(v2d_add(p,size));color_t c=color_rgb(90,220,240);
 image_line((int)a.x,(int)a.y,(int)b.x,(int)a.y,c);image_line((int)b.x,(int)a.y,(int)b.x,(int)b.y,c);image_line((int)b.x,(int)b.y,(int)a.x,(int)b.y,c);image_line((int)a.x,(int)b.y,(int)a.x,(int)a.y,c);
}
static struct {uint64_t id;v2d_t cursor,screen,start;int grid;bool moved;} shell_decoration_drag;
bool bsl_shell_decoration_drag_active(void){return shell_decoration_drag.id!=0;}
static bool shell_decoration_position_valid(double x,double y){return isfinite(x)&&isfinite(y)&&x>=INT_MIN+8192.0&&x<=INT_MAX-8192.0&&y>=INT_MIN+8192.0&&y<=INT_MAX-8192.0;}
struct BslSceneMovePlan {
 uint64_t generation;
 int count;
 bool applied,poisoned;
 BslSceneMoveItem items[];
};
static void shell_scene_move_error(char* error,int capacity,const char* message){
 if(error&&capacity>0)snprintf(error,(size_t)capacity,"%s",message);
}
static bool shell_scene_move_read(BslSceneSelection selection,v2d_t* spawn,v2d_t* world){
 if(!selection.identity||!spawn||!world)return false;
 if(selection.kind==BSL_SELECTION_OBJECT){
  surgescript_object_t* object=bsl_inspect_drag_object(selection.identity);
  if(!object)return false;
  *spawn=entity_info_spawnpoint(object);
  *world=scripting_util_world_position(object);
 }else if(selection.kind==BSL_SELECTION_DECORATION){
  brick_t* brick=bsl_brick_by_uid(selection.identity);
  if(!brickmanager_can_move_decoration(brick_manager,brick))return false;
  *spawn=brick_spawnpoint(brick);
  *world=brick_position(brick);
 }else return false;
 return isfinite(spawn->x)&&isfinite(spawn->y)&&isfinite(world->x)&&isfinite(world->y);
}
BslSceneMovePlan* bsl_shell_scene_move_prepare(const BslSceneSelection* scene,int count,double dx,double dy,char* error,int capacity){
 shell_scene_move_error(error,capacity,"");
 if(!editor_is_enabled()||readonly||count<0||(count&&!scene)||!isfinite(dx)||!isfinite(dy)){
  shell_scene_move_error(error,capacity,"Invalid scene move or editor state");return NULL;
 }
 if((size_t)count>(SIZE_MAX-sizeof(BslSceneMovePlan))/sizeof(BslSceneMoveItem)){
  shell_scene_move_error(error,capacity,"Scene move is too large");return NULL;
 }
 BslSceneMovePlan* plan=malloc(sizeof *plan+(size_t)count*sizeof plan->items[0]);
 if(!plan){shell_scene_move_error(error,capacity,"Cannot allocate scene move");return NULL;}
 plan->generation=shell_level_generation;plan->count=count;plan->applied=false;plan->poisoned=false;
 for(int i=0;i<count;i++){
  for(int j=0;j<i;j++)if(scene[j].kind==scene[i].kind&&scene[j].identity==scene[i].identity){shell_scene_move_error(error,capacity,"Duplicate scene move member");free(plan);return NULL;}
  v2d_t spawn,world;
  if(!shell_scene_move_read(scene[i],&spawn,&world)){shell_scene_move_error(error,capacity,"A scene move member is unavailable");free(plan);return NULL;}
  double sx=(double)spawn.x+dx,sy=(double)spawn.y+dy,wx=(double)world.x+dx,wy=(double)world.y+dy;
  if(!isfinite(sx)||!isfinite(sy)||!isfinite(wx)||!isfinite(wy)||fabs(sx)>FLT_MAX||fabs(sy)>FLT_MAX||fabs(wx)>FLT_MAX||fabs(wy)>FLT_MAX){shell_scene_move_error(error,capacity,"Scene move exceeds supported coordinates");free(plan);return NULL;}
  if((dx!=0.0&&((float)sx==spawn.x||(float)wx==world.x))||(dy!=0.0&&((float)sy==spawn.y||(float)wy==world.y))){shell_scene_move_error(error,capacity,"Movement is too small to represent for a scene member");free(plan);return NULL;}
  if((double)(float)sx-(double)spawn.x!=dx||(double)(float)sy-(double)spawn.y!=dy||(double)(float)wx-(double)world.x!=dx||(double)(float)wy-(double)world.y!=dy){shell_scene_move_error(error,capacity,"Scene move would round the requested displacement");free(plan);return NULL;}
  if(scene[i].kind==BSL_SELECTION_DECORATION&&(spawn.x!=world.x||spawn.y!=world.y||floor(dx)!=dx||floor(dy)!=dy||!shell_decoration_position_valid(sx,sy)||(double)(float)sx!=sx||(double)(float)sy!=sy)){shell_scene_move_error(error,capacity,"Decoration must be stationary and use exactly representable whole-pixel positions");free(plan);return NULL;}
  plan->items[i]=(BslSceneMoveItem){scene[i],spawn.x,spawn.y,world.x,world.y,(float)sx,(float)sy,(float)wx,(float)wy};
 }
 return plan;
}
static bool shell_scene_move_close(double value,double expected){
 return fabs(value-expected)<=2.0*FLT_EPSILON*fmax(1.0,fabs(expected));
}
static bool shell_scene_move_matches(const BslSceneMoveItem* item,bool target){
 v2d_t spawn,world;
 if(!shell_scene_move_read(item->selection,&spawn,&world))return false;
 double sx=target?item->target_spawn_x:item->spawn_x,sy=target?item->target_spawn_y:item->spawn_y;
 double wx=target?item->target_world_x:item->world_x,wy=target?item->target_world_y:item->world_y;
 if(item->selection.kind==BSL_SELECTION_DECORATION)return spawn.x==sx&&spawn.y==sy&&world.x==wx&&world.y==wy;
 return spawn.x==sx&&spawn.y==sy&&shell_scene_move_close(world.x,wx)&&shell_scene_move_close(world.y,wy);
}
bool bsl_shell_scene_move_valid(const BslSceneMovePlan* plan,char* error,int capacity){
 shell_scene_move_error(error,capacity,"");
 if(!plan||plan->poisoned||!editor_is_enabled()||readonly||plan->generation!=shell_level_generation){shell_scene_move_error(error,capacity,"Level or editor state changed during scene move");return false;}
 for(int i=0;i<plan->count;i++){
  if(!shell_scene_move_matches(&plan->items[i],plan->applied)){shell_scene_move_error(error,capacity,"A scene move member changed or disappeared");return false;}
 }
 return true;
}
static bool shell_scene_move_exact(const BslSceneMoveItem* item,bool target){
 v2d_t spawn,world;
 if(!shell_scene_move_read(item->selection,&spawn,&world))return false;
 return spawn.x==(target?item->target_spawn_x:item->spawn_x)&&spawn.y==(target?item->target_spawn_y:item->spawn_y)&&world.x==(target?item->target_world_x:item->world_x)&&world.y==(target?item->target_world_y:item->world_y);
}
static bool shell_scene_move_set(const BslSceneMoveItem* item,bool target){
 if(shell_scene_move_exact(item,target))return true;
 double sx=target?item->target_spawn_x:item->spawn_x,sy=target?item->target_spawn_y:item->spawn_y;
 double wx=target?item->target_world_x:item->world_x,wy=target?item->target_world_y:item->world_y;
 if(item->selection.kind==BSL_SELECTION_DECORATION){
  brick_t* brick=bsl_brick_by_uid(item->selection.identity);
  if(!brickmanager_move_decoration(brick_manager,brick,(int)sx,(int)sy))return false;
 }else if(item->selection.kind==BSL_SELECTION_OBJECT){
  surgescript_object_t* object=bsl_inspect_drag_object(item->selection.identity);
  if(!object)return false;
  bsl_inspect_move(object,v2d_new((float)sx,(float)sy),v2d_new((float)wx,(float)wy));
  bsl_bor_editor_origin(object,(float)sx,(float)sy);
  bsl_inspect_unsaved=true;
 }else return false;
 return shell_scene_move_matches(item,target);
}
int bsl_shell_scene_move_apply(BslSceneMovePlan* plan,bool forward,char* error,int capacity){
 if(!bsl_shell_scene_move_valid(plan,error,capacity))return 0;
 if(plan->applied==forward){shell_scene_move_error(error,capacity,"Scene move is already in the requested state");return 0;}
 bool changed=false;
 for(int i=0;i<plan->count;i++){
  bool was_at_target=shell_scene_move_exact(&plan->items[i],forward);
  if(!shell_scene_move_set(&plan->items[i],forward)){
   bool restored=true;
   for(int j=i;j>=0;j--)if(!shell_scene_move_set(&plan->items[j],!forward))restored=false;
   brickmanager_recalculate_world_size(brick_manager);
   if(changed||!restored)shell_mark_dirty();
   if(!restored){plan->poisoned=true;shell_scene_move_error(error,capacity,"Scene move failed and rollback was incomplete; preserve and inspect the level draft");return -1;}
   shell_scene_move_error(error,capacity,"Scene move failed; changed members were restored");return 0;
  }
  changed|=!was_at_target;
 }
 if(changed){brickmanager_recalculate_world_size(brick_manager);shell_mark_dirty();}
 plan->applied=forward;
 return 1;
}
bool bsl_shell_scene_move_item(const BslSceneMovePlan* plan,int index,BslSceneMoveItem* item){
 if(!plan||!item||index<0||index>=plan->count)return false;
 *item=plan->items[index];return true;
}
void bsl_shell_scene_move_destroy(BslSceneMovePlan* plan){free(plan);}
int bsl_shell_group_move_record(const int* terrain,int terrain_count,const BslSceneSelection* scene,int scene_count,double dx,double dy,char* error,int capacity){
 if(!editor_is_enabled()||readonly||!editor_action_buffer_cursor){shell_scene_move_error(error,capacity,"Editor history is unavailable");return 0;}
 if(!editor_action_redo_preflight()){shell_scene_move_error(error,capacity,"Redo history cannot be safely retired");return 0;}
 editor_action_list_t* node=malloc(sizeof *node);
 if(!node){shell_scene_move_error(error,capacity,"Cannot allocate editor history entry");return 0;}
 BslGroupMove* move=bsl_shell_group_move_prepare(terrain,terrain_count,scene,scene_count,dx,dy,error,capacity);
 if(!move){free(node);return 0;}
 int result=bsl_shell_group_move_apply(move,true,error,capacity);
 if(result!=1){bsl_shell_group_move_destroy(move);free(node);return result;}
 editor_action_t action={0};action.type=EDA_GROUPMOVE;action.obj_type=EDT_INSPECT;action.group_move=move;action.group_has_terrain=terrain_count>0;action.history_order=bsl_shell_group_move_order(move);
 editor_action_list_t* previous=editor_action_buffer_cursor;
 editor_action_prune_redo(previous);
 node->action=action;node->in_group=FALSE;node->abandoned=false;node->group_key=0;node->prev=previous;node->next=previous->next;if(node->next)node->next->prev=node;previous->next=node;editor_action_buffer_cursor=node;
 shell_mark_dirty();
 return 1;
}
/* Merge native and vector histories without replaying a stale redo branch. */
static bool shell_history_route(bool redo){
 if(!editor_action_buffer_cursor||!editor_action_buffer_head)return false;
 editor_action_list_t* node=redo?editor_action_buffer_cursor->next:editor_action_buffer_cursor;
 if(node==editor_action_buffer_head)node=NULL;
 if(redo&&node&&node->abandoned){bsl_shell_note("history","Redo branch is unavailable after a history cleanup failure.",2);return true;}
 uint64_t native_step=node?node->action.history_order:0;
 uint64_t native_applied=editor_action_buffer_cursor==editor_action_buffer_head?0:editor_action_buffer_cursor->action.history_order;
 uint64_t terrain_step=bsl_shell_vector_history_step(redo),terrain_applied=bsl_shell_vector_history_applied(),level_step=0,level_applied=0;
 if(ps_hub_level_history_info(redo,&level_step,&level_applied)<0)return true;
 int route=bsl_editor_history_choose_level(redo,native_step,terrain_step,level_step,native_applied,terrain_applied,level_applied);
 if(route<0){bsl_shell_note("history","Redo belongs to an abandoned history branch.",1);return true;}
 if(route==1){if(redo)editor_action_redo();else editor_action_undo();return true;}
 if(route==3){ps_hub_level_history_apply(redo,readonly);return true;}
 if(route==2){if(bsl_shell_terrain_history_top(redo)==2){bsl_shell_note("history","A coordinated group move is no longer available in editor history.",1);return true;}bsl_shell_terrain_command(redo?"redo":"undo",0);return true;}
 return false;
}
struct BslGroupGesture {
 uint64_t generation,terrain_revision;double x,y,anchor_x,anchor_y;int grid,terrain_count,scene_count;int* terrain;BslSceneSelection* scene;BslSceneMovePlan* scene_snapshot;
};
void bsl_shell_group_gesture_destroy(BslGroupGesture* gesture){if(!gesture)return;bsl_shell_scene_move_destroy(gesture->scene_snapshot);free(gesture->terrain);free(gesture->scene);free(gesture);}
BslGroupGesture* bsl_shell_group_gesture_begin(double x,double y,int grid,char* error,int capacity){
 shell_scene_move_error(error,capacity,"");
 int terrains=bsl_shell_vector_selection_count(),scenes=bsl_shell_mixed_selection_count();
 if(terrains&&bsl_shell_pick_locked(BSL_PICK_TERRAIN)){shell_scene_move_error(error,capacity,"Unlock terrain before dragging this group");return NULL;}
 for(int i=0;i<scenes;i++)if((shell_mixed[i].kind==BSL_SELECTION_OBJECT&&bsl_shell_pick_locked(BSL_PICK_OBJECT))||(shell_mixed[i].kind==BSL_SELECTION_DECORATION&&bsl_shell_pick_locked(BSL_PICK_DECORATION))){shell_scene_move_error(error,capacity,"Unlock the selected categories before dragging this group");return NULL;}
 if(!editor_is_enabled()||readonly||shell_tool!=0||!isfinite(x)||!isfinite(y)||grid<1||terrains<0||scenes<0||(int64_t)terrains+scenes<2){shell_scene_move_error(error,capacity,"Select at least two available elements in Pick");return NULL;}
 if((size_t)terrains>SIZE_MAX/sizeof(int)||(size_t)scenes>SIZE_MAX/sizeof(BslSceneSelection)){shell_scene_move_error(error,capacity,"Group selection is too large");return NULL;}
 BslGroupGesture* gesture=calloc(1,sizeof *gesture);if(!gesture){shell_scene_move_error(error,capacity,"Cannot allocate group gesture");return NULL;}
 gesture->terrain_count=terrains;gesture->scene_count=scenes;gesture->terrain=terrains?malloc((size_t)terrains*sizeof *gesture->terrain):NULL;gesture->scene=scenes?malloc((size_t)scenes*sizeof *gesture->scene):NULL;
 if((terrains&&!gesture->terrain)||(scenes&&!gesture->scene)){shell_scene_move_error(error,capacity,"Cannot allocate group selection");goto fail;}
 for(int i=0;i<terrains;i++)if(!bsl_shell_vector_selection_token(i,&gesture->terrain[i])){shell_scene_move_error(error,capacity,"A selected terrain shape is unavailable");goto fail;}
 for(int i=0;i<scenes;i++)if(!bsl_shell_mixed_selection_identity(i,&gesture->scene[i].kind,&gesture->scene[i].identity)){shell_scene_move_error(error,capacity,"A selected scene element is unavailable");goto fail;}
 gesture->scene_snapshot=bsl_shell_scene_move_prepare(gesture->scene,scenes,0,0,error,capacity);if(!gesture->scene_snapshot)goto fail;
 gesture->generation=shell_level_generation;gesture->terrain_revision=bsl_shell_vector_revision();gesture->x=x;gesture->y=y;gesture->grid=grid;
 double right,bottom;
 if(terrains&&grid>1){
  if(!bsl_shell_vector_selection_bounds(&gesture->anchor_x,&gesture->anchor_y,&right,&bottom)){
   shell_scene_move_error(error,capacity,"Cannot locate the selected terrain bounds");
   goto fail;
  }
  // Mixed groups include pixel-locked decorations. Keep one shared integral translation.
  if(scenes){
   gesture->anchor_x=round(gesture->anchor_x);
   gesture->anchor_y=round(gesture->anchor_y);
  }
 }
 return gesture;
fail:bsl_shell_group_gesture_destroy(gesture);return NULL;
}
// Preview and commit use the same frozen anchor. Signed: President.
static void shell_group_delta(const BslGroupGesture* gesture,double x,double y,double* dx,double* dy){
 double u=x-gesture->x,v=y-gesture->y;
 if(gesture->terrain_count&&fabs(u)<.5&&fabs(v)<.5){*dx=*dy=0;return;}
 double ax=gesture->anchor_x,ay=gesture->anchor_y;
 *dx=round((u+ax)/gesture->grid)*gesture->grid-ax;
 *dy=round((v+ay)/gesture->grid)*gesture->grid-ay;
}
int bsl_shell_group_gesture_finish(BslGroupGesture* gesture,double x,double y,char* error,int capacity){
 shell_scene_move_error(error,capacity,"");
 if(!gesture||!editor_is_enabled()||readonly||shell_tool!=0||gesture->generation!=shell_level_generation||!isfinite(x)||!isfinite(y)){shell_scene_move_error(error,capacity,"Group drag was cancelled because editor state changed");return 0;}
 if(bsl_shell_vector_selection_count()!=gesture->terrain_count||bsl_shell_mixed_selection_count()!=gesture->scene_count||(gesture->terrain_count&&bsl_shell_vector_revision()!=gesture->terrain_revision)){shell_scene_move_error(error,capacity,"Group selection or terrain changed during drag");return 0;}
 for(int i=0;i<gesture->terrain_count;i++){int token=0;if(!bsl_shell_vector_selection_token(i,&token)||token!=gesture->terrain[i]){shell_scene_move_error(error,capacity,"Terrain selection changed during drag");return 0;}}
 for(int i=0;i<gesture->scene_count;i++){int kind=0;uint64_t id=0;if(!bsl_shell_mixed_selection_identity(i,&kind,&id)||kind!=gesture->scene[i].kind||id!=gesture->scene[i].identity){shell_scene_move_error(error,capacity,"Scene selection changed during drag");return 0;}}
 if(!bsl_shell_scene_move_valid(gesture->scene_snapshot,error,capacity))return 0;
 double dx,dy;shell_group_delta(gesture,x,y,&dx,&dy);
 if(!isfinite(dx)||!isfinite(dy)){shell_scene_move_error(error,capacity,"Group movement exceeds supported coordinates");return 0;}if(dx==0&&dy==0)return 0;
 return bsl_shell_group_move_record(gesture->terrain,gesture->terrain_count,gesture->scene,gesture->scene_count,dx,dy,error,capacity);
}
static void shell_decoration_drag_cancel(void){if(shell_decoration_drag.id){brick_t* b=bsl_brick_by_uid(shell_decoration_drag.id);if(b){brickmanager_move_decoration(brick_manager,b,(int)shell_decoration_drag.start.x,(int)shell_decoration_drag.start.y);brickmanager_recalculate_world_size(brick_manager);}shell_decoration_drag.id=0;}}
static void shell_decoration_drag_begin(brick_t* b){shell_decoration_drag_cancel();if(!b||brick_role_preview(brick_id(b))!=BRR_DECORATION||!editor_action_redo_preflight())return;shell_decoration_drag.id=brick_placement_id(b);shell_decoration_drag.start=brick_spawnpoint(b);shell_decoration_drag.cursor=v2d_subtract(editor_cursor.world_position,brick_layer_offset(b,editor_camera));shell_decoration_drag.screen=editor_cursor.screen_position;shell_decoration_drag.grid=editor_grid_is_enabled()?editor_grid_size:1;shell_decoration_drag.moved=false;}
static bool shell_decoration_commit(uint64_t id,v2d_t before,v2d_t after){if(nearly_zero(after.x-before.x)&&nearly_zero(after.y-before.y))return true;editor_action_t action={0};action.type=EDA_MOVEDECORATION;action.obj_type=EDT_BRICK;action.brick_uid=id;action.obj_old_position=before;action.obj_position=after;action=editor_action_commit(action);if(action.rejected){bsl_shell_note("selection","Decoration movement could not be applied.",2);return false;}editor_action_register(action);shell_last_terrain_move=false;return true;}
static void shell_decoration_drag_update(bool held){
 if(!shell_decoration_drag.id)return;
 brick_t* b=bsl_brick_by_uid(shell_decoration_drag.id);if(!b){shell_decoration_drag.id=0;return;}
 v2d_t screen_delta=v2d_subtract(editor_cursor.screen_position,shell_decoration_drag.screen);if(fabsf(screen_delta.x)>=3||fabsf(screen_delta.y)>=3)shell_decoration_drag.moved=true;
 if(shell_decoration_drag.moved){v2d_t anchor=v2d_subtract(editor_cursor.world_position,brick_layer_offset(b,editor_camera));v2d_t delta=v2d_subtract(anchor,shell_decoration_drag.cursor);int grid=shell_decoration_drag.grid;delta.x=roundf(delta.x/grid)*grid;delta.y=roundf(delta.y/grid)*grid;v2d_t target=v2d_add(shell_decoration_drag.start,delta);if(shell_decoration_position_valid(target.x,target.y))brickmanager_move_decoration(brick_manager,b,(int)roundf(target.x),(int)roundf(target.y));}
 if(!held){uint64_t id=shell_decoration_drag.id;v2d_t before=shell_decoration_drag.start,after=brick_spawnpoint(b);shell_decoration_drag.id=0;if(!shell_decoration_commit(id,before,after)){brickmanager_move_decoration(brick_manager,b,(int)before.x,(int)before.y);brickmanager_recalculate_world_size(brick_manager);}}
}
bool bsl_shell_decoration_position(uint64_t id,double x,double y){
 brick_t* b=shell_selected_brick();if(readonly||!b||id!=shell_brick||brick_role_preview(brick_id(b))!=BRR_DECORATION||!shell_decoration_position_valid(x,y)){bsl_shell_note("selection","Invalid decoration position or selection changed.",1);return false;}
 shell_decoration_drag_cancel();return shell_decoration_commit(id,brick_spawnpoint(b),v2d_new((float)round(x),(float)round(y)));
}
typedef struct {uint64_t id;int kind;char label[256];} ShellSceneItem;
static ShellSceneItem* shell_scene_items=NULL;static size_t shell_scene_count=0,shell_scene_capacity=0;
static void shell_scene_append(uint64_t id,int kind,const char* label){if(!id)return;if(shell_scene_count==shell_scene_capacity){size_t capacity=shell_scene_capacity?shell_scene_capacity*2:64;void* next=realloc(shell_scene_items,capacity*sizeof *shell_scene_items);if(!next)return;shell_scene_items=next;shell_scene_capacity=capacity;}ShellSceneItem* item=&shell_scene_items[shell_scene_count++];item->id=id;item->kind=kind;snprintf(item->label,sizeof item->label,"%s",label);}
static bool shell_scene_visit(surgescript_object_t* object,void* unused){(void)unused;if(surgescript_object_has_tag(object,"entity")&&entity_info_exists(object)&&entity_info_is_persistent(object)&&!surgescript_object_has_tag(object,"detached")&&!surgescript_object_is_killed(object)){uint64_t id=entity_info_id(object);const char* label=bsl_label_get(id,1);shell_scene_append(id,0,*label?label:surgescript_object_name(object));}return true;}
void bsl_shell_scene_items_refresh(void){shell_scene_count=0;surgescript_object_traverse_tree_ex(level_ssobject(),NULL,shell_scene_visit);iterator_t* it=brickmanager_retrieve_all_bricks(brick_manager);while(iterator_has_next(it)){brick_t* brick=iterator_next(it);if(!brick_is_alive(brick))continue;char label[128];bool decoration=brick_role_preview(brick_id(brick))==BRR_DECORATION;const char* path=brick_decoration_path(brick_id(brick));if(decoration&&*path)snprintf(label,sizeof label,"%s",path+strlen("images/decoration/"));else snprintf(label,sizeof label,decoration?"Decoration %d":"Legacy terrain %d",brick_id(brick));const char* custom=bsl_label_get(brick_placement_id(brick),2);shell_scene_append(brick_placement_id(brick),decoration?1:2,*custom?custom:label);}iterator_destroy(it);}
int bsl_shell_scene_items_count(void){return shell_scene_count>INT_MAX?INT_MAX:(int)shell_scene_count;}
bool bsl_shell_scene_item_info(int index,int* kind,bool* selected,char* label,int capacity){if(index<0||(size_t)index>=shell_scene_count||!kind||!selected||!label||capacity<1)return false;ShellSceneItem* item=&shell_scene_items[index];*kind=item->kind;*selected=item->kind==0?(item->id==bsl_inspect_id||shell_mixed_has(item->id,BSL_SELECTION_OBJECT)):item->kind==1?(item->id==shell_brick||shell_mixed_has(item->id,BSL_SELECTION_DECORATION)):item->id==shell_brick;snprintf(label,capacity,"%s",item->label);return true;}
bool bsl_shell_scene_item_identity(int index,int* kind,uint64_t* identity){
 if(index<0||(size_t)index>=shell_scene_count||!kind||!identity)return false;const ShellSceneItem* item=&shell_scene_items[index];if(!item->id||item->kind<0||item->kind>1)return false;*kind=item->kind==0?BSL_SELECTION_OBJECT:BSL_SELECTION_DECORATION;*identity=item->id;return true;
}
bool bsl_shell_scene_selection_replace(const int* terrain,int terrain_count,const BslSceneSelection* scene,int scene_count){
 if(!editor_is_enabled()||terrain_count<0||scene_count<0||(terrain_count&&!terrain)||(scene_count&&!scene))return false;
 ShellMixedItem* next=NULL;if((size_t)scene_count>SIZE_MAX/sizeof *next)return false;if(scene_count){next=malloc((size_t)scene_count*sizeof *next);if(!next)return false;}
 for(int i=0;i<scene_count;i++){if(!scene[i].identity||(scene[i].kind!=BSL_SELECTION_OBJECT&&scene[i].kind!=BSL_SELECTION_DECORATION)){free(next);return false;}bool found=false;for(size_t n=0;n<shell_scene_count;n++){const ShellSceneItem* item=&shell_scene_items[n];if(item->id==scene[i].identity&&((item->kind==0&&scene[i].kind==BSL_SELECTION_OBJECT)||(item->kind==1&&scene[i].kind==BSL_SELECTION_DECORATION))){found=true;break;}}for(int n=0;n<i;n++)if(next[n].id==scene[i].identity&&next[n].kind==scene[i].kind)found=false;if(!found){free(next);return false;}next[i]=(ShellMixedItem){scene[i].identity,scene[i].kind};}
 if(!bsl_shell_vector_selection_replace(terrain,terrain_count)){free(next);return false;}
 shell_marquee_drag=false;bsl_shell_knife_cancel();editor_brush_reset();bsl_shell_terrain_move_cancel();bsl_inspect_drag_cancel();shell_decoration_drag_cancel();ps_hub_prefab_deselect();ps_hub_wall_detach();bsl_inspect_id=0;shell_brick=0;shell_tool=0;shell_last_terrain_move=false;shell_terrain_picked=terrain_count>0;editor_selected_entity_type=EDT_INSPECT;bsl_shell_terrain_tool(false);free(shell_mixed);shell_mixed=next;shell_mixed_count=shell_mixed_capacity=(size_t)scene_count;return true;
}
bool bsl_shell_rename_placement(uint64_t id,int selection_kind,const char* text){
 int kind=selection_kind==BSL_SELECTION_OBJECT?1:(selection_kind==BSL_SELECTION_DECORATION||selection_kind==BSL_SELECTION_LEGACY_TERRAIN)?2:0;
 if(readonly||!kind||!id||!bsl_label_valid(text)||(kind==1?(id!=bsl_inspect_id||!bsl_inspect_object()):(id!=shell_brick||!shell_selected_brick()))){bsl_shell_note("selection","Cannot rename this placement.",1);return false;}
 const char* before=bsl_label_get(id,kind);if(!strcmp(before,text))return true;
 if(bsl_label_index(id,kind)<0&&*text&&bsl_label_count==BSL_LABEL_LIMIT){bsl_shell_note("selection","Placement name limit reached.",1);return false;}
 editor_action_t action={0};action.type=EDA_PLACEMENTNAME;action.label_kind=kind;action.ssobj_id=kind==1?id:0;action.brick_uid=kind==2?id:0;str_cpy(action.label_before,before,sizeof action.label_before);str_cpy(action.label_after,text,sizeof action.label_after);action=editor_action_commit(action);if(action.rejected)return false;editor_action_register(action);return true;
}
void bsl_shell_level_begin(void){++shell_level_generation;shell_mixed_clear();shell_marquee_drag=false;shell_knife_drag=false;shell_level_message[0]=0;shell_level_dirty=false;shell_brick=0;shell_tool=0;shell_terrain_picked=true;shell_last_terrain_move=false;bsl_shell_file_capture(file);}
void bsl_shell_level_end(void){bsl_shell_group_drag_cancel();++shell_level_generation;free(shell_mixed);shell_mixed=NULL;shell_mixed_count=shell_mixed_capacity=0;shell_decoration_drag.id=0;free(shell_scene_items);shell_scene_items=NULL;shell_scene_count=shell_scene_capacity=0;shell_knife_drag=false;bsl_shell_detach();shell_brick=0;shell_tool=0;}
void bsl_shell_enter(void){shell_tool=0;editor_selected_entity_type=EDT_INSPECT;bsl_shell_terrain_tool(false);editor_brush_reset();}
void bsl_shell_snapshot(BslShellState* s){
 memset(s,0,sizeof *s);s->mixed_scene_count=shell_mixed_count>INT_MAX?INT_MAX:(int)shell_mixed_count;s->editing=editor_is_enabled();s->presentation=level_is_setup_object("BSL Presentation Only");s->ready_kind=-1;s->ready_index=-1;s->tool=shell_tool;s->grid=editor_grid_size;
 s->decoration_random_flip_h=editor_random_flip_h;s->decoration_random_flip_v=editor_random_flip_v;s->decoration_random_rotation=editor_random_rotation;if(shell_tool==4)s->decoration_depth_step=editor_stamp_depth;
 s->decoration_orientation=shell_tool==4?editor_flip:(shell_selected_brick()?brick_flip(shell_selected_brick()):editor_flip);
 s->placements_dirty=shell_level_dirty||bsl_inspect_unsaved;s->terrain_history=shell_tool==1||(shell_tool==0&&shell_last_terrain_move);s->readonly=readonly;s->zoom=editor_zoom;
 snprintf(s->level,sizeof s->level,"%.*s",(int)sizeof(s->level)-1,file);
 s->x=(editor_cursor.world_position.x-4096)/32;s->y=(editor_cursor.world_position.y-4096)/32;
 surgescript_object_t* o=bsl_inspect_object();
 if(o){s->selection_kind=BSL_SELECTION_OBJECT;s->status_z_available=true;s->status_z=scripting_util_object_zindex(o);s->selection=bsl_inspect_id;snprintf(s->name,sizeof s->name,"%s",surgescript_object_name(o));v2d_t p=entity_info_spawnpoint(o);s->selected_x=p.x;s->selected_y=p.y;if(bsl_event_is_anchor(o))str_cpy(s->definition,bsl_event_definition(entity_info_id(o)),sizeof s->definition);}
 else if(shell_selected_brick()){brick_t* b=shell_selected_brick();s->selection_kind=brick_role_preview(brick_id(b))==BRR_DECORATION?BSL_SELECTION_DECORATION:BSL_SELECTION_LEGACY_TERRAIN;s->selection=shell_brick;snprintf(s->name,sizeof s->name,brick_role_preview(brick_id(b))==BRR_DECORATION?"Decoration / %d":"Legacy terrain / %d",brick_id(b));v2d_t p=brick_position(b);s->selected_x=p.x;s->selected_y=p.y;s->brightness=brick_brightness(b);s->opacity=brick_opacity(b);s->decoration_depth_step=brick_depth_step(b);s->status_z_available=true;s->status_z=brick_zindex(b);s->status_brightness_available=true;s->status_brightness=(float)s->brightness;}
 if(*s->name){const char* label=bsl_label_get(s->selection,s->selection_kind==BSL_SELECTION_OBJECT?1:2);snprintf(s->placement_label,sizeof s->placement_label,"%s",label);snprintf(s->display_name,sizeof s->display_name,"%s",*label?label:s->name);}
 if((shell_tool==2||shell_tool==3)&&(editor_selected_entity_type==EDT_SSOBJ||editor_selected_entity_type==EDT_EVENTS)){s->ready_kind=0;s->ready_index=editor_selected_entity_id;}
 else if(shell_tool==4&&editor_selected_entity_type==EDT_BRICK){s->ready_kind=1;for(int i=0;i<editor_brick_count;i++)if(editor_brick_id(i)==editor_selected_entity_id){s->ready_index=i;break;}}
 bsl_shell_terrain_snapshot(s);
 if(s->vector_terrain){s->x=editor_cursor.world_position.x/32;s->y=editor_cursor.world_position.y/32;}
 if(shell_tool==0&&!shell_terrain_picked)s->selected_shape=0;
 if(!s->selection&&s->vector_terrain&&(s->selected_shape>0||shell_tool==1)){s->status_z_available=true;s->status_z=s->selected_shape>0?s->vector_z:0.5f;s->status_z_mixed=s->vector_mixed_z;s->status_brightness_available=true;s->status_brightness=s->selected_shape>0?s->vector_brightness:1.0f;s->status_brightness_mixed=s->vector_mixed_brightness;}
 if(!s->selection&&shell_tool==4&&editor_selected_entity_type==EDT_BRICK&&brick_exists(editor_selected_entity_id)){s->status_z_available=true;s->status_z=editor_stamp_z>=0?editor_stamp_z/100.0f:brick_zindex_preview(editor_selected_entity_id);s->status_brightness_available=true;s->status_brightness=(float)editor_stamp_brightness;}
 if(shell_tool==1&&s->terrain&&!(s->vector_terrain&&s->vector_hole)){s->ready_kind=2;s->ready_index=s->material;}
 if(*shell_level_message)snprintf(s->message,sizeof s->message,"%s",shell_level_message);
}
int bsl_shell_palette_count(int kind){if(kind==1&&editor_selected_entity_type!=EDT_BRICK)return 0;return kind==3?bsl_host_event_count():kind==0?editor_ssobj_count:kind==1?editor_brick_count:kind==2?({BslShellState s={0};bsl_shell_terrain_snapshot(&s);s.materials;}):0;}
const char* bsl_shell_palette_name(int kind,int index){
 static char text[128];
 if(index<0||index>=bsl_shell_palette_count(kind))return "";
 if(kind==3)return bsl_host_event_id(index);
 if(kind==0)return editor_ssobj_name(index);
 if(kind==2)return bsl_shell_material_name(index);
 int id=editor_brick_id(index);const char* path=brick_decoration_path(id);if(*path)return path+strlen("images/decoration/");snprintf(text,sizeof text,brick_role_preview(id)==BRR_DECORATION?"Decoration %d":"Legacy terrain %d",id);return text;
}
void* bsl_shell_palette_image(int kind,int index){
 if(index<0||index>=bsl_shell_palette_count(kind))return NULL;
 if(kind==2)return bsl_shell_material_image(index);
 const image_t* image;
 if(kind==0){const char* name=editor_ssobj_name(index);image=animation_image(sprite_get_animation(sprite_animation_exists(name,0)?name:NULL,0),0);}
 else image=brick_palette_thumbnail(editor_brick_id(index));
 return image?IMAGE2BITMAP(image):NULL;
}
bool bsl_shell_field(int index,BslShellField* out){
 surgescript_object_t* o=bsl_inspect_object();if(!o)return false;
 int n=0;
 for(int i=0;i<BSL_INSTANCE_FIELDS;i++){
  const bsl_instance_field_t* f=&bsl_instance_fields[i];if(strcmp(f->object_name,surgescript_object_name(o)))continue;
  if(n++!=index)continue;
  memset(out,0,sizeof *out);out->index=i;out->boolean=f->boolean;out->minimum=f->minimum;out->maximum=f->maximum;out->step=f->step;
  out->value=bsl_instance_authored(bsl_inspect_id,i,&out->overridden);snprintf(out->name,sizeof out->name,"%s",f->key);
  char getter[128];snprintf(getter,sizeof getter,"get_%s",f->key);out->live_available=surgescript_object_has_function(o,getter);
  if(out->live_available){surgescript_var_t* v=surgescript_var_create();surgescript_object_call_function(o,getter,NULL,0,v);out->effective=f->boolean?surgescript_var_get_bool(v):surgescript_var_get_number(v);surgescript_var_destroy(v);}
  return true;
 }return false;
}
bool bsl_shell_level_preflight(void){
 if(readonly){bsl_shell_note("save","This level is read-only.",2);return false;}
 if(!bsl_shell_file_unchanged(file)){bsl_shell_note("save","Level changed externally; save refused. Your draft is retained.",2);return false;}
 return true;
}
static bool shell_save_all(void){
 if(bsl_inspect_drag.id)bsl_inspect_drag_update(false);
 if(shell_decoration_drag.id)shell_decoration_drag_update(false);
 editor_brush_reset();
 if(!bsl_shell_terrain_preflight()||!bsl_shell_level_preflight())return false;
 if(!bsl_shell_terrain_save()){bsl_shell_note("save","Terrain save failed; placements were not saved.",2);return false;}
 bsl_shell_note("save","Terrain saved / unchanged.",0);
 if((shell_level_dirty||bsl_inspect_unsaved)&&!level_save(file)){if(!ps_lab_automatic())ps_lab_retain_authoring("Partial level save retained; scene placements remain unsaved");bsl_shell_note("save","Terrain saved; placements FAILED and remain unsaved.",2);return false;}
 shell_level_dirty=bsl_inspect_unsaved=false;bsl_shell_file_capture(file);
 if(!ps_hub_save_level_record()){if(!ps_lab_automatic())ps_lab_retain_authoring("Partial level save retained; level record remains unsaved");bsl_shell_note("save","Terrain and scene placements saved; level record FAILED and remains unsaved.",2);return false;}
 bsl_shell_note("save",ps_hub_has_drafts()?"Level files saved; other database drafts remain.":"All level edits saved.",0);return true;
}
static void shell_pick_brick(void){
 shell_brick=0;float z=-1e9;int best_depth=0;iterator_t* it=brickmanager_retrieve_all_bricks(brick_manager);
 while(iterator_has_next(it)){brick_t* b=iterator_next(it);if(!brick_is_alive(b))continue;brickrole_t role=brick_role_preview(brick_id(b));if(bsl_shell_pick_locked(role==BRR_DECORATION?BSL_PICK_DECORATION:BSL_PICK_TERRAIN))continue;
  if(brick_decoration_hit(b,editor_camera,editor_cursor.world_position)&&(brick_zindex(b)>z||(brick_zindex(b)==z&&(!shell_brick||brick_depth_step(b)<=best_depth)))){shell_brick=brick_placement_id(b);z=brick_zindex(b);best_depth=brick_depth_step(b);}
 }iterator_destroy(it);
}
/* Match renderqueue's float Z tolerance, terrain priority and enqueue order. */
static bool shell_pick_layer_above(float z,int priority,int order,float old_z,int old_priority,int old_order){
 if(fabsf(z-old_z)*10.0f<0.000001f)return priority>old_priority||(priority==old_priority&&order>old_order);return z>old_z;
}
static void shell_choose_wall_overlap(void){
 float wall_z=0;double wall_brightness=0;bool wall_has_z=ps_hub_wall_display_properties(&wall_z,&wall_brightness);if(!wall_has_z){bsl_shell_terrain_deselect();shell_last_terrain_move=false;shell_terrain_picked=false;shell_brick=0;bsl_inspect_drag_cancel();bsl_shell_wall_focus();return;}
 /* Walls enqueue first, vector terrain next, ordinary decorations last. */
 int winner=0,priority=0,order=0;float best=wall_z;double terrain_z=0;int terrain_priority=0;
 if(!bsl_shell_pick_locked(BSL_PICK_TERRAIN)&&bsl_shell_terrain_probe(editor_cursor.world_position.x,editor_cursor.world_position.y,&terrain_z,&terrain_priority)&&shell_pick_layer_above((float)terrain_z,terrain_priority,1,best,priority,order)){winner=1;priority=terrain_priority;order=1;best=(float)terrain_z;}
 shell_pick_brick();brick_t* brick=shell_selected_brick();if(brick){int p=brick_role_preview(brick_id(brick))==BRR_DECORATION?0:1;float z=brick_zindex(brick);if(shell_pick_layer_above(z,p,2,best,priority,order)){winner=2;priority=p;order=2;best=z;}}
 bool prefab_hit=!readonly&&!bsl_shell_pick_locked(BSL_PICK_PREFAB)&&ps_hub_prefab_pick_world(editor_cursor.world_position.x,editor_cursor.world_position.y,editor_grid_is_enabled()?editor_grid_size:1,true,best,priority,winner==2);
 bsl_inspect_drag_cancel();shell_last_terrain_move=false;
 if(prefab_hit){ps_hub_wall_detach();shell_brick=0;bsl_shell_terrain_deselect();shell_terrain_picked=false;}
 else if(winner==1){ps_hub_prefab_deselect();ps_hub_wall_detach();shell_brick=0;shell_terrain_picked=bsl_shell_terrain_pick(editor_cursor.world_position.x,editor_cursor.world_position.y);if(shell_terrain_picked&&!readonly)bsl_shell_terrain_move_begin(editor_cursor.world_position.x,editor_cursor.world_position.y,editor_grid_is_enabled()?editor_grid_size:1);}
 else if(winner==2){ps_hub_prefab_deselect();ps_hub_wall_detach();bsl_shell_terrain_deselect();shell_terrain_picked=false;if(!readonly)shell_decoration_drag_begin(brick);}
 else{ps_hub_prefab_deselect();bsl_shell_terrain_deselect();shell_terrain_picked=false;shell_brick=0;bsl_shell_wall_focus();}
}
void bsl_shell_prefab_focus(void){shell_mixed_clear();shell_marquee_drag=false;bsl_shell_knife_cancel();editor_brush_reset();bsl_shell_terrain_deselect();bsl_shell_terrain_move_cancel();bsl_inspect_drag_cancel();shell_decoration_drag_cancel();bsl_inspect_id=0;shell_brick=0;shell_terrain_picked=false;shell_last_terrain_move=false;ps_hub_wall_detach();shell_tool=0;editor_selected_entity_type=EDT_INSPECT;bsl_shell_terrain_tool(false);}
static void shell_sample(v2d_t point){
 editor_cursor.world_position=point;
 if(shell_tool==1){bsl_cell_cancel_line();if(bsl_shell_terrain_pick(point.x,point.y)){bsl_shell_terrain_command("vector.sample",0);bsl_shell_note("sample","Terrain shape and material sampled.",0);}return;}
 if(shell_tool==4||shell_tool==0){
  shell_pick_brick();brick_t* b=shell_selected_brick();
  if(b&&shell_tool==4&&!editor_brick_matches_filter(b)){shell_brick=0;b=NULL;}
  if(b){
   editor_selected_entity_id=brick_id(b);editor_layer=brick_layer(b);editor_flip=brick_flip(b);
   editor_stamp_brightness=brick_brightness(b);editor_stamp_opacity=brick_opacity(b);editor_stamp_z=brick_z_override(b);editor_stamp_depth=brick_depth_step(b);str_cpy(editor_stamp_texture,brick_texture(b),sizeof editor_stamp_texture);
   shell_tool=4;editor_selected_entity_type=EDT_BRICK;bsl_shell_terrain_tool(false);return;
  }
 }
 if(shell_tool==0||shell_tool==2||shell_tool==3){
  surgescript_object_t* picked=NULL;surgescript_object_t* manager=entitymanager_ssobject();
  iterator_t* it=entitymanager_activeentities_iterator(manager);
  while(iterator_has_next(it)){
   surgescript_var_t** var=iterator_next(it);surgescript_objecthandle_t h=surgescript_var_get_objecthandle(*var);
   if(!surgescript_objectmanager_exists(surgescript_object_manager(manager),h))continue;
   surgescript_object_t* o=surgescript_objectmanager_get(surgescript_object_manager(manager),h);
   if(shell_tool!=3||surgescript_object_has_tag(o,"bsl-event"))editor_pick_entity(o,&picked);
  }iterator_destroy(it);
  if(picked){
   int index=editor_ssobj_index(surgescript_object_name(picked));if(index<0)return;
   editor_selected_entity_id=index;editor_ssobj_picked_entity.id=entity_info_id(picked);
   str_cpy(editor_ssobj_picked_entity.name,surgescript_object_name(picked),sizeof editor_ssobj_picked_entity.name);
   shell_tool=surgescript_object_has_tag(picked,"bsl-event")?3:2;editor_selected_entity_type=shell_tool==3?EDT_EVENTS:EDT_SSOBJ;
   bsl_shell_terrain_tool(false);bsl_shell_note("sample","Entity template and instance overrides sampled.",0);return;
  }
  if(shell_tool==0&&bsl_shell_terrain_pick(point.x,point.y)){shell_tool=1;editor_selected_entity_type=EDT_SSOBJ;bsl_shell_terrain_tool(true);}
 }
}
typedef struct {double left,top,right,bottom;bool found;} ShellSelectionBounds;
static void shell_selection_bounds_add(ShellSelectionBounds* bounds,double left,double top,double right,double bottom){
 if(!isfinite(left)||!isfinite(top)||!isfinite(right)||!isfinite(bottom)||left>right||top>bottom)return;
 if(!bounds->found){*bounds=(ShellSelectionBounds){left,top,right,bottom,true};return;}
 bounds->left=fmin(bounds->left,left);bounds->top=fmin(bounds->top,top);bounds->right=fmax(bounds->right,right);bounds->bottom=fmax(bounds->bottom,bottom);
}
static void shell_selection_bounds_object(ShellSelectionBounds* bounds,surgescript_object_t* object){
 if(!object)return;const char* name=surgescript_object_name(object);const animation_t* anim=sprite_animation_exists(name,0)?sprite_get_animation(name,0):sprite_get_animation(NULL,0);const image_t* image=animation_image(anim,0);v2d_t p=v2d_subtract(scripting_util_world_position(object),animation_hot_spot(anim));shell_selection_bounds_add(bounds,p.x,p.y,p.x+image_width(image),p.y+image_height(image));
}
static void shell_selection_bounds_decoration(ShellSelectionBounds* bounds,brick_t* brick){if(!brick)return;v2d_t p,size;brick_decoration_bounds(brick,editor_camera,&p,&size);shell_selection_bounds_add(bounds,p.x,p.y,p.x+size.x,p.y+size.y);}
static bool shell_view_selection(bool focus){
 ShellSelectionBounds bounds={0};double l,t,r,b;if(bsl_shell_vector_selection_bounds(&l,&t,&r,&b))shell_selection_bounds_add(&bounds,l,t,r,b);
 for(size_t i=0;i<shell_mixed_count;i++){if(shell_mixed[i].kind==BSL_SELECTION_OBJECT)shell_selection_bounds_object(&bounds,bsl_inspect_drag_object(shell_mixed[i].id));else if(shell_mixed[i].kind==BSL_SELECTION_DECORATION)shell_selection_bounds_decoration(&bounds,bsl_brick_by_uid(shell_mixed[i].id));}
 if(!shell_mixed_count){shell_selection_bounds_object(&bounds,bsl_inspect_object());shell_selection_bounds_decoration(&bounds,shell_selected_brick());}
 if(ps_hub_prefab_selection_bounds(&l,&t,&r,&b))shell_selection_bounds_add(&bounds,l,t,r,b);
 if(!bounds.found){bsl_shell_note("camera","Select an element before finding or focusing it.",1);return false;}
 if(focus){v2d_t screen=video_get_screen_size();double width=fmax(32,bounds.right-bounds.left),height=fmax(32,bounds.bottom-bounds.top);double zoom=fmin(screen.x*.8/width,screen.y*.8/height);editor_view_zoom((float)zoom,v2d_multiply(screen,.5f));}
 editor_camera=v2d_new((float)((bounds.left+bounds.right)*.5),(float)((bounds.top+bounds.bottom)*.5));return true;
}
static bool shell_view_command(const char* command,double value){
 if(!strncmp(command,"view.pan_",9)){
  v2d_t zero=video_convert_window_to_screen(v2d_new(0,0));
  v2d_t delta=v2d_subtract(video_convert_window_to_screen(v2d_new(command[9]=='x'?value:0,command[9]=='y'?value:0)),zero);
  editor_camera=v2d_subtract(editor_camera,v2d_multiply(delta,1.0f/editor_zoom));return true;
 }
 if(!strcmp(command,"view.zoom")){
  ALLEGRO_MOUSE_STATE mouse;al_get_mouse_state(&mouse);
  v2d_t anchor=video_convert_window_to_screen(v2d_new(mouse.x,mouse.y));
  editor_view_zoom(editor_zoom*powf(1.1f,clip(value,-32,32)),anchor);return true;
 }
 if(!strcmp(command,"view.find")){shell_view_selection(false);return true;}
 if(!strcmp(command,"view.focus")){shell_view_selection(true);return true;}
 if(!strcmp(command,"view.set")){editor_view_zoom(value,v2d_multiply(video_get_screen_size(),.5f));return true;}
 if(!strcmp(command,"view.reset")){editor_view_zoom(1.0f,v2d_multiply(video_get_screen_size(),.5f));return true;}
 if(!strcmp(command,"view.sample")){
  BslShellDrop sample;if(bsl_shell_drop_payload(&sample))shell_sample(editor_screen2world(video_convert_window_to_screen(v2d_new(sample.x,sample.y))));return true;
 }
 return false;
}
/* Placement owns R while its tool is active, even if an older pick remains. */
static bool shell_orient_decoration(uint64_t target,bool yaw){
 if(readonly)return false;
 if(shell_tool==4&&editor_selected_entity_type==EDT_BRICK&&brick_exists(editor_selected_entity_id)&&brick_role_preview(editor_selected_entity_id)==BRR_DECORATION){
  editor_flip=(brickflip_t)(yaw?(editor_flip^BRF_DEPTH_CARD):(editor_flip&(BRF_VHFLIP|BRF_DEPTH_CARD))|((editor_flip+BRF_ROT90)&BRF_ROT_MASK));return true;
 }
 if(shell_tool!=0)return false;
 brick_t* b=shell_selected_brick();
 if(!b||brick_role_preview(brick_id(b))!=BRR_DECORATION||shell_mixed_count||shell_decoration_drag.id||bsl_shell_group_drag_active()||target!=shell_brick||!editor_action_redo_preflight())return false;
 editor_action_t a=bsl_brick_style_action(b,brick_brightness(b),brick_texture(b));a.flip=(brickflip_t)(yaw?(a.flip^BRF_DEPTH_CARD):(a.flip&(BRF_VHFLIP|BRF_DEPTH_CARD))|((a.flip+BRF_ROT90)&BRF_ROT_MASK));a=editor_action_commit(a);if(a.rejected)return false;editor_action_register(a);return true;
}
static bool shell_rotate_decoration(uint64_t target){return shell_orient_decoration(target,false);}
bool bsl_shell_level_update(void){
 static char previous_bridge[512]="";
 bsl_editor_poll();
 if(strcmp(previous_bridge,bsl_editor_status)){snprintf(previous_bridge,sizeof previous_bridge,"%s",bsl_editor_status);if(*previous_bridge)bsl_shell_note("bridge",previous_bridge,strstr(previous_bridge,"Cannot")||strstr(previous_bridge,"missing")?2:0);}
 bool gesture=false;
 char command[128];double value;
 while(bsl_shell_pop(command,sizeof command,&value)){
  if(shell_group_drag)bsl_shell_group_drag_cancel();
  if(!isfinite(value)){bsl_shell_note("commands","Non-finite editor input refused.",2);continue;}
  if(shell_view_command(command,value)){gesture=true;continue;}
  if(!strcmp(command,"assets.refresh")){
   int selected=editor_selected_entity_id;brickrole_t previous_role=editor_brick_filter_count?editor_brick_filter_roles[editor_brick_filter]:BRR_LEGACY;char previous_category[65]="";if(editor_brick_filter_count)str_cpy(previous_category,editor_brick_filter_categories[editor_brick_filter],sizeof previous_category);int count=brick_refresh_decorations();
   editor_brick_release();editor_brick=mallocx(brickset_size()*sizeof(*editor_brick));editor_brick_filter_roles=mallocx(brickset_size()*sizeof(*editor_brick_filter_roles));editor_brick_filter_categories=mallocx(brickset_size()*sizeof(*editor_brick_filter_categories));
   for(int i=0;i<brickset_size();i++)if(brick_palette_available(i)){brickrole_t role=brick_role_preview(i);const char* category=brick_category_preview(i);int f=0;for(;f<editor_brick_filter_count;f++)if(editor_brick_filter_roles[f]==role&&!strcmp(editor_brick_filter_categories[f],category))break;if(f==editor_brick_filter_count){editor_brick_filter_roles[f]=role;str_cpy(editor_brick_filter_categories[f],category,sizeof editor_brick_filter_categories[f]);++editor_brick_filter_count;}}
   int filter=0;for(int i=0;i<editor_brick_filter_count;i++)if((shell_tool==4&&editor_brick_filter_roles[i]==BRR_DECORATION&&!strcmp(editor_brick_filter_categories[i],"Decorations"))||(shell_tool!=4&&editor_brick_filter_roles[i]==previous_role&&!strcmp(editor_brick_filter_categories[i],previous_category))){filter=i;break;}
   editor_brick_refresh_filter(filter);
   if(shell_tool==4){bool available=editor_brick_count&&editor_brick_filter_roles[editor_brick_filter]==BRR_DECORATION&&!strcmp(editor_brick_filter_categories[editor_brick_filter],"Decorations");editor_selected_entity_type=available?EDT_BRICK:EDT_INSPECT;if(available&&brick_palette_available(selected)&&editor_brick_index(selected)>=0)editor_selected_entity_id=selected;}else editor_selected_entity_id=selected;
   char notice[1024];snprintf(notice,sizeof notice,"Decoration list: %d PNGs. Active content: %s",count,asset_gamedir()?asset_gamedir():"application assets");bsl_shell_note("assets",notice,count?0:1);ps_hub_refresh_asset_lists();bsl_shell_terrain_command("reload_materials",0);continue;
  }
  if(!strcmp(command,"pick.lock.changed")){
   int category=(int)value;brick_t* selected=shell_selected_brick();bool affects=category==BSL_PICK_TERRAIN&&bsl_shell_vector_selection_count()>0;
   if(category==BSL_PICK_OBJECT&&bsl_inspect_id)affects=true;
   if(selected&&((category==BSL_PICK_DECORATION&&brick_role_preview(brick_id(selected))==BRR_DECORATION)||(category==BSL_PICK_TERRAIN&&brick_role_preview(brick_id(selected))!=BRR_DECORATION)))affects=true;
   for(size_t i=0;i<shell_mixed_count;i++)if((category==BSL_PICK_OBJECT&&shell_mixed[i].kind==BSL_SELECTION_OBJECT)||(category==BSL_PICK_DECORATION&&shell_mixed[i].kind==BSL_SELECTION_DECORATION))affects=true;
   if(category==BSL_PICK_PREFAB){double l,t,r,b;if(ps_hub_prefab_selection_bounds(&l,&t,&r,&b)||ps_hub_prefab_mixed_group_active())affects=true;}
   if(category==BSL_PICK_WALL){float z;double brightness;if(ps_hub_wall_display_properties(&z,&brightness))affects=true;}
   if(affects){shell_marquee_drag=false;bsl_shell_knife_cancel();bsl_shell_group_drag_cancel();shell_mixed_clear();ps_hub_prefab_deselect();bsl_shell_terrain_deselect();bsl_shell_terrain_move_cancel();bsl_inspect_drag_cancel();shell_decoration_drag_cancel();bsl_inspect_id=0;shell_brick=0;shell_terrain_picked=false;ps_hub_wall_detach();}
   bsl_shell_note("selection","Category locked for viewport picking and dragging.",0);continue;
  }
  if(!strcmp(command,"cancel")){shell_marquee_drag=false;bsl_shell_knife_cancel();bsl_shell_terrain_move_cancel();bsl_inspect_drag_cancel();shell_decoration_drag_cancel();editor_brush_reset();bsl_shell_terrain_command("finish",0);continue;}
  if(!strcmp(command,"tool")){
   if(ps_hub_prefab_mixed_group_active()){ps_hub_prefab_deselect();bsl_shell_terrain_deselect();}shell_mixed_clear();
   BslShellState availability={0};bsl_shell_terrain_snapshot(&availability);if((int)value==1&&!availability.terrain){bsl_shell_note("tools","Terrain is unavailable: this level has no cell attachment.",1);continue;}
   if(value!=0&&(ps_hub_wall_open()||ps_hub_wall_selected()))ps_hub_wall_detach();
   ps_hub_prefab_place_cancel();bsl_shell_knife_cancel();bsl_shell_terrain_move_cancel();bsl_inspect_drag_cancel();shell_decoration_drag_cancel();editor_brush_reset();shell_tool=clip((int)value,0,5);if(shell_tool!=0)shell_last_terrain_move=false;if(shell_tool==1){bsl_inspect_id=0;shell_brick=0;}
   bsl_shell_terrain_tool(shell_tool==1);
   editor_selected_entity_type=(shell_tool==0||shell_tool==5)?EDT_INSPECT:shell_tool==3?EDT_EVENTS:shell_tool==4?EDT_BRICK:EDT_SSOBJ;
   if(shell_tool==3)editor_selected_entity_id=editor_ssobj_index("BSL Event Anchor");
   if(shell_tool==4){bool found=false;for(int i=0;i<editor_brick_filter_count;i++)if(editor_brick_filter_roles[i]==BRR_DECORATION&&!strcmp(editor_brick_filter_categories[i],"Decorations")){editor_brick_refresh_filter(i);found=true;break;}if(found&&editor_brick_count)editor_selected_entity_id=editor_brick_id(0);else{editor_selected_entity_type=EDT_INSPECT;bsl_shell_note("assets","No decoration PNGs in the active project. Use File > Refresh Assets after adding them.",1);}}
  }else if(!strcmp(command,"deselect")){ps_hub_prefab_place_cancel();shell_mixed_clear();ps_hub_prefab_deselect();bsl_shell_terrain_deselect();bsl_shell_terrain_move_cancel();bsl_inspect_drag_cancel();shell_decoration_drag_cancel();editor_brush_reset();bsl_inspect_id=0;shell_brick=0;shell_terrain_picked=false;ps_hub_wall_detach();shell_tool=0;editor_selected_entity_type=EDT_INSPECT;bsl_shell_terrain_tool(false);bsl_shell_note("selection","Selection cleared.",0);
  }else if(!strcmp(command,"scene.item")||!strcmp(command,"scene.item.delete")||!strcmp(command,"scene.item.duplicate")){if(shell_mixed_count&&strcmp(command,"scene.item")){bsl_shell_note("selection","Mixed selection editing is not available yet.",1);continue;}shell_mixed_clear();ps_hub_prefab_deselect();if(!isfinite(value)||value<0||floor(value)!=value||(size_t)value>=shell_scene_count){bsl_shell_note("selection","Scene entry is no longer available.",1);continue;}ShellSceneItem item=shell_scene_items[(size_t)value];shell_decoration_drag_cancel();shell_last_terrain_move=false;bsl_shell_terrain_deselect();bsl_shell_terrain_move_cancel();bsl_inspect_drag_cancel();ps_hub_wall_detach();shell_tool=0;editor_selected_entity_type=EDT_INSPECT;shell_terrain_picked=false;bsl_shell_terrain_tool(false);bsl_inspect_id=item.kind?0:item.id;shell_brick=item.kind?item.id:0;if(!strcmp(command,"scene.item"))continue;if(readonly)continue;
   if(item.kind==0){surgescript_object_t* object=bsl_inspect_object();if(!object)continue;int index=editor_ssobj_index(surgescript_object_name(object));if(index<0)continue;v2d_t pos=entity_info_spawnpoint(object);if(!strcmp(command,"scene.item.delete")){editor_action_t a=editor_action_entity_new(false,EDT_SSOBJ,index,pos);a.ssobj_id=item.id;a=editor_action_commit(a);if(!a.rejected){editor_action_register(a);bsl_inspect_id=0;}}else{editor_ssobj_picked_entity.id=item.id;str_cpy(editor_ssobj_picked_entity.name,surgescript_object_name(object),sizeof editor_ssobj_picked_entity.name);editor_action_t a=editor_action_entity_new(true,EDT_SSOBJ,index,v2d_add(pos,v2d_new(editor_grid_size,editor_grid_size)));a=editor_action_commit(a);if(!a.rejected){editor_action_register(a);bsl_inspect_id=a.ssobj_id;}}}
   else{brick_t* brick=shell_selected_brick();if(!brick)continue;bool duplicate=!strcmp(command,"scene.item.duplicate");if(duplicate&&!bsl_label_copy_has_capacity(item.id,2)){bsl_shell_note("selection","Placement name limit reached; duplication cancelled.",1);continue;}editor_action_t a=editor_action_entity_new(duplicate,EDT_BRICK,brick_id(brick),duplicate?v2d_add(brick_spawnpoint(brick),v2d_new(editor_grid_size,editor_grid_size)):brick_spawnpoint(brick));a.brick_uid=duplicate?0:brick_placement_id(brick);a.rejected=false;a.layer=brick_layer(brick);a.flip=brick_flip(brick);a.brightness=brick_brightness(brick);a.opacity=brick_opacity(brick);a.z_override=brick_z_override(brick);a.depth_step=brick_depth_step(brick);str_cpy(a.texture_id,brick_texture(brick),sizeof a.texture_id);a=editor_action_commit(a);if(!a.rejected){if(duplicate)bsl_label_copy(item.id,a.brick_uid,2);editor_action_register(a);shell_brick=duplicate?a.brick_uid:0;}}
  }else if(!strcmp(command,"scene.terrain")){shell_mixed_clear();ps_hub_prefab_deselect();bsl_shell_terrain_move_cancel();if(!isfinite(value)||value<1||value>INT_MAX||floor(value)!=value){bsl_shell_note("selection","Invalid terrain shape identity.",1);continue;}bsl_shell_terrain_tool(false);if(!bsl_shell_terrain_select((int)value)){bsl_shell_note("selection","Terrain shape is no longer available.",1);continue;}bsl_inspect_drag_cancel();editor_brush_reset();bsl_inspect_id=0;shell_brick=0;ps_hub_wall_detach();shell_tool=0;shell_terrain_picked=true;editor_selected_entity_type=EDT_INSPECT;
  }else if(!strcmp(command,"palette.entity")){if(value<0||value>=editor_ssobj_count)continue;bsl_inspect_drag_cancel();editor_brush_reset();bsl_inspect_id=0;shell_brick=0;shell_tool=2;bsl_shell_terrain_tool(false);editor_selected_entity_type=EDT_SSOBJ;editor_selected_entity_id=(int)value;}
  else if(!strcmp(command,"palette.brick")){if(value<0||value>=editor_brick_count)continue;bsl_inspect_drag_cancel();editor_brush_reset();bsl_inspect_id=0;shell_brick=0;shell_tool=4;bsl_shell_terrain_tool(false);editor_selected_entity_type=EDT_BRICK;editor_selected_entity_id=editor_brick_id((int)value);}
  else if(!strcmp(command,"palette.drop")){
   gesture=true;
   BslShellDrop drop={0};if(!bsl_shell_drop_payload(&drop)||readonly||!editor_is_enabled()||!isfinite(drop.x)||!isfinite(drop.y))continue;
   v2d_t window=video_get_window_size();if(drop.x<0||drop.y<0||drop.x>=window.x||drop.y>=window.y)continue;
   if(drop.kind<0||drop.kind>2||drop.index<0||drop.index>=bsl_shell_palette_count(drop.kind))continue;
   v2d_t screen=video_convert_window_to_screen(v2d_new(drop.x,drop.y));
   v2d_t at=editor_screen2world(editor_grid_screen_snap(screen));
   if(drop.kind==2){if(bsl_shell_terrain_pick(at.x,at.y)){bsl_shell_terrain_command("material",drop.index);bsl_shell_terrain_tool(true);shell_tool=1;}else bsl_shell_note("placement","No terrain shape under this drop; material remains ready.",1);continue;}
   bsl_inspect_drag_cancel();editor_brush_reset();bsl_shell_terrain_tool(false);bsl_inspect_id=0;shell_brick=0;
   shell_tool=drop.kind==0?2:4;editor_selected_entity_type=drop.kind==0?EDT_SSOBJ:EDT_BRICK;
   editor_selected_entity_id=drop.kind==0?drop.index:editor_brick_id(drop.index);
   editor_action_t placed=editor_action_entity_new(true,editor_selected_entity_type,editor_selected_entity_id,at);placed=editor_action_commit(placed);
   if(!placed.rejected){editor_action_register(placed);if(drop.kind==0)bsl_inspect_id=placed.ssobj_id;bsl_shell_note("placement","Placed. Undo is available.",0);}
  }
  else if(!strncmp(command,"terrain.",8)){if(shell_mixed_count||ps_hub_prefab_mixed_group_active()){bsl_shell_note("selection","Mixed selection editing is not available yet.",1);continue;}bsl_shell_terrain_command(command+8,value);if(shell_tool==0&&(!strcmp(command,"terrain.vector.duplicate")||!strcmp(command,"terrain.vector.delete")||!strcmp(command,"terrain.vector.mark")||!strcmp(command,"terrain.vector.resimplify")||!strcmp(command,"terrain.vector.route")||!strcmp(command,"terrain.vector.z")||!strcmp(command,"terrain.vector.brightness")||!strcmp(command,"terrain.vector.opacity")||!strcmp(command,"terrain.vector.rotation")||!strcmp(command,"terrain.vector.scale_x")||!strcmp(command,"terrain.vector.scale_y")||!strcmp(command,"terrain.vector.node_curve")||!strcmp(command,"terrain.vector.node_insert")||!strcmp(command,"terrain.vector.node_delete")||!strcmp(command,"terrain.vector.fill")||!strcmp(command,"terrain.vector.width")||!strcmp(command,"terrain.vector.path_width")||!strcmp(command,"terrain.vector.collision")||!strcmp(command,"terrain.vector.material")||!strncmp(command,"terrain.vector.group.",21)||!strncmp(command,"terrain.depth.",14)))shell_last_terrain_move=true;}
  else if(!strcmp(command,"grid")){editor_grid_size=clip((int)value,8,128);bsl_shell_terrain_command("brush",editor_grid_size);}
  else if(!strcmp(command,"undo")){if(ps_hub_wall_history(false))continue;if(ps_hub_prefab_mixed_group_active()){if(!bsl_shell_scene_selection_replace(NULL,0,NULL,0)){bsl_shell_note("selection","Mixed selection could not be cleared; history was not changed.",1);continue;}}else if(shell_mixed_count){shell_mixed_clear();bsl_shell_terrain_deselect();shell_terrain_picked=false;}if(shell_history_route(false)){}else if(shell_tool==1||(shell_tool==0&&shell_last_terrain_move))bsl_shell_terrain_command("undo",0);else editor_action_undo();}
  else if(!strcmp(command,"redo")){if(ps_hub_wall_history(true))continue;if(ps_hub_prefab_mixed_group_active()){if(!bsl_shell_scene_selection_replace(NULL,0,NULL,0)){bsl_shell_note("selection","Mixed selection could not be cleared; history was not changed.",1);continue;}}else if(shell_mixed_count){shell_mixed_clear();bsl_shell_terrain_deselect();shell_terrain_picked=false;}if(shell_history_route(true)){}else if(shell_tool==1||(shell_tool==0&&shell_last_terrain_move))bsl_shell_terrain_command("redo",0);else editor_action_redo();}
  else if(!strcmp(command,"save")){bool saved=shell_save_all();bsl_shell_save_completed(saved);if(saved)ps_lab_mark_saved();}
  else if(!strncmp(command,"lab.",4)){editor_disable();if(!ps_lab_spawn(command+4))bsl_shell_note("lab","Cannot switch to the requested laboratory.",2);return true;}
  else if(!strcmp(command,"resume")){editor_disable();}
  else if(!strcmp(command,"mainmenu")){ps_lab_home(value!=0);return true;}
  else if(!strcmp(command,"reload")){char path[PATH_MAXLEN];str_cpy(path,file,sizeof path);editor_disable();if(!editor_is_enabled()){scenestack_pop();scripting_reload();scenestack_push(storyboard_get_scene(SCENE_LEVEL),path);}return true;}
  else if(!strcmp(command,"home")){editor_camera=spawn_point;}
  else if(!strcmp(command,"door"))bsl_door_navigate(value>=0?1:-1);
  else if(!strcmp(command,"event")){if(value>=-1&&value<bsl_host_event_count()&&bsl_event_is_anchor(bsl_inspect_object()))bsl_event_change(bsl_inspect_id,value<0?"":bsl_host_event_id((int)value));}
  else if(!strcmp(command,"database")||!strcmp(command,"external")){bsl_editor_launch(bsl_inspect_object(),"");}
  else if(!strcmp(command,"level")){BslLevelProbe p={0};bsl_host_level_probe(&p);if(p.registered)bsl_editor_launch(NULL,p.id);else bsl_shell_note("inspector","This level has no registered properties.",1);}
  else if(!strcmp(command,"definition")){surgescript_object_t* o=bsl_inspect_object();if(!o||bsl_inspect_id!=bsl_shell_command_target())bsl_shell_note("inspector","Selection changed; definition request cancelled.",1);else if(bsl_event_is_anchor(o)){const char* id=bsl_event_definition(entity_info_id(o));if(*id)bsl_editor_launch(o,id);else bsl_shell_note("inspector","Bind a common event before editing its definition.",1);}else bsl_shell_note("inspector","No supported definition binding for this selection.",1);}
  else if(!strncmp(command,"field.",6)){int index=atoi(command+6);if(index>=0&&index<BSL_INSTANCE_FIELDS&&bsl_inspect_id==bsl_shell_command_target()&&bsl_inspect_object()&&!strcmp(bsl_instance_fields[index].object_name,surgescript_object_name(bsl_inspect_object())))bsl_inspect_change(bsl_inspect_id,index,true,bsl_instance_fields[index].boolean?(value!=0):clip(value,bsl_instance_fields[index].minimum,bsl_instance_fields[index].maximum));}
  else if(!strncmp(command,"reset.",6)){int index=atoi(command+6);if(index>=0&&index<BSL_INSTANCE_FIELDS&&bsl_inspect_id==bsl_shell_command_target()&&bsl_inspect_object()&&!strcmp(bsl_instance_fields[index].object_name,surgescript_object_name(bsl_inspect_object())))bsl_inspect_change(bsl_inspect_id,index,false,0);}
  else if(!strcmp(command,"decoration.random_flip_h"))editor_random_flip_h=value!=0;
  else if(!strcmp(command,"decoration.random_flip_v"))editor_random_flip_v=value!=0;
  else if(!strcmp(command,"decoration.random_rotation"))editor_random_rotation=value!=0;
  else if(!strcmp(command,"decoration.card"))shell_orient_decoration(bsl_shell_command_target(),true);
  else if(!strcmp(command,"decoration.rotate"))shell_rotate_decoration(bsl_shell_command_target());
  else if(!strcmp(command,"zlayer")){brick_t* b=shell_selected_brick();if(b&&brick_role_preview(brick_id(b))==BRR_DECORATION&&value>=0&&value<=1){editor_action_t a=bsl_brick_style_action(b,brick_brightness(b),brick_texture(b));a.z_override=(int)lround(value*100.0);editor_action_register(editor_action_commit(a));}}
  else if(!strcmp(command,"decoration.opacity")){
   brick_t* b=shell_selected_brick();
   if(b&&brick_role_preview(brick_id(b))==BRR_DECORATION&&isfinite(value)&&value>=0&&value<=1&&value!=brick_opacity(b)){
    editor_action_t a=bsl_brick_style_action(b,brick_brightness(b),brick_texture(b));
    a.opacity=value;
    editor_action_register(editor_action_commit(a));
   }
  }
  else if(!strcmp(command,"decoration.stamp_depth")){
   if(shell_tool==4&&isfinite(value)&&value>=INT_MIN&&value<=INT_MAX&&floor(value)==value)editor_stamp_depth=(int)value;
  }
  else if(!strcmp(command,"decoration.depth")){brick_t* b=shell_selected_brick();if(b&&brick_role_preview(brick_id(b))==BRR_DECORATION&&isfinite(value)&&value>=INT_MIN&&value<=INT_MAX){editor_action_t a=bsl_brick_style_action(b,brick_brightness(b),brick_texture(b));a.depth_step=(int)value;editor_action_register(editor_action_commit(a));}}
  else if(!strcmp(command,"brightness")){brick_t* b=shell_selected_brick();if(b&&brick_role_preview(brick_id(b))==BRR_DECORATION&&isfinite(value)&&value>=0&&value<=FLT_MAX){editor_action_t a=bsl_brick_style_action(b,value,brick_texture(b));editor_action_register(editor_action_commit(a));}}
  else if(!strcmp(command,"delete")){if(shell_mixed_count){bsl_shell_note("selection","Mixed selection deletion is not available yet.",1);continue;}if(bsl_inspect_object()){int index=editor_ssobj_index(surgescript_object_name(bsl_inspect_object()));if(index>=0){editor_action_t a=editor_action_entity_new(false,EDT_SSOBJ,index,entity_info_spawnpoint(bsl_inspect_object()));a.ssobj_id=bsl_inspect_id;editor_action_register(editor_action_commit(a));bsl_inspect_id=0;}}}
 }
 if(!editor_is_enabled())return true;
 if(getenv("BSL_SHELL_CHECK"))return true;
 if(bsl_shell_block_editor()){if(shell_marquee_drag){ALLEGRO_MOUSE_STATE mouse;al_get_mouse_state(&mouse);if(!(mouse.buttons&1)){shell_marquee_drag=false;int count=shell_select_terrain_rect(shell_marquee_start,shell_marquee_end);bool okay=shell_mixed_select_rect(shell_marquee_start,shell_marquee_end);shell_terrain_picked=count>0;if(!okay)bsl_shell_note("selection","Could not allocate mixed selection; terrain selection retained.",2);else if(count||shell_mixed_count)bsl_shell_note("selection","Scene elements selected.",0);}return true;}bsl_shell_group_drag_cancel();if(shell_knife_drag)bsl_shell_knife_cancel();if(shell_decoration_drag.id&&!editorcmd_is_triggered(editor_cmd,"paint-item"))shell_decoration_drag_update(false);return true;}
 if(gesture)return true;
 if(shell_tool==0&&!getenv("BSL_SHELL_CHECK")){
  editor_cursor_update();
  if(shell_group_drag){
   shell_group_delta(shell_group_drag,editor_cursor.world_position.x,editor_cursor.world_position.y,&shell_group_dx,&shell_group_dy);
   if(!editorcmd_is_triggered(editor_cmd,"paint-item")){char failure[512]="";int result=bsl_shell_group_gesture_finish(shell_group_drag,editor_cursor.world_position.x,editor_cursor.world_position.y,failure,sizeof failure);bsl_shell_group_drag_cancel();if(result==1)bsl_shell_note("selection","Group moved. Undo is available.",0);else if(*failure)bsl_shell_note("selection",failure,result<0?2:1);}
   return true;
  }
  if(shell_decoration_drag.id){shell_decoration_drag_update(editorcmd_is_triggered(editor_cmd,"paint-item"));return true;}
  if(shell_marquee_drag){ALLEGRO_MOUSE_STATE mouse;al_get_mouse_state(&mouse);v2d_t window=video_get_window_size();if(mouse.x>=0&&mouse.y>=0&&mouse.x<window.x&&mouse.y<window.y)shell_marquee_end=editor_cursor.world_position;if(!(mouse.buttons&1)){shell_marquee_drag=false;int count=shell_select_terrain_rect(shell_marquee_start,shell_marquee_end);bool okay=shell_mixed_select_rect(shell_marquee_start,shell_marquee_end);shell_terrain_picked=count>0;if(!okay)bsl_shell_note("selection","Could not allocate mixed selection; terrain selection retained.",2);else if(count||shell_mixed_count)bsl_shell_note("selection","Scene elements selected.",0);}return true;}
  if(shell_knife_drag){if(!editorcmd_is_triggered(editor_cmd,"paint-item")){shell_knife_drag=false;if(bsl_shell_vector_knife(shell_knife_target,shell_knife_revision,shell_knife_start.x,shell_knife_start.y,editor_cursor.world_position.x,editor_cursor.world_position.y))shell_last_terrain_move=true;}return true;}
  if(ps_hub_prefab_mixed_group_active()&&(editorcmd_is_triggered(editor_cmd,"put-item")||editorcmd_is_triggered(editor_cmd,"paint-item")||editorcmd_is_triggered(editor_cmd,"delete-item")||editorcmd_vector_point_click(editor_cmd))){bsl_shell_note("selection","Mixed groups containing prefabs cannot be edited together yet. Deselect or choose an individual tree entry.",1);return true;}
  int point_click=editorcmd_vector_point_click(editor_cmd);if(!bsl_shell_pick_locked(BSL_PICK_TERRAIN)&&!readonly&&!shell_mixed_count&&(editorcmd_is_triggered(editor_cmd,"put-item")||point_click)){ALLEGRO_KEYBOARD_STATE keys;al_get_keyboard_state(&keys);bool alt=al_key_down(&keys,ALLEGRO_KEY_ALT)||al_key_down(&keys,ALLEGRO_KEY_ALTGR);if(alt&&bsl_shell_vector_selected_id()){shell_knife_target=bsl_shell_vector_selected_id();shell_knife_revision=bsl_shell_vector_revision();shell_knife_start=editor_cursor.world_position;shell_knife_drag=true;bsl_shell_note("terrain","Knife splits filled, unsampled shapes; drag across all boundaries. Curves become segments; undo restores them.",1);return true;}if(!alt&&point_click){int consumed=point_click==2?bsl_shell_vector_remove_at(editor_cursor.world_position.x,editor_cursor.world_position.y,7.0/max(editor_zoom,.0625f)):bsl_shell_vector_insert_at(editor_cursor.world_position.x,editor_cursor.world_position.y);if(consumed){if(consumed==2)shell_last_terrain_move=true;return true;}}}
  if(!bsl_shell_pick_locked(BSL_PICK_TERRAIN)&&!readonly&&!shell_mixed_count&&editorcmd_is_triggered(editor_cmd,"put-item")&&bsl_shell_vector_affine_begin(editor_cursor.world_position.x,editor_cursor.world_position.y,9.0/max(editor_zoom,.0625f),editor_grid_is_enabled()?editor_grid_size:1))return true;
  if(!bsl_shell_pick_locked(BSL_PICK_TERRAIN)&&!readonly&&!shell_mixed_count&&bsl_shell_vector_affine_update(editor_cursor.world_position.x,editor_cursor.world_position.y,editorcmd_is_triggered(editor_cmd,"paint-item"))!=0){shell_last_terrain_move=true;return true;}
  if(!bsl_shell_pick_locked(BSL_PICK_TERRAIN)&&bsl_shell_vector_nodes_enabled()&&!readonly&&!shell_mixed_count){
   if(editorcmd_is_triggered(editor_cmd,"put-item")){if(bsl_shell_vector_node_begin(editor_cursor.world_position.x,editor_cursor.world_position.y,7.0/max(editor_zoom,.0625f),editor_grid_is_enabled()?editor_grid_size:1)){bsl_inspect_drag_cancel();return true;}}
   else if(bsl_shell_terrain_move_active()){if(bsl_shell_vector_node_update(editor_cursor.world_position.x,editor_cursor.world_position.y,editorcmd_is_triggered(editor_cmd,"paint-item"))>0)shell_last_terrain_move=true;return true;}
  }
  if(!readonly&&shell_mixed_count&&(shell_mixed_count+(size_t)bsl_shell_vector_selection_count())>1&&editorcmd_is_triggered(editor_cmd,"put-item")&&shell_mixed_hit(editor_cursor.world_position)){
   ALLEGRO_KEYBOARD_STATE modifiers;al_get_keyboard_state(&modifiers);bool modified=al_key_down(&modifiers,ALLEGRO_KEY_ALT)||al_key_down(&modifiers,ALLEGRO_KEY_ALTGR)||al_key_down(&modifiers,ALLEGRO_KEY_LCTRL)||al_key_down(&modifiers,ALLEGRO_KEY_RCTRL)||al_key_down(&modifiers,ALLEGRO_KEY_LSHIFT)||al_key_down(&modifiers,ALLEGRO_KEY_RSHIFT);
   if(!modified){char failure[512]="";int grid=editor_grid_is_enabled()?editor_grid_size:1;shell_group_drag=bsl_shell_group_gesture_begin(editor_cursor.world_position.x,editor_cursor.world_position.y,grid,failure,sizeof failure);if(shell_group_drag){shell_group_dx=shell_group_dy=0;return true;}if(*failure)bsl_shell_note("selection",failure,1);}
  }
  if(editorcmd_is_triggered(editor_cmd,"put-item")){if(shell_mixed_count)bsl_shell_terrain_deselect();shell_mixed_clear();shell_brick=0;}
  bsl_inspect_update();
  if(editorcmd_is_triggered(editor_cmd,"put-item")){bsl_shell_terrain_move_cancel();if(bsl_inspect_id){ps_hub_prefab_deselect();bsl_shell_terrain_deselect();shell_last_terrain_move=false;shell_terrain_picked=false;ps_hub_wall_detach();}else{if(!bsl_shell_pick_locked(BSL_PICK_WALL)&&ps_hub_wall_pick_world(editor_cursor.world_position.x,editor_cursor.world_position.y)){shell_choose_wall_overlap();}else{ps_hub_wall_detach();shell_pick_brick();brick_t* competing=shell_selected_brick();if(!readonly&&!bsl_shell_pick_locked(BSL_PICK_PREFAB)&&ps_hub_prefab_pick_world(editor_cursor.world_position.x,editor_cursor.world_position.y,editor_grid_is_enabled()?editor_grid_size:1,competing!=NULL,competing?brick_zindex(competing):0,competing&&brick_role_preview(brick_id(competing))!=BRR_DECORATION?1:0,true)){shell_brick=0;bsl_shell_terrain_deselect();shell_last_terrain_move=false;shell_terrain_picked=false;bsl_inspect_drag_cancel();}else{ps_hub_prefab_deselect();if(shell_brick&&competing){double terrain_z=0;int terrain_priority=0;if(!bsl_shell_pick_locked(BSL_PICK_TERRAIN)&&bsl_shell_terrain_probe(editor_cursor.world_position.x,editor_cursor.world_position.y,&terrain_z,&terrain_priority)){float a=(float)terrain_z,b=brick_zindex(competing);bool tied=fabsf(a-b)*10.0f<0.000001f;bool decoration=brick_role_preview(brick_id(competing))==BRR_DECORATION;if((tied&&terrain_priority>(decoration?0:1))||(!tied&&a>b))shell_brick=0;}}shell_terrain_picked=!shell_brick&&!bsl_shell_pick_locked(BSL_PICK_TERRAIN)&&bsl_shell_terrain_pick(editor_cursor.world_position.x,editor_cursor.world_position.y);if(shell_terrain_picked&&!readonly)bsl_shell_terrain_move_begin(editor_cursor.world_position.x,editor_cursor.world_position.y,editor_grid_is_enabled()?editor_grid_size:1);else if(shell_brick){bsl_shell_terrain_deselect();shell_last_terrain_move=false;if(!readonly)shell_decoration_drag_begin(shell_selected_brick());}else if(!readonly){shell_marquee_start=shell_marquee_end=editor_cursor.world_position;shell_marquee_drag=true;}}}}}
  else if(bsl_shell_terrain_move_update(editor_cursor.world_position.x,editor_cursor.world_position.y,editorcmd_is_triggered(editor_cmd,"paint-item"))>0)shell_last_terrain_move=true;
  return true;
 }
 return false;
}

/* Disposable automatic lab only: exercise real terrain and object history together. */
bool bsl_shell_mixed_move_fixture(int token,char* error,int capacity){
 if(!ps_lab_automatic()||editor_is_enabled()){shell_scene_move_error(error,capacity,"Mixed move fixture requires a disposable lab outside the editor");return false;}
 double x=0,y=0,tx=0,ty=0;if(!bsl_shell_vector_shape_position(token,&x,&y)){shell_scene_move_error(error,capacity,"Mixed move terrain fixture unavailable");return false;}
 editor_enable();bool okay=false;int index=editor_ssobj_index("BOR Pole");
 if(index<0){shell_scene_move_error(error,capacity,"Mixed move object fixture unavailable");goto cleanup;}
 editor_action_t action=editor_action_entity_new(true,EDT_SSOBJ,index,v2d_add(spawn_point,v2d_new(224,0)));action=editor_action_commit(action);
 if(action.rejected||!action.ssobj_id){shell_scene_move_error(error,capacity,"Mixed move object creation failed");goto cleanup;}
 editor_action_register(action);surgescript_object_t* object=level_get_entity_by_id(x64_to_str(action.ssobj_id,NULL,0));
 if(!object){shell_scene_move_error(error,capacity,"Mixed move object disappeared");goto cleanup;}
 int decoration_id=-1;for(int i=0;i<brickset_size();i++)if(brick_role_preview(i)==BRR_DECORATION&&!strcmp(brick_decoration_path(i),"images/decoration/mixed-fixture.png")){decoration_id=i;break;}
 if(decoration_id<0){shell_scene_move_error(error,capacity,"Mixed move decoration fixture unavailable");goto cleanup;}
 editor_action_t decoration_action=editor_action_entity_new(true,EDT_BRICK,decoration_id,v2d_add(spawn_point,v2d_new(512,0)));decoration_action=editor_action_commit(decoration_action);
 if(decoration_action.rejected||!decoration_action.brick_uid){shell_scene_move_error(error,capacity,"Mixed move decoration creation failed");goto cleanup;}
 editor_action_register(decoration_action);brick_t* decoration=bsl_brick_by_uid(decoration_action.brick_uid);if(!decoration){shell_scene_move_error(error,capacity,"Mixed move decoration disappeared");goto cleanup;}
 v2d_t decoration_before=brick_spawnpoint(decoration),before=entity_info_spawnpoint(object);editor_action_list_t* previous=editor_action_buffer_cursor;BslSceneSelection members[]={{BSL_SELECTION_OBJECT,action.ssobj_id},{BSL_SELECTION_DECORATION,decoration_action.brick_uid}};
 bsl_shell_scene_items_refresh();if(!bsl_shell_scene_selection_replace(&token,1,members,2)){shell_scene_move_error(error,capacity,"Cannot select the mixed move fixture");goto cleanup;}
 BslPrefabDecorationCapture captured={0};const char* captured_shape=bsl_shell_vector_capture_one(token);if(!captured_shape||!*captured_shape||!bsl_shell_capture_decoration_id(decoration_action.brick_uid,&captured)||strcmp(captured.source,"images/decoration/mixed-fixture.png")||captured.x!=decoration_before.x||captured.y!=decoration_before.y||bsl_shell_mixed_selection_count()!=2||bsl_shell_vector_selection_count()!=1){shell_scene_move_error(error,capacity,"Member capture changed or lost the mixed selection");goto cleanup;}
 const char* object_name=surgescript_object_name(object);const animation_t* object_anim=sprite_animation_exists(object_name,0)?sprite_get_animation(object_name,0):sprite_get_animation(NULL,0);const image_t* object_image=animation_image(object_anim,0);v2d_t hit=v2d_add(v2d_subtract(scripting_util_world_position(object),animation_hot_spot(object_anim)),v2d_new(image_width(object_image)*.5f,image_height(object_image)*.5f));
 if(!shell_mixed_hit(hit)){shell_scene_move_error(error,capacity,"Selected group member did not receive Pick hit testing");goto cleanup;}
 BslGroupGesture* gesture=bsl_shell_group_gesture_begin(0,0,1,error,capacity);if(!gesture)goto cleanup;
 shell_group_drag=gesture;shell_group_dx=320;shell_group_dy=-8;double preview_x=0,preview_y=0;bool preview=bsl_shell_group_drag_preview(&preview_x,&preview_y)&&preview_x==320&&preview_y==-8;bsl_shell_group_drag_cancel();
 if(!preview||!bsl_shell_vector_shape_position(token,&tx,&ty)||tx!=x||ty!=y||entity_info_spawnpoint(object).x!=before.x){shell_scene_move_error(error,capacity,"Cancelling a mixed gesture changed the level");goto cleanup;}
 gesture=bsl_shell_group_gesture_begin(0,0,1,error,capacity);if(!gesture)goto cleanup;
 if(!bsl_shell_scene_selection_replace(NULL,0,NULL,0)){bsl_shell_group_gesture_destroy(gesture);shell_scene_move_error(error,capacity,"Cannot change mixed selection");goto cleanup;}
 int stale=bsl_shell_group_gesture_finish(gesture,320,-8,error,capacity);bsl_shell_group_gesture_destroy(gesture);
 if(stale!=0||!*error||editor_action_buffer_cursor!=previous||!bsl_shell_vector_shape_position(token,&tx,&ty)||tx!=x||entity_info_spawnpoint(object).x!=before.x){shell_scene_move_error(error,capacity,"Stale mixed selection was not rejected");goto cleanup;}
 if(!bsl_shell_scene_selection_replace(&token,1,members,2)){shell_scene_move_error(error,capacity,"Cannot restore mixed fixture selection");goto cleanup;}
 gesture=bsl_shell_group_gesture_begin(0,0,1,error,capacity);if(!gesture)goto cleanup;
 int moved=bsl_shell_group_gesture_finish(gesture,320,-8,error,capacity);bsl_shell_group_gesture_destroy(gesture);if(moved!=1)goto cleanup;
 if(!bsl_shell_vector_shape_position(token,&tx,&ty)||tx!=x+320||ty!=y-8||entity_info_spawnpoint(object).x!=before.x+320||(brick_spawnpoint(decoration).x!=decoration_before.x+320||brick_spawnpoint(decoration).y!=decoration_before.y-8)||!brickmanager_can_move_decoration(brick_manager,decoration)){shell_scene_move_error(error,capacity,"Mixed move did not translate all participants");goto cleanup;}
 editor_action_list_t* group_node=editor_action_buffer_cursor;
 editor_action_t later={0};later.type=EDA_MOVEINSTANCE;later.obj_type=EDT_INSPECT;later.ssobj_id=action.ssobj_id;later.obj_old_position=entity_info_spawnpoint(object);later.obj_position=v2d_add(later.obj_old_position,v2d_new(4,0));later.move_world_before=scripting_util_world_position(object);later.move_world_after=v2d_add(later.move_world_before,v2d_new(4,0));later=editor_action_commit(later);if(later.rejected){shell_scene_move_error(error,capacity,"Cannot create later scene edit");goto cleanup;}editor_action_register(later);
 BslShellState state={0};bsl_shell_terrain_snapshot(&state);uint64_t revision=bsl_shell_vector_revision();bsl_shell_terrain_command("vector.z",state.vector_z<.5?1:0);
 if(bsl_shell_vector_revision()==revision||bsl_shell_terrain_history_top(false)!=1||!shell_history_route(false)||bsl_shell_terrain_history_top(false)!=2||editor_action_buffer_cursor==group_node){shell_scene_move_error(error,capacity,"Later terrain edit did not undo first");goto cleanup;}
 if(!shell_history_route(false)||editor_action_buffer_cursor!=group_node||entity_info_spawnpoint(object).x!=before.x+320){shell_scene_move_error(error,capacity,"Later scene edit did not undo before mixed move");goto cleanup;}
 shell_tool=1;if(!shell_history_route(false)||editor_action_buffer_cursor!=previous||!bsl_shell_vector_shape_position(token,&tx,&ty)||tx!=x||ty!=y||entity_info_spawnpoint(object).x!=before.x||(brick_spawnpoint(decoration).x!=decoration_before.x||brick_spawnpoint(decoration).y!=decoration_before.y)||!brickmanager_can_move_decoration(brick_manager,decoration)){shell_scene_move_error(error,capacity,"Mixed move undo did not restore all participants in terrain mode");goto cleanup;}
 shell_tool=0;if(!shell_history_route(true)||editor_action_buffer_cursor==previous||!bsl_shell_vector_shape_position(token,&tx,&ty)||tx!=x+320||ty!=y-8||entity_info_spawnpoint(object).x!=before.x+320||(brick_spawnpoint(decoration).x!=decoration_before.x+320||brick_spawnpoint(decoration).y!=decoration_before.y-8)||!brickmanager_can_move_decoration(brick_manager,decoration)){shell_scene_move_error(error,capacity,"Mixed move redo did not restore all participants");goto cleanup;}
 if(!shell_history_route(false)||editor_action_buffer_cursor!=previous||!bsl_shell_vector_shape_position(token,&tx,&ty)||tx!=x||ty!=y||entity_info_spawnpoint(object).x!=before.x||(brick_spawnpoint(decoration).x!=decoration_before.x||brick_spawnpoint(decoration).y!=decoration_before.y)){shell_scene_move_error(error,capacity,"Mixed move final undo failed");goto cleanup;}
 editor_action_undo();if(bsl_brick_by_uid(decoration_action.brick_uid)){shell_scene_move_error(error,capacity,"Mixed move fixture decoration cleanup failed");goto cleanup;}
 editor_action_undo();if(level_get_entity_by_id(x64_to_str(action.ssobj_id,NULL,0))){shell_scene_move_error(error,capacity,"Mixed move fixture object cleanup failed");goto cleanup;}
 okay=true;
cleanup:
 editor_disable();if(editor_is_enabled()){shell_scene_move_error(error,capacity,"Mixed move fixture could not leave the editor");return false;}return okay;
}

/* Explicitly opt-in native fixture; only used by the private verification runner. */
static bool shell_count_pole_visit(surgescript_object_t* o,void* data){if(!strcmp(surgescript_object_name(o),"BOR Pole"))(*(int*)data)++;return true;}
static int shell_count_poles(void){int n=0;surgescript_object_traverse_tree_ex(level_ssobject(),&n,shell_count_pole_visit);return n;}
bool bsl_shell_native_fixture(int phase){
 static uint64_t fixture=0,physics_fixture=0,bridge_fixture=0;static int before_drop=-1;
 if(!getenv("BSL_SHELL_CHECK"))return false;
 if(phase==11){
  int decoration=-1;for(int i=0;i<brickset_size();++i)if(brick_exists(i)&&brick_role_preview(i)==BRR_DECORATION){if(decoration<0)decoration=i;const char* path=brick_decoration_path(i);if(path&&!strcmp(path,"images/decoration/fern.png")){decoration=i;break;}}if(decoration<0)return false;
  int old_tool=shell_tool,old_type=editor_selected_entity_type,old_id=editor_selected_entity_id;brickflip_t old_stamp=editor_flip;uint64_t old_selected=shell_brick;bool old_dirty=shell_level_dirty,old_unsaved=bsl_inspect_unsaved;
  surgescript_object_t* object=fixture?level_get_entity_by_id(x64_to_str(fixture,NULL,0)):NULL;if(!object)return false;v2d_t test_position=entity_info_spawnpoint(object);
  brick_t* placed=bsl_brick_create(decoration,test_position,BRL_DEFAULT,BRF_HFLIP,0);if(!placed)return false;uint64_t selected=brick_placement_id(placed);editor_action_list_t* history_before=editor_action_buffer_cursor;
  shell_brick=selected;shell_tool=4;editor_selected_entity_type=EDT_BRICK;editor_selected_entity_id=decoration;editor_flip=BRF_VFLIP;
  bool okay=shell_rotate_decoration(selected)&&editor_flip==(BRF_VFLIP|BRF_ROT90)&&brick_flip(placed)==BRF_HFLIP;
  shell_tool=0;okay=okay&&shell_rotate_decoration(selected)&&brick_flip(placed)==(BRF_HFLIP|BRF_ROT90)&&editor_flip==(BRF_VFLIP|BRF_ROT90);
  if(editor_action_buffer_cursor!=history_before){editor_action_undo();okay=okay&&brick_flip(placed)==BRF_HFLIP;editor_action_redo();okay=okay&&brick_flip(placed)==(BRF_HFLIP|BRF_ROT90);editor_action_undo();okay=okay&&brick_flip(placed)==BRF_HFLIP;editor_action_prune_redo(history_before);}else okay=false;
  bool object_lock=bsl_shell_pick_locked(BSL_PICK_OBJECT),decoration_lock=bsl_shell_pick_locked(BSL_PICK_DECORATION),terrain_lock=bsl_shell_pick_locked(BSL_PICK_TERRAIN);v2d_t low=v2d_subtract(test_position,v2d_new(256,256)),high=v2d_add(test_position,v2d_new(256,256));
  bool locks_ready=bsl_shell_pick_lock_test_set(BSL_PICK_OBJECT,false)&&bsl_shell_pick_lock_test_set(BSL_PICK_DECORATION,false)&&bsl_shell_pick_lock_test_set(BSL_PICK_TERRAIN,false);
  bool selected_both=locks_ready&&shell_mixed_select_rect(low,high)&&shell_mixed_has(fixture,BSL_SELECTION_OBJECT)&&shell_mixed_has(selected,BSL_SELECTION_DECORATION);
  bool locked=bsl_shell_pick_lock_test_set(BSL_PICK_DECORATION,true);char lock_error[256]="";BslGroupGesture* denied=locked?bsl_shell_group_gesture_begin(test_position.x,test_position.y,1,lock_error,sizeof lock_error):NULL;bool group_blocked=locked&&!denied;if(denied)bsl_shell_group_gesture_destroy(denied);
  v2d_t old_cursor=editor_cursor.world_position;editor_cursor.world_position=scripting_util_world_position(object);surgescript_object_t* point_object=NULL;bsl_inspect_pick(object,&point_object);shell_pick_brick();brick_t* point_brick=shell_selected_brick();bool point_pass=locked&&point_object==object&&(!point_brick||brick_role_preview(brick_id(point_brick))!=BRR_DECORATION);editor_cursor.world_position=old_cursor;
  bool passed_objects=locked&&shell_mixed_select_rect(low,high)&&shell_mixed_has(fixture,BSL_SELECTION_OBJECT)&&!shell_mixed_has(selected,BSL_SELECTION_DECORATION);
  bool passed_decorations=bsl_shell_pick_lock_test_set(BSL_PICK_DECORATION,false)&&bsl_shell_pick_lock_test_set(BSL_PICK_OBJECT,true)&&shell_mixed_select_rect(low,high)&&!shell_mixed_has(fixture,BSL_SELECTION_OBJECT)&&shell_mixed_has(selected,BSL_SELECTION_DECORATION);
  bool terrain_skipped=bsl_shell_pick_lock_test_set(BSL_PICK_TERRAIN,true)&&shell_select_terrain_rect(low,high)==0;
  bsl_shell_pick_lock_test_set(BSL_PICK_OBJECT,object_lock);bsl_shell_pick_lock_test_set(BSL_PICK_DECORATION,decoration_lock);bsl_shell_pick_lock_test_set(BSL_PICK_TERRAIN,terrain_lock);shell_mixed_clear();okay=okay&&selected_both&&group_blocked&&point_pass&&passed_objects&&passed_decorations&&terrain_skipped;
  brick_kill(placed);shell_tool=old_tool;editor_selected_entity_type=old_type;editor_selected_entity_id=old_id;editor_flip=old_stamp;shell_brick=old_selected;shell_level_dirty=old_dirty;bsl_inspect_unsaved=old_unsaved;return okay;
 }
 if(phase==8){
  int index=editor_ssobj_index("BSL Event Anchor");if(index<0)return false;
  editor_action_t a=editor_action_entity_new(true,EDT_SSOBJ,index,v2d_add(spawn_point,v2d_new(224,0)));a=editor_action_commit(a);if(a.rejected||!a.ssobj_id)return false;editor_action_register(a);bridge_fixture=a.ssobj_id;bsl_event_change(bridge_fixture,"event:training_reward");bsl_inspect_id=bridge_fixture;BslPrefabEntityCapture captured={0};return bsl_event_is_anchor(bsl_inspect_object())&&!strcmp(bsl_event_definition(bridge_fixture),"event:training_reward")&&bsl_shell_capture_entity(bridge_fixture,&captured,NULL,0)>=0&&!strcmp(captured.script_class,"BSL Event Anchor")&&!strcmp(captured.event,"event:training_reward");
 }
 if(phase==9){extern bool ps_hub_native_origin(const char*,const char*,const char*);return bridge_fixture&&ps_hub_native_origin("event:training_reward",file,x64_to_str(bridge_fixture,NULL,0));}
 if(phase==10){if(!bridge_fixture)return false;bsl_event_change(bridge_fixture,"");bsl_inspect_id=bridge_fixture;return !*bsl_event_definition(bridge_fixture);}
 if(phase==0){
  int index=editor_ssobj_index("BOR Pole");if(index<0)return false;
  v2d_t at=v2d_add(spawn_point,v2d_new(160,0));
  editor_action_t a=editor_action_entity_new(true,EDT_SSOBJ,index,at);a=editor_action_commit(a);editor_action_register(a);fixture=a.ssobj_id;
  surgescript_object_t* object=fixture?level_get_entity_by_id(x64_to_str(fixture,NULL,0)):NULL;if(!object)return false;
  if(brickmanager_can_move_decoration(NULL,NULL))return false;iterator_t* ownership=brickmanager_retrieve_all_bricks(brick_manager);bool ownership_ok=true;while(iterator_has_next(ownership)){brick_t* brick=iterator_next(ownership);if(brick_is_alive(brick)&&brick_role_preview(brick_id(brick))==BRR_DECORATION&&!brick_has_movement_path(brick)&&!brickmanager_can_move_decoration(brick_manager,brick))ownership_ok=false;}iterator_destroy(ownership);if(!ownership_ok)return false;
  BslSceneSelection member={BSL_SELECTION_OBJECT,fixture};char move_error[256]="";v2d_t saved_spawn=entity_info_spawnpoint(object),saved_world=scripting_util_world_position(object);BslSceneMovePlan* prepared=bsl_shell_scene_move_prepare(&member,1,16,-8,move_error,sizeof move_error);BslSceneMoveItem prepared_item={0};bool scene_plan_ok=prepared&&bsl_shell_scene_move_valid(prepared,move_error,sizeof move_error)&&bsl_shell_scene_move_item(prepared,0,&prepared_item)&&prepared_item.target_spawn_x==(double)saved_spawn.x+16&&prepared_item.target_world_y==(double)saved_world.y-8;if(prepared){bsl_inspect_move(object,v2d_add(saved_spawn,v2d_new(1,0)),saved_world);bool stale=!bsl_shell_scene_move_valid(prepared,move_error,sizeof move_error);bsl_inspect_move(object,saved_spawn,saved_world);scene_plan_ok=scene_plan_ok&&stale&&bsl_shell_scene_move_valid(prepared,move_error,sizeof move_error);int forward=bsl_shell_scene_move_apply(prepared,true,move_error,sizeof move_error);bool moved=forward==1&&bsl_shell_scene_move_valid(prepared,move_error,sizeof move_error)&&nearly_zero(entity_info_spawnpoint(object).x-saved_spawn.x-16);int backward=forward==1?bsl_shell_scene_move_apply(prepared,false,move_error,sizeof move_error):0;scene_plan_ok=scene_plan_ok&&moved&&backward==1&&bsl_shell_scene_move_valid(prepared,move_error,sizeof move_error)&&nearly_zero(entity_info_spawnpoint(object).x-saved_spawn.x);bsl_shell_scene_move_destroy(prepared);}BslSceneSelection duplicate[]={member,member};BslSceneMovePlan* duplicate_plan=bsl_shell_scene_move_prepare(duplicate,2,16,-8,move_error,sizeof move_error);bool duplicate_rejected=duplicate_plan==NULL;if(duplicate_plan)bsl_shell_scene_move_destroy(duplicate_plan);if(!scene_plan_ok||!duplicate_rejected)return false;
  editor_action_list_t* history_before=editor_action_buffer_cursor;
  int history_result=bsl_shell_group_move_record(NULL,0,&member,1,16,-8,move_error,sizeof move_error);
  if(history_result!=1||editor_action_buffer_cursor==history_before||!nearly_zero(entity_info_spawnpoint(object).x-saved_spawn.x-16))return false;
  editor_action_undo();if(editor_action_buffer_cursor!=history_before||!nearly_zero(entity_info_spawnpoint(object).x-saved_spawn.x))return false;
  editor_action_redo();if(editor_action_buffer_cursor==history_before||!nearly_zero(entity_info_spawnpoint(object).x-saved_spawn.x-16))return false;
  editor_action_undo();if(editor_action_buffer_cursor!=history_before||!nearly_zero(entity_info_spawnpoint(object).x-saved_spawn.x))return false;
  editor_action_t missing={0};missing.type=EDA_MOVEINSTANCE;missing.obj_type=EDT_INSPECT;if(!editor_action_commit(missing).rejected)return false;editor_action_t rejected={0};rejected.type=EDA_MOVEINSTANCE;rejected.obj_type=EDT_INSPECT;rejected.ssobj_id=fixture;rejected.rejected=true;v2d_t original=entity_info_spawnpoint(object);rejected.obj_position=v2d_add(original,v2d_new(96,0));if(!editor_action_commit(rejected).rejected||!nearly_zero(entity_info_spawnpoint(object).x-original.x))return false;
  if(getenv("BSL_PHYSICS_LAB")){
   int p=editor_ssobj_index("BSL Physics Ball");if(p<0)return false;
   editor_action_t body=editor_action_entity_new(true,EDT_SSOBJ,p,v2d_add(at,v2d_new(128,-80)));body=editor_action_commit(body);editor_action_register(body);physics_fixture=body.ssobj_id;if(!physics_fixture)return false;
  }
  int f=bsl_instance_field("BOR Pole","width");if(f<0)return false;
  bsl_inspect_change(fixture,f,true,64);
  if(!bsl_instance_put(fixture,"BOR Pole","future_fixture",false,true,12.5))return false;
  BslPrefabEntityCapture captured={0};int field_count=bsl_shell_capture_entity(fixture,&captured,NULL,0);if(field_count!=2||captured.fields!=2||strcmp(captured.script_class,"BOR Pole")||captured.source_id!=fixture)return false;
  BslPrefabEntityField fields[2];memset(fields,0,sizeof fields);if(bsl_shell_capture_entity(fixture,&captured,fields,1)!=-1||bsl_shell_capture_entity(fixture,&captured,fields,2)!=2)return false;bool width=false,unknown=false;for(int n=0;n<2;n++){if(!strcmp(fields[n].key,"width"))width=fields[n].known&&fields[n].value==64;if(!strcmp(fields[n].key,"future_fixture"))unknown=!fields[n].known&&fields[n].value==12.5;}if(!width||!unknown)return false;

  editor_action_t move={0};move.type=EDA_MOVEINSTANCE;move.obj_type=EDT_INSPECT;move.ssobj_id=fixture;
  move.obj_old_position=entity_info_spawnpoint(object);move.obj_position=v2d_add(move.obj_old_position,v2d_new(32,0));
  move.move_world_before=scripting_util_world_position(object);move.move_world_after=v2d_add(move.move_world_before,v2d_new(32,0));
  editor_action_register(editor_action_commit(move));if(editor_action_buffer_cursor->next!=NULL)return false;bool over=false;
  return shell_level_dirty&&bsl_instance_authored(fixture,f,&over)==64&&over&&entity_info_spawnpoint(object).x==at.x+32;
 }
 if(phase==1){
  ALLEGRO_FILE* f=al_fopen(asset_path(file),"rb");if(!f)return false;int64_t n=al_fsize(f);if(n<0||n>16000000){al_fclose(f);return false;}
  char* bytes=mallocx((size_t)n+1);bool okay=al_fread(f,bytes,(size_t)n)==(size_t)n;bytes[n]=0;al_fclose(f);
  char id[64];snprintf(id,sizeof id,"\"%s\"",x64_to_str(fixture,NULL,0));okay=okay&&strstr(bytes,id)&&strstr(bytes,"\"BOR Pole\"")&&strstr(bytes,"\"width\" number 64");free(bytes);return okay;
 }
 if(phase==2){
  shell_level_dirty=true;
#ifdef _WIN32
  _putenv_s("BSL_INSTANCE_FAIL_SAVE","1");
#endif
  bool refused=!shell_save_all();
#ifdef _WIN32
  _putenv_s("BSL_INSTANCE_FAIL_SAVE","");
#endif
  return refused&&shell_level_dirty&&bsl_shell_file_unchanged(file);
 }
 if(phase==3){
  ALLEGRO_FILE* f=al_fopen(asset_path(file),"rb");if(!f)return false;
  int64_t n=al_fsize(f);if(n<0||n>16000000){al_fclose(f);return false;}
  char* bytes=mallocx((size_t)n);bool read=al_fread(f,bytes,(size_t)n)==(size_t)n;al_fclose(f);
  char native[PATH_MAXLEN*2];if(!read||!bsl_instance_native_path(file,native,sizeof native)){free(bytes);return false;}
  FILE* out=fopen(native,"ab");if(!out){free(bytes);return false;}fputs("\n// private external conflict fixture\n",out);fclose(out);
  bool refused=!shell_save_all()&&shell_level_dirty;
  out=fopen(native,"wb");if(!out){free(bytes);return false;}bool restored=fwrite(bytes,1,(size_t)n,out)==(size_t)n;restored=fclose(out)==0&&restored;free(bytes);
  return refused&&restored&&bsl_shell_file_unchanged(file);
 }
 if(phase==6){before_drop=shell_count_poles();return true;}
 if(phase==7)return before_drop>=0&&shell_count_poles()==before_drop+1;
 if(phase==5){
  uint64_t id=bsl_inspect_id;surgescript_object_t* o=bsl_inspect_object();if(!o||strcmp(surgescript_object_name(o),"BOR Pole"))return false;
  editor_action_undo();bool removed=level_get_entity_by_id(x64_to_str(id,NULL,0))==NULL;
  editor_action_redo();bsl_inspect_id=id;return removed&&bsl_inspect_object()!=NULL;
 }
 if(phase==4){
  const uint64_t ids[]={UINT64_C(0xb5010001),UINT64_C(0xb5010002),UINT64_C(0xb5010003),UINT64_C(0xb5010004),UINT64_C(0xb5010005)};
  for(int i=0;i<5;i++)if(!bsl_shell_physics_body(x64_to_str(ids[i],NULL,0)))return false;
  if(physics_fixture&&!bsl_shell_physics_body(x64_to_str(physics_fixture,NULL,0)))return false;
  return true;
 }
 return false;
}

/* Opt-in native view contract check. No authored content is changed. Signed: President. */
bool bsl_shell_view_fixture(void){
 if(!getenv("BSL_SHELL_CHECK")||!editor_is_enabled())return false;
 v2d_t saved_camera=editor_camera,game=camera_get_position();float saved_zoom=editor_zoom;
 bool okay=true;
 const float scales[]={.0625f,1.0f,8.0f};
 v2d_t anchor=v2d_multiply(video_get_screen_size(),.37f),point=v2d_new(-96,4096);
 for(int i=0;i<3;i++){
  v2d_t before=editor_screen2world(anchor);editor_view_zoom(scales[i],anchor);
  v2d_t after=editor_screen2world(anchor),roundtrip=editor_screen2world(editor_world2screen(point));
  okay=okay&&fabsf(before.x-after.x)<.01f&&fabsf(before.y-after.y)<.01f&&fabsf(roundtrip.x-point.x)<.01f&&fabsf(roundtrip.y-point.y)<.01f;
  rect_t roi=create_roi(editor_camera,0);(void)roi;
 }
 editor_view_zoom(20,anchor);okay=okay&&editor_zoom==8;
 editor_view_zoom(.01f,anchor);okay=okay&&fabsf(editor_zoom-.0625f)<.0001f;
 v2d_t before=editor_camera;shell_view_command("view.pan_x",40);okay=okay&&editor_camera.x<before.x;
 v2d_t unchanged=camera_get_position();okay=okay&&unchanged.x==game.x&&unchanged.y==game.y;
 okay=okay&&shell_pick_layer_above(.5f,1,1,.5f,0,0)&&shell_pick_layer_above(.5f,0,2,.5f,0,0)&&!shell_pick_layer_above(.5f,0,0,.5f,0,2)&&shell_pick_layer_above(.6f,0,0,.5f,1,1);
 editor_camera=saved_camera;editor_zoom=saved_zoom;return okay;
}
