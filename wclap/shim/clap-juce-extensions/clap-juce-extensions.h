// The part of clap-juce-extensions that JC303 uses. Nobody asks for its preset files here: the kit has no preset-load.

#pragma once

#include <juce_core/juce_core.h>

namespace clap_juce_extensions
{
struct clap_juce_audio_processor_capabilities
{
    virtual ~clap_juce_audio_processor_capabilities() = default;
    virtual bool supportsPresetLoad() const noexcept { return false; }
    virtual bool presetLoadFromLocation (uint32_t, const char*, const char*) noexcept { return false; }
    void reportPresetLoadError (uint32_t, const char*, const char*, int32_t, const juce::String&) {}
    void reportPresetLoaded (uint32_t, const char*, const char*) {}
};
} // namespace clap_juce_extensions
