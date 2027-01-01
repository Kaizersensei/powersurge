#pragma once
#include "records.hpp"
#include <filesystem>
#include <functional>
namespace ps::walls {
std::filesystem::path checked_source(const std::filesystem::path&,const std::string&);
void validate_sources(const std::filesystem::path&,const Layout&);
void preview(const Json&,unsigned long long expected,const std::function<void()>& before_commit={});
const Layout& current();
const std::string& loaded_document();
}
