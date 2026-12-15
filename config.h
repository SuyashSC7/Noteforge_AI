#pragma once
#include <cstddef>
#include <filesystem>
#include <string>
#include "prompts.h"

using std::string;
namespace fs= std::filesystem;

const string PYTHON = "/Users/suyashsudhakarchavan/Desktop/projects/noteforge_ai/.venv/bin/python3";
const string SCRIPT = "/Users/suyashsudhakarchavan/Desktop/projects/noteforge_ai/extract.py";

const fs::path CACHE_FILE = "cache/summaries.json";

const fs::path NOTES_CACHE_FILE = "cache/notes.json";

const fs::path OUTPUT_ROOT = "output";

const size_t PLAN_TOKEN_LIMIT = 4000;