// Database-owned object definitions; runtime and prefab spawning remain separate. Signed: President.
#pragma once
#include "documents.hpp"
#include <cmath>
#include <map>
#include <stdexcept>
#include <utility>
#include <string>
#include <vector>
namespace ps::authoring {
struct ObjectParameterDefinition {std::string key,type;bool bounded=false;double minimum=0,maximum=0;};
struct ObjectTemplateDefinition {
 std::string id,name,script_class,reference_policy="unresolved";
 bool allow_unknown_parameters=false,interact_event=false;
 std::map<std::string,ObjectParameterDefinition> parameters;
};
inline void object_require(bool okay,const char* message){if(!okay)throw std::runtime_error(message);}
inline std::string object_text(const Json& value,const char* key,size_t max){
 object_require(value.is_object()&&value.contains(key)&&value.at(key).is_string(),"Object template text field required");auto text=value.at(key).get<std::string>();object_require(!text.empty()&&text.size()<=max,"Invalid object template text length");for(unsigned char c:text)object_require(c>=32&&c!=127,"Invalid object template text character");return text;
}
inline bool object_flag(const Json& value,const char* key,bool fallback=false){if(!value.contains(key))return fallback;object_require(value.at(key).is_boolean(),"Object template flag must be boolean");return value.at(key).get<bool>();}
inline bool object_key_valid(const std::string& key){if(key.empty()||key.size()>=64)return false;for(unsigned char c:key)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'))return false;return true;}
inline ObjectTemplateDefinition object_template_definition(const Json& record){
 object_require(record.is_object()&&record.value("kind",std::string{})=="object_template","Expected object template record");object_require(record.contains("version")&&record.at("version").is_number_integer()&&record.at("version")==1,"Unsupported object template version");ObjectTemplateDefinition result;result.id=object_text(record,"id",256);result.name=object_text(record,"name",256);result.script_class=object_text(record,"script_class",127);object_require(result.id.rfind("object:",0)==0&&result.id.size()>7,"Object template ID must begin with object:");
 result.allow_unknown_parameters=object_flag(record,"allow_unknown_parameters");result.interact_event=object_flag(record,"interact_event");if(record.contains("reference_policy")){result.reference_policy=object_text(record,"reference_policy",32);object_require(result.reference_policy=="unresolved"||result.reference_policy=="none","Unsupported object reference policy");}
 if(record.contains("parameters")){
  const auto& parameters=record.at("parameters");object_require(parameters.is_array()&&parameters.size()<=4096,"Object template parameters must be an array within host capacity");
  for(const auto& item:parameters){ObjectParameterDefinition field;field.key=object_text(item,"key",63);field.type=object_text(item,"type",16);object_require(object_key_valid(field.key),"Invalid object template parameter key");object_require(field.type=="bool"||field.type=="number","Unsupported object template parameter type");bool minimum=item.contains("minimum"),maximum=item.contains("maximum");object_require(minimum==maximum&&(!minimum||field.type=="number"),"Numeric parameter bounds require minimum and maximum");if(minimum){object_require(item.at("minimum").is_number()&&item.at("maximum").is_number(),"Object parameter bounds must be numeric");field.minimum=item.at("minimum").get<double>();field.maximum=item.at("maximum").get<double>();object_require(std::isfinite(field.minimum)&&std::isfinite(field.maximum)&&field.minimum<=field.maximum,"Invalid object parameter bounds");field.bounded=true;}object_require(result.parameters.emplace(field.key,std::move(field)).second,"Duplicate object template parameter");}
 }
 return result;
}
inline std::map<std::string,ObjectTemplateDefinition> compile_object_templates(const std::vector<Json>& records){std::map<std::string,ObjectTemplateDefinition> result;for(const auto& record:records)if(record.is_object()&&record.value("kind",std::string{})=="object_template"){auto value=object_template_definition(record);auto id=value.id;object_require(result.emplace(id,std::move(value)).second,"Duplicate object template identity");}return result;}
inline bool object_template_parameter_allowed(const ObjectTemplateDefinition& definition,const Json& parameter){
 if(!parameter.is_object()||!parameter.contains("key")||!parameter.at("key").is_string()||!parameter.contains("type")||!parameter.at("type").is_string()||!parameter.contains("value")) return false;
 auto key=parameter.at("key").get<std::string>();
 auto type=parameter.at("type").get<std::string>();
 if(!object_key_valid(key)) return false;
 const auto& value=parameter.at("value");
 if(type=="bool") { if(!value.is_boolean()) return false; }
 else if(type=="number") { if(!value.is_number()||!std::isfinite(value.get<double>())) return false; }
 else return false;
 auto field=definition.parameters.find(key);
 if(field==definition.parameters.end()) return definition.allow_unknown_parameters;
 if(field->second.type!=type) return false;
 if(type=="number"&&field->second.bounded) {
  double number=value.get<double>();
  if(number<field->second.minimum||number>field->second.maximum) return false;
 }
 return true;
}
}
