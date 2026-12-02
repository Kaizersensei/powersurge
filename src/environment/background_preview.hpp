// Captured shared-document closure, applied only at a main-thread update boundary. Signed: President.
#pragma once
#include "background_records.hpp"
#include "background_runtime.h"
namespace ps::background {
authoring::Json inspect(const bgtheme_t*,const std::string& placement);
void preview(bgtheme_t*,const PsBackgroundInfo& expected,const std::vector<authoring::Json>& records);
}
