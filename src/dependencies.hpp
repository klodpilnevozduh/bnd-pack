#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

struct Backend {
    std::vector<std::string> command;
    std::map<std::string, std::vector<std::string>> packages;
    bool apt_rpm = false;
};

Backend system_backend(std::string_view os_release = "/etc/os-release");
std::string dependency_key(std::string key);
std::string canonical_dependency(const std::string &name);
const std::map<std::string, std::string> &dependency_aliases();
std::map<std::string, std::string> dependency_catalog();

namespace dependency_detail {
std::map<std::string, std::string_view> package_aliases();
}
