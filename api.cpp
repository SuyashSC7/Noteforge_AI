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
#include <cmath>

using namespace std;
using json= nlohmann::json;

struct AiResult{
    string text;
    int status=0;
    string error;
    double retry_after =0;
};

//api call
AiResult askai_once(const json& history, bool show = true,
                    const string& effort = "", int max_tokens = 0){    
    const char* key= getenv("groq_api");        //key in the envirnment variable of system

    if (key==nullptr){
        cerr<<"no api key\n";
        return {"",-1,"no api key"};
    }

    string url = "https://api.groq.com/openai/v1/chat/completions";

    //type of request needed to send for groq
    json requestBody = {

        {"model", "openai/gpt-oss-20b"},
        {"messages",history},
        {"stream",true}

    };
    if (!effort.empty()) requestBody["reasoning_effort"] = effort;
    if (max_tokens > 0)  requestBody["max_completion_tokens"] = max_tokens;

    string pending;
    string full;
    string rawbody;

    auto handleline= [&](const string& line){

        if (line.rfind("data: ",0)!=0) return;  //no data entered

        string payload=line.substr(6);      //first is [done] so skip that and then put that as payload

        if (payload == "[DONE]") return;

        try {
            json chunk =json::parse(payload);

            const json& delta=chunk["choices"][0]["delta"];

            if (!chunk["choices"][0]["finish_reason"].is_null()){
                string reason = chunk["choices"][0]["finish_reason"].get<string>();
                if (reason != "stop") cerr << "\n[warning: reply ended early: " << reason << "]\n";
            }

            if (delta.contains("content") && delta["content"].is_string()) {
                string piece = delta["content"].get<string>();
                if (show==true) cout << piece << flush;
                full +=piece;
            }
        }

        catch ( const json::exception& ){}
    };


    //handling the response
    cpr:: Response res= cpr::Post(
        cpr::Url{url},

        cpr::Header{
            {"Authorization", string("Bearer ") + key},
            {"Content-Type", "application/json"}
        },

        cpr::Body{requestBody.dump()},

        cpr::Timeout{120000},

        cpr::WriteCallback{

            [&](const std::string_view& data, intptr_t) -> bool {
                if (rawbody.size()<4000) rawbody += data;

                pending+=data;
                
                size_t pos;

                while ((pos=pending.find('\n'))!= string::npos){

                    string line = pending.substr(0,pos);
                    pending.erase(0,pos+1);

                    if (!line.empty() && line.back()=='\r') line.pop_back();

                    handleline(line);

                }

                return true;

            }

        }
    );

    if (res.error){
        return {"",0,res.error.message};
    }

    if ( res.status_code != 200){
        double ra = 0;
        auto it = res.header.find("retry-after");
        if (it != res.header.end()){
            try { ra = stod(it->second); } catch (...) {}
        }
        return {"", (int)res.status_code, rawbody, ra};    
    }

    return {full,200,""};
}


string askai(const json& history, bool show = true,
             const string& effort = "", int max_tokens = 0){
    int wait_seconds=2;

    for (int attempt=1; attempt<=4 ; attempt++){
        AiResult r = askai_once(history, show, effort, max_tokens);

        if (r.status==200){
            if (r.text.empty()) cerr << "warning: the model returned an empty reply\n";

            return r.text;
        }

        if (r.status==429 && attempt<4){
            int wait = (int)ceil(max((double)wait_seconds, r.retry_after + 1));
            cerr << "rate limited, waiting " << wait << " s (attempt " << attempt << "/4)\n";
            this_thread::sleep_for(chrono::seconds(wait));
            wait_seconds *= 2;

            continue;
        }
        
        else{
            cerr<< "status code :"<< r.status <<'\n';
            cerr<< "error message :"<<r.error <<'\n';
            return "";
        }

    }
    return "";
}


json ask_with_tools(const json& messages, const json& tools){
    const char* key = getenv("groq_api");
    if (key == nullptr){
        cerr << "no api key\n";
        return json();
    }

    json body = {
        {"model", "openai/gpt-oss-20b"},
        {"messages", messages},
        {"tools", tools},
        {"stream", false}                    // one complete reply, no fragments to reassemble
    };

    string url = "https://api.groq.com/openai/v1/chat/completions";

    for (int attempt = 1; attempt <= 4; attempt++){
        cpr::Response res = cpr::Post(
            cpr::Url{url},
            cpr::Header{
                {"Authorization", string("Bearer ") + key},
                {"Content-Type", "application/json"}
            },
            cpr::Body{body.dump()},
            cpr::Timeout{120000}
        );

        if (res.error){
            cerr << "network error: " << res.error.message << "\n";
            return json();                   // not retried here
        }

        if (res.status_code == 200){
            try{
                return json::parse(res.text);
            }
            catch (const json::exception& e){
                cerr << "could not parse the reply: " << e.what() << "\n";
                return json();
            }
        }

        if (res.status_code == 429 && attempt < 4){
            double retry_after = 0;
            auto it = res.header.find("retry-after");
            if (it != res.header.end()){
                try { retry_after = stod(it->second); } catch (...) {}
            }
            int wait = (int)ceil(max((double)(2 * attempt), retry_after + 1));
            cerr << "rate limited, waiting " << wait << " s (attempt " << attempt << "/4)\n";
            this_thread::sleep_for(chrono::seconds(wait));
            continue;                        // try the same request again
        }

        // any other status (400, 401, 500...) or the last attempt: report and give up
        cerr << "http error " << res.status_code << "\n" << res.text << "\n";
        return json();
    }
    return json();
}
