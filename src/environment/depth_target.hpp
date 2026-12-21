// Local depth rendering restores the surrounding level queue state. Signed: Graphite.
#pragma once
#ifndef ALLEGRO_UNSTABLE
#define ALLEGRO_UNSTABLE
#endif
extern "C" {
#include "../core/shader.h"
}
namespace ps::render {
struct DepthTargetState {
 ALLEGRO_STATE state;
 const shader_t* managed=shader_get_active();
 ALLEGRO_SHADER* actual=al_get_current_shader();
 int depth_test=al_get_render_state(ALLEGRO_DEPTH_TEST);
 int depth_function=al_get_render_state(ALLEGRO_DEPTH_FUNCTION);
 int write_mask=al_get_render_state(ALLEGRO_WRITE_MASK);
 bool held=al_is_bitmap_drawing_held();
 DepthTargetState(){al_store_state(&state,ALLEGRO_STATE_ALL);if(held)al_hold_bitmap_drawing(false);}
 ~DepthTargetState(){
  al_restore_state(&state);
  al_set_render_state(ALLEGRO_DEPTH_TEST,depth_test);
  al_set_render_state(ALLEGRO_DEPTH_FUNCTION,depth_function);
  al_set_render_state(ALLEGRO_WRITE_MASK,write_mask);
  shader_set_active(managed);al_use_shader(actual);
  if(held)al_hold_bitmap_drawing(true);
 }
 DepthTargetState(const DepthTargetState&)=delete;
 DepthTargetState& operator=(const DepthTargetState&)=delete;
};
}
