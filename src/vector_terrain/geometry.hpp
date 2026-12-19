// Vector terrain authoring data and geometry operations. Signed: President.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>
namespace ps::vector_terrain {
struct Point { double x=0,y=0; };
struct Node { std::string id; Point position,in,out; bool curve=false; };
struct Contour { std::string id; bool closed=true,hole=false; double width=32; std::vector<Node> nodes; std::vector<Point> samples; };
struct Transform { Point position; double rotation=0,scale_x=1,scale_y=1; };
struct Shape { std::string id,name,material; Transform transform; bool collision=true,blend=false,filled=true; int route=0,blend_cells=0; double brightness=1.0,z=0.5,outline_width=32; std::vector<Contour> contours; std::vector<Point> frame; };
struct Document { std::vector<Shape> shapes; };
using Ring=std::vector<Point>;
struct Region { std::vector<Ring> rings; };
using Triangle=std::array<Point,3>;
struct TopologyIssue { std::string contour,other,code; };
void validate(const Document&);
std::string encode(const Document&);
Document decode(const std::string&);
std::vector<Point> flatten(const Contour&,const Transform&,double tolerance);
std::vector<TopologyIssue> inspect_topology(const Shape&,double tolerance);
Region normalize(const Shape&,double tolerance);
Region coverage(const Shape&,double tolerance);
Region unite(const Region&,const Region&);
Region subtract(const Region&,const Region&);
Region intersect(const Region&,const Region&);
std::vector<Triangle> triangulate(const Region&);
}
