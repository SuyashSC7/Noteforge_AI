#pragma once
#include <cstddef>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "config.h"

extern std::set<std::string> STOP_WORDS;

extern nlohmann::json history;

struct Chunk{
    string filename;
    size_t index;
    string text;
    size_t tokens;
    string summary;
    bool useful;
};

extern std::vector<Chunk> chunks;
extern std::vector<std::pair<std::string, std::string>> documents;

extern std::size_t total_token;

std::size_t estimate_tokens( const std::string& text );
std::vector<std::size_t> retrieve(const std::string& questions, std::size_t token_limit);
std::size_t adjust_to_char_boundary(const std::string& text, std::size_t pos);
std::string build_excerpts(const std::vector<std::size_t>& picked);
std::string chat_with_retrieval(const std::string& question);
void readfile(const std::filesystem::path& p);
void summarize_all_chunks();
void generate_notes_large();
std::vector<std::size_t> select_sample(std::size_t token_limit);
void reload_folder(const std::string& folder);
std::string planning_material(std::size_t token_limit);
std::vector<std::string> document_names();