#pragma once

#include <algorithm>
#include <cctype>
#include <string>

namespace openvlsi {

// Canonical signal comparison form matching openvlsipy_sim._normalize_signal:
// strips all whitespace, lowercases, and unwraps a leading v(...).
inline std::string normalizeSignalName(const std::string &name) {
    std::string value;
    value.reserve(name.size());
    for (unsigned char ch : name) {
        if (!std::isspace(ch))
            value.push_back(static_cast<char>(std::tolower(ch)));
    }
    if (value.size() >= 3 && value.starts_with("v(") && value.back() == ')')
        return value.substr(2, value.size() - 3);
    return value;
}

inline bool signalNamesMatch(const std::string &left, const std::string &right) {
    return normalizeSignalName(left) == normalizeSignalName(right);
}

} // namespace openvlsi
