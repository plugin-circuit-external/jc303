/*
    JC303's editor as ui.wasm: the original's JC303Editor on a JC303 that never plays (JC303_PAGE), whose parameters and state the
    kit's bridge carries. The editor also reads and changes the processor's sequencer. That one is kept equal to the engine's
    with the frames of sync.h.

    The exports at the end are called from webclap-ui.js.
*/

#include <emscripten.h>

#include "sync.h"

#include <wclap_juce/editor.h>
#include <wclap_juce/editor_bridge.h>

#include "WebFonts.h"

EM_JS (void, wclap_js_send, (const void* data, int size), {
    const host = Module["webclapHost"];
    if (host && host.send) host.send (HEAPU8.slice (data, data + size));
});

namespace
{
using namespace jc303_sync;

void sendToHost (const void* data, size_t size) { wclap_js_send (data, (int) size); }

struct App
{
    App()
    {
        files.setShipped();
        sent = processor.getSequencer().getView();
        bridge.onPluginFrame = [this] (juce::uint8 type, const juce::uint8* payload, size_t size) { receiveFrame (type, payload, size); };
        bridge.onRemoteState = [this]
        {
            sent = processor.getSequencer().getView();
            knobs = getKnobs();
        };
        // Only the tuning tells of a change that isn't a parameter
        bridge.sendStateChange = [this]
        {
            juce::MemoryOutputStream out;
            processor.writeTuning (out);
            bridge.sendPluginFrame (kTuning, out.getData(), out.getDataSize());
            return true;
        };
        bridge.sendHello();
    }

    void createEditor()
    {
        editor.reset (processor.createEditorIfNeeded());
        editor->setTopLeftPosition (0, 0);
        juce::webclap::setDesktop (editor->getWidth(), editor->getHeight(), pixelRatio);

        editor->addToDesktop (0);
        editor->setVisible (true);
        editor->grabKeyboardFocus();
        bridge.sendResize (editor->getWidth(), editor->getHeight());
    }

    void tick (double timeMs)
    {
        if (startTime < 0)
            startTime = timeMs;

        // The menu lists the presets as they are when the editor is made. Without an answer from the module after a second, the factory's
        if (editor == nullptr && (hasUserFiles || (bridge.getSnapshotsReceived() == 0 && timeMs - startTime > 1000.0)))
            createEditor();

        sendEdits();
        // Also without one, now and then: with the host's audio off this is what lets the module obey, see commandsWithoutAudio
        if (const auto commands = processor.takeSeqCommands(); commands != 0 || timeMs - lastCommands > 200.0)
        {
            lastCommands = timeMs;
            bridge.sendPluginFrame (kCommands, &commands, sizeof (commands));
        }
        if (const auto now = getKnobs(); now != knobs)
        {
            knobs = now;
            sendStrings (kKnobs, now);
        }
        if (const auto now = getProgram(); hasUserFiles && now != program)
        {
            program = now;
            sendStrings (kProgram, now);
        }

        bridge.flush();

        if (hasUserFiles && timeMs - lastFiles > 100.0)
        {
            lastFiles = timeMs;
            files.sendChanges ([this] (const std::vector<uint8_t>& payload) { bridge.sendPluginFrame (kFile, payload.data(), payload.size()); }, 4 << 20);
        }
    }

    juce::ScopedJuceInitialiser_GUI juce;
    JC303 processor;
    juce::webclap::ProcessorBridge bridge { processor, sendToHost };
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    double pixelRatio = 1.0;

private:
    /** What the user has changed in the pattern since the last time. */
    void sendEdits()
    {
        Edit edit;
        std::memset (&edit, 0, sizeof (edit));
        edit.view = processor.getSequencer().getView();
        edit.steps = changedSteps (edit.view, sent);
        edit.recording = edit.view.recOn != sent.recOn || edit.view.recStep != sent.recStep;
        edit.reversePlay = edit.view.reversePlay != sent.reversePlay;
        if (edit.steps == 0 && ! edit.recording && ! edit.reversePlay)
            return;

        edit.number = ++lastEdit;
        sent = edit.view;
        bridge.sendPluginFrame (kEdit, &edit, sizeof (edit));
    }

    void receiveFrame (juce::uint8 type, const juce::uint8* payload, size_t size)
    {
        juce::MemoryInputStream in (payload, size, false);

        if (type == kEngine && size == sizeof (Engine))
        {
            Engine engine;
            std::memcpy (&engine, payload, size);
            auto& sequencer = processor.getSequencer();
            sequencer.showEngine (engine.view);

            // While an edit is on its way, the engine's pattern is older than the one shown here
            sendEdits();
            if (engine.edit != lastEdit && ! (first && lastEdit == 0))
                return;
            first = false;
            lastEdit = engine.edit;
            sequencer.setSteps (engine.view.step, 0xffff);
            sequencer.setRecStep (engine.view.recStep);
            sequencer.setRecState (engine.view.recOn);
            sequencer.setReversePlayback (engine.view.reversePlay);
            sent = sequencer.getView();
        }
        else if (type == kFile)
        {
            files.receive (payload, size);
        }
        else if (type == kProgram)
        {
            program.clear();
            program.add (in.readString());
            program.add (in.readString());
        }
        else if (type == kFilesDone)
        {
            reloadPresetBank();
            if (program.size() == 2)
            {
                if (presetBanks().contains (program[0]))
                    loadPresetBank (program[0]);
                const auto& presets = factoryPresets();
                for (size_t i = 0; i < presets.size(); ++i)
                    if (presets[i].file.getFileName() == program[1])
                        processor.setShownProgram ((int) i);
            }
            program = getProgram();
            hasUserFiles = true;
        }
    }

    juce::StringArray getKnobs() const { return { processor.getModKnob (0), processor.getModKnob (1) }; }

    juce::StringArray getProgram()
    {
        const auto& presets = factoryPresets();
        const auto index = (size_t) processor.getCurrentProgram();
        return { currentPresetBank(), index < presets.size() ? presets[index].file.getFileName() : juce::String() };
    }

    void sendStrings (uint8_t type, const juce::StringArray& strings)
    {
        juce::MemoryOutputStream out;
        for (const auto& string : strings)
            out.writeString (string);
        bridge.sendPluginFrame (type, out.getData(), out.getDataSize());
    }

    wclap_juce::FileSync files { presetFolder() };
    AcidSequencer303::View sent; // the pattern the engine has or gets
    juce::StringArray knobs { getKnobs() }, program;
    uint32_t lastEdit = 0;
    double startTime = -1.0, lastFiles = 0.0, lastCommands = 0.0;
    bool hasUserFiles = false, first = true;
};

App* app = nullptr;
} // namespace

extern "C"
{
EMSCRIPTEN_KEEPALIVE void wclap_ui_set_screen (int width, int height)
{
    juce::webclap::setScreenSize (width, height);
}

EMSCRIPTEN_KEEPALIVE int wclap_ui_init (double pixelRatio)
{
    if (app != nullptr)
        return 1;

    juce::webclap::registerFont (WebFonts::DejaVuSans_ttf, (size_t) WebFonts::DejaVuSans_ttfSize, true);
    juce::webclap::setDesktop (16, 16, pixelRatio);
    app = new App();
    app->pixelRatio = pixelRatio;
    return 1;
}

/** Returns the number of dirty rectangles to copy to the canvas. */
EMSCRIPTEN_KEEPALIVE int wclap_ui_frame (double timeMs)
{
    if (app == nullptr)
        return 0;

    const auto changed = juce::webclap::tick (timeMs);
    app->tick (timeMs);

    return changed ? (int) juce::webclap::getDirtyRects().size() : 0;
}

EMSCRIPTEN_KEEPALIVE void wclap_ui_set_desktop (int width, int height, double pixelRatio)
{
    if (app != nullptr)
        app->pixelRatio = pixelRatio;

    juce::webclap::setDesktop (width, height, pixelRatio);
}

EMSCRIPTEN_KEEPALIVE const uint8_t* wclap_ui_framebuffer() { return juce::webclap::getFramebuffer(); }
EMSCRIPTEN_KEEPALIVE int wclap_ui_framebuffer_width()      { return juce::webclap::getFramebufferWidth(); }
EMSCRIPTEN_KEEPALIVE int wclap_ui_framebuffer_height()     { return juce::webclap::getFramebufferHeight(); }

/** x, y, width, height per rectangle, physical pixels. */
EMSCRIPTEN_KEEPALIVE const int* wclap_ui_dirty_rects()
{
    return reinterpret_cast<const int*> (juce::webclap::getDirtyRects().data());
}

EMSCRIPTEN_KEEPALIVE void wclap_ui_mouse (int type, float x, float y, int buttons, int modifiers)
{
    juce::webclap::mouse ((juce::webclap::MouseEventType) type, x, y, buttons, modifiers);
}

EMSCRIPTEN_KEEPALIVE int wclap_ui_wheel (float x, float y, float deltaX, float deltaY, int isSmooth, int modifiers)
{
    return juce::webclap::wheel (x, y, deltaX, deltaY, isSmooth != 0, modifiers) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE int wclap_ui_key (int isDown, int keyCode, int textCharacter, int modifiers)
{
    return juce::webclap::key (isDown != 0, keyCode, (juce::juce_wchar) textCharacter, modifiers) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE void wclap_ui_focus (int hasFocus) { juce::webclap::focus (hasFocus != 0); }

EMSCRIPTEN_KEEPALIVE void wclap_ui_clipboard (const char* utf8)
{
    juce::webclap::setClipboardText (juce::String::fromUTF8 (utf8));
}

/** A protocol frame from the DSP side (relayed by the host). */
EMSCRIPTEN_KEEPALIVE void wclap_ui_receive (const uint8_t* data, int size)
{
    if (app != nullptr)
        app->bridge.receive (data, (size_t) size);
}

/** Parameter list as JSON, for test hosts that have no DSP module to ask. Not part of the protocol. */
EMSCRIPTEN_KEEPALIVE const char* wclap_ui_describe()
{
    static std::string json;

    if (app == nullptr)
        return "[]";

    juce::Array<juce::var> list;

    for (auto* parameter : app->processor.getParameters())
    {
        auto* object = new juce::DynamicObject();
        object->setProperty ("id", (juce::int64) juce::webclap::ProcessorBridge::clapIdFor (*parameter));
        object->setProperty ("name", parameter->getName (64));
        object->setProperty ("value", parameter->getValue());
        object->setProperty ("text", parameter->getCurrentValueAsText());
        list.add (juce::var (object));
    }

    json = juce::JSON::toString (juce::var (list), true).toStdString();
    return json.c_str();
}

/** Display text for a normalised value, for the same test hosts. */
EMSCRIPTEN_KEEPALIVE const char* wclap_ui_value_text (uint32_t clapId, double value)
{
    static std::string text;

    if (app == nullptr)
        return "";

    if (auto* parameter = app->bridge.findParameter (clapId))
        text = parameter->getText ((float) value, 32).toStdString();
    else
        text.clear();

    return text.c_str();
}
}
