// Staged prefab decoration image resources and world-space quads. Signed: President.
#pragma once
// Graphite: projected quad elements must be complete for scene and editor callers.
#include "prefab_records.hpp"
#include <array>
#include <memory>
#include <string>
namespace ps::authoring {
class PrefabDecorationVisuals {
 struct Data;std::unique_ptr<Data> data_;
 PrefabDecorationVisuals();
public:
 ~PrefabDecorationVisuals();
 static std::unique_ptr<PrefabDecorationVisuals> prepare(const Json& instances,const PrefabDecorationVisuals* previous=nullptr);
 const std::string& terrain_snapshot()const;
 size_t count()const;
 double z(size_t index)const;
 int step(size_t index)const;
 void quad(size_t index,double points[8])const;
 const std::string& instance_id(size_t index)const;
 const std::string& member_id(size_t index)const;
 bool contains(size_t index,double x,double y)const;
 bool visible(size_t index,double left,double top,double right,double bottom)const;
 bool depth_card(size_t index)const;
 std::array<PrefabDecorationVertex,4> projected(size_t index,double dx,double dy)const;
 void draw(size_t index,double camera_x,double camera_y,double width,double height,double dx=0,double dy=0)const;
};
}
