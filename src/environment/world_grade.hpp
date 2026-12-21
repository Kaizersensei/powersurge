// Typed authored world grading. The environment and its clocks remain external. Signed: Graphite.
#pragma once
#include <array>
#include <string>

namespace ps::environment {
struct WorldGrade {
 std::string mode;
 double daylight_exposure=0,night_exposure=0,forced_exposure=0;
 double saturation=1,tint_amount=0,weather_haze=0;
 std::array<double,3> tint{1,1,1},haze_color{1,1,1};
};
}
