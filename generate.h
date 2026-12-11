#pragma once
#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>

void generate(const std::string& instructions, const std::filesystem::path& outfile, const std::string& excerpts = "");
nlohmann::json parsequiz(const std::string& response);
nlohmann::json validate_quiz(const nlohmann::json& questions);
int readchoice();
void quiz(const std::string& excerpts = "");
