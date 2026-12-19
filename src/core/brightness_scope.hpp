// Restore the active shader and deferred-drawing state, including on exceptions. Signed: President.
#pragma once
extern "C" {
#include "shader.h"
}
namespace ps::render {
struct BrightnessScope {
 shader_brightness_scope_t state{};
 explicit BrightnessScope(float value){shader_brightness_begin(&state,value);}
 ~BrightnessScope(){shader_brightness_end(&state);}
 BrightnessScope(const BrightnessScope&)=delete;
 BrightnessScope& operator=(const BrightnessScope&)=delete;
};
}
