// Deterministic prefab record creation plan for atomic publishing and recovery. Signed: President.
#pragma once
#include "level_creation.hpp"
#include "prefab_records.hpp"
namespace ps::authoring {
inline LevelPlan prefab_record_plan(const Json& index,const std::string& slug,const std::string& name,const Json& content=Json()){
 if(slug.empty()||slug.size()>48||slug.front()<'a'||slug.front()>'z'||!std::all_of(slug.begin(),slug.end(),[](unsigned char c){return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-';}))throw std::runtime_error("Key: 1–48 lowercase letters, digits or hyphens, beginning with a letter");
 if(name.empty()||name.size()>128||std::any_of(name.begin(),name.end(),[](unsigned char c){return c<32||c==127;}))throw std::runtime_error("Name: 1–128 bytes without control characters");
 if(index.at("format")!=1||!index.at("records").is_array()||index["records"].size()>4095)throw std::runtime_error("Unsupported or full project index");
 LevelPlan plan;plan.index=index;plan.id="prefab:user-"+slug;auto file="records/prefab-user-"+slug+".json";
 auto fold=[](std::string value){std::transform(value.begin(),value.end(),value.begin(),[](unsigned char c){return char(std::tolower(c));});return value;};
 for(const auto& entry:index["records"])if(fold(entry.at("id").get<std::string>())==fold(plan.id)||fold(entry.at("file").get<std::string>())==fold(file))throw std::runtime_error("Prefab key or file is already registered");
 Json record={{"version",1},{"kind","prefab"},{"id",plan.id},{"name",name},{"nodes",Json::array()}};if(!content.is_null()){prefab_require(content.is_object()&&prefab_text(content,"id")==plan.id&&prefab_text(content,"name")==name,"Captured prefab identity differs from creation request");record=content;}validate_prefab(record);
 plan.index["records"].push_back({{"id",plan.id},{"file",file}});plan.files["database/"+file]=record.dump(2)+'\n';
 if(plan.index.dump(2).size()+1>1024*1024)throw std::runtime_error("Creation index exceeds recovery limit");return plan;
}
}
