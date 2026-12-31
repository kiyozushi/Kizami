#pragma once
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace startup {
inline std::string name(const std::string &p) {
    return p.substr(p.find_last_of('/')+1);
}
inline bool usable(const std::string &p) {
    struct stat st{};
    return !p.empty() && p.front()=='/' && name(p)!="nologin" && name(p)!="false"
        && name(p)!="kizami" && stat(p.c_str(),&st)==0 && S_ISREG(st.st_mode)
        && access(p.c_str(),X_OK)==0;
}
inline std::string selectShell(const std::string &requested, const std::string &fish,
                               const std::string &env, const std::string &login) {
    if (!requested.empty()) return usable(requested) ? requested : "";
    if (usable(fish)) return fish;
    if (usable(env)) return env;
    if (usable(login)) return login;
    for (auto path : {"/bin/bash","/bin/sh"}) if (usable(path)) return path;
    return {};
}
}
