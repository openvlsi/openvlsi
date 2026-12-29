#pragma once

#include "openvlsilib/pdk.hpp"
#include "openvlsilib/platform.hpp"
#include "openvlsilib/simulation.hpp"

#include <doctest/doctest.h>

#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

// Shared capability guards for the doctest suite. External-tool tests stay
// registered (and pass) on hosts without optional tools, while reporting a
// visible WARN line so skipped coverage is grep-able in CI and local logs.
namespace testsupport {

inline std::optional<std::filesystem::path> findExecutable(const std::string &name) {
    std::string environmentName = "OPENVLSI_";
    for (const char character : name)
        environmentName.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(character))));
    if (const auto *overridePath = std::getenv(environmentName.c_str()); overridePath && *overridePath) {
        std::error_code status;
        if (std::filesystem::is_regular_file(overridePath, status) && !status)
            return std::filesystem::path(overridePath);
    }
    if (const auto found = openvlsi::findExecutableOnPath(name))
        return *found;
    return std::nullopt;
}

inline bool hasExecutable(const std::string &name) { return findExecutable(name).has_value(); }

inline std::vector<std::string> missingExecutables(std::initializer_list<const char *> names) {
    std::vector<std::string> missing;
    for (const auto *name : names) {
        if (!hasExecutable(name))
            missing.push_back(name);
    }
    return missing;
}

// Returns true when every tool is available. Otherwise logs a visible warning
// naming the missing tools so the caller can return early without failing.
inline bool requireExecutables(std::initializer_list<const char *> names) {
    const auto missing = missingExecutables(names);
    if (missing.empty())
        return true;
    std::string message = "SKIP: missing external tool(s): ";
    for (std::size_t index = 0; index < missing.size(); ++index) {
        if (index != 0)
            message += ", ";
        message += missing[index];
    }
    WARN(message);
    return false;
}

inline bool hasIcarusVerilog() { return hasExecutable("iverilog") && hasExecutable("vvp"); }
inline bool hasNgspiceExecutable() { return hasExecutable("ngspice"); }
inline bool hasNgspiceLibrary() { return openvlsi::ngspiceLibraryAvailable(); }
inline bool hasKlayout() { return hasExecutable("klayout"); }
inline bool hasYosys() { return hasExecutable("yosys"); }

inline bool hasOpenRoadHelper() {
    const auto isFile = [](const std::filesystem::path &path) {
        std::error_code status;
        return std::filesystem::is_regular_file(path, status) && !status;
    };
    if (const auto *configured = std::getenv("OPENVLSI_OPENROAD_HELPER"); configured && *configured) {
        if (isFile(configured))
            return true;
    }
    const auto executable = openvlsi::currentExecutablePath();
    if (!executable.empty()) {
        if (isFile(executable.parent_path() / "openvlsi-openroad"))
            return true;
#ifdef _WIN32
        if (isFile(executable.parent_path() / "openvlsi-openroad.exe"))
            return true;
#endif
    }
    return hasExecutable("openvlsi-openroad");
}

inline bool hasPdk(const std::string &id) { return !openvlsi::findPdks(id).empty(); }

inline bool requirePdk(const std::string &id) {
    if (hasPdk(id))
        return true;
    WARN("SKIP: optional PDK package " + id + " is not installed");
    return false;
}

} // namespace testsupport
