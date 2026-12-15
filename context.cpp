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

#include "context.h"
#include "api.h"
#include "shell.h"
#include "extract.h"
#include "config.h"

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

//for tracking history
json history=json::array();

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

   
    if ( !response.empty() ){

        if (!response.empty()){
            history.push_back({{"role", "user"},      {"content", question}});
            history.push_back({{"role", "assistant"}, {"content", response}});
        }
            
    }
    
    return response;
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


void reload_folder(const string& folder){
    documents.clear();
    chunks.clear();
    total_token = 0;

    vector<fs::path> files = findtextfile(folder);
    for (auto &file : files) readfile(file);

    cout << "total tokens: " << total_token << " , budget: " << token_budget << "\n";

    if (total_token > token_budget) summarize_all_chunks();   // cheap: cached by content
}


string planning_material(size_t token_limit){
    string out;
    if (documents.empty()) return out;

    // every file gets an equal share of the limit (1 token is about 4 characters)
    size_t per_file_chars = (token_limit / documents.size()) * 4;

    for (const auto& doc : documents){
        string block = "FILE: " + doc.first + "\n";

        for (const auto& ch : chunks){
            if (ch.filename != doc.first || !ch.useful) continue;

            if (!ch.summary.empty()){
                block += ch.summary + '\n';
            }
            else{
                // no summary yet: use the start of the raw text instead
                size_t len = min<size_t>(ch.text.size(), 600);
                len = adjust_to_char_boundary(ch.text, len);
                block += ch.text.substr(0, len) + '\n';
            }
        }

        // keep this file's block inside its share, without splitting a UTF-8 character
        if (block.size() > per_file_chars){
            size_t cut = adjust_to_char_boundary(block, per_file_chars);
            block.erase(cut);
            block += '\n';
        }

        out += block + '\n';
    }
    return out;
}

vector<string> document_names(){
    vector<string> names;
    for (const auto& d : documents) names.push_back(d.first);
    return names;
}