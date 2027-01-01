// Native file/document authority shared by all authoring views. Signed: President.
#pragma once
#include "../foundation/foundation.hpp"
#include <nlohmann/json.hpp>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <map>
#include <set>
#include <utility>
namespace ps::authoring {
using Json=nlohmann::json;namespace fs=std::filesystem;
using Read=std::function<std::string(const std::string&)>;
Json parse(const std::string&);
std::vector<Json> read_records(const Read&);
void append_level_files(std::vector<Json>& records,const fs::path& root,const Read& read={},std::vector<std::string>* warnings=nullptr);
std::vector<Json> project_records(const fs::path& root,std::vector<std::string>* warnings=nullptr);
struct LevelShareInfo {
 std::set<std::string> files,definitions,issues;
};
LevelShareInfo level_share_info(const fs::path& root,const Json& level,const std::vector<Json>& records);
bsl::Catalog compile(const std::vector<Json>&);
std::string read_file(const fs::path&);
// Graphite: read one saved level layout without mutating the session registry or drafts.
Json saved_wall_layout(const fs::path& root,const std::string& id,const std::string& scene);
void atomic_file(const fs::path&,const std::string&);
struct Entry {std::string id,file,kind,name,storage;};
struct PrefabDependencyDiagnostic {std::string kind,id,status;};
struct PrefabInstanceEdit;
struct RetainedPrefab {std::string id,file,name,source;};
struct PrefabRecoveryInfo {std::string level,placement,file,error;};
struct Document {
 const std::string id,file;std::string baseline,source,merge,error;
 struct HistoryState {std::string source;uint64_t applied_order=0,step_order=0;bool coordinated=false;uint64_t expected_parent=0;};
 explicit Document(std::string identity,std::string path):id(std::move(identity)),file(std::move(path)){}std::vector<HistoryState> undo,redo;uint64_t history_applied_order=0;
 bool external=false,recovery=false;std::string checkpoint;
 bool dirty()const{return source!=baseline;}
};
struct WorkspaceLifetime {bool alive=true;};
class Workspace {
 std::map<fs::path,std::pair<fs::file_time_type,unsigned>> poll_stamps_;
 bool index_external_=false;
 std::shared_ptr<WorkspaceLifetime> lifetime_=std::make_shared<WorkspaceLifetime>();
 fs::path root_,cache_;std::string project_baseline_;std::vector<Entry> entries_;std::map<std::string,std::shared_ptr<Document>> documents_;
 mutable std::map<std::string,std::pair<uintmax_t,fs::file_time_type>> validated_color_assets_;
 void owns(const Document&)const;fs::path source_path(const std::string&)const;fs::path draft_path(const std::string&)const;
 void refresh_index();
 void preflight_prefab_change(const Document&,const Json&)const;
 std::vector<Json> candidate(const Document* replacement,std::map<std::string,std::string>* inputs=nullptr)const;
public:
 Workspace(fs::path project_root,fs::path recovery_root);
 ~Workspace(){lifetime_->alive=false;}
 Workspace(const Workspace&)=delete;Workspace& operator=(const Workspace&)=delete;
 Workspace(Workspace&&)=delete;Workspace& operator=(Workspace&&)=delete;
 std::weak_ptr<const WorkspaceLifetime> lifetime_token()const{return lifetime_;}
 const fs::path& root()const{return root_;}const fs::path& cache()const{return cache_;}
 const std::vector<Entry>& entries()const{return entries_;}
 std::shared_ptr<Document> open(const std::string& id);
 void edit(Document&,const std::string&,const std::string& group={});
 void finish_edits();bool undo(Document&);bool redo(Document&);
 /* Coordinated history is owned and replayed by the corresponding group transaction. */
 bool edit_coordinated(Document&,const std::string& expected,const std::string& source,uint64_t order);
 bool undo_coordinated(Document&,uint64_t order,const std::string& expected);
 bool redo_coordinated(Document&,uint64_t order,const std::string& expected);
 bool discard_coordinated_redo(Document&,uint64_t order,const std::string& expected);
 // Discard the selected undone step and redo states that depend on it.
 bool can_discard_coordinated_branch(const Document&,uint64_t order)const;
 bool discard_coordinated_branch(Document&,uint64_t order);
 bool can_clear_coordinated_history(const Document&)const;
 bool clear_coordinated_history(Document&);
 std::vector<Json> background_preview_records()const;
 void verify_source(const Document&)const;
 std::vector<PrefabDependencyDiagnostic> prefab_report(const Document&,const Json* definition_override=nullptr,std::map<std::string,std::pair<int,int>>* image_dimensions=nullptr)const;
 std::vector<std::string> prefab_material_ids()const;
 void preflight_prefab_placement(const Document&,const Json& level,const Json& definition)const;
 void validate(Document&)const;void save(Document&);void save_all();
 void poll();void reload(Document&,bool discard=false);
 void checkpoint();void recover(Document&);
 std::vector<PrefabRecoveryInfo> list_prefab_edits()const;
 bool has_prefab_edit(const std::string& level,const std::string& placement)const;
 void checkpoint_prefab_edit(const PrefabInstanceEdit&,std::string& revision);
 PrefabInstanceEdit recover_prefab_edit(const std::string& level,const std::string& placement,std::string& revision)const;
 void discard_prefab_edit(const std::string& level,const std::string& placement,const std::string& revision);
 void stage_prefab_instance_update(const std::string& level,const std::string& placement,const std::string& revision);
 void stage_prefab_instance_copy(const std::string& level,const std::string& placement,const std::string& revision,const std::string& target);
 bool creation_pending()const;
 void recover_creation();
 std::string create_level(const std::string& slug,const std::string& name,const std::string& parent="");
 std::string create_level_file(const std::string& slug,const std::string& name);
 std::vector<RetainedPrefab> retained_prefabs()const;
 void restore_prefab_to_library(const RetainedPrefab&);
 void remove_prefab_from_library(const std::string& id,const std::string& expected_source);
 std::string create_prefab(const std::string& slug,const std::string& name,const std::string& terrain_capture={},const Json& decoration_capture=Json(),const std::string& source_level={},const Json& definition_copy=Json(),const std::string& edit_level={},const std::string& edit_placement={},const std::string& edit_revision={});
 std::string create_background(const std::string& kind,const std::string& slug,const std::string& name,const std::string& owner="",const std::string& source="");
 void attach_background(const std::string& level,const std::string& composition);
 bool dirty()const;bool pending()const;std::vector<std::string> usages(const std::string&)const;
};
}
