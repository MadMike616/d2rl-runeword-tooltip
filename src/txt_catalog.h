// Copyright (c) 2026 MadMike. MIT License.
#pragma once
#include "tooltip.h"
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>

namespace RunewordTooltip {
class TxtCatalog {
    struct Base { std::string type,type2,name,key; bool quest{}; std::set<std::string> lineage; };
    struct Recipe { std::string key,name; std::vector<std::string> types,excluded,runes; };
    std::map<std::string,std::pair<std::string,std::string>> types;
    std::map<std::string,Base> bases;
    std::vector<Recipe> recipes;
    bool ready{};
    struct Table {
        std::map<std::string,std::size_t> columns;
        std::vector<std::vector<std::string>> rows;
        static std::vector<std::string> Split(std::string_view line) {
            std::vector<std::string> cells;
            for(;;){const auto end=line.find('\t');cells.push_back(Trim(line.substr(0,end)));if(end==line.npos)break;line.remove_prefix(end+1);}
            return cells;
        }
        Table(const std::string& text,std::initializer_list<const char*> required){
            if(text.find('\0')!=text.npos)throw std::runtime_error("TXT file contains NUL bytes");
            std::istringstream input(text);std::string line;
            if(!std::getline(input,line))throw std::runtime_error("Empty TXT file");
            if(line.starts_with("\xef\xbb\xbf"))line.erase(0,3);
            auto header=Split(line);
            for(std::size_t i=0;i<header.size();++i)if(header[i].empty()||!columns.emplace(header[i],i).second)throw std::runtime_error("TXT header has empty or duplicate columns");
            for(const auto* name:required)if(!columns.count(name))throw std::runtime_error(std::string("Missing TXT column: ")+name);
            while(std::getline(input,line)){
                if(Trim(line).empty())continue;
                auto row=Split(line);if(row.size()>header.size())throw std::runtime_error("TXT row has extra columns");
                if(rows.size()>=50000)throw std::runtime_error("Too many TXT rows");
                rows.push_back(std::move(row));
            }
        }
        std::string Get(const std::vector<std::string>& row,const std::string& column) const {
            const auto c=columns.find(column);return c!=columns.end()&&c->second<row.size()?row[c->second]:std::string{};
        }
    };
    static std::string Read(const std::filesystem::path& path){
        std::ifstream input(path,std::ios::binary|std::ios::ate);
        if(!input)throw std::runtime_error("Missing or unreadable "+path.filename().string());
        const auto size=input.tellg();if(size<0||size>16*1024*1024)throw std::runtime_error("TXT file is too large");
        std::string text(static_cast<std::size_t>(size),'\0');input.seekg(0);
        if(!text.empty()&&!input.read(text.data(),static_cast<std::streamsize>(text.size())))throw std::runtime_error("Could not read TXT file");
        return text;
    }
    void AddBases(const Table& table){
        for(const auto& row:table.rows){
            const auto code=table.Get(row,"code");if(code.empty())continue;
            if(code.size()>4)continue; // Expansion separators are not item rows.
            Base base{table.Get(row,"type"),table.Get(row,"type2"),table.Get(row,"name"),table.Get(row,"namestr"),false,{}};
            const auto quest=table.Get(row,"quest");base.quest=!quest.empty()&&quest!="0";
            if(base.key.empty())base.key=code;
            if(!bases.emplace(code,std::move(base)).second)throw std::runtime_error("Duplicate item code in TXT tables");
        }
    }
    std::set<std::string> Lineage(const Base& base) const {
        std::set<std::string> out;std::vector<std::string> pending{base.type,base.type2};
        while(!pending.empty()){
            auto code=std::move(pending.back());pending.pop_back();if(code.empty()||!out.insert(code).second)continue;
            const auto row=types.find(code);if(row==types.end())throw std::runtime_error("TXT item type references an unknown type");
            pending.push_back(row->second.first);pending.push_back(row->second.second);
        }
        return out;
    }
public:
    // Testable raw-table entry point; all data is copied and no game files are written.
    void Parse(const std::string& runes,const std::string& itemTypes,const std::string& weapons,const std::string& armor,const std::string& misc){
        ready=false;types.clear();bases.clear();recipes.clear();
        const Table typeTable(itemTypes,{"Code","Equiv1","Equiv2"});
        for(const auto& row:typeTable.rows){const auto code=typeTable.Get(row,"Code");if(code.empty())continue;if(!types.emplace(code,std::pair{typeTable.Get(row,"Equiv1"),typeTable.Get(row,"Equiv2")}).second)throw std::runtime_error("Duplicate item type in TXT");}
        AddBases(Table(weapons,{"code","type"}));AddBases(Table(armor,{"code","type"}));AddBases(Table(misc,{"code","type"}));
        // Type ancestry is immutable until reload. Validate and cache it once,
        // rather than traversing and allocating a set on every tooltip frame.
        for(auto& [code,base]:bases){(void)code;base.lineage=Lineage(base);}
        const Table words(runes,{"Name","complete","itype1","Rune1","Rune2","Rune3","Rune4","Rune5","Rune6"});
        for(const auto& row:words.rows){
            if(words.Get(row,"complete")!="1")continue;
            Recipe word{words.Get(row,"Name"),words.Get(row,"*Rune Name"),{},{},{}};
            if(word.key.empty())throw std::runtime_error("Enabled runeword has no Name key");
            if(word.name.empty())word.name=word.key;
            for(unsigned i=1;i<=6;++i){const auto type=words.Get(row,"itype"+std::to_string(i));if(!type.empty()){if(!types.count(type))throw std::runtime_error("Runeword references unknown item type");word.types.push_back(type);}}
            for(unsigned i=1;i<=3;++i){const auto type=words.Get(row,"etype"+std::to_string(i));if(!type.empty()){if(!types.count(type))throw std::runtime_error("Runeword excludes unknown item type");word.excluded.push_back(type);}}
            bool ended=false;
            for(unsigned i=1;i<=6;++i){const auto rune=words.Get(row,"Rune"+std::to_string(i));if(rune.empty()){ended=true;continue;}if(ended||!bases.count(rune))throw std::runtime_error("Runeword has a missing or unknown ingredient");word.runes.push_back(rune);}
            if(!word.types.empty()&&!word.runes.empty())recipes.push_back(std::move(word));
        }
        if(types.empty()||bases.empty()||recipes.empty())throw std::runtime_error("TXT catalog has no enabled recipes or bases");
        ready=true;
    }
    bool Load(const std::filesystem::path& directory,std::string& error) noexcept {
        try {Parse(Read(directory/L"runes.txt"),Read(directory/L"itemtypes.txt"),Read(directory/L"weapons.txt"),Read(directory/L"armor.txt"),Read(directory/L"misc.txt"));error.clear();return true;}
        catch(const std::exception& e){ready=false;error=e.what();return false;}
    }
    bool Ready() const noexcept {return ready;}
    using Translate=std::function<std::string(const std::string&,const std::string&)>;
    std::vector<Candidate> Match(std::uint32_t baseCode,std::uint32_t sockets,const Translate& translate) const {
        std::vector<Candidate> out;if(!ready||!sockets||sockets>6)return out;
        std::string code;for(unsigned i=0;i<4;++i){const char c=static_cast<char>((baseCode>>(i*8))&255U);if(!c||c==' ')break;code+=c;}
        const auto base=bases.find(code);if(base==bases.end()||base->second.quest)return out;
        const auto& lineage=base->second.lineage;
        if(lineage.count("tpot"))return out;
        const auto has=[&](const std::vector<std::string>& list){return std::any_of(list.begin(),list.end(),[&](const std::string& type){return lineage.count(type)!=0;});};
        for(std::size_t i=0;i<recipes.size();++i){
            const auto& word=recipes[i];if(word.runes.size()!=sockets||!has(word.types)||has(word.excluded))continue;
            Candidate entry{word.key+"#"+std::to_string(i),translate(word.key,word.name),{},false,false};
            for(const auto& rune:word.runes){const auto& item=bases.at(rune);if(!entry.runes.empty())entry.runes+=" + ";entry.runes+=translate(item.key,item.name.empty()?rune:item.name);}
            out.push_back(std::move(entry));
        }
        return out;
    }
};
}
