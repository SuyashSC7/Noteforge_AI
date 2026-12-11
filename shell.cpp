#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

using namespace std;
namespace fs= std::filesystem;

#include "shell.h"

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

