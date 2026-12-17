#pragma once
#include <algorithm>
#include <cctype>
#include <string>

namespace beatsling {
inline bool isYouTubeUrl(const std::string& value) {
    if (value.size() > 2048 || value.compare(0,8,"https://") != 0) return false;
    for (unsigned char c : value)
        if (c <= 32 || c >= 127 || c == '\\' || c == '"' || c == '\'') return false;
    auto slash = value.find('/',8);
    if (slash == std::string::npos) return false;
    auto host = value.substr(8,slash-8);
    std::transform(host.begin(),host.end(),host.begin(),[](unsigned char c){return char(std::tolower(c));});
    if (host != "youtube.com" && host != "www.youtube.com" && host != "m.youtube.com"
        && host != "music.youtube.com" && host != "youtu.be" && host != "www.youtu.be") return false;
    auto tail = value.substr(slash);
    auto end = tail.find_first_of("?#");
    auto path = tail.substr(0,end);
    std::string id;
    if (host == "youtu.be" || host == "www.youtu.be") id = path.substr(1);
    else if (path.compare(0,8,"/shorts/") == 0) id = path.substr(8);
    else if (path.compare(0,6,"/live/") == 0) id = path.substr(6);
    else if (path.compare(0,7,"/embed/") == 0) id = path.substr(7);
    else if (path == "/watch" && end != std::string::npos && tail[end] == '?') {
        size_t pos = end+1;
        while (pos < tail.size()) {
            size_t next = tail.find_first_of("&#",pos);
            auto pair = tail.substr(pos,next-pos);
            if (pair.compare(0,2,"v=") == 0) {
                if (!id.empty()) return false;
                id = pair.substr(2);
            }
            if (next == std::string::npos || tail[next] == '#') break;
            pos = next+1;
        }
    }
    return id.size() == 11 && std::all_of(id.begin(),id.end(),[](unsigned char c){
        return std::isalnum(c) || c == '_' || c == '-';
    });
}
}
