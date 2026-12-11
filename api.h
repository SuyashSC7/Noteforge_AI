#pragma once
#include <nlohmann/json.hpp>
#include <string>

std::string askai(const nlohmann::json&history, bool show=true);
nlohmann::json ask_with_tools(const nlohmann::json& messages, const nlohmann::json& tools);
