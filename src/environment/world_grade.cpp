// Optional world-only backbuffer effect. Signed: Graphite.
#include "world_grade.h"
#include "projection.hpp"
#include "../authoring/render_records.hpp"
#include "../authoring/world_records.hpp"
#include "../lighting/render_util.hpp"
extern "C" {
#include "../foundation/foundation_host.h"
#include "../core/logfile.h"
}
#include <algorithm>
#include <memory>

namespace {
using Image=std::unique_ptr<image_t,decltype(&image_destroy)>;
Image snapshot(nullptr,image_destroy);
bool reported_failure=false;
const char fragment[]=FRAGMENT_SHADER_GLSL_PREFIX("highp") R"GLSL(
uniform sampler2D tex;
uniform float gain,saturation,tint_amount,haze;
uniform vec3 tint_color,haze_color;
vec3 linear_rgb(vec3 c){return mix(c/12.92,pow((c+.055)/1.055,vec3(2.4)),step(vec3(.04045),c));}
vec3 srgb(vec3 c){c=clamp(c,0.0,1.0);return mix(c*12.92,1.055*pow(c,vec3(1./2.4))-.055,step(vec3(.0031308),c));}
void main(){
 vec4 source=texture2D(tex,v_texcoord);
 vec3 c=linear_rgb(source.rgb/max(source.a,.0001))*gain;
 float luminance=dot(c,vec3(.2126,.7152,.0722));
 c=max(vec3(0.),mix(vec3(luminance),c,saturation));
 c*=mix(vec3(1.),linear_rgb(tint_color),tint_amount);
 c=mix(c,linear_rgb(haze_color),haze);
 gl_FragColor=vec4(srgb(c)*source.a,source.a);
}
)GLSL";

void color(shader_t* shader,const char* key,const std::array<double,3>& source){
 const float rgb[]={float(source[0]),float(source[1]),float(source[2])};
 shader_set_float_vector(shader,key,3,rgb);
}

void apply(const ps::environment::WorldGrade& grade,double exposure,double haze){
 if(exposure==0&&haze==0&&grade.saturation==1&&grade.tint_amount==0)return;
 constexpr auto name="__ps_world_grade_v1";
 auto* shader=shader_exists(name)?shader_get(name):nullptr;
 if(!shader){
  char error[512]{};
  shader=shader_try_create(name,fragment,error,sizeof error);
  if(!shader)throw std::runtime_error(error);
 }
 auto* world=image_drawing_target();
 if(!world)return;
 const auto w=image_width(world),h=image_height(world);
 ps::lighting::detail::State state;
 if(!snapshot||image_width(snapshot.get())!=w||image_height(snapshot.get())!=h){
  Image next(image_create_ex(w,h,IC_DEFAULT),image_destroy);
  if(!next)throw std::runtime_error("Can't allocate the world effect buffer");
  snapshot.swap(next);
 }
 ALLEGRO_TRANSFORM identity,projection;
 al_identity_transform(&identity);
 al_identity_transform(&projection);
 al_orthographic_transform(&projection,0,0,-1,w,h,1);
 image_set_drawing_target(snapshot.get());
 al_use_transform(&identity);al_use_projection_transform(&projection);
 al_set_clipping_rectangle(0,0,w,h);
 al_set_blender(ALLEGRO_ADD,ALLEGRO_ONE,ALLEGRO_ZERO);
 if(!shader_set_active(shader_get_default()))throw std::runtime_error("Can't copy the world color");
 image_draw(world,0,0,IF_NONE);

 image_set_drawing_target(world);
 al_use_transform(&identity);al_use_projection_transform(&projection);
 al_set_blender(ALLEGRO_ADD,ALLEGRO_ONE,ALLEGRO_ZERO);
 shader_set_float(shader,"gain",float(std::exp2(exposure)));
 shader_set_float(shader,"saturation",float(grade.saturation));
 shader_set_float(shader,"tint_amount",float(grade.tint_amount));
 shader_set_float(shader,"haze",float(haze));
 color(shader,"tint_color",grade.tint);
 color(shader,"haze_color",grade.haze_color);
 if(!shader_set_active(shader))throw std::runtime_error("Can't activate the world color effect");
 image_draw(snapshot.get(),0,0,IF_NONE);
}
}

extern "C" void ps_world_grade_render(){
 if(reported_failure)return;
 try{
  const auto* level=ps::authoring::world_snapshot().levels.by_scene(bsl_engine_level_file());
  if(!level)return;
  const auto& registry=ps::authoring::render_snapshot();
  const auto attachment=registry.level_grades.find(level->id);
  if(attachment==registry.level_grades.end())return;
  const auto& grade=registry.world_grades.at(attachment->second);
  if(grade.mode=="off")return;
  BslEnvironmentProbe environment{};
  bsl_host_environment_probe(&environment);
  double exposure=grade.forced_exposure;
  if(grade.mode=="calendar"){
   if(!environment.available)return;
   ps::environment::Cycle cycle;
   const auto sky=registry.level_skies.find(level->id);
   if(sky!=registry.level_skies.end())cycle=registry.skies.at(sky->second.profile).cycle;
   const auto view=ps::environment::project(environment,cycle);
   exposure=grade.night_exposure+(grade.daylight_exposure-grade.night_exposure)*view.daylight;
  }
  const auto haze=grade.weather_haze*std::clamp(environment.local.precipitation/10.,0.,1.);
  apply(grade,exposure,haze);
 }catch(const std::exception& e){
  logfile_message("World color effect unavailable for this level: %s",e.what());
  reported_failure=true;
 }
}

extern "C" void ps_world_grade_release(){
 snapshot.reset();
 reported_failure=false;
}
