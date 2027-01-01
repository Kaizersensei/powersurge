// Shared authoring units. Layer placement is independent of thickness. Signed Graphite.
#pragma once
#include <cmath>
#include <stdexcept>
namespace ps {
struct Extrusion {
 enum Mode { Level, Pixels, Steps };
 Mode mode=Level;
 double value=0;
 double length(double level)const {
  return mode==Pixels?value:level*(mode==Steps?value:1.);
 }
 bool valid()const {
  return std::isfinite(value)&&value>=0&&
         ((mode==Level&&value==0)||(mode==Pixels&&value<=1024)||
          (mode==Steps&&value<=32&&std::floor(value)==value));
 }
 template<class Json> static Extrusion read(const Json& record){
  const bool px=record.contains("depth_pixels"),steps=record.contains("depth_steps");
  if(!px&&!steps)return {};
  const auto& amount=record.at(px?"depth_pixels":"depth_steps");
  if((px&&steps)||!amount.is_number()||(steps&&!amount.is_number_integer()))
   throw std::runtime_error("Specify either depth pixels or whole depth steps");
  Extrusion result{px?Pixels:Steps,amount.template get<double>()};
  if(!result.valid())throw std::runtime_error("Depth must be 0-1024 pixels or 0-32 whole steps");
  return result;
 }
};
}
