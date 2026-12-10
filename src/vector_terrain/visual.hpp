// Material-textured vector mesh staging; lighting and material transitions are separate. Signed: President.
#pragma once
#include "api.h"
#include <memory>
#include <string>
namespace ps::vector_terrain {
class Visuals {
public:
 static std::unique_ptr<Visuals> prepare(const PsVectorWorld*,const std::string& materials,const Visuals* previous=nullptr);
 ~Visuals();
 void draw(const PsVectorWorld*,double camera_x,double camera_y,double width,double height) const;
 void draw_shape(const PsVectorWorld*,size_t index,double camera_x,double camera_y,double width,double height) const;
private:
 struct Data;std::unique_ptr<Data> data_;
 Visuals();
};
}
