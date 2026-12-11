#pragma once
#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>

extern std::filesystem::path root_folder;

extern nlohmann::json agent_msgs;

bool safe_path(const std::filesystem::path& root, const std::string& requested, std::filesystem::path& out);
bool confirm(const std::string& question);
std::string tool_list_files();
std::string tool_read_file(const nlohmann::json& args);
std::string tool_write_file(const nlohmann::json& args);
std::string tool_move_file(const nlohmann::json& args);
std::string run_tool(const std::string& name, const nlohmann::json& args);
nlohmann::json build_tools();
std::string run_agent(const std::string& user_request);
