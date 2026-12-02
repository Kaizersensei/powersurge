// Explicit per-texture patch defaults; applying returns an independent wall copy. Signed: Atlas.
#pragma once
#include "records.hpp"
#include <filesystem>
#include <functional>
#include <utility>
namespace ps::walls::presets {
namespace fs=std::filesystem;
using ImageProbe=std::function<std::pair<int,int>(const fs::path&)>;
struct Snapshot {
 fs::path root;
 std::string source;
 bool exists=false;
 std::string baseline;
 Json document;
};
// One mounted-project owner supplies an actual PNG decoder. No hidden defaults, links or disk refresh.
class Store {
 fs::path root_;
 ImageProbe probe_;
public:
 Store(fs::path mounted_root,ImageProbe actual_png_probe);
 Snapshot load(const std::string& source)const;
 // Exact baseline required; saves only metadata. Optional callback runs before publication.
 Snapshot save(const Snapshot& expected,const Json& wall,const std::function<void()>& before_commit={})const;
 // Copies grid/tiling only. No preset means unchanged. Existing instances never inherit later edits.
 Json apply(const Snapshot&,const Json& wall)const;
 fs::path path(const std::string& source)const;
};
}
