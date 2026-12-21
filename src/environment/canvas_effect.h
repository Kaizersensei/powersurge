// Scoped registered canvas effects for existing 2D queue entries. Signed: Graphite.
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
#include "../core/shader.h"
void ps_canvas_effects_begin_frame(void);
void ps_canvas_effects_end_level(void);
bool ps_canvas_effect_begin(shader_brightness_scope_t* scope,const char* target,const char* id,float brightness);
#ifdef __cplusplus
}
namespace ps::render {
class CanvasEffect {
 shader_brightness_scope_t state_{};
public:
 CanvasEffect(const char* target,const char* id,float brightness){ps_canvas_effect_begin(&state_,target,id,brightness);}
 ~CanvasEffect(){shader_brightness_end(&state_);}
 CanvasEffect(const CanvasEffect&)=delete;
 CanvasEffect& operator=(const CanvasEffect&)=delete;
 explicit operator bool()const{return state_.active;}
};
}
#endif
