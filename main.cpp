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
#include "prompts.h"

using namespace std;
using json= nlohmann::json;
namespace fs= std::filesystem;


const fs::path OUTPUT_ROOT = "output";


fs::path root_folder;

const fs::path CACHE_FILE = "cache/summaries.json";

const fs::path NOTES_CACHE_FILE = "cache/notes.json";
const string PYTHON = "/Users/suyashsudhakarchavan/Desktop/projects/noteforge_ai/.venv/bin/python3";
const string SCRIPT = "/Users/suyashsudhakarchavan/Desktop/projects/noteforge_ai/extract.py";

set<string> STOP_WORDS = {
    "the", "and", "for", "are", "what", "which", "that", "this", "with",
    "from", "how", "why", "when", "where", "does", "about", "explain", "give",

    "a", "an", "is", "am", "was", "were", "be", "been", "being",
    "to", "of", "in", "on", "at", "by", "as", "or", "but",
    "if", "then", "than", "so", "not", "no", "yes",
    "it", "its", "he", "she", "they", "them", "their",
    "we", "you", "your", "i", "me", "my", "our",
    "do", "did", "doing", "done", "have", "has", "had",
    "can", "could", "would", "should", "will", "shall",
    "may", "might", "must",
    "there", "here", "all", "any", "some", "each", "every",
    "also", "just", "only", "very", "more", "most", "much",
    "many", "such", "other", "another", "same",
    "into", "over", "under", "between", "through",
    "up", "down", "out", "off", "again",
    "because", "while", "during", "before", "after",
    "get", "got", "make", "made", "use", "used",
    "explain", "describe", "define", "discuss", "write",
    "show", "tell", "provide", "find", "list"
};



json agent_msgs = json::array();

//for tracking history
json history=json::array();

struct Chunk{
    string filename;
    size_t index;
    string text;
    size_t tokens;
    string summary;
    bool useful;
};

struct AiResult{
    string text;
    int status=0;
    string error;
    double retry_after =0;
};


vector<Chunk> chunks;
vector<pair<string, string>> documents;     // (filename, full text)


size_t total_token = 0;

void add_keywords(string& word, set<string>& keywords){
    if (word.size()>=3 && STOP_WORDS.count(word)==0){
        keywords.insert(word);
    }

    word.clear();
}


set<string> extract_keywords(const string& question){
    set<string> keywords;

    string word;

    for (char c:question){
        if (isalnum(static_cast<unsigned char>(c))){
            word+= static_cast<char>(tolower(static_cast<unsigned char>(c)));
        }
        else{
            add_keywords(word, keywords);
        }
    }
    add_keywords(word,keywords);

    return keywords;
}


bool confirm(const string& question){
    cout << question << " (y/n): " << flush;
    string answer;
    if (!getline(cin, answer)) return false;          // input ended: decline

    transform(answer.begin(), answer.end(), answer.begin(), ::tolower);
    return answer == "y" || answer == "yes";          // anything else: decline
}

size_t estimate_tokens( const string& text ){
    return text.size()/4;
}

string to_lower(string s){
    transform(s.begin(),s.end(),s.begin(), ::tolower);
    return s;
}

size_t score_chunk(const Chunk& ch, const set<string>& keywords){
    size_t score=0;
    string name=to_lower(ch.filename);
    string summ=to_lower(ch.summary);
    string text=to_lower(ch.text);

    for ( const auto& keyword:keywords){
        if (name.find(keyword) != string::npos) score+=3;

        if (summ.find(keyword) != string::npos) score+=2;

        if (text.find(keyword) != string::npos) score+=1;
    }

    return score;
    
}

vector<size_t> retrieve(const string& questions, size_t token_limit){
    set<string> keywords= extract_keywords(questions);

    vector<size_t> scores(chunks.size());

    for (size_t i=0;i<chunks.size();i++){
        scores[i]=score_chunk(chunks[i],keywords);
    }

    vector<size_t> order(chunks.size());

    iota(order.begin(), order.end(),0);
    sort(order.begin(),order.end(), [&](size_t a, size_t b){
        if (scores[a] != scores[b]) return scores[a]>scores[b];
        return a<b;
    });

    vector<size_t> picked;

    size_t used=0;
    for ( size_t idx: order){
        if (scores[idx]==0){
            break;
        }
        if ( used+chunks[idx].tokens>token_limit){
            continue;
        }
        
        picked.push_back(idx);
        used+=chunks[idx].tokens;
    }
    return picked;
}


size_t adjust_to_char_boundary(const string& text, size_t pos){
    while (pos>0 && pos<text.size() && (static_cast<unsigned char>(text[pos])&0xc0)==0x80){
        pos--;
    }
    return pos;
}


size_t find_cut(const string& text, size_t start, size_t max_chars){
    size_t end = start + max_chars;
    if (end >= text.size()) return text.size();

    size_t window_start = start + max_chars* 8/10;

    vector<pair<string,size_t>> seps = {
        {"\f", 1}, {"\n--- Slide", 1}, {"\n\n", 2}, {"\n", 1}, {". ", 2}, {" ", 1}
    };

    for (const auto& [sep, stays] : seps){
        size_t position = text.rfind(sep, end - sep.size());
        if (position == string::npos) continue;      // separator not found, try the next one

        size_t cut = position + stays;               // `stays` characters remain in this chunk
        if (cut >= window_start) return cut;
    }

    return adjust_to_char_boundary(text,end);
}


vector<string> chunk_text( const string& text , size_t max_chars , size_t overlap_chars){
    size_t i = 0;
    vector<string> chunked_text;
    
    if( max_chars==0 ){
        cerr<<"could not process chunks wrong parameter passed\n";
        return chunked_text;
    }

    if(overlap_chars>=max_chars){
        cerr<<"wrong parameters passed readjusted the overlap \n";
        overlap_chars=max_chars/10;
    }

    while ( i< text.size() ){
        size_t cut= find_cut(text,i,max_chars);
        chunked_text.push_back(text.substr(i,cut-i));

        if (cut >= text.size()){
            break;
        }

        size_t next;
        if (cut <= i + overlap_chars) next = cut;     // overlap would not move us forward
        else next = cut - overlap_chars;

        i=adjust_to_char_boundary(text,next); 
        
    }

    return chunked_text;

}


bool savetofile(const fs::path& path , const string& text){
    std::error_code ec;

    if (!path.parent_path().empty()){
        fs::create_directories(path.parent_path(),ec);

        if (ec){
            cerr << "could not create folder "<<path.parent_path().string()<<" error : "<<ec.message()<<"\n";
            return false;
        }
    }

    ofstream file(path);

    if (!file){
        cerr << "could not open the file "<<path.string()<<" for writing.\n";
        return false;
    }

    file << text;
    return file.good();
}


vector<fs::path> findtextfile(const string& folder){
    
    vector<fs::path> files;     //for storing the path

    try{
        for (const auto& entry : fs::directory_iterator(folder)){   //iterator iterates through all the files

            string ext = entry.path().extension().string();       //for getting the extension 
            transform( ext.begin(),ext.end(),ext.begin(), ::tolower);

            if (entry.is_regular_file() && (ext==".txt" || ext==".md" || ext == ".pdf" || ext == ".docx" || ext == ".pptx")){
                files.push_back(entry.path());      //adding path to files vector
            }
            
        }
    }
    catch(const fs::filesystem_error& e){
        cerr<<"could not read folder: "<<e.what()<<"\n";        //error catching
    }

    return files;
}

//api call
AiResult askai_once(const json& history, bool show = true){
    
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


string askai(const json&history, bool show=true){
    int wait_seconds=2;

    for (int attempt=1; attempt<=4 ; attempt++){
        AiResult r= askai_once(history,show);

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


string build_excerpts(const vector<size_t>& picked){
    string out = "Excerpts from the user's files:\n\n";
    for (size_t idx : picked){
        out += "[file: " + chunks[idx].filename + ", part: " + to_string(chunks[idx].index) + "]\n";
        out += chunks[idx].text + "\n\n";
    }
    return out;
}

string chat_with_retrieval(const string& question){
    vector<size_t> picked = retrieve(question, RETRIEVE_LIMIT);

    json request = history;          // a COPY, so the excerpts never end up in history

    if (picked.empty()){
        // TODO: push a system message into `request` saying that no matching
        //       excerpts were found, and that the model must say the files
        //       don't cover this instead of answering from general knowledge
        request.push_back({
            {"role" , "system"},
            {"content", "No excerpts from the user's files matched this question. Tell the user the files do not appear to cover it. Do not answer from general knowledge."}
        });
    }

    else{
        string excerpts = build_excerpts(picked);

        request.push_back({
            {"role" , "system"},
            {"content" , excerpts}
        });

        // TODO: push `excerpts` into `request` as a system message
    }

    request.push_back({{"role", "user"}, {"content", question}});


    string response = askai(request);

    // TODO: if response is not empty, push the question (role "user") and
    //       the response (role "assistant") into `history`. Not the excerpts.
    if ( !response.empty() ){

        if (!response.empty()){
            history.push_back({{"role", "user"},      {"content", question}});
            history.push_back({{"role", "assistant"}, {"content", response}});
        }
            
    }
    
    return response;
}


string run_comand(const string& cmd , int& status){
    FILE* pipe=popen(cmd.c_str(),"r");

    if (!pipe){
        status=-1;
        return "";
    }

    char buf[4096];
    string output;

    while(fgets(buf,sizeof(buf),pipe)){
        output += buf;
    }


    status=pclose(pipe);

    return output;
}


string shellquote(const string& s){
    string out="'";
    for (char c: s){
        if ( c== '\'' ){
            out+="'\\''";
        }
        else{
            out+=c;
        }
    }
    out += "'";
    return out;
}


string extract_text(const fs::path& p) {
    string ext = p.extension().string();
    transform( ext.begin(),ext.end(),ext.begin(), ::tolower);

    if (ext == ".txt" || ext == ".md") {
        ifstream file(p);
        if (!file) return "";

        stringstream buffer;
        buffer << file.rdbuf();
        return buffer.str();
    }

    else if ( ext == ".pdf"){
        string cmd = "pdftotext -layout " + shellquote(p.string()) + " -";
        int status=0;
        string text = run_comand(cmd , status);
        
        if ( status!=0 ){
            cerr << p.filename().string() << "- pdftotextfailed \n";
            return "";
        }

        return text;
    }

    else if ( ext == ".docx" || ext == ".pptx" ){
        string cmd = shellquote(PYTHON) + " " + shellquote(SCRIPT) + " " + shellquote(p.string());
        int status = 0;
        string text = run_comand( cmd , status );
        
        if (status != 0){
            cerr << p.filename().string() << ": extract.py failed \n";
            return "" ;
        }

        return text;

    }
   

    cerr << p.filename().string() << ": unsupported file\n";
    return "";
}


void readfile(const fs::path& p) {

    string text = extract_text(p);

    if (text.empty()) {
        cerr << "skipped (no text): " << p.filename().string() << '\n';
        return;
    }

    size_t tokens= estimate_tokens(text);

    total_token+= tokens;
    cout << "estimated token usage for " << p.filename().string() << " is " << tokens << "\n";

    vector<string> c_text= chunk_text(text,CHUNK_CHARS,CHUNK_OVERLAP);
    size_t index=0;
    for (const auto& c : c_text){
        Chunk ch;
        ch.filename=p.filename().string();
        ch.text =c;
        ch.tokens = c.size()/4;
        ch.index = index++;
        ch.useful =true;
        chunks.push_back(ch);
    }

    documents.push_back({p.filename().string(), text});
}


string summarize_chunk(const string& text){
    json messages = json::array({
        {{"role", "system"}, {"content", SUMMARY_PROMPT}},
        {{"role", "user"},   {"content", text}}
    });

    return askai(messages, false);       // "" means the call failed
}


string fingerprint(const string& text){
    uint64_t h = 1469598103934665603ULL;     // FNV-1a starting value
    for (unsigned char c : text){
        h ^= c;                              // mix in one byte
        h *= 1099511628211ULL;               // multiply by the FNV prime
    }
    return to_string(h);
}


json load_cache(const fs::path& path){
    ifstream file(path);
    if (!file) return json::object();            // no cache yet is normal, not an error

    try{

        json cache = json::parse(file);
        return cache;
       
    }
    catch (const json::exception&){
        cerr << "cache unreadable, starting fresh\n";
        return json::object();
    }
}

void save_cache(const fs::path& path,const json& cache){
   
    savetofile(path,cache.dump(2));

}


void summarize_all_chunks(){
    json cache = load_cache(CACHE_FILE);

    for (size_t k = 0; k < chunks.size(); k++){
        Chunk& ch = chunks[k];
        string key = fingerprint(ch.text);


        if (cache.contains(key)){
            string stored = cache[key].get<string>();
            if (stored == "NO_CONTENT") ch.useful = false;
            else ch.summary = stored;
            cout << "cached " << k + 1 << "/" << chunks.size() << "\n";
            continue;
        }

        cout << "summarizing " << k + 1 << "/" << chunks.size() << " ...\n";
        string summary = summarize_chunk(ch.text);

        if (summary.empty()){
            cerr << "could not summarize: " << ch.filename << ", part " << ch.index << "\n";
            continue;
        }

        if (summary.find("NO_CONTENT")==0){
            ch.useful=false;
            cache[key]="NO_CONTENT";
            save_cache(CACHE_FILE,cache);
            continue;
        }
        ch.summary=summary;
        cache[key] = summary;        // this line was missing

        save_cache(CACHE_FILE,cache);
        
    }

}

void generate_notes_large(){
    json cache = load_cache(NOTES_CACHE_FILE);
    string output;

    for (const auto& [name, text] : documents){
        output += "# " + name + "\n\n";

        for (const auto& ch : chunks){
            if (ch.filename != name) continue;

            string key = fingerprint(ch.text);
            string notes;

            if (cache.contains(key)){
                notes = cache[key].get<string>();
                cout << "cached notes: " << name << " part " << ch.index << "\n";

                if (notes != "NO_CONTENT") output += notes + "\n\n";
                continue;

            }

            cout << "notes for " << name << " part " << ch.index << " ...\n";

            json messages = json::array({
                {{"role", "system"}, {"content", NOTES_CHUNK_PROMPT}},
                {{"role", "user"},   {"content", ch.text}}
            });
            notes = askai(messages, false);

    
            if (notes.empty()){
                cerr << "could not generate notes for the file "<<name<< " part "<<ch.index<<"\n";
                output+="[section failed: part "+ to_string(ch.index) + "]\n\n";
                continue;
            }


            if (notes.find("NO_CONTENT")==0){
                cache[key] = "NO_CONTENT";
                save_cache(NOTES_CACHE_FILE, cache);
                continue;
            }

            
            cache[key] = notes; save_cache(NOTES_CACHE_FILE, cache);
            output += notes + "\n\n";
        }
    }

    savetofile("output/notes.md", output);
    cout << "notes saved to output/notes.md\n";
}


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

bool is_supported_ext(const fs::path& p){
    string ext = p.extension().string();
    transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    return ext == ".txt" || ext == ".md" || ext == ".pdf" || ext == ".docx" || ext == ".pptx";
}


vector<size_t> select_sample(size_t token_limit){
    vector<size_t> picked;

    if (documents.empty()){
        return picked;
    }


    size_t per_file = token_limit / documents.size();      // each file gets an equal share

    for (const auto& doc : documents){
        // 1. collect the indices (into `chunks`) of this file's useful chunks

        vector<size_t> mine;
        for (size_t i = 0; i < chunks.size(); i++){

            if (chunks[i].filename == doc.first && chunks[i].useful){
                mine.push_back(i);
            }

        }

        if (mine.empty()) continue;

        // 2. how many chunks fit in this file's share?
        size_t one = chunks[mine[0]].tokens;                 // size of a typical chunk
        size_t k = (one == 0) ? 1 : per_file / one;
        if (k < 1) k = 1;                                    // every file gets at least one chunk
        if (k > mine.size()) k = mine.size();                // can't take more than exist

        // 3. take k chunks evenly spaced through the file
        for (size_t j = 0; j < k; j++){
            size_t position = j * mine.size() / k;
            picked.push_back(mine[position]);
        }
    }
    return picked;
}


bool safe_path(const fs::path& root, const string& requested, fs::path& out){
    std::error_code ec;

    const fs::path canonical_root= fs::weakly_canonical(root,ec);
    if(ec){
        cerr<<"could not find the path for root\n";
        return false;
    }

    const fs::path canonical_path= fs::weakly_canonical(root / requested,ec);
    if(ec){
        cerr<<"could not find the path for what the model requested\n";
        return false;
    }

    const fs::path rel= fs::relative(canonical_path,canonical_root,ec);
    if (ec || rel.empty() || rel.is_absolute()) return false;

    auto it = rel.begin();
    if(it == rel.end() || *it == "..") return false; 

    out= canonical_path;
    return true;
}

string tool_list_files(){
    string result;
    std::error_code ec;

    for (const auto& entry : fs::directory_iterator(root_folder, ec)){

        string name = entry.path().filename().string();

        if (name.empty() || name[0] == '.') continue;                 // hidden files like .DS_Store
        if (!entry.is_regular_file() || !is_supported_ext(entry.path())) continue;

        uintmax_t size = fs::file_size(entry.path(), ec);
        if (ec) continue;
        result += name + " (" + to_string(size) + " bytes)\n";
    }

    if (result.empty()) return "The folder has no supported files.";
    return result;
}

string tool_read_file(const json& args){
    // 1. is "path" present and a string? if not: return "Error: missing 'path'"
    if (!args.contains("path") || !args["path"].is_string()){
        return "Error: missing 'path'";
    }
    string requested = args["path"].get<string>();

    fs::path resolved;
    if (!safe_path(root_folder, requested, resolved)){
        return "Error: that path is not allowed";
    }

    std::error_code ec;
    if (!fs::exists(resolved, ec))            return "Error: file not found";
    if (!fs::is_regular_file(resolved, ec))   return "Error: that is not a file";


    if (!is_supported_ext(resolved)){
        return "Error: unsupported file type";
    }
    string text = extract_text(resolved) ;

    if (text.empty()) return "Error: no text could be extracted from this file";

    if (text.size() > MAX_TOOL_CHARS){
        size_t total = text.size();
        size_t cut = adjust_to_char_boundary(text, MAX_TOOL_CHARS);   // don't split a UTF-8 character
        text.erase(cut);                                              // remove everything after `cut`
        text += "\n\n[Truncated: showing the first " + to_string(cut) +
                " of " + to_string(total) + " characters.]";
    }
    return text;
}

string tool_write_file(const json& args){
    if (!args.contains("path") || !args["path"].is_string())
        return "Error: missing 'path'.";
    if (!args.contains("content") || !args["content"].is_string())
        return "Error: missing 'content'.";


    string content = args["content"].get<string>();
    if (content.empty()) return "Error: 'content' is empty.";
    if (content.size() > MAX_WRITE_CHARS) return "Error: content is too long.";
    
    fs:: path resolved;
    string path = args["path"].get<string>();

    if(!safe_path(OUTPUT_ROOT, path, resolved)){
        return "Error: that path is not allowed.";
    }

    if(resolved.extension()!=".md" && resolved.extension() != ".txt"){
        return "Error: only .md and .txt files can be written.";
    }

    if(fs::exists(resolved)){
        return "cant modify file already exsists";
    }

    cout<< resolved <<'\n';

    cout<< content.substr(0, 300)<<'\n';
    if (!confirm("Write this file?")) return "The user declined to write this file.";

    if (savetofile(resolved, content)) return "The file was saved: " + path;
    return "Error: the file could not be written.";

}

void reload_folder(const string& folder){
    vector<fs::path> files=findtextfile(folder);
    documents.clear();

    for(auto &file : files){
        readfile(file);
    }

    cout << "total tokens spend : " << total_token << " , budget : " << token_budget << "\n" ;

}


string tool_move_file(const json& args){
    // ---------- pass 1: validate every move, touch nothing ----------
    if (!args.contains("moves") || !args["moves"].is_array() || args["moves"].empty())
        return "Error: 'moves' must be a non-empty list of {source, destination}.";

    const json& moves = args["moves"];
    if (moves.size() > MAX_MOVES)
        return "Error: too many moves in one request (maximum " + to_string(MAX_MOVES) + ").";

    struct Move { fs::path from, to; string src, dst; };
    vector<Move> plan;
    set<string> sources, destinations;
    std::error_code ec;

    for (size_t i = 0; i < moves.size(); i++){
        const json& m = moves[i];
        string n = "move " + to_string(i + 1) + ": ";

        if (!m.is_object() || !m.contains("source") || !m["source"].is_string()
                           || !m.contains("destination") || !m["destination"].is_string())
            return "Error: " + n + "needs a text 'source' and a text 'destination'.";

        Move mv;
        mv.src = m["source"].get<string>();
        mv.dst = m["destination"].get<string>();

        if (!safe_path(root_folder, mv.src, mv.from))
            return "Error: " + n + "the source path is not allowed.";
        if (!safe_path(root_folder, mv.dst, mv.to))
            return "Error: " + n + "the destination path is not allowed.";

        if (!fs::is_regular_file(mv.from, ec))
            return "Error: " + n + "the source file was not found, or it is not a regular file.";
        if (fs::exists(mv.to, ec))
            return "Error: " + n + "a file already exists at the destination. Choose a different name.";
        if (mv.from == mv.to)
            return "Error: " + n + "the source and destination are the same.";

        if (!sources.insert(mv.from.string()).second)
            return "Error: " + n + "this source file appears in more than one move.";
        if (!destinations.insert(mv.to.string()).second)
            return "Error: " + n + "another move already uses this destination.";

        plan.push_back(mv);
    }

    // ---------- pass 2: show the plan, ask once ----------
    cout << "planned moves (" << plan.size() << "):\n";
    for (size_t i = 0; i < plan.size(); i++)
        cout << "  " << i + 1 << ". " << plan[i].src << "  ->  " << plan[i].dst << '\n';

    if (!confirm("Apply these moves?"))
        return "The user declined. Nothing was moved.";

    // ---------- pass 3: do the moves, report each result ----------
    string report;
    size_t done = 0;

    for (const Move& mv : plan){
        fs::create_directories(mv.to.parent_path(), ec);
        if (ec){
            report += "FAILED " + mv.src + ": could not create the folder (" + ec.message() + ")\n";
            ec.clear();
            continue;
        }

        fs::rename(mv.from, mv.to, ec);
        if (ec){
            report += "FAILED " + mv.src + ": " + ec.message() + "\n";
            ec.clear();
            continue;
        }

        report += "moved " + mv.src + " -> " + mv.dst + "\n";
        done++;
    }

    if (done > 0) reload_folder(root_folder);     // once, at the end

    return to_string(done) + " of " + to_string(plan.size()) + " moves done:\n" + report;
}



string run_tool(const string& name, const json& args){
    if (name == "list_files") return tool_list_files();

    if (name == "read_file") return tool_read_file(args);

    if (name == "write_file") return tool_write_file(args);

    if (name == "move_file") return tool_move_file(args);

    return "Error: unknown tool '" + name + "'";

}

json build_tools(){
    return json::array({
        {
            {"type", "function"},
            {"function", {
                {"name", "list_files"},
                {"description", "List the supported files (pdf, docx, pptx, txt, md) in the user's study folder, with their sizes."},
                {"parameters", {
                    {"type", "object"},
                    {"properties", json::object()}
                }}
            }}
        },
        {
            {"type", "function"},
            {"function", {
                {"name", "read_file"},
                {"description", "Read the text of one file in the study folder. Use list_files first to get the exact file name."},
                {"parameters", {
                    {"type", "object"},
                    {"properties", {
                        {"path", {{"type", "string"}, {"description", "File name, relative to the study folder"}}}
                    }},
                    {"required", json::array({"path"})}
                }}
            }}
        },
        {
            {"type", "function"},
            {"function", {
                {"name", "write_file"},
                {"description", "Create a NEW text file in the output folder. Only .md and .txt files are allowed and existing files are never overwritten. The program itself asks the user to approve each write, so do NOT ask the user for permission or confirmation first. Just call this tool."},
                {"parameters", {
                    {"type", "object"},
                    {"properties", {
                        {"path",    {{"type", "string"}, {"description", "New file name relative to the study folder, ending in .md or .txt"}}},
                        {"content", {{"type", "string"}, {"description", "The full text to write into the file"}}}
                    }},
                    {"required", json::array({"path", "content"})}
                }}
            }}
        },
        {
            {"type", "function"},
            {"function", {
                {"name", "move_file"},
                {"description", "Move or rename one or more files inside the study folder. Always pass a list of moves; a single move is a list with one entry. Paths are relative to the study folder. Destinations must not already exist, and missing destination folders are created. Check the file names with list_files first. The program shows the whole plan and asks the user for approval once, so do NOT ask the user for permission first. Just call this tool."},
                {"parameters", {
                    {"type", "object"},
                    {"properties", {
                        {"moves", {
                            {"type", "array"},
                            {"description", "The moves to make"},
                            {"items", {
                                {"type", "object"},
                                {"properties", {
                                    {"source",      {{"type", "string"}, {"description", "Current file path"}}},
                                    {"destination", {{"type", "string"}, {"description", "New file path"}}}
                                }},
                                {"required", json::array({"source", "destination"})}
                            }}
                        }}
                    }},
                    {"required", json::array({"moves"})}
                }}
            }}
        }

    });
}


string run_agent(const string& user_request){
    json tools = build_tools();                    // returns the tools array (list_files, read_file)

    json messages = json::array();

    messages.push_back({{"role", "system"}, {"content", AGENT_SYSTEM_PROMPT}});

    for (const auto& m : agent_msgs) messages.push_back(m);

    messages.push_back({{"role", "user"}, {"content", user_request}});

    for (int round = 1; round <= MAX_AGENT_ROUNDS; round++){
        json reply = ask_with_tools(messages, tools);

        if (reply.is_null()){
            return "Error: the request failed";
        }

        json msg = reply["choices"][0]["message"];

        cerr << "[round " << round << ": " << (msg.contains("tool_calls") ? "tool request" : "final answer") << "]\n";

        if (!msg.contains("tool_calls")){
            if (msg.contains("content") && msg["content"].is_string()){

                string answer = msg["content"].get<string>();
                
                agent_msgs.push_back({{"role", "user"},      {"content", user_request}});
                agent_msgs.push_back({{"role", "assistant"}, {"content", answer}});

                return answer;
            }
            return "Error: the model returned no text";
        }


        json clean = msg;
        clean.erase("reasoning");                    // drop the model's private thinking before sending it back
        messages.push_back(clean);


        for (const auto& call : msg["tool_calls"]){
            string name = call["function"]["name"];

            json args = json::object();
            try{
                args = json::parse(call["function"]["arguments"].get<string>());
            }
            catch (const json::exception& e){
                cerr << "bad tool arguments: " << e.what() << "\n";
            }

            cout << "[tool: " << name;
            if (args.contains("path") && args["path"].is_string())
                cout << " " << args["path"].get<string>();
            cout << "]\n";

            string result = run_tool(name, args);
            cerr << "[result: " << result.substr(0, 300) << "]\n";
            messages.push_back({
                {"role", "tool"},
                {"tool_call_id", call["id"]},
                {"content", result}
            });
        }

        // the loop now goes round again, and the model sees the tool results
    }

    return "Stopped: the model used too many tool calls without finishing.";
}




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

    if (large_mode){
        cout << "folder exceeds budget, summarizing chunks ...\n";
        summarize_all_chunks();
    }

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