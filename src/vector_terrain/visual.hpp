// Material-textured vector mesh staging; lighting and material transitions are separate. Signed: President.
#pragma once
#include "api.h"
#include "world.hpp"
#include <memory>
#include <string>
namespace ps::vector_terrain {
const World& visual_world(const PsVectorWorld*);
struct RenderLayer {
 float z;
 int depth_step;
 bool walls;
 std::vector<size_t> indices;
};
class Visuals {
public:
 static std::unique_ptr<Visuals> prepare(const PsVectorWorld*,const std::string& materials,const Visuals* previous=nullptr);
 ~Visuals();
 void discard_gpu();
 Point decoration_offset(double z,Point camera) const;
 double step_length()const;
 Point extrusion_offset(double pixels,Point camera)const;
 Point depth_offset(int step,Point camera) const;
 std::vector<size_t> projected_fronts(const PsVectorWorld*,double left,double top,double right,double bottom,Point camera) const;
 std::vector<size_t> visible_shapes(const PsVectorWorld*,double left,double top,double right,double bottom) const;
 void draw(const PsVectorWorld*,double camera_x,double camera_y,double width,double height) const;
 std::vector<RenderLayer> visible_layers(const PsVectorWorld*,double camera_x,double camera_y,double width,double height) const;
 void draw_layer(const PsVectorWorld*,const RenderLayer&,double camera_x,double camera_y,double width,double height) const;
private:
 std::vector<size_t> projected_shapes(const PsVectorWorld*,double left,double top,double right,double bottom,Point camera,bool walls) const;
 struct Data;std::unique_ptr<Data> data_;
 Visuals();
};
}
