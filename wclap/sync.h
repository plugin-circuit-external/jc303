/*
    What the editor (ui.wasm) and the engine (module.wasm) exchange beside parameters and whole states:

        file      both           a file of the user's preset folder, see wclap_juce/file_sync.h
        filesDone module -> UI   all of the user's files were sent
        engine    module -> UI   Engine: what the sequencer does and its pattern
        edit      UI -> module   Edit: steps, recording and reverse playback that the user has changed
        commands  UI -> module   u32: JC303::SeqCommand, four bits each, the oldest in the highest ones, or 0
        knobs     UI -> module   two strings: the parameters on the two mod knobs
        tuning    UI -> module   JC303::writeTuning()
        program   both           two strings: bank and file name of the preset that is chosen. Kept as long as the plugin lives, as in the original
*/

#pragma once

#include "JC303.h"
#include "Presets.h"

#include <wclap_juce/file_sync.h>
#include <wclap_juce/protocol.h>

#include <type_traits>

namespace jc303_sync
{
enum Frame : uint8_t
{
    kFile = juce::webclap::protocol::firstPluginType,
    kFilesDone,
    kEngine,
    kEdit,
    kCommands,
    kKnobs,
    kTuning,
    kProgram
};

struct Engine
{
    uint32_t edit; // the last Edit that is in it
    AcidSequencer303::View view;
};

struct Edit
{
    uint32_t number;
    uint32_t steps; // a bit for each step that has changed
    bool recording, reversePlay; // whether these have changed
    AcidSequencer303::View view;
};

static_assert (std::is_trivially_copyable_v<Engine> && std::is_trivially_copyable_v<Edit>);

inline bool equal (const StepData303& a, const StepData303& b) { return std::memcmp (&a, &b, sizeof (a)) == 0; }

inline uint32_t changedSteps (const AcidSequencer303::View& a, const AcidSequencer303::View& b)
{
    uint32_t mask = 0;
    for (int i = 0; i < SEQ303_STEP_MAX; ++i)
        if (! equal (a.step[i], b.step[i]))
            mask |= 1u << i;
    return mask;
}

inline juce::File presetFolder() { return factoryPresetsDirectory().getParentDirectory(); }
} // namespace jc303_sync
