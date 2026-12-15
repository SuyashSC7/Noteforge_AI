#pragma once
#include <nlohmann/json.hpp>

nlohmann::json get_topics();

std::string to_lower(std::string s);

nlohmann::json validate_topics(const nlohmann::json& raw);

std::string match_source(const std::string& source, const std::vector<std::string>& names);

int days_until(const std::string& date);

bool read_plan_inputs(int& days, double& hours);

std::vector<double> allocate_hours(const nlohmann::json& topics, double total_hours);

nlohmann::json build_schedule(const nlohmann::json& topics, int days, double hours);

std::string fmt(double v, int decimals);

std::string day_label(int day_number);

std::string render_plan(const nlohmann::json& schedule, int days, double hours);

void run_plan();

void show_progress();

void set_done(const std::string& arg, bool value);

nlohmann::json load_plan();

bool inlist(const nlohmann::json& list, const std::string& name);

