#include <iostream>
#include <nlohmann/json.hpp>
#include "plan.h"
#include "context.h"
#include "api.h"
#include "config.h"
#include "prompts.h"
#include "shell.h"
#include "generate.h"
#include <string>
#include <numeric>
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <fstream>
#include <ctime>


using namespace std;
using json= nlohmann::json;
namespace fs= std::filesystem;


json get_topics(){
    string material = planning_material(PLAN_TOKEN_LIMIT);
    if (material.empty()){
        cerr << "no study material loaded\n";
        return json::array();
    }

    json request = json::array();

    request.push_back({
        {"role", "system"}, {"content", TOPICS_PROMPT}
    });
    
    request.push_back({
        {"role", "user"}, {"content", material}
    });


    cout << "extracting topics ...\n";
    string response = askai(request, false, "low", 3000);
    if (response.empty()){
        cerr << "could not get topics\n";
        return json::array();
    }

    // C: cut the JSON array out of the response and parse it (like parsequiz does);
    //    on any problem print an error and return json::array()

    size_t start= response.find('[');
    size_t end= response.rfind("]");
    
    if ( start == string::npos || end == string::npos || end<start){
        cerr << "could not find any topics in the output \n";
        return json::array();
    }

    try{
        json topics = json::parse(response.substr(start,end-start+1));

        if (!topics.is_array()){ cerr<<"not an array\n";return json::array();}

        return topics;
    }
    catch (const json::exception& e){
        cerr<<"could not parse topic"<<e.what()<<"\n";
        return json::array();
    }
}


string match_source(const string& source, const vector<string>& names){
    string s = to_lower(source);
    if (s.empty()) return "unknown";

    // 1. exact match, ignoring upper/lower case
    for (const auto& name : names){
        if (to_lower(name) == s) return name;
    }

    // 2. one contains the other, e.g. "Entrepreneurship" and "Entrepreneurship 1-3.pdf"
    for (const auto& name : names){
        string n = to_lower(name);
        if (n.find(s) != string::npos || s.find(n) != string::npos) return name;
    }

    // 3. nothing fits
    return "unknown";
}


json validate_topics(const json& raw){
    json clean = json::array();
    set<string> seen;

    vector<string> names = document_names();
    for (size_t i = 0; i < raw.size(); i++){
        const json& t = raw[i];
        string n = "topic " + to_string(i + 1) + " skipped: ";


        if (!t.is_object() || !t.contains("topic") || !t.contains("source") || !t.contains("importance")
            || !t["topic"].is_string() || !t["source"].is_string() || !t["importance"].is_number_integer()){
            cerr << n << "wrong shape\n";
            continue;
        }

        string name = t["topic"].get<string>();
        if (name.empty()){
            cerr << n << "name of topic empty\n";
            continue;
        }


        int imp = t["importance"].get<int>();
        if (!(imp == 1 || imp == 2 || imp ==3)){
            imp = 2;
        }

        string key = to_lower(name);
        if (seen.count(key) != 0){
            cerr << n << "duplicate topic\n";
            continue;
        }
        seen.insert(key);

        clean.push_back({
            {"topic", name},
            {"source", match_source(t["source"].get<string>(), names)},
            {"importance", imp}
        });
    }
    return clean;
}


int days_until(const string& date){
    int y, m, d;
    if (sscanf(date.c_str(), "%d-%d-%d", &y, &m, &d) != 3) return -1;

    if (y > 2100 || y < 2000){
        cerr << "year must be between 2000 and 2100\n";
        return -1;
    }

    if (m > 12 || m < 1){
        cerr << "no such month exist\n";
        return -1;
    }

    if (d > 31 || d < 1){
        cerr << "no such date exist\n";
        return -1;
    }

    tm exam = {};
    exam.tm_year = y - 1900;        // tm counts years from 1900
    exam.tm_mon  = m - 1;           // and months from 0
    exam.tm_mday = d;
    exam.tm_hour = 12;              // noon avoids daylight-saving edge cases
    time_t exam_t = mktime(&exam);

    if (exam_t == -1) return -1;

    if (exam.tm_mday != d || exam.tm_mon != m - 1) return -1;

    time_t now = time(nullptr);
    tm today = *localtime(&now);
    today.tm_hour = 12; today.tm_min = 0; today.tm_sec = 0;
    time_t today_t = mktime(&today);

    return (int)llround(difftime(exam_t, today_t) / 86400.0);
}


bool read_plan_inputs(int& days, double& hours){
    string line;

    // 1. exam date
    while (true){
        cout << "exam date (YYYY-MM-DD, or q to cancel): ";
        if (!getline(cin, line)) return false;      // input ended
        if (line == "q" || line == "Q") return false;

        int d = days_until(line);
        if (d < 1){
            cout << "please give a real date that is at least tomorrow, like 2027-01-20\n";
            continue;
        }
        days = d;
        break;
    }

    // 2. hours per day
    while (true){
        cout << "study hours per day (0.5 to 16, or q to cancel): ";
        if (!getline(cin, line)) return false;
        if (line == "q" || line == "Q") return false;

        double h;
        try{
            h = stod(line);
        }
        catch (...){
            cout << "please type a number, for example 2.5\n";
            continue;
        }

        if (!(h >= 0.5 && h <= 16)){
            cout << "hours must be between 0.5 and 16\n";
            continue;
        }
        hours = h;
        break;
    }

    return true;
}

vector<double> allocate_hours(const json& topics, double total_hours){
    if (topics.empty()) return {};

    vector<double> result;
    int total_imp = 0;

    for (const auto& topic : topics){
        total_imp += topic["importance"].get<int>();
    }

    if (total_imp == 0) return {};

    for (const auto& topic : topics){
        double hrs = total_hours * topic["importance"].get<int>() / total_imp;
        result.push_back(hrs);
    }

    return result;
}


json build_schedule(const json& topics, int days, double hours){
    json schedule = json::array();
    if (topics.empty() || days < 1) return schedule;

    int revision_days = (days >= 4) ? max(1, days / 5) : 0;
    int study_days = days - revision_days;

    vector<double> remaining = allocate_hours(topics, study_days * hours);

    if (remaining.size() != topics.size()) return schedule;


    size_t i = 0;                       // the topic we are currently placing

    for (int d = 1; d <= study_days; d++){
        json items = json::array();
        double capacity = hours;

        while (capacity > 0.01 && i < topics.size()){
            double take = min(capacity, remaining[i]);

            items.push_back({
                {"topic",  topics[i]["topic"]},
                {"source", topics[i]["source"]},
                {"hours", round(take * 100) / 100}
            });

            capacity -= take;
            remaining[i] -= take;

            if (remaining[i] < 0.01) i++;
            
        }

        schedule.push_back({{"day", d}, {"type", "study"}, {"items", items}});
    }

    if (revision_days > 0){
        vector<size_t> order(topics.size());
        iota(order.begin(), order.end(), 0);
        
        stable_sort(order.begin(), order.end(), [&](size_t a, size_t b){
            return topics[a]["importance"].get<int>() > topics[b]["importance"].get<int>();
        });

        for (int r = 0; r < revision_days; r++){
            json items = json::array();

            for (size_t k = r; k < order.size(); k += revision_days){
                items.push_back({
                    {"topic", topics[order[k]]["topic"]},
                    {"source", topics[order[k]]["source"]}
                });
            }
            if (!items.empty()){
                for (auto& it : items) it["hours"] = round(hours / items.size() * 100) / 100;
            }

            schedule.push_back({{"day", study_days + r + 1}, {"type", "revision"}, {"items", items}});
        }
    }
    return schedule;
}


string fmt(double v, int decimals){
    ostringstream s;
    s << fixed << setprecision(decimals) << v;
    return s.str();
}

string day_label(int day_number, time_t start){
    time_t t = start + (time_t)(day_number - 1) * 86400;
    tm local = *localtime(&t);
    char buf[32];
    strftime(buf, sizeof(buf), "%a %d %b", &local);
    return buf;
}

bool in_list(const json& list, const string& name){
    for (const auto& x : list) if (x.is_string() && x.get<string>() == name) return true;
    return false;
}

string render_plan(const json& schedule, int days, double hours, const json& done, time_t start){
    string out = "# Study plan\n\n";
    out += to_string(days) + " days until the exam, " + fmt(hours, 1) + " hours per day.\n\n";

    for (const auto& day : schedule){
        int n = day["day"].get<int>();
        out += "## Day " + to_string(n) + " - " + day_label(n, start)
             + " (" + day["type"].get<string>() + ")\n\n";

        for (const auto& it : day["items"]){
            string name = it["topic"].get<string>();
            out += string("- [") + (in_list(done, name) ? "x" : " ") + "] " + name
                 + " (" + it["source"].get<string>() + ") - "
                 + fmt(it["hours"].get<double>(), 2) + " h\n";
        }
        out += "\n";
    }
    return out;
}


json load_plan(){
    ifstream file("output/plan.json");
    if (!file){
        cerr << "no plan found, type plan first\n";
        return json();
    }

    json plan;
    try{
        plan = json::parse(file);
    }
    catch (const json::exception&){
        cerr << "plan.json is damaged, run plan again\n";
        return json();
    }

    if (!plan.is_object()
        || !plan.contains("topics")   || !plan["topics"].is_array()
        || !plan.contains("schedule") || !plan["schedule"].is_array()
        || !plan.contains("days")     || !plan["days"].is_number_integer()
        || !plan.contains("hours")    || !plan["hours"].is_number()){
        cerr << "plan.json is damaged, run plan again\n";
        return json();
    }

    // older plan files may not have these two fields yet
    if (!plan.contains("done") || !plan["done"].is_array())
        plan["done"] = json::array();
    if (!plan.contains("start") || !plan["start"].is_number_integer())
        plan["start"] = (long long)time(nullptr);

    return plan;
}

void run_plan(){
    int days;
    double hours;
    if (!read_plan_inputs(days, hours)){
        cout << "plan cancelled\n";
        return;
    }

    json topics = get_topics();
    if (topics.empty()){
        cerr << "no topics found, so no plan was made\n";
        return;
    }
    cout << topics.size() << " topics found\n";

    json schedule = build_schedule(topics, days, hours);

    if (schedule.empty()){
        cerr << "schedule is empty.\n";
        return;
    }


    time_t start = time(nullptr);
    bool flag = savetofile("output/plan.md",
                        render_plan(schedule, days, hours, json::array(), start));

    json saved = {
        {"days", days},
        {"hours", hours},
        {"start", (long long)start},
        {"topics", topics},
        {"schedule", schedule}
    };
    if (savetofile("output/plan.json", saved.dump(2)))
        cout << "plan data saved to output/plan.json\n";
}


bool save_plan(const json& plan){
    return savetofile("output/plan.json", plan.dump(2));
}

void show_progress(){
    json plan = load_plan();
    if (plan.is_null()) return;

    const json& topics = plan["topics"];
    size_t finished = 0;
    for (size_t i = 0; i < topics.size(); i++){
        string name = topics[i]["topic"].get<string>();
        bool d = in_list(plan["done"], name);
        if (d) finished++;
        cout << i + 1 << ". [" << (d ? "x" : " ") << "] " << name
             << "  (" << topics[i]["source"].get<string>() << ")\n";
    }
    cout << finished << " of " << topics.size() << " topics done\n";
}

void set_done(const string& arg, bool value){
    json plan = load_plan();
    if (plan.is_null()) return;

    const json& topics = plan["topics"];
    int n;
    try { n = stoi(arg); }
    catch (...) { cerr << "usage: done <number>   (see the numbers with: progress)\n"; return; }
    if (n < 1 || n > (int)topics.size()){ cerr << "no topic with that number\n"; return; }

    string name = topics[n - 1]["topic"].get<string>();

    json updated = json::array();
    for (const auto& d : plan["done"])
        if (d.get<string>() != name) updated.push_back(d);
    if (value) updated.push_back(name);
    plan["done"] = updated;

    if (!save_plan(plan)) return;
    savetofile("output/plan.md",
        render_plan(plan["schedule"], plan["days"].get<int>(), plan["hours"].get<double>(),
                    plan["done"], (time_t)plan["start"].get<long long>()));
    cout << (value ? "marked done: " : "marked not done: ") << name << '\n';
}