// Shared authoring session for a vector level. Signed: President.
#pragma once
#include "draft.hpp"
#include "tools.hpp"
#include <functional>
#include <map>
#include <memory>
namespace ps::vector_terrain {
class AuthoringSession {
public:
 using Publish=std::function<void(const Document&)>;
 AuthoringSession(Document initial,Publish publish);
 const Draft& draft()const{return *draft_;}
 int token(const std::string& id)const;
 std::string identity(int token)const;
 uint64_t revision()const{return revision_;}
 bool dirty()const;
 std::string saveable()const{return draft_->saveable();}
 void mark_saved();
 bool replace(Document document);
 bool move(const std::string& id,double dx,double dy);
 bool add(Template kind,const std::string& id,const std::string& material,double x,double y,double width,double height,bool filled=true,double outline_width=32,bool collision=true);
 bool add_hole(const std::string& id,Template kind,double x,double y,double width,double height);
 bool add_polygon(const std::string& id,const std::string& material,const std::vector<Point>& points,bool filled,double outline_width,bool collision);
 bool add_polygon_hole(const std::string& id,const std::vector<Point>& points);
 bool union_template(const std::string& id,Template kind,double x,double y,double width,double height);
 bool union_polygon(const std::string& id,const std::vector<Point>& points);
 bool carve_template(const std::string& id,Template kind,double x,double y,double width,double height);
 bool carve_polygon(const std::string& id,const std::vector<Point>& points);
 bool knife(const std::string& id,const std::string& new_id,Point start,Point end);
 bool add_closed_line(const std::string& id,const std::string& material,Point start,Point end,double width,int mode,double curvature,bool collision);
 bool add_closed_freehand(const std::string& id,const std::string& material,const std::vector<Point>& samples,double width,double tolerance,double smoothness,bool collision);
 bool add_line(const std::string& id,const std::string& material,Point start,Point end,double width,int mode,double curvature,bool collision);
 bool add_freehand(const std::string& id,const std::string& material,const std::vector<Point>& samples,double width,double tolerance,double smoothness,bool collision);
 bool set_path_width(const std::string& id,double width);
 bool outline_path(const std::string& id);
 bool resimplify_path(const std::string& id,double tolerance,double smoothness);
 bool move_node(const std::string& shape,const std::string& contour,const std::string& node,Point world);
 bool move_handle(const std::string& shape,const std::string& contour,const std::string& node,bool incoming,Point world);
 bool set_node_curve(const std::string& shape,const std::string& contour,const std::string& node,bool curve);
 bool insert_node(const std::string& shape,const std::string& contour,const std::string& after,double fraction=.5,const Point* position=nullptr,std::string* inserted=nullptr);
 bool insert_nearest(const std::string& shape,Point world,std::string& contour,std::string& node);
 bool erase_node(const std::string& shape,const std::string& contour,const std::string& node);
 bool set_name(const std::string& id,const std::string& name);
 bool set_transform(const std::string& id,double rotation,double scale_x,double scale_y);
 bool set_fill(const std::string& id,bool filled);
 bool set_outline_width(const std::string& id,double width);
 bool set_collision(const std::string& id,bool enabled);
 bool set_route(const std::string& id,int route);
 bool set_z(const std::string& id,double z);
 bool set_brightness(const std::string& id,int brightness);
 bool set_material(const std::string& id,const std::string& material);
 bool duplicate(const std::string& id,const std::string& new_id,double dx,double dy);
 bool erase(const std::string& id);
 bool undo();
 bool redo();
private:
 bool transact(const std::function<bool(Draft&)>& operation);
 bool edit_shape(const std::string& id,const std::function<void(Shape&)>& edit);
 bool edit_node(const std::string& shape,const std::string& contour,const std::string& node,const std::function<void(Shape&,Contour&,size_t)>& edit);
 bool add_hole_shape(const std::string& id,Shape cut);
 bool carve_shape(const std::string& id,Shape cut);
 std::unique_ptr<Draft> draft_;Publish publish_;std::map<std::string,int> tokens_;int next_token_=1;uint64_t revision_=0;bool dirty_=false;std::string saved_;
};
}
