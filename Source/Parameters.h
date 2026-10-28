#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace snackverb::params
{
// Parameter IDs are part of the saved-state format; never rename them.
inline constexpr const char* mix = "mix";
inline constexpr const char* preDelay = "predelay";
inline constexpr const char* size = "size";
inline constexpr const char* decay = "decay";
inline constexpr const char* damping = "damping";
inline constexpr const char* lowCut = "lowcut";
inline constexpr const char* highCut = "highcut";
inline constexpr const char* width = "width";
inline constexpr const char* modulation = "modulation";
inline constexpr const char* reverseMode = "reversemode";
inline constexpr const char* reverseSync = "reversesync";
inline constexpr const char* reverseDivision = "reversedivision";
inline constexpr const char* reverseWindowMs = "reversewindowms";
inline constexpr const char* quality = "quality";

inline constexpr int parameterVersion = 1;

inline const juce::StringArray reverseModeChoices { "Off", "Swell (Experimental)", "True Reverse (Experimental)" };
inline const juce::StringArray reverseDivisionChoices { "1/8", "1/4", "1/2", "1 Bar" };
inline const juce::StringArray qualityChoices { "Eco", "High" };

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
} // namespace snackverb::params
