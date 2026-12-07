/**
 * @file center_short_names.cpp
 * @brief Implementation of CenterShortNames lookup table.
 */

#include "live_renderer/iplaylaserforce/center_short_names.hpp"

#include <cctype>

namespace live_renderer {
namespace {

std::string TrimWhitespace(std::string_view input) {
    size_t start = 0;
    while (start < input.size() &&
           std::isspace(static_cast<unsigned char>(input[start]))) {
        ++start;
    }
    size_t end = input.size();
    while (end > start &&
           std::isspace(static_cast<unsigned char>(input[end - 1]))) {
        --end;
    }
    return std::string(input.substr(start, end - start));
}

}  // namespace

const std::unordered_map<std::string, std::string>& CenterShortNames::GetMap() {
    static const std::unordered_map<std::string, std::string> kCenterShortNames = {
        {"The Fun Warehouse, Syracuse", "Syracuse"},
        {"Invasion Laser Tag, San Marcos, CA, US", "San Marcos"},
        {"Loveland Laser Tag Fun Center", "Loveland"},
        {"Lost Worlds Entertainment, City of Industry, CA", "Lost Worlds LA"},
        {"Lasertag Deutschland 1, Darmstadt, Germany", "Darmstadt"},
        {"Lasertag Deutschland 2, Darmstadt, Germany", "Darmstadt"},
        {"Lazertag Extreme, CA, USA", "Simi Valley"},
        {"Ricany Lasergame, Ricany, CZ", "Ricany"},
        {"Laserforce Brisbane, QLD, AU", "Brisbane"},
        {"Laserforce Wellington, NZ", "Wellington"},
        {"Laserforce Auckland", "Auckland"},
        {"Lasertag Of Carmichael", "Sacramento"},
        {"Revolution Laser Tag & Arcade, MI, USA", "Detroit"},
        {"Atlantis Laser Tag, San Diego", "Atlantis"},
        {"Laser Mania, St George, UT, USA", "St. George"},
    };
    return kCenterShortNames;
}

std::string CenterShortNames::GetShortName(std::string_view center_name) {
    const std::string trimmed = TrimWhitespace(center_name);
    const auto& map = GetMap();
    const auto it = map.find(trimmed);
    if (it != map.end()) {
        return it->second;
    }
    return trimmed.empty() ? std::string(center_name) : trimmed;
}

}  // namespace live_renderer
