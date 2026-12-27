/*
    JC303 as module.wasm: the original's processor, wrapped by the kit's plugin.cpp. JC303_HEADLESS leaves out the editor, which
    is ui.wasm (editor.cpp). sync.h lists what the two exchange beside parameters and states.
*/

#include "sync.h"

#include <wclap_juce/plugin.h>

#include <clap/plugin-features.h>

#include <atomic>
#include <cmath>

namespace
{
using namespace jc303_sync;

/** The original's processor with a guard on its output: what isn't a finite number becomes 0 and the rest stays within 100 (+40 dBFS),
    below that nothing changes. When it happens, the engine is cleared. plugin.cpp creates this one, see CMakeLists.txt. */
struct GuardedPlugin final : JC303
{
    using JC303::processBlock;

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        blocks.fetch_add (1, std::memory_order_relaxed);
        if (busy.exchange (true, std::memory_order_acquire)) // commandsWithoutAudio, once in the moment audio comes back
        {
            lostMidi = true;
            buffer.clear();
            midi.clear();
            return;
        }
        if (lostReset.exchange (false))
            JC303::reset();
        if (lostMidi.exchange (false))
            endAllNotes();
        JC303::processBlock (buffer, midi);
        busy.store (false, std::memory_order_release);

        constexpr auto limit = 99.99999f; // +40 dB. Bridges take 100 and more for a fault and set it to 0
        auto found = false;
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        {
            auto* samples = buffer.getWritePointer (channel);
            for (int i = 0; i < buffer.getNumSamples(); ++i)
            {
                if (std::abs (samples[i]) <= limit)
                    continue;
                samples[i] = std::isfinite (samples[i]) ? std::copysign (limit, samples[i]) : 0.0f;
                found = true;
            }
        }
        if (found)
            reset();
    }

    void reset() override
    {
        if (busy.exchange (true, std::memory_order_acquire))
        {
            lostReset = true; // done with the next block
            return;
        }
        JC303::reset();
        busy.store (false, std::memory_order_release);
    }

    /** Main thread, about 30 times a second: "generate", "clear", "undo" and pattern offsets wait for the next block. A host
        that has stopped processing never sends one. */
    void commandsWithoutAudio()
    {
        const auto now = juce::Time::getMillisecondCounter();
        if (const auto count = blocks.load (std::memory_order_relaxed); count != seenBlocks)
        {
            seenBlocks = count;
            lastBlock = now;
        }
        if (now - lastBlock < 300u || busy.exchange (true, std::memory_order_acquire))
            return;
        applySeqCommandsWithoutAudio();
        busy.store (false, std::memory_order_release);
    }

private:
    std::atomic<uint32_t> blocks { 0 };
    std::atomic<bool> busy { false };
    std::atomic<bool> lostMidi { false }, lostReset { false };
    uint32_t seenBlocks = 0;
    juce::uint32 lastBlock = juce::Time::getMillisecondCounter();
};

struct Page final : wclap_juce::PageExtension
{
    void opened() override
    {
        files.forget();
        sending = true;
        sentEngine = false;
    }

    void receive (juce::AudioProcessor& processor, uint8_t type, const void* payload, size_t size) override
    {
        auto& p = static_cast<JC303&> (processor);
        juce::MemoryInputStream in (payload, size, false);

        if (type == kFile)
        {
            files.receive (payload, size);
        }
        else if (type == kEdit && size == sizeof (Edit))
        {
            Edit edit;
            std::memcpy (&edit, payload, size);
            auto& sequencer = p.getSequencer();
            for (auto& step : edit.view.step)
                step.note = std::min<uint8_t> (step.note, 127);
            sequencer.setSteps (edit.view.step, edit.steps);
            if (edit.recording)
            {
                sequencer.setRecStep (edit.view.recStep % SEQ303_STEP_MAX);
                sequencer.setRecState (edit.view.recOn);
            }
            if (edit.reversePlay)
                sequencer.setReversePlayback (edit.view.reversePlay);
            lastEdit = edit.number;
            pageEditedState = edit.steps != 0;
        }
        else if (type == kCommands && size == sizeof (uint32_t))
        {
            const auto commands = (uint32_t) in.readInt();
            for (int shift = 28; shift >= 0; shift -= 4)
                if (const auto command = (commands >> shift) & 15u; command != 0)
                    p.seqCommand (static_cast<JC303::SeqCommand> (command));
            // The page also sends this empty, now and then: with the host's audio off nothing else may run here
            const auto before = p.getSequencer().getView();
            static_cast<GuardedPlugin&> (p).commandsWithoutAudio();
            const auto after = p.getSequencer().getView();
            pageEditedState = commands != 0 || std::memcmp (before.step, after.step, sizeof (before.step)) != 0;
        }
        else if (type == kKnobs)
        {
            for (int i = 0; i < 2; ++i)
                p.setModKnob (i, in.readString());
            pageEditedState = true;
        }
        else if (type == kTuning)
        {
            p.readTuning (in);
            pageEditedState = true;
        }
        else if (type == kProgram)
        {
            program.replaceAll (payload, size);
        }
    }

    void update (juce::AudioProcessor& processor, const Sender& send) override
    {
        Engine now;
        std::memset (&now, 0, sizeof (now)); // also between its members
        now.edit = lastEdit;
        now.view = static_cast<JC303&> (processor).getSequencer().getView();
        if (! sentEngine || std::memcmp (&now, &last, sizeof (now)) != 0)
        {
            send (kEngine, &now, sizeof (now));
            std::memcpy (&last, &now, sizeof (now));
            sentEngine = true;
        }

        if (sending && files.sendChanges ([&] (const std::vector<uint8_t>& payload) { send (kFile, payload.data(), payload.size()); }, 1 << 20))
        {
            sending = false;
            if (! program.isEmpty())
                send (kProgram, program.getData(), program.getSize());
            send (kFilesDone, nullptr, 0);
        }
    }

    void runMainThread (juce::AudioProcessor& processor) override { static_cast<GuardedPlugin&> (processor).commandsWithoutAudio(); }

private:
    bool sending = false, sentEngine = false;
    uint32_t lastEdit = 0;
    Engine last;
    juce::MemoryBlock program;
    wclap_juce::FileSync files { presetFolder() };
};
} // namespace

juce::AudioProcessor* createGuardedPlugin() { return new GuardedPlugin(); }

std::unique_ptr<wclap_juce::PageExtension> wclap_juce::createPageExtension() { return std::make_unique<Page>(); }

const wclap_juce::PluginInfo& wclap_juce::getPluginInfo()
{
    static const char* const features[] = { CLAP_PLUGIN_FEATURE_INSTRUMENT, CLAP_PLUGIN_FEATURE_SYNTHESIZER, CLAP_PLUGIN_FEATURE_STEREO, nullptr };

    static const PluginInfo info {
        "co.midilab.JC303",
        JucePlugin_Name,
        JucePlugin_Manufacturer,
        "https://github.com/midilab/jc303",
        JucePlugin_VersionString,
        "TB-303 bass line synthesizer with a step sequencer, further filter and oscillator models and neural overdrive",
        features,
        "/ui/index.html",
        930,
        540
    };

    return info;
}
