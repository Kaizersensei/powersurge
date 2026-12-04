// Vector terrain shape templates and freehand path tools. Signed: President.
#pragma once
#include "geometry.hpp"
namespace ps::vector_terrain {
enum class Template { Triangle, Rectangle, Ellipse, Circle };
Shape make_template(Template kind,const std::string& id,const std::string& material,double width,double height);
Contour line_path(const std::string& id,Point end,double width,int mode,double curvature);
Contour freehand_path(const std::string& id,const std::vector<Point>& samples,double width,double tolerance,double smoothness);
Contour resimplify(const Contour& source,double tolerance,double smoothness);
}
