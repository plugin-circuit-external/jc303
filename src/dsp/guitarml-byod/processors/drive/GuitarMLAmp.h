#pragma once

#include <atomic>

#include "neural_utils/ResampledRNNAccelerated.h"

#include "../BaseProcessor.h"
#include "../utility/DCBlocker.h"
#include "GuitarMLModels.h"

class GuitarMLAmp : public BaseProcessor
{
public:
    explicit GuitarMLAmp (UndoManager* um = nullptr);
    ~GuitarMLAmp() override;

    ProcessorType getProcessorType() const override { return Drive; }
    static ParamLayout createParameterLayout();

    void prepare (double sampleRate, int samplesPerBlock) override;
    void processAudio (AudioBuffer<float>& buffer) override;

    /** Audio thread: forgets the sound, when it processes the next time. */
    void resetState() { needsReset = true; }

    /* std::unique_ptr<XmlElement> toXML() override;
    void fromXML (XmlElement* xml, const chowdsp::Version& version, bool loadPosition) override;

    bool getCustomComponents (OwnedArray<Component>& customComps, chowdsp::HostContextProvider& hcp) override;
    void addToPopupMenu (PopupMenu& menu) override; */

    void loadModel (int modelIndex, Component* parentComponent = nullptr, bool immediate = false);
    String getCurrentModelName() const;
    
    // added by midilab
    void setModelList(juce::Array<juce::File> modelFileList, juce::StringArray modelNameList) { 
        // modelList should contain built in models data first
        modelListNames.addArray(RONNTags::guitarMLModelNames);
        // add each element of modelNameList to the end of modelListNames
        modelListNames.addArray(modelNameList);
        // this list is only for user json files. no buil-in here
        modelList = modelFileList;
    }
    juce::StringArray getModelListNames() { return modelListNames; }
    int getModelListSize() { return RONNTags::numBuiltInModels + modelList.size(); }
    int getCurrentModelIndex() { return currentModelIndex; }
    void loadUserModel(int modelIndex) {
        jassert (juce::MessageManager::existsAndIsCurrentThread());
        if (modelIndex >= getModelListSize())
            modelIndex = getModelListSize() - 1;
        if (modelIndex < 0)
            modelIndex = 0;
        // load built-in model
        if (modelIndex < RONNTags::numBuiltInModels) {
            loadModel (modelIndex);
        // load user model
        } else {
            try
            {
                const auto modelFile = modelList[modelIndex];
                const auto modelJson = chowdsp::JSONUtils::fromFile (modelFile);

                // throws on anything but the two LSTM40 shapes
                requestModelSwap (modelJson, modelFile.getFileNameWithoutExtension());
                currentModelIndex = modelIndex;
            } catch (const std::exception& exc) {
                loadModel (0);
                //const auto errorMessage = String { "Unable to load GuitarML model from file!\n\n" } + exc.what();
            }
        }
    }
    void setDriver (float value) {
        driver.store (value);
        applyDriver();
    }

private:
    std::atomic<float> driver { -1.0f }; // below 0: not set yet
    void applyDriver() {
        const float value = driver.load();
        if (value < 0.0f)
            return;
        // audio thread: JUCE 8's base setValue() is the host's own audio-callback write API, so
        // it is safe here; only the per-call ValueTree lookup used to be. Use the pointers cached
        // at construction instead (same write, no lookup).
        chowdsp::FloatParameter* target = (modelArch == ModelArch::LSTM40Cond) ? conditionParamPtr : gainParam;
        if (target != nullptr)
            static_cast<juce::AudioProcessorParameter*> (target)->setValue (value);
    }

    struct Model;
    std::unique_ptr<Model> createModel (const chowdsp::json& modelJson, const String& modelName) const;
    void prepareModel (Model& model) const;
    void useActiveModel();
    void requestModelSwap (const chowdsp::json& modelJson, const String& newModelName);
    using ModelChangeBroadcaster = chowdsp::Broadcaster<void()>;
    ModelChangeBroadcaster modelChangeBroadcaster;

    chowdsp::FloatParameter* gainParam = nullptr;
    chowdsp::FloatParameter* conditionParamPtr = nullptr;
    chowdsp::SmoothedBufferValue<float> conditionParam;
    chowdsp::BoolParameter* sampleRateCorrectionFilterParam = nullptr;
    chowdsp::Gain<float> inGain;

    SpinLock modelChangingMutex;
    double processSampleRate = 96000.0;
    std::shared_ptr<FileChooser> customModelChooser;

    template <int numIns, int hiddenSize>
    using GuitarML_LSTM = EA::Variant<rnn_sse_arm::RNNAccelerated<numIns, hiddenSize, RecurrentLayerType::LSTMLayer, (int) RTNeural::SampleRateCorrectionMode::LinInterp>
#if JUCE_INTEL
                                      ,
                                      rnn_avx::RNNAccelerated<numIns, hiddenSize, RecurrentLayerType::LSTMLayer, (int) RTNeural::SampleRateCorrectionMode::LinInterp>
#endif
                                      >;

    using LSTM40Cond = GuitarML_LSTM<2, 40>;
    using LSTM40NoCond = GuitarML_LSTM<1, 40>;

    chowdsp::HighShelfFilter<float> sampleRateCorrectionFilter;

    enum class ModelArch
    {
        LSTM40Cond,
        LSTM40NoCond,
    };

    ModelArch modelArch = ModelArch::LSTM40NoCond;

    // One network with its weights. The message thread builds and frees them, the audio thread only swaps the
    // pointers, see processAudio()
    struct Model
    {
        String name;
        ModelArch arch = ModelArch::LSTM40NoCond;
        double sampleRate = 44100.0;
        LSTM40Cond cond;
        LSTM40NoCond noCond;
    };

    std::unique_ptr<Model> activeModel;
    bool needsReset = false;
    int maxBlockSize = 0;
    void settle();

    DCBlocker dcBlocker;

    float normalizationGain = 1.0f;

    // click-free model swap: UI thread builds + queues, audio thread fades/swaps/fades
    enum class FadeState { Idle, FadeOut, Gap, FadeIn };
    std::atomic<bool> modelSwapRequested { false };
    std::unique_ptr<Model> pendingModel; // the next one, after a swap the last one

    // audio-thread-only swap fade state
    FadeState fadeState = FadeState::Idle;
    float overdriveFade = 1.0f;
    static constexpr float modelFadeSeconds = 0.01f; // 10 ms fade-out + fade-in

    // added by midilab
    juce::Array<juce::File> modelList;    
    juce::StringArray modelListNames;
    int currentModelIndex = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GuitarMLAmp)
};
