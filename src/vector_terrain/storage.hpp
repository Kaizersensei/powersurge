// Conflict-aware vector document replacement. Signed: President.
#pragma once
#include <filesystem>
#include <string>
namespace ps::vector_terrain {
std::string read_document(const std::filesystem::path& path);
void save_document(const std::filesystem::path& path,const std::string& expected,const std::string& document);
}
