#pragma once

#include <cstdint>
#include <string>

namespace obs_app_mixer {

// Supported language override values: "auto", "ru-RU", "en-US"
std::string getLanguageOverride();
void setLanguageOverride(const std::string &langCode);

// Scene transition fade override: -1 = Auto (OBS transition duration), 0 = Off, >0 = manual ms
int getSceneFadeDurationOverrideMs();
void setSceneFadeDurationOverrideMs(int durationMs);
uint32_t resolveSceneFadeDurationMs();

} // namespace obs_app_mixer
