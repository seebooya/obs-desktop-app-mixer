#pragma once

#include <string>

namespace obs_app_mixer {

// Supported language override values: "auto", "ru-RU", "en-US"
std::string getLanguageOverride();
void setLanguageOverride(const std::string &langCode);

} // namespace obs_app_mixer
