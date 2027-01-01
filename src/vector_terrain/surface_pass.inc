// Registered normal lighting for vector surface materials. Signed: Graphite.
struct SurfaceStyle {
 ps::lighting::Settings settings;
 Bitmap normals{nullptr,al_destroy_bitmap}, orm_emission{nullptr,al_destroy_bitmap};
 std::array<float,2> color_extent{},normal_extent{},properties_extent{};
 float metallic=0,ambient_occlusion=1;
 bool pbr=false;
};

const char vector_surface_shader[]=FRAGMENT_SHADER_GLSL_PREFIX("highp") R"GLSL(
uniform sampler2D tex,vector_normals,vector_properties;
uniform vec2 color_extent,normal_extent,properties_extent,uv_scale,uv_offset;
uniform vec3 light_direction,light_color,ambient_color;
uniform float angle,normal_strength,roughness,specular,emission_energy,light_energy,ambient_energy,brightness,metallic,ambient_occlusion;
uniform bool directx,pbr;
)GLSL"
#include "../lighting/shading.inc"
R"GLSL(
float geometry_term(float cosine,float k){return cosine/max(cosine*(1.0-k)+k,.0001);}
vec3 physically_lit(vec3 base,vec3 n,vec4 mask){
 vec3 color=linearize(base);
 float m=clamp(metallic*mask.b,0.,1.);
 float r=clamp(roughness*mask.g,.045,1.);
 float ao=clamp(ambient_occlusion*mask.r,0.,1.);
 vec3 view=vec3(0.,0.,1.);
 vec3 half_vector=normalize(light_direction+view);
 float nl=max(dot(n,light_direction),0.);
 float nv=max(dot(n,view),.0001);
 float nh=max(dot(n,half_vector),0.);
 float hv=clamp(dot(half_vector,view),0.,1.);
 vec3 f0=mix(vec3(.04),color,m);
 vec3 fresnel=f0+(1.-f0)*pow(1.-hv,5.);
 float alpha=r*r;
 float alpha2=alpha*alpha;
 float denominator=nh*nh*(alpha2-1.)+1.;
 float distribution=alpha2/max(3.141593*denominator*denominator,.0000001);
 float k=(r+1.)*(r+1.)*.125;
 float geometry=geometry_term(nv,k)*geometry_term(nl,k);
 vec3 diffuse=(1.-fresnel)*(1.-m)*color/3.141593;
 vec3 specular_light=fresnel*geometry*distribution/max(4.*nl*nv,.0001);
 vec3 direct=(diffuse+specular_light)*linearize(light_color)*light_energy*nl;
 vec3 ambient=color*(1.-m*.85)*linearize(ambient_color)*ambient_energy*ao;
 return encode(direct+ambient+color*emission_energy*mask.a);
}
void main(){
 float c=cos(angle),s=sin(angle);
 vec2 p=vec2(v_texcoord.x/color_extent.x,1.0-v_texcoord.y/color_extent.y)-.5;
 vec2 q=fract(vec2(c*p.x+s*p.y,-s*p.x+c*p.y)*uv_scale+.5+uv_offset);
 vec2 uv=vec2(q.x,1.0-q.y);
 vec4 base=texture2D(tex,uv*color_extent);
 if(base.a<=0.0)discard;
 vec3 n=texture2D(vector_normals,uv*normal_extent).rgb*2.0-1.0;
 n.y*=directx?-1.0:1.0;
 vec2 xy=vec2(n.x,-n.y)*sign(uv_scale)*normal_strength;
 vec3 face=normalize(v_color.rgb*2.0-1.0);
 vec3 tangent=abs(face.z)>.5?vec3(1.,0.,0.):vec3(-face.y,face.x,0.);
 vec3 bitangent=cross(face,tangent);
 vec3 detail=vec3(c*xy.x-s*xy.y,s*xy.x+c*xy.y,max(n.z,.0001));
 vec3 normal=normalize(tangent*detail.x+bitangent*detail.y+face*detail.z);
 vec3 lit=pbr?physically_lit(base.rgb/base.a,normal,texture2D(vector_properties,uv*properties_extent)):
              shade_surface(base.rgb/base.a,normal,roughness,specular,emission_energy);
 float alpha=base.a*v_color.a;
 gl_FragColor=vec4(clamp(lit*brightness,0.,1.)*alpha,alpha);
}
)GLSL";

std::array<float,2> bitmap_extent(ALLEGRO_BITMAP* image){
 int w=0,h=0;
 al_get_opengl_texture_size(image,&w,&h);
 require(w>0&&h>0,"Vector lighting texture storage unavailable");
 return {float(al_get_bitmap_width(image))/w,float(al_get_bitmap_height(image))/h};
}

class SurfacePass {
public:
 SurfacePass(const SurfaceStyle* style,float brightness){
  if(!style)return;
  constexpr auto name="__ps_vector_surface_v1";
  auto* shader=shader_exists(name)?shader_get(name):nullptr;
  if(!shader){
   if(compile_failed_)return;
   char error[512]{};
   shader=shader_try_create(name,vector_surface_shader,error,sizeof error);
   if(!shader){
    logfile_message("Vector normal lighting unavailable: %s",error);
    compile_failed_=true;
    return;
   }
  }
  previous_=shader_get_active();
  actual_=al_get_current_shader();
  const auto& v=style->settings;
  ps::lighting::detail::bind_light(shader,v);
  shader_set_float(shader,"angle",v.rotation*float(3.14159265358979323846/180));
  shader_set_float(shader,"normal_strength",v.strength);
  shader_set_float(shader,"roughness",v.roughness);
  shader_set_float(shader,"specular",v.specular);
  shader_set_float(shader,"emission_energy",v.emission);
  shader_set_float(shader,"brightness",brightness);
  shader_set_bool(shader,"directx",v.directx);
  const float uv_scale[]={v.scale_x,v.scale_y},uv_offset[]={v.offset_x,v.offset_y};
  shader_set_float_vector(shader,"uv_scale",2,uv_scale);
  shader_set_float_vector(shader,"uv_offset",2,uv_offset);
  shader_set_float_vector(shader,"color_extent",2,style->color_extent.data());
  shader_set_float_vector(shader,"normal_extent",2,style->normal_extent.data());
  shader_set_bool(shader,"pbr",style->pbr);
  shader_set_float(shader,"metallic",style->metallic);
  shader_set_float(shader,"ambient_occlusion",style->ambient_occlusion);
  shader_set_float_vector(shader,"properties_extent",2,style->properties_extent.data());
  if(shader_set_active(shader)&&al_set_shader_sampler("vector_normals",style->normals.get(),1)&&
     al_set_shader_sampler("vector_properties",style->pbr?style->orm_emission.get():style->normals.get(),2))active_=true;
  else restore();
 }
 ~SurfacePass(){if(active_)restore();}
 SurfacePass(const SurfacePass&)=delete;
 SurfacePass& operator=(const SurfacePass&)=delete;
 bool active()const{return active_;}
private:
 void restore(){shader_set_active(previous_);al_use_shader(actual_);}
 static inline bool compile_failed_=false;
 const shader_t* previous_=nullptr;
 ALLEGRO_SHADER* actual_=nullptr;
 bool active_=false;
};

std::optional<ps::lighting::Settings> vector_level_light(const ps::authoring::RenderRegistry& registry){
 const auto* level=ps::authoring::world_snapshot().levels.by_scene(bsl_engine_level_file());
 if(!level)return {};
 const auto attached=registry.level_profiles.find(level->id);
 if(attached==registry.level_profiles.end()||attached->second.empty())return {};
 const auto& profile=registry.profiles.at(attached->second);
 if(profile.driver!="static")return {};
 if(!profile.sun.empty())return ps::lighting::detail::light_settings(registry,profile.sun,profile.id);
 ps::lighting::Settings light;light.energy=0;light.ambient_energy=float(profile.energy);
 std::copy(profile.ambient.begin(),profile.ambient.end(),light.ambient.begin());
 return light;
}

cell::MaterialTexture load_role(const ps::authoring::Json& maps,const char* channel,const std::string& id){
 const auto file=maps.value(channel,ps::authoring::Json{});
 if(file.is_string())try{return ps::lighting::detail::normal_data(file.get<std::string>());}
 catch(const std::exception& e){logfile_message("Vector material '%s' %s: %s. Using scalar value.",id.c_str(),channel,e.what());}
 return {1,1,{{255,255,255,255}}};
}

cell::MaterialTexture pack_properties(const ps::authoring::Json& maps,const std::string& id){
 const std::array<cell::MaterialTexture,4> sources={load_role(maps,"ao",id),load_role(maps,"roughness",id),
                                                   load_role(maps,"metallic",id),load_role(maps,"emission",id)};
 int w=1,h=1;
 for(const auto& source:sources){w=std::max(w,source.w);h=std::max(h,source.h);}
 cell::MaterialTexture packed{w,h,std::vector<cell::MaterialPixel>(size_t(w)*h)};
 for(int y=0;y<h;++y)for(int x=0;x<w;++x){
  auto read=[&](size_t index){
   const auto& image=sources[index];
   return image.pixels[(y*image.h/h)*image.w+x*image.w/w].r;
  };
  packed.pixels[y*w+x]={read(0),read(1),read(2),read(3)};
 }
 return packed;
}

void prepare_surface_styles(std::map<std::string,std::shared_ptr<SurfaceStyle>>& styles,
                            const std::map<std::string,std::shared_ptr<Texture>>& images,
                            const std::map<std::string,std::shared_ptr<SurfaceStyle>>* previous_styles,
                            const std::map<std::string,std::shared_ptr<Texture>>* previous_images){
 using ps::authoring::Json;
 const auto& registry=ps::authoring::render_snapshot();
 const auto light=vector_level_light(registry);
 if(!light)return;
 for(const auto& item:registry.libraries)for(const auto& material:item.second.materials){
  auto id=material.at("id").get<std::string>();
  auto image=images.find(id);
  if(image==images.end())continue;
  const auto program=material.value("shader",Json{});
  if(!program.is_string()||!material.value("lighting",Json::object()).value("receive",false))continue;
  const auto preset=registry.shaders.find(program.get<std::string>());
  if(preset==registry.shaders.end())continue;
  const bool pbr=preset->second.program=="builtin:surface-pbr";
  if(!pbr&&preset->second.program!="builtin:terrain-lit")continue;
  if(previous_styles&&previous_images){
   const auto previous=previous_styles->find(id);
   const auto texture=previous_images->find(id);
   if(previous!=previous_styles->end()&&texture!=previous_images->end()&&texture->second==image->second){
    styles.emplace(id,previous->second);
    continue;
   }
  }
  try{
   auto style=std::make_shared<SurfaceStyle>();
   style->pbr=pbr;
   style->settings=ps::lighting::detail::material_settings(registry,material);
   if(pbr){
    auto number=[&](const char* key){
     return material.value("parameters",Json::object()).value(key,preset->second.parameters.at(key).at("default")).get<float>();
    };
    style->settings.strength=number("normal_strength");
    style->settings.roughness=number("roughness");
    style->settings.emission=number("emission_energy");
    style->metallic=number("metallic");style->ambient_occlusion=number("ambient_occlusion");
    const auto packed=pack_properties(material.value("maps",Json::object()),id);
    style->orm_emission=std::move(upload(cell::Material{},packed)->image);
    style->properties_extent=bitmap_extent(style->orm_emission.get());
   }
   style->settings.angle=light->angle;style->settings.elevation=light->elevation;
   style->settings.energy=light->energy;style->settings.ambient_energy=light->ambient_energy;
   style->settings.color=light->color;style->settings.ambient=light->ambient;
   const auto normal=material.value("maps",Json::object()).value("normal",Json{});
   cell::MaterialTexture pixels;
   try{pixels=ps::lighting::detail::normal_data(normal.is_string()?normal.get<std::string>():std::string{});}
   catch(const std::exception& e){
    logfile_message("Vector material '%s': %s. Using a flat normal.",id.c_str(),e.what());
    pixels=ps::lighting::detail::normal_data({});
   }
   style->normals=std::move(upload(cell::Material{},pixels)->image);
   style->color_extent=bitmap_extent(image->second->image.get());
   style->normal_extent=bitmap_extent(style->normals.get());
   styles.emplace(id,std::move(style));
  }catch(const std::exception& e){logfile_message("Vector material '%s': %s. Drawing albedo.",id.c_str(),e.what());}
 }
}
