// What juce_generate_juce_header writes for JC303: the modules it links. The editor needs chowdsp's only for the models, which it hasn't got.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

#if ! JC303_PAGE
#include <chowdsp_json/chowdsp_json.h>
#include <chowdsp_dsp_utils/chowdsp_dsp_utils.h>
#include <chowdsp_plugin_base/chowdsp_plugin_base.h>
#endif

#if ! JC303_HEADLESS
#include "BinaryData.h"
#endif

using namespace juce;
