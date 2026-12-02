// Deterministic new background records; existing images are never transaction-owned. Signed: President.
#pragma once
#include "level_creation.hpp"
#include "../environment/background_records.hpp"
namespace ps::authoring {
inline LevelPlan background_record_plan(const Json& index,const std::string& kind,const std::string& slug,const std::string& name,const std::string& owner,const std::string& source,int width,int height,int record_version=2){
 if(record_version!=1&&record_version!=2)throw std::runtime_error("Unsupported background creation version");
 if(slug.empty()||slug.size()>48||slug.front()<'a'||slug.front()>'z'||!std::all_of(slug.begin(),slug.end(),[](unsigned char c){return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-';}))throw std::runtime_error("Key:1–48 lowercase letters/digits/hyphens, beginning with a letter");
 if(name.empty()||name.size()>128||std::any_of(name.begin(),name.end(),[](unsigned char c){return c<32;}))throw std::runtime_error("Name:1–128 bytes without control characters");
 bool layer=kind=="background_layer_template";if(!layer&&kind!="background_composition")throw std::runtime_error("Unsupported background creation kind");
 if(index.at("format")!=1||!index.at("records").is_array()||index["records"].size()>4095)throw std::runtime_error("Unsupported/full project index");
 LevelPlan plan;plan.index=index;std::string prefix=layer?"background-layer:":"background:";std::string file="records/"+std::string(layer?"background-layer-":"background-")+"user-"+slug+".json";plan.id=prefix+"user-"+slug;
 auto folded=[](std::string text){std::transform(text.begin(),text.end(),text.begin(),[](unsigned char c){return char(std::tolower(c));});return text;};for(auto& e:index["records"])if(folded(e.at("id").get<std::string>())==folded(plan.id)||folded(e.at("file").get<std::string>())==folded(file))throw std::runtime_error("Background key/file is already registered");
 Json record={{"version",1},{"kind",kind},{"id",plan.id},{"name",name}};
 if(layer){if(!owner.empty()||!(record_version==1?background::source_path(source):background::authoring_source_path(source))||width<1||height<1||width>4096||height>4096)throw std::runtime_error("Safe PNG source and bounded dimensions required");record["source"]=source;record["frames"]=Json::array({{{"rect",{0,0,width,height}},{"seconds",1}}});record["loop"]=true;record["defaults"]={{"position",{0,0}},{"origin",{0,0}},{"parallax",{0,0}},{"velocity",{0,0}},{"scale",{1,1}},{"tint",{1,1,1}},{"opacity",1},{"repeat",{false,false}},{"visible",true},{"pass","background"}}; /* Frozen creation-v1 defaults, not mutable UI presets. */background::layer_template(record);}
 else {if(owner.rfind("level:",0)!=0||owner.size()>128||!source.empty()||width||height)throw std::runtime_error("Composition requires an owning level only");record["level"]=owner;record["layers"]=Json::array();background::composition(record);}
 plan.index["records"].push_back({{"id",plan.id},{"file",file}});plan.files["database/"+file]=record.dump(2)+'\n';if(plan.index.dump(2).size()+1>1024*1024)throw std::runtime_error("Creation index exceeds1MiB recovery limit");return plan;
}
inline LevelPlan background_journal_plan(const Json& journal){int version=1;if(journal.contains("record_version")){auto& v=journal.at("record_version");if(!v.is_number_integer()||(v!=1&&v!=2))throw std::runtime_error("Unsupported background creation version");version=v.get<int>();}for(auto key:{"width","height"})if(!journal.at(key).is_number_integer()||journal.at(key).get<double>()<0||journal.at(key).get<double>()>4096)throw std::runtime_error("Invalid captured PNG dimensions");return background_record_plan(parse(journal.at("before").get<std::string>()),journal.at("record_kind"),journal.at("slug"),journal.at("name"),journal.at("owner"),journal.at("source"),journal.at("width"),journal.at("height"),version);}
}
