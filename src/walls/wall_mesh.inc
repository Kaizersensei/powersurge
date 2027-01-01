// Signed Graphite. Quads already include nine-slice cuts and openings.
// Depth is stored in vertex Z and projected by a shear at draw time.
struct WallMesh {
 enum Face { Front, Top, Left, Right, Bottom, Count };
 struct Batch {
  std::vector<ALLEGRO_VERTEX> vertices;
  ALLEGRO_VERTEX_BUFFER* buffer=nullptr;
  bool attempted=false;
  int count=0;
  ~Batch(){if(buffer)al_destroy_vertex_buffer(buffer);}
  void draw(ALLEGRO_BITMAP* image){
   if(!count)return;
   if(!attempted&&al_get_current_display()&&al_get_target_bitmap()&&
      !(al_get_bitmap_flags(image)&ALLEGRO_MEMORY_BITMAP)&&
      !(al_get_bitmap_flags(al_get_target_bitmap())&ALLEGRO_MEMORY_BITMAP)){
    attempted=true;
    buffer=al_create_vertex_buffer(nullptr,vertices.data(),count,ALLEGRO_PRIM_BUFFER_STATIC);
    if(buffer)std::vector<ALLEGRO_VERTEX>().swap(vertices);
   }
   if(buffer)al_draw_vertex_buffer(buffer,image,0,count,ALLEGRO_PRIM_TRIANGLE_LIST);
   else al_draw_prim(vertices.data(),nullptr,image,0,count,ALLEGRO_PRIM_TRIANGLE_LIST);
  }
  void quad(ALLEGRO_VERTEX a,ALLEGRO_VERTEX b,ALLEGRO_VERTEX c,ALLEGRO_VERTEX d){
   vertices.insert(vertices.end(),{a,b,c,a,c,d});
   count+=6;
  }
 };
 Batch faces[Count];
 const double length;
 // The tangent coordinate follows the original wall. The other axis spans
 // the full thickness, using the same atlas cells and tiling rules as Front.
 static std::vector<Quad> face_layout(const Wall& wall,int width,int height,int extent,bool horizontal){
  Wall panel=wall;
  panel.holes.clear();
  panel.rect={0,0,horizontal?wall.rect.w:extent,horizontal?extent:wall.rect.h};
  // If the borders alone would consume the entire face, fit a complete
  // source slice into the available thickness, including the center band.
  if(horizontal&&extent<=wall.top+wall.bottom)
   panel.rect.h=wall.top+wall.bottom+(wall.cells.empty()?height-wall.top-wall.bottom:wall.cells[4].h);
  if(!horizontal&&extent<=wall.left+wall.right)
   panel.rect.w=wall.left+wall.right+(wall.cells.empty()?width-wall.left-wall.right:wall.cells[4].w);
  try{return geometry(panel,width,height);}
  catch(const std::runtime_error&){
   // A narrow repeating cell can exceed the front's tile budget at maximum
   // thickness. Keep all nine patches, stretching the repeatable regions.
   panel.tile_center=panel.tile_edges=false;
   return geometry(panel,width,height);
  }
 }

 // Top and left read the atlas from rear to front. The reverse faces
 // use the other direction. Clipping a rim never restarts its tile pattern.
 void emit_tile(const Quad& q,bool horizontal,int side,float at,int base,
                int from,int to,double span,ALLEGRO_COLOR color){
   const double origin=horizontal?q.x:q.y,run=horizontal?q.w:q.h;
   const double begin=std::max(double(from),origin),end=std::min(double(to),origin+run);
   if(begin>=end)return;
   double d0=(horizontal?q.y:q.x)/span;
   double d1=(horizontal?q.y+q.h:q.x+q.w)/span;
   if(side==Left||side==Top){d0=1-d0;d1=1-d1;}
   const float z0=float(d0),z1=float(d1);
   const float start=float((base)+begin);
   const float finish=float((base)+end);
   const double uv=horizontal?q.sx:q.sy,rate=(horizontal?q.sw:q.sh)/run;
   const float uv0=float(uv+(begin-origin)*rate),uv1=float(uv+(end-origin)*rate);
   if(horizontal){
    const float v0=float(q.sy),v1=float(q.sy+q.sh);
    faces[side].quad({start,at,z0,uv0,v0,color},{finish,at,z0,uv1,v0,color},
                     {finish,at,z1,uv1,v1,color},{start,at,z1,uv0,v1,color});
   }else{
    const float u0=float(q.sx),u1=float(q.sx+q.sw);
    faces[side].quad({at,start,z0,u0,uv0,color},{at,start,z1,u1,uv0,color},
                     {at,finish,z1,u1,uv1,color},{at,finish,z0,u0,uv1,color});
   }
 }

 WallMesh(const Wall& w,const std::vector<Quad>& quads,float tint,double pixels,int width,int height):length(pixels){
  const float a=float(w.opacity);
  const auto color=al_map_rgba_f(tint*a,tint*a,tint*a,a);
  for(const auto& q:quads){
   float l=float(q.x),t=float(q.y),r=float(q.x+q.w),b=float(q.y+q.h);
   float u=float(q.sx),v=float(q.sy),ur=float(q.sx+q.sw),vb=float(q.sy+q.sh);
   faces[Front].quad({l,t,0,u,v,color},{r,t,0,ur,v,color},{r,b,0,ur,vb,color},{l,b,0,u,vb,color});
  }
  if(length<=0)return;

  // Signed interval endpoints cancel shared edges between the solid pieces.
  // This leaves the outer contour and the exposed parts of opening rims.
  std::map<std::pair<int,int>,std::map<int,int>> lines;
  auto edge=[&](bool horizontal,int at,int start,int span,int sign){
   auto& changes=lines[{horizontal,at}];
   changes[start]+=sign;
   changes[start+span]-=sign;
  };
  for(auto r:pieces(w)){
   edge(true,r.y,r.x,r.w,1);
   edge(true,r.y+r.h,r.x,r.w,-1);
   edge(false,r.x,r.y,r.h,1);
   edge(false,r.x+r.w,r.y,r.h,-1);
  }
  const int extent=std::max(1,int(std::lround(length)));
  for(bool horizontal:{true,false}){
   const auto tiles=face_layout(w,width,height,extent,horizontal);
   double span=0;
   for(const auto& q:tiles)span=std::max(span,horizontal?q.y+q.h:q.x+q.w);
   if(span<=0)continue;
   for(const auto& line:lines){
    if(line.first.first!=horizontal)continue;
    int level=0,from=0;
    for(const auto& change:line.second){
     if(!change.second)continue;
     int to=change.first;
     if(level&&from<to){
      const int side=horizontal?(level>0?Top:Bottom):(level>0?Left:Right);
      const float at=float(line.first.second+(horizontal?w.rect.y:w.rect.x));
      const int base=horizontal?w.rect.x:w.rect.y;
      for(const auto& q:tiles)
       emit_tile(q,horizontal,side,at,base,from,to,span,color);
     }
     level+=change.second;
     from=to;
    }
   }
  }
 }
 void draw(ALLEGRO_BITMAP* image,float x,float y,float dx,float dy,int hidden,bool cap,bool sides,bool front){
  const auto saved=*al_get_current_transform();
  ALLEGRO_TRANSFORM model;
  al_identity_transform(&model);
  model.m[2][0]=dx;model.m[2][1]=dy;model.m[2][2]=0;
  model.m[3][0]=-x;model.m[3][1]=-y;
  al_compose_transform(&model,&saved);
  if(sides&&cap&&(dx||dy)){
   auto back=model;
   al_identity_transform(&back);
   al_translate_transform(&back,dx-x,dy-y);
   al_compose_transform(&back,&saved);
   al_use_transform(&back);
   faces[Front].draw(image);
  }
  al_use_transform(&model);
  if(sides){
   if(dy<0&&!(hidden&2))faces[Top].draw(image);
   if(dy>0)faces[Bottom].draw(image);
   if(dx<0&&!(hidden&4))faces[Left].draw(image);
   if(dx>0&&!(hidden&8))faces[Right].draw(image);
  }
  if(front&&!(hidden&1))faces[Front].draw(image);
  al_use_transform(&saved);
 }
};
