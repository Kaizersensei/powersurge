// Vector terrain authoring data and geometry operations. Signed: President.
#pragma once
#include "../projection_length.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace ps::vector_terrain {
struct Point { double x=0,y=0; };
struct Node { std::string id; Point position,in,out; bool curve=false; };
struct Contour { std::string id; bool closed=true,hole=false; double width=32; std::vector<Node> nodes; std::vector<Point> samples; };
struct Transform { Point position; double rotation=0,scale_x=1,scale_y=1; };
struct VisualDepth {
 static constexpr double default_angle_degrees=-135;
 double pixels=0, angle_degrees=default_angle_degrees;
 Point parallax;
 std::string side_material;
 bool rear_cap=false;
};
enum class FaceGroup : uint8_t { Front, Top, Left, Right, Count };
inline constexpr std::array<const char*,static_cast<std::size_t>(FaceGroup::Count)> face_group_ids={"front","top","left","right"};
constexpr uint8_t face_bit(FaceGroup face){return uint8_t(1u<<static_cast<unsigned>(face));}
constexpr uint8_t all_face_bits=face_bit(FaceGroup::Count)-1;

struct Shape { static constexpr double default_z=.5; std::string id,name,material; Transform transform; bool collision=true,blend=false,filled=true; int route=0,blend_cells=0; double brightness=1.0,z=default_z,outline_width=32; std::vector<Contour> contours; std::vector<Point> frame; VisualDepth visual_depth; bool depth_enabled=true; uint8_t hidden_faces=0; int depth_step=0,action_step=0; std::optional<double> wall_z={}; double opacity=1.; Extrusion extrusion{}; };
struct Document { std::vector<Shape> shapes; Point depth_origin{}; std::optional<VisualDepth> shared_depth={}; double action_plane_pixels=0; };
VisualDepth level_depth(const Document&);
VisualDepth& enable_shared_depth(Document&);
Point action_plane_offset(const Document&,const Shape&);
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
Region unite(const std::vector<const Region*>& regions);
Region subtract(const Region&,const Region&);
Region intersect(const Region&,const Region&);
std::vector<Triangle> triangulate(const Region&);
}
