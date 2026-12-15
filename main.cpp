#include <iostream>
#include <nlohmann/json.hpp>
#include <string>
#include <filesystem>
#include "config.h"
#include "shell.h"
#include "extract.h"
#include "api.h"
#include "context.h"
#include "generate.h"
#include "agent.h"
#include "plan.h"

using namespace std;
using json= nlohmann::json;
namespace fs= std::filesystem;


int main(int argc,char* argv[]){
    cout << "build: " << __DATE__ << " " << __TIME__ << '\n';
    if ( argc<2 ){
        cerr<<"folder for resources not there\n";
        return 1;
    }
    
    string folder= argv[1];
    root_folder=folder;


    //checking the name
    if (!fs::exists(folder) || !fs::is_directory(folder)){
        cerr<<"no such folder exist\n";
        return 1;
    }



    std::cout<<"WELCOME TO NOTEFORGE"<<'\n';

    string prompt;

    history.push_back({
        {"role","system"},
        {"content","you are a world class study notes maker, quizzer, question paper maker from all the documents and files whih are given in this message you will do all the things user wants you to do be precise carefull and accurate"}
    });


    //for file reading
    reload_folder(folder);


    bool large_mode = total_token > token_budget;


    if (!large_mode){
        for (const auto& [name, text] : documents){
            history.push_back({
                {"role", "system"},
                {"content", "file name: " + name + "\n" + text + "\n"}
            });
        }
    }
    else{
        string index = "The user has these files:\n";
        
        for (const auto& [name,text] : documents){
            size_t parts=0;
            for ( const auto& c:chunks){
                if ( c.filename == name) parts++;      
            }

            index += name + ": " + to_string(parts) + " parts\n";

        }

        history.push_back({
            {"role", "system"},
            {"content", index}
        });
    }

    json base = history;  
    

    while (true){

        std::cout<<":";

        if(!getline(cin,prompt)) break;


        if (prompt=="c"){
            return 0;
        }


        else{
            if (prompt == "clear"){

                history = base;
                agent_msgs = json::array();

                std::cout<<"HISTORY CLEARED"<<'\n';

                continue;
            }

            else if (prompt == "notes"){
                if (large_mode) generate_notes_large();
                else generate(notes_prompt, "output/notes.md");
                continue;
            }

            else if (prompt == "quiz"){
                if (large_mode) quiz(SAMPLE_NOTE + build_excerpts(select_sample(SAMPLE_LIMIT))); 
                else quiz();
                continue;
            }

            else if (prompt == "paper"){
                if (large_mode){ 
                    string ex = SAMPLE_NOTE + build_excerpts(select_sample(SAMPLE_LIMIT));
                    generate(paper_prompt, "output/paper.md", ex);
                 }
                else generate(paper_prompt, "output/paper.md");
                continue;
            }

            else if (prompt == "plan"){
                try { run_plan(); }
                catch (const exception& e){ cerr << "plan failed: " << e.what() << '\n'; }
                continue;
            }

            else if (prompt == "progress"){ show_progress(); continue; }
            else if (prompt.rfind("done ", 0) == 0){ set_done(prompt.substr(5), true); continue; }
            else if (prompt.rfind("undone ", 0) == 0){ set_done(prompt.substr(7), false); continue; }
                        
            else if (prompt.rfind("agent ", 0) == 0){
                cout << "### AGENT MODE (type 'back' to leave) ###\n";
                cout << "AGENT: " << run_agent(prompt.substr(6)) << '\n';

                while (true){
                    string agent_prompt;
                    cout << "agent> ";

                    if (!getline(cin, agent_prompt)) break;

                    if (agent_prompt == "back") break;

                    if (agent_prompt.empty()) continue;

                    cout << "AGENT: " << run_agent(agent_prompt) << '\n';
                }
                continue;
            }

            // normal chat
            if (large_mode){
                chat_with_retrieval(prompt);
                cout << "\n";
            }
            else{

                history.push_back({
                    {"role","user"},
                    {"content",prompt}
                });
                
                string response = askai(history);

                std::cout<< '\n';
                
                if (!response.empty()){

                    history.push_back({

                        {"role","assistant"},
                        {"content", response}

                    });
            }
    
            }
        }
    }

    return 0;
}
