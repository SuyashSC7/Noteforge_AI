#pragma once
#include <filesystem>
#include <string>
#include <vector>

std::string extract_text(const std::filesystem::path& p) ;
std::vector<std::filesystem::path> findtextfile(const std::string& folder);
bool is_supported_ext(const std::filesystem::path& p);
