// Copyright (c) 2026 MadMike. MIT License.
#pragma once
#include <D2RLPlugin/item.h>
#include "../include/grail_runeword_service.h"
#include <algorithm>
#include <charconv>
#include <cctype>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace RunewordTooltip {
struct Settings { bool enabled = true; unsigned modifier = 0x11; std::size_t pageSize = 5; std::string txtDirectory; };
inline std::string Trim(std::string_view s) {
    auto a = s.find_first_not_of(" \t\r\n");
    if (a == s.npos) return {};
    return std::string(s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1));
}
inline std::string_view ConfigLine(std::string_view raw) {
    char quote{};
    for (std::size_t i=0;i<raw.size();++i) {
        const char c=raw[i];
        if (quote=='"' && c=='\\') { if(i+1<raw.size())++i; continue; }
        if (quote) { if(c==quote)quote=0; }
        else if(c=='\'' || c=='"')quote=c;
        else if(c=='#')return raw.substr(0,i);
    }
    return raw;
}
inline std::string ConfigString(const std::string& value) {
    if(value.size()<2 || (value.front()!='\'' && value.front()!='"') || value.back()!=value.front())throw std::runtime_error("Expected a quoted string");
    std::string out;
    for(std::size_t i=1;i+1<value.size();++i){
        char c=value[i];
        if(c==value.front())throw std::runtime_error("Unescaped quote in string");
        if(value.front()=='"' && c=='\\'){
            if(++i+1>=value.size())throw std::runtime_error("Incomplete string escape");
            c=value[i];if(c!='\\'&&c!='"')throw std::runtime_error("Use a single-quoted literal for Windows paths");
        }
        out+=c;
    }
    return out;
}
// Reads owned values only. Other sections, including IHT metadata, are never saved.
inline Settings ParseSettings(std::string_view text) {
    Settings out;
    std::string section;
    bool enabledSeen{}, modifierSeen{}, pageSeen{}, directorySeen{};
    while (!text.empty()) {
        const auto end = text.find('\n');
        auto raw = text.substr(0, end);
        text = end == text.npos ? std::string_view{} : text.substr(end + 1);
        auto line = Trim(ConfigLine(raw));
        if (line.empty()) continue;
        if (line.front() == '[') { section = line; continue; }
        if (section != "[settings]") continue;
        const auto eq = line.find('=');
        if (eq == line.npos) throw std::runtime_error("Expected a setting assignment");
        const auto name = Trim(std::string_view(line).substr(0, eq));
        const auto value = Trim(std::string_view(line).substr(eq + 1));
        if (name == "enabled") {
            if (enabledSeen || (value != "true" && value != "false")) throw std::runtime_error("enabled must be true or false");
            enabledSeen = true; out.enabled = value == "true";
        } else if (name == "modifier") {
            if (modifierSeen) throw std::runtime_error("Duplicate modifier");
            modifierSeen = true;
            if (value == "\"Ctrl\"") out.modifier = 0x11;
            else if (value == "\"Shift\"") out.modifier = 0x10;
            else if (value == "\"Alt\"") out.modifier = 0x12;
            else throw std::runtime_error("modifier must be Ctrl, Shift or Alt");
        } else if (name == "page_size") {
            unsigned n{};
            const auto result = std::from_chars(value.data(), value.data() + value.size(), n);
            if (pageSeen || result.ec != std::errc{} || result.ptr != value.data() + value.size() || n < 1 || n > 16)
                throw std::runtime_error("page_size must be 1 through 16");
            pageSeen = true; out.pageSize = n;
        } else if (name == "txt_directory") {
            if(directorySeen)throw std::runtime_error("Duplicate txt_directory");
            directorySeen=true;out.txtDirectory=ConfigString(value);
        }
    }
    return out;
}
inline bool Eligible(const D2RL::Items::ItemInfo& item) {
    using Q = D2RL::Items::Quality;
    return (item.quality == Q::Inferior || item.quality == Q::Normal || item.quality == Q::Superior)
        && item.socketCount > 0 && item.socketCount <= 6 && item.socketedItemCount == 0;
}
struct Candidate { std::string key, name, runes; bool stored{}; bool statusKnown=true; };
// Strip embedded markup/control bytes before applying our own per-name color.
inline std::string Plain(std::string_view input) {
    std::string out;
    for (std::size_t i = 0; i < input.size();) {
        const auto rest = input.substr(i);
        if (rest.starts_with("\xee\x81\xbe") || rest.starts_with("\xc3\xbf" "c")) {
            i += std::min<std::size_t>(4, rest.size()); continue;
        }
        if (rest.starts_with("\xff" "c")) { i += std::min<std::size_t>(3, rest.size()); continue; }
        const auto c = static_cast<unsigned char>(input[i++]);
        if (c >= 32 && c != 127) out += static_cast<char>(c);
        else if (c == '\n' || c == '\r' || c == '\t') out += ' ';
    }
    return out;
}
inline std::string Render(const std::vector<Candidate>& entries, std::size_t page, std::size_t pageSize, std::size_t capacity) {
    if (entries.empty() || !pageSize || capacity < 2) return {};
    const auto pages = (entries.size() + pageSize - 1) / pageSize;
    page %= pages;
    // The UTF-8 service preserves already-native D2R color controls. The live
    // game parses U+E07E plus the palette digit, not the literal text "ÿc".
    constexpr char white[] = "\xee\x81\xbe" "0";
    constexpr char green[] = "\xee\x81\xbe" "2";
    constexpr char red[] = "\xee\x81\xbe" "1";
    constexpr char gold[] = "\xee\x81\xbe" "4";
    std::string out;
    // Reserve room for the complete paging footer; never cut a UTF-8 string or color marker.
    const auto footer = pages > 1 ? std::string(white) + "[ " + std::to_string(page + 1) + " / " + std::to_string(pages) + " ]" : std::string{};
    for (auto i = page * pageSize; i < std::min(entries.size(), (page + 1) * pageSize); ++i) {
        const auto& e = entries[i];
        auto line = std::string(!e.statusKnown ? gold : e.stored ? green : red) + Plain(e.name) + white + ": " + Plain(e.runes) + white;
        const auto needed = out.size() + (out.empty() ? 0 : 1) + line.size() + (footer.empty() ? 0 : footer.size() + 1);
        if (needed >= capacity) return {}; // Fail closed; do not silently omit recipes.
        if (!out.empty()) out += '\n';
        out += line;
    }
    if (!footer.empty()) out += '\n' + footer;
    return out;
}
}
