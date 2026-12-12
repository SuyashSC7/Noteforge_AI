#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace std;
namespace fs= std::filesystem;

#include "extract.h"
#include "shell.h"
#include "config.h"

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


bool is_supported_ext(const fs::path& p){
    string ext = p.extension().string();
    transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    return ext == ".txt" || ext == ".md" || ext == ".pdf" || ext == ".docx" || ext == ".pptx";
}
