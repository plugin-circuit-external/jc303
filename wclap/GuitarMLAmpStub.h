// In the editor's half: GuitarMLAmp without its 5.6 MB of models. Only the names are needed.

#pragma once

#include "dsp/guitarml-byod/processors/drive/GuitarMLModels.h"

class GuitarMLAmp
{
public:
    void prepareProcessing (double, int) {}
    void processAudioBlock (juce::AudioBuffer<float>&) {}
    void resetState() {}
    void setDriver (float) {}
    void loadUserModel (int) {}
    void setModelList (juce::Array<juce::File>, juce::StringArray) {}
    juce::StringArray getModelListNames() { return RONNTags::guitarMLModelNames; }
    int getModelListSize() { return RONNTags::numBuiltInModels; }
};
