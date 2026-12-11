#pragma once
#include <filesystem>
#include <string>

std::string run_comand(const std::string& cmd , int& status);
std::string shellquote(const std::string& s);
bool savetofile(const std::filesystem::path& path , const std::string& text);
