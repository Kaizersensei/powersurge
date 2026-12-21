// Visual models and placements. No entity, physics or save-state ownership. Signed: Graphite.
#pragma once
#include <array>
#include <string>
namespace ps::environment {
using Vector3=std::array<double,3>;
struct VisualModel {
 std::string kind, source, texture, material;
 double width=1,height=1,alpha_cutoff=.5;
};
struct VisualPlacement {
 std::string id, model, material;
 std::array<double,2> position{};
 Vector3 rotation{}, scale{1,1,1}, shear{};
 double z=.5,depth_m=0;
};
}
