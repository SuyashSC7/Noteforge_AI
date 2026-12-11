#include <iostream>
#include <cpr/cpr.h>
#include <nlohmann/json.hpp>
#include <string>
#include <cstdlib>
#include <sstream>
#include <filesystem>
#include <fstream>
#include <cstdio>
#include <algorithm>
#include <vector>
#include <set>
#include <cctype>
#include <numeric>
#include <thread>
#include <chrono>
#include <cstdint>

using namespace std;
using json= nlohmann::json;
namespace fs= std::filesystem;

#include "api.h"
#include "shell.h"
#include "context.h"
#include "config.h"

void generate(const string& instructions, const fs::path& outfile, const string& excerpts = ""){
    json request=history;


    if (!excerpts.empty()){
        request.push_back({{"role", "system"}, {"content", excerpts}});
    }

    request.push_back({{"role","user"}, {"content", instructions}});

    request.push_back({
        {"role","user"},
        {"content",instructions}
    });

    string response=askai(request);
    cout<<"\n";

    if (response.empty()){
        cerr << "could not generate output \n";
        return;

    }
    if ( savetofile(outfile,response)){
        cout << "output saved to " << outfile.string() << '\n';
    }
    return;
}
json parsequiz(const string& response){

    size_t start= response.find('[');
    size_t end= response.rfind("]");
    
    if ( start == string::npos || end == string::npos || end<start){
        cerr << "could not find any question in the output \n";
        return json::array();
    }

    try{
        json quiz = json::parse(response.substr(start,end-start+1));

        if (!quiz.is_array()){ cerr<<"not an array\n";return json::array();}

        return quiz;
    }
    catch (const json::exception& e){
        cerr<<"could not parse quiz"<<e.what()<<"\n";
        return json::array();
    }
}
json validate_quiz(const json& questions){
    json clean = json::array();

    for (size_t i = 0; i < questions.size(); i++){
        const json& q = questions[i];
        size_t n = i + 1;   // question number as a person counts it

        if (!q.is_object() || !q.contains("question") || !q.contains("options") || !q.contains("answer")){
            cerr << "question " << n << " skipped: missing fields\n";
            continue;
        }

        if (!q["question"].is_string() || !q["options"].is_array() || !q["answer"].is_string()){
            cerr << "question " << n << " skipped: a field has the wrong type\n";
            continue;
        }

        if (q["options"].size() != 4){
            cerr << "question " << n << " skipped: needs exactly 4 options\n";
            continue;
        }

        bool ok = true;
        for (const auto& opt : q["options"]){
            if (!opt.is_string()){ ok = false; break; }
        }
        if (!ok){
            cerr << "question " << n << " skipped: an option is not text\n";
            continue;
        }

        string ans = q["answer"].get<string>();
        if (ans != "A" && ans != "B" && ans != "C" && ans != "D"){
            cerr << "question " << n << " skipped: answer must be A, B, C or D\n";
            continue;
        }

        clean.push_back(q);
    }
    return clean;
}
// returns 1-4, or 0 if the user quits / input ends
int readchoice(){
    while (true){
        cout << "your answer (1-4, or q to quit): ";
        string line;
        if (!getline(cin, line)) return 0;

        if (line.size() == 1){
            if (line[0] >= '1' && line[0] <= '4') return line[0] - '0';
            if (line[0] == 'q' || line[0] == 'Q') return 0;
        }
        cout << "please type 1, 2, 3 or 4 (or q to quit)\n";
    }
}
void quiz(const string& excerpts = ""){
    json request = history;

    if (!excerpts.empty()){
        request.push_back({{"role", "system"}, {"content", excerpts}});
    }

    request.push_back({
        {"role", "user"},
        {"content", QUIZ_PROMPT}
    });

    cout << "generating quiz ...\n";

    string response = askai(request, false);
    if (response.empty()){
        cerr << "quiz could not be generated\n";
        return;
    }

    json questions = parsequiz(response);
    if (questions.empty()){
        cerr << "no usable questions generated\n";
        return;
    }

    json clean = validate_quiz(questions);
    if (clean.empty()){
        cerr << "no valid questions found\n";
        return;
    }
    cout << "kept " << clean.size() << " of " << questions.size() << " questions\n\n";

    vector<int> user_answers;

    for (size_t i = 0; i < clean.size(); i++){
        const json& q = clean[i];

        cout << "Q" << i + 1 << "/" << clean.size() << ": " << q["question"].get<string>() << '\n';
        for (int j = 0; j < 4; j++){
            cout << "  " << j + 1 << ") " << q["options"][j].get<string>() << '\n';
        }

        int choice = readchoice();
        if (choice == 0){
            cout << "\nquiz stopped\n";
            break;
        }
        user_answers.push_back(choice);
        cout << '\n';
    }

    size_t asked = user_answers.size();
    if (asked == 0) return;

    int score = 0;
    for (size_t i = 0; i < asked; i++){
        int correct = clean[i]["answer"].get<string>()[0] - 'A' + 1;
        if (correct == user_answers[i]) score++;
    }

    cout << "your score: " << score << " / " << asked << '\n';

    // review the mistakes
    for (size_t i = 0; i < asked; i++){
        const json& q = clean[i];
        int correct = q["answer"].get<string>()[0] - 'A' + 1;
        if (correct == user_answers[i]) continue;

        cout << "\nQ" << i + 1 << ": " << q["question"].get<string>() << '\n';
        cout << "  your answer:    " << q["options"][user_answers[i] - 1].get<string>() << '\n';
        cout << "  correct answer: " << q["options"][correct - 1].get<string>() << '\n';
        if (q.contains("explanation") && q["explanation"].is_string()){
            cout << "  why: " << q["explanation"].get<string>() << '\n';
        }
    }
}
