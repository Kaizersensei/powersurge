/* Regression for Surge low-speed control lock with high C2 braking friction.
 * Uses actual native collision masks and the same BOR movement bridge. Signed: Atlas. */
static void slope_fixture(HostActor* h,const obstaclemap_t* map,double x,double y,double angle){
 physicsactor_t* old=h->body;h->body=physicsactor_create(v2d_new(x,y-20));physicsactor_destroy(old);
 reconstruct_actor(h,x,y,h->a.model->health,true);physicsactor_detach_from_ground(h->body);h->a.grounded=false;
 input_reset(h->drive_input);physicsactor_capture_input(h->body,h->drive_input);
 for(int i=0;i<100;i++){physicsactor_update(h->body,map);if(!physicsactor_is_midair(h->body))break;}
 if(fabs(angle)>45){
  physicsactor_set_gsp(h->body,angle>0?-500:500);
  for(int i=0;i<90;i++){physicsactor_update(h->body,map);if(fabs(fabs(remainder(physicsactor_get_angle(h->body),360))-fabs(angle))<3)break;}
 }
 physicsactor_set_gsp(h->body,0);physicsactor_set_xsp(h->body,0);physicsactor_set_ysp(h->body,0);
 for(int i=0;i<30;i++)physicsactor_update(h->body,map);
 v2d_t p=physicsactor_get_position(h->body);h->a.x=p.x;h->a.y=p.y+20;h->a.grounded=!physicsactor_is_midair(h->body);h->was_ground=h->a.grounded;motion_query(h);commit_pose(h);
}
bool bsl_vector_compare_slope(const obstaclemap_t* map,double offset,int* downhill,int* uphill){if(!ps_lab_automatic()||!map||!downhill||!uphill)return false;HostActor* h=hero();if(!h||!h->placed)return false;test_terrain=map;test_skip_slope_snap=true;int lost[2]={0,0};bool landed=true;for(int pass=0;pass<2;pass++){double start=pass?160:-240,top=-60+(start+368)*112/624.;slope_fixture(h,map,start+offset,top-80,0);landed=landed&&h->a.grounded;for(int i=0;i<120;i++){drive(h,pass?-1:1,h->physics.speed);move_actor(h);if(h->a.x-offset>220||h->a.x-offset< -320)break;if(!h->a.grounded)++lost[pass];}}test_skip_slope_snap=false;test_terrain=NULL;*downhill=lost[0];*uphill=lost[1];return landed;}
bool bsl_vector_test_slope_walk(const obstaclemap_t* map,char* report,unsigned capacity){
 if(!ps_lab_automatic()||!map)return false;HostActor* h=hero();if(!h||!h->placed)return false;test_terrain=map;bool old_suspended[64]={0};for(int slot=0;slot<64;slot++)if(slots[slot]&&slots[slot]!=h){old_suspended[slot]=slots[slot]->suspended;slots[slot]->suspended=true;}int losses[2]={0,0},penetrations[2]={0,0},stalls[2]={0,0},stationary=0;double distances[2]={0,0};bool landed=true;
 for(int pass=0;pass<2;pass++){double start=pass?160:-240,top=-60+(start+368)*112/624.;slope_fixture(h,map,start,top-80,0);landed=landed&&h->a.grounded;double begin=h->a.x;for(int i=0;i<120;i++){double previous_x=h->a.x;drive(h,pass?-1:1,h->physics.speed);move_actor(h);if(h->a.x>220||h->a.x< -320)break;if(!h->a.grounded)++losses[pass];if(solid_at(h,map,(int)floor(h->a.x),(int)floor(h->a.y-4))){++penetrations[pass];logfile_message("VECTOR PENETRATION pass=%d tick=%d x=%.3f y=%.3f vy=%.2f grounded=%d angle=%d",pass,i,h->a.x,h->a.y,h->a.vy,h->a.grounded,physicsactor_get_angle(h->body));}stationary=fabs(h->a.x-previous_x)<.05?stationary+1:0;if(stationary>12)++stalls[pass];}distances[pass]=fabs(h->a.x-begin);stationary=0;}
 double top=-60+(0+368)*112/624.;slope_fixture(h,map,0,top-80,0);double before_jump=h->a.y;physicsactor_detach_from_ground(h->body);physicsactor_set_ysp(h->body,-400);h->a.grounded=false;h->was_ground=true;h->a.vy=-400;move_actor(h);bool jump_works=!h->a.grounded&&h->a.y<before_jump;
 top=-60+(230+368)*112/624.;slope_fixture(h,map,230,top-80,0);bool left_ledge=false;for(int i=0;i<100;i++){drive(h,1,h->physics.speed);move_actor(h);if(h->a.x>275&&!h->a.grounded){left_ledge=true;break;}}
 if(report&&capacity)snprintf(report,capacity,"landed=%d losses=%d/%d penetrations=%d/%d stalls=%d/%d distance=%.1f/%.1f jump=%d ledge=%d",landed,losses[0],losses[1],penetrations[0],penetrations[1],stalls[0],stalls[1],distances[0],distances[1],jump_works,left_ledge);for(int slot=0;slot<64;slot++)if(slots[slot]&&slots[slot]!=h)slots[slot]->suspended=old_suspended[slot];test_terrain=NULL;return landed&&losses[0]==0&&losses[1]==0&&penetrations[0]==0&&penetrations[1]==0&&stalls[0]==0&&stalls[1]==0&&distances[0]>30&&distances[1]>30&&jump_works&&left_ledge;
}
static void slope_test_tick(void){
 if(!getenv("BSL_SLOPE_TEST"))return;
 static int waited;if(++waited<60)return;
 int checks=0,failures=0;HostActor* h=hero();if(!h)return;
 for(int i=0;i<64;i++)if(slots[i]!=h&&slots[i])slots[i]->suspended=true;
#define SLOPE_CHECK(expr,msg) do{bool ok=(expr);++checks;if(!ok)++failures;logfile_message("SLOPE %s: %s",ok?"PASS":"FAIL",msg);if(!ok)logfile_message("SLOPE observed case=%d angle=%d ground=%d x=%.3f y=%.3f gsp=%.3f lock=%.3f frc=%.3f",which,physicsactor_get_angle(h->body),h->a.grounded,h->a.x,h->a.y,physicsactor_get_gsp(h->body),physicsactor_hlock_timer(h->body),physicsactor_get_frc(h->body));}while(0)
 const double angles[]={45,-45,60,-50,45,-45,0,30,-30,40};
 for(int which=0;which<10;which++){
  double angle=angles[which],gradient=tan(fabs(angle)*3.141592653589793/180);bool filled=which==4||which==5||which==6;
  image_t* before=image_drawing_target();image_t* im=image_create(480,1024);image_set_drawing_target(im);image_clear(color_rgba(0,0,0,0));
  for(int x=0;x<480;x++){double u=angle>=0?x:479-x;int top=(int)lround(900-gradient*fmin(u,300)-(fabs(angle)>45?tan(3.141592653589793/6):gradient)*fmax(0,u-300));image_line(x,top,x,filled?1023:top+7,color_rgb(255,255,255));}image_set_drawing_target(before);
  image_lock(im,"r");collisionmask_t* mask=collisionmask_create(im,0,0,480,1024,0);image_unlock(im);obstacle_t* ramp=obstacle_create(mask,(point2d_t){100,8000},OL_DEFAULT,0);obstaclemap_t* map=obstaclemap_create();obstaclemap_add(map,ramp);obstaclemap_build(map);test_terrain=map;
  double u=fabs(angle)>45?420:240;double top=900-gradient*fmin(u,300)-(fabs(angle)>45?tan(3.141592653589793/6):gradient)*fmax(0,u-300);double x=100+(angle>=0?u:479-u),y=8000+top-80;
  slope_fixture(h,map,x,y,angle);bool steep=which<6;double begin=h->a.x;
  SLOPE_CHECK(h->a.grounded&&fabs(fabs(remainder(physicsactor_get_angle(h->body),360))-fabs(angle))<4,"actual terrain solver lands on the fixture at its authored incline");
  if(steep){
   for(int i=0;i<120;i++){input_reset(h->drive_input);if(fabs(angle)>45)input_simulate_button_down(h->drive_input,angle>0?IB_LEFT:IB_RIGHT);physicsactor_capture_input(h->body,h->drive_input);physicsactor_update(h->body,map);}
   v2d_t at=physicsactor_get_position(h->body);h->a.x=at.x;h->a.y=at.y+20;h->a.grounded=!physicsactor_is_midair(h->body);SLOPE_CHECK(fabs(at.x-begin)<1&&(fabs(angle)<=45||physicsactor_hlock_timer(h->body)>0),"high friction holds steep actor still; above45 the solver renews its lock despite downhill input");
   slope_fixture(h,map,x,y,angle);begin=h->a.x;
   for(int i=0;i<90;i++){h->steering=0;h->input_direction=0;move_actor(h);}
   SLOPE_CHECK(fabs(h->a.x-begin)>8,"steep actor slides under native gravity without jump or dash");
   slope_fixture(h,map,x,y,angle);begin=h->a.x;
   for(int i=0;i<90;i++){drive(h,angle>0?-1:1,h->physics.speed);move_actor(h);}
   SLOPE_CHECK(fabs(h->a.x-begin)>15&&h->a.state==BOR_FREE,"normal downhill steering escapes the lock without entering a special move");
  }else{
   for(int i=0;i<90;i++){h->steering=0;h->input_direction=0;move_actor(h);}
   SLOPE_CHECK(h->a.grounded&&fabs(h->a.x-begin)<.1&&physicsactor_get_frc(h->body)==h->physics.deceleration,"flat and shallow terrain retain authored stopping friction");
   begin=h->a.x;for(int i=0;i<40;i++){drive(h,angle>=0?-1:1,h->physics.speed);move_actor(h);}
   SLOPE_CHECK(fabs(h->a.x-begin)>5,"ordinary walking still starts on flat and shallow surfaces");
  }
  test_terrain=NULL;obstaclemap_destroy(map);obstacle_destroy(ramp);collisionmask_destroy(mask);image_destroy(im);
 }
 const char* path=getenv("BSL_SLOPE_REPORT");FILE* f=path?fopen(path,"w"):NULL;if(f){fprintf(f,"{\"ok\":%s,\"checks\":%d,\"failures\":%d}\n",failures?"false":"true",checks,failures);fclose(f);}engine_quit();
#undef SLOPE_CHECK
}
