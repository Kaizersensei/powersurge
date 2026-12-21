#include "canvas_effect.h"
#include "../authoring/render_records.hpp"
#include "../authoring/world_records.hpp"
extern "C" {
#include "../core/logfile.h"
#include "../foundation/foundation_host.h"
}
#include <algorithm>

namespace {
const std::vector<ps::authoring::CanvasEffectBinding>* effects=nullptr;
const ps::authoring::RenderRegistry* catalog=nullptr;
bool reported=false;
float rain=0;
const char fragment[]=FRAGMENT_SHADER_GLSL_PREFIX("highp") R"GLSL(
uniform sampler2D tex;
uniform bool use_tex;
uniform vec3 effect_tint;
uniform float strength,brightness;
void main(){
 vec4 source=(use_tex?texture2D(tex,v_texcoord):vec4(1.0))*v_color;
 if(source.a<=0.0)discard;
 gl_FragColor=vec4(clamp(source.rgb*mix(vec3(1.),effect_tint,strength)*brightness,0.,source.a),source.a);
}
)GLSL";
}

extern "C" void ps_canvas_effects_begin_frame(){
 effects=nullptr;
 const auto* level=ps::authoring::world_snapshot().levels.by_scene(bsl_engine_level_file());
 if(!level)return;
 catalog=&ps::authoring::render_snapshot();
 const auto found=catalog->canvas_effects.find(level->id);
 if(found==catalog->canvas_effects.end())return;
 effects=&found->second;
 BslEnvironmentProbe environment{};
 bsl_host_environment_probe(&environment);
 rain=float(std::clamp(environment.local.precipitation/10.,0.,1.));
}
extern "C" void ps_canvas_effects_end_level(){effects=nullptr;catalog=nullptr;reported=false;}

extern "C" bool ps_canvas_effect_begin(shader_brightness_scope_t* scope,const char* target,const char* id,float brightness){
 *scope={};
 if(!effects||reported)return false;
 const auto found=std::find_if(effects->begin(),effects->end(),[&](const auto& effect){return effect.target==target&&effect.id==id;});
 if(found==effects->end())return false;
 constexpr auto name="__ps_canvas_tint_v1";
 auto* shader=shader_exists(name)?shader_get(name):nullptr;
 if(!shader){
  char error[512]{};shader=shader_try_create(name,fragment,error,sizeof error);
  if(!shader){reported=true;logfile_message("Canvas tint unavailable: %s",error);return false;}
 }
 const auto& params=catalog->shaders.at(found->profile).parameters;
 const auto tint=ps::authoring::render_color(params.at("tint").at("default"));
 const auto base=params.at("strength").at("default").get<float>();
 const auto weather=params.at("weather_response").at("default").get<float>();
 const float color[]={float(tint[0]),float(tint[1]),float(tint[2])};
 scope->managed=shader_get_active();scope->actual=al_get_current_shader();scope->held=al_is_bitmap_drawing_held();
 if(scope->held)al_hold_bitmap_drawing(false);
 shader_set_float_vector(shader,"effect_tint",3,color);
 shader_set_float(shader,"strength",std::clamp(base+rain*weather,0.f,1.f));
 shader_set_float(shader,"brightness",brightness);
 scope->active=shader_set_active(shader);
 if(!scope->active){
  shader_set_active(scope->managed);al_use_shader(scope->actual);
  if(scope->held)al_hold_bitmap_drawing(true);
 }
 return scope->active;
}
