// Shared normalized brightness data; old 0..15 values remain readable. Signed: President.
#pragma once
#include <nlohmann/json.hpp>
#include <cmath>
#include <limits>
#include <stdexcept>
namespace ps::authoring {
inline bool brightness_valid(double value){return std::isfinite(value)&&value>=0&&value<=std::numeric_limits<float>::max();}
inline double brightness_read(const nlohmann::json& j){
 double legacy_value=1.;
 if(j.contains("brightness")){const auto& legacy=j.at("brightness");if(!legacy.is_number_integer())throw std::runtime_error("Invalid legacy brightness");double value=legacy.get<double>();if(value<0||value>15)throw std::runtime_error("Invalid legacy brightness");legacy_value=value/15.;}
 if(j.contains("brightness_factor")){const auto& factor=j.at("brightness_factor");if(!factor.is_number())throw std::runtime_error("Brightness must be numeric");double value=factor.get<double>();if(!brightness_valid(value))throw std::runtime_error("Invalid brightness");return value;}
 return legacy_value;
}
inline void brightness_write(nlohmann::json& j,double value){if(!brightness_valid(value))throw std::runtime_error("Invalid brightness");j["brightness_factor"]=value;j.erase("brightness");}
}
