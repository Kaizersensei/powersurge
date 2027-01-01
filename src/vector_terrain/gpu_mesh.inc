// Graphite. Local Z is the extrusion fraction. Use Allegro's existing
// projection shader and supply the oblique projection as a model transform.
// Timestamp pairs allow other profilers to use elapsed queries concurrently.
// Read completed pairs on later layers and skip samples when the ring is full.
#if !defined(ALLEGRO_CFG_OPENGL_ES) && defined(GL_TIMESTAMP)
static unsigned terrain_generation=1;
struct TerrainTimers {
 using Gen=void (APIENTRY*)(GLsizei,GLuint*);
 using Delete=void (APIENTRY*)(GLsizei,const GLuint*);
 using Issue=void (APIENTRY*)(GLuint,GLenum);
 using Ready=void (APIENTRY*)(GLuint,GLenum,GLint*);
 using Result=void (APIENTRY*)(GLuint,GLenum,uint64_t*);
 Gen generate=nullptr;
 Delete release=nullptr;
 Issue stamp=nullptr;
 Ready available=nullptr;
 Result result=nullptr;
 ALLEGRO_DISPLAY* display=al_get_current_display();
 GLuint ids[64]{};
 unsigned write=0,read=0;
 void discard(){
  if(ids[0]&&display==al_get_current_display())release(64,ids);
  ids[0]=0;
  read=write=0;
 }
 TerrainTimers(){
  if(!display || !(al_get_display_flags(display)&ALLEGRO_OPENGL) || al_get_opengl_version()<0x03030000)return;
  generate=reinterpret_cast<Gen>(al_get_opengl_proc_address("glGenQueries"));
  release=reinterpret_cast<Delete>(al_get_opengl_proc_address("glDeleteQueries"));
  stamp=reinterpret_cast<Issue>(al_get_opengl_proc_address("glQueryCounter"));
  available=reinterpret_cast<Ready>(al_get_opengl_proc_address("glGetQueryObjectiv"));
  result=reinterpret_cast<Result>(al_get_opengl_proc_address("glGetQueryObjectui64v"));
  if(generate&&release&&stamp&&available&&result)generate(64,ids);
 }
 ~TerrainTimers(){discard();}
 bool begin(){
  if(!ids[0] || display!=al_get_current_display())return false;
  // Poll the oldest completion only. Query availability can flush a driver
  // command stream, so bound the polling overhead across busy wall layers.
  if(read!=write){
   GLint ready=0;
   available(ids[read+1],GL_QUERY_RESULT_AVAILABLE,&ready);
   if(ready){
    uint64_t a=0,b=0;
    result(ids[read],GL_QUERY_RESULT,&a);
    result(ids[read+1],GL_QUERY_RESULT,&b);
    if(b>=a)ps_perf_add(PS_GPU,double(b-a)*1e-9);
    read=(read+2)%64;
   }
  }
  if((write+2)%64==read)return false;
  stamp(ids[write],GL_TIMESTAMP);
  return true;
 }
 void end(){stamp(ids[write+1],GL_TIMESTAMP);write=(write+2)%64;}
};
#else
static unsigned terrain_generation=1;
struct TerrainTimers {void discard(){}bool begin(){return false;}void end(){}};
#endif

struct TerrainSubmission {
 TerrainTimers& timer;
 explicit TerrainSubmission(TerrainTimers& clock):timer(clock),active(clock.begin()){}
 bool active;
 double start=al_get_time();
 ~TerrainSubmission(){ if(active)timer.end(); ps_perf_add(PS_TERRAIN,al_get_time()-start); }
};

bool mesh_enabled(){
 static const bool enabled=[]{
  const auto* mode=ps_terrain_renderer();
  return mode && (!std::strcmp(mode,"mesh")||!std::strcmp(mode,"direct"));
 }();
 return enabled && al_get_current_display() && al_get_target_bitmap() && !al_is_bitmap_drawing_held() &&
        !(al_get_bitmap_flags(al_get_target_bitmap())&ALLEGRO_MEMORY_BITMAP);
}

// Own depth only in a 1:1, untransformed pass. Other targets keep local depth.
bool direct_terrain_target(ALLEGRO_BITMAP* output,double width,double height){
 static const bool direct=[]{
  auto* mode=ps_terrain_renderer();
  return mode && !std::strcmp(mode,"direct");
 }();
 if(!direct || !mesh_enabled() || renderqueue_owns_depth() ||
    !(al_get_display_flags(al_get_current_display())&ALLEGRO_OPENGL) ||
    al_get_bitmap_width(output)!=width || al_get_bitmap_height(output)!=height ||
    al_get_parent_bitmap(output))return false;
 ALLEGRO_TRANSFORM identity;
 al_identity_transform(&identity);
 if(std::memcmp(&identity,al_get_current_transform(),sizeof identity))return false;
 ALLEGRO_TRANSFORM projection;
 al_identity_transform(&projection);
 al_orthographic_transform(&projection,0,0,-1,float(width),float(height),1);
 if(std::memcmp(&projection,al_get_current_projection_transform(),sizeof projection))return false;
 using GetInteger=void (APIENTRY*)(GLenum,GLint*);
 auto get=reinterpret_cast<GetInteger>(al_get_opengl_proc_address("glGetIntegerv"));
 GLint bits=0;
 if(get)get(GL_DEPTH_BITS,&bits);
 return bits>=16 && !al_get_render_state(ALLEGRO_DEPTH_TEST);
}

struct TerrainGpuMesh {
 std::unique_ptr<ALLEGRO_VERTEX_BUFFER,decltype(&al_destroy_vertex_buffer)> buffer{nullptr,al_destroy_vertex_buffer};
 ALLEGRO_DISPLAY* display=al_get_current_display();
 unsigned generation=terrain_generation;
 ALLEGRO_COLOR tint{};
 float pixels=0;
 bool lit=false,cap=false;
 // Mesh edge order is immutable. Reuse an index list while parallax keeps
 // the same edges facing the camera. Never lock a buffer still in flight.
 std::unique_ptr<ALLEGRO_INDEX_BUFFER,decltype(&al_destroy_index_buffer)> sides{nullptr,al_destroy_index_buffer};
 std::vector<int> visible,staging,indices;
 int count=0;
 void upload(std::vector<ALLEGRO_VERTEX>& vertices){
  if(vertices.empty()||vertices.size()>INT_MAX)return;
  count=int(vertices.size());
  buffer.reset(al_create_vertex_buffer(nullptr,vertices.data(),count,ALLEGRO_PRIM_BUFFER_STATIC));
  if(buffer)ps_perf_count(PS_UPLOADS,1);
 }
};

struct TerrainProjection {
 ALLEGRO_TRANSFORM saved=*al_get_current_transform();
 TerrainProjection(Point corner,Point offset,float front,float rear){
  ALLEGRO_TRANSFORM model;
  al_identity_transform(&model);
  model.m[2][0]=float(offset.x);
  model.m[2][1]=float(offset.y);
  model.m[2][2]=rear-front;
  model.m[3][0]=-float(corner.x);
  model.m[3][1]=-float(corner.y);
  model.m[3][2]=front;
  al_compose_transform(&model,&saved);
  al_use_transform(&model);
 }
 ~TerrainProjection(){al_use_transform(&saved);}
};

void mesh_range(const TerrainGpuMesh& mesh,ALLEGRO_BITMAP* image,int first,int end){
 if(first>=end)return;
 al_draw_vertex_buffer(mesh.buffer.get(),image,first,end,ALLEGRO_PRIM_TRIANGLE_LIST);
 ps_perf_count(PS_DRAWS,1);
 ps_perf_count(PS_VERTICES,end-first);
}
void append_cap(std::vector<ALLEGRO_VERTEX>& vertices,const PreparedShape& shape,float z,ALLEGRO_COLOR tint){
 for(const auto& triangle:shape.triangles)
  for(const auto& p:triangle)
   vertices.push_back({float(p.x),float(p.y),z,float(p.x),float(p.y),tint});
}

bool gpu_front(std::shared_ptr<TerrainGpuMesh>& mesh,const PreparedShape& shape,
               ALLEGRO_BITMAP* texture,Point corner,ALLEGRO_COLOR tint){
 if(!mesh_enabled())return false;
 if(!mesh || mesh->generation!=terrain_generation || mesh->display!=al_get_current_display() || std::memcmp(&tint,&mesh->tint,sizeof tint)){
  auto next=std::make_shared<TerrainGpuMesh>();
  next->tint=tint;
  std::vector<ALLEGRO_VERTEX> vertices;
  vertices.reserve(shape.triangles.size()*3);
  append_cap(vertices,shape,0,tint);
  next->upload(vertices);
  mesh=std::move(next);
 }
 if(!mesh->buffer)return false;
 TerrainProjection transform(corner,{},0,1);
 mesh_range(*mesh,texture,0,mesh->count);
 return true;
}

bool gpu_relief(const DepthMesh& mesh,ALLEGRO_BITMAP* texture,Point corner,Point offset,
                float rear,float pixels,float light,bool lit,bool cap){
 if(!mesh_enabled())return false;
 const auto& shape=*mesh.source;
 auto& gpu=mesh.gpu;
 if(!gpu || gpu->generation!=terrain_generation || gpu->display!=al_get_current_display() || gpu->pixels!=pixels ||
    gpu->lit!=lit || gpu->cap!=cap || gpu->tint.r!=light){
  auto next=std::make_shared<TerrainGpuMesh>();
  next->lit=lit;
  next->cap=cap;
  next->pixels=pixels;
  next->tint.r=light;
  std::vector<ALLEGRO_VERTEX> vertices;
  vertices.reserve((cap?shape.triangles.size()*3:0)+mesh.edges.size()*6);
  if(cap)append_cap(vertices,shape,1,lit?al_map_rgba_f(.5f,.5f,1,1):
      al_map_rgba_f(light*.60f,light*.60f,light*.60f,1));
  for(const auto& edge:mesh.edges){
   double dx=edge.end.x-edge.start.x,dy=edge.end.y-edge.start.y;
   double length=std::hypot(dx,dy);
   if(length==0)length=1;
   float shade=float(.72+.18*std::clamp(-dx/length,-1.,1.));
   auto tint=lit?al_map_rgba_f(float(.5+.5*dy/length),float(.5-.5*dx/length),.5f,1):
                 al_map_rgba_f(light*shade,light*shade,light*shade,1);
   auto v=[&](Point p,double u,float z){
    return ALLEGRO_VERTEX{float(p.x),float(p.y),z,float(u),z*pixels,tint};
   };
   auto a=v(edge.start,edge.u0,0),b=v(edge.end,edge.u1,0);
   auto c=v(edge.end,edge.u1,1),d=v(edge.start,edge.u0,1);
   vertices.insert(vertices.end(),{a,b,c,a,c,d});
  }
  next->upload(vertices);
  gpu=std::move(next);
 }
 if(!gpu->buffer)return false;
 TerrainProjection transform(corner,offset,front_depth,rear);
 auto& ranges=gpu->staging;
 ranges.clear();
 int at=cap?int(shape.triangles.size()*3):0;
 auto include=[&](int start,int end){
  if(!ranges.empty() && ranges.back()==start)ranges.back()=end;
  else {ranges.push_back(start);ranges.push_back(end);}
 };
 if(at)include(0,at);
 for(const auto& edge:mesh.edges){
  const double facing=(edge.end.y-edge.start.y)*offset.x-(edge.end.x-edge.start.x)*offset.y;
  if(!(edge.face&shape.definition.hidden_faces) && facing>1e-8)include(at,at+6);
  at+=6;
 }
 if(ranges.empty())return true;
 if(ranges.size()==2){
  mesh_range(*gpu,texture,ranges.front(),ranges.back());
  return true;
 }
 if(ranges!=gpu->visible){
  auto& indices=gpu->indices;
  indices.clear();
  for(size_t i=0;i<ranges.size();i+=2)
   for(int vertex=ranges[i];vertex<ranges[i+1];++vertex)indices.push_back(vertex);
  gpu->sides.reset(al_create_index_buffer(4,indices.data(),int(indices.size()),ALLEGRO_PRIM_BUFFER_STATIC));
  gpu->visible.swap(ranges);
  if(gpu->sides)ps_perf_count(PS_UPLOADS,1);
 }
 if(!gpu->sides)return false;
 al_draw_indexed_buffer(gpu->buffer.get(),texture,gpu->sides.get(),0,int(gpu->indices.size()),ALLEGRO_PRIM_TRIANGLE_LIST);
 ps_perf_count(PS_DRAWS,1);
 ps_perf_count(PS_VERTICES,gpu->indices.size());
 return true;
}
