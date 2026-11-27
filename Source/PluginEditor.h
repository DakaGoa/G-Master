#pragma once
#include "PluginProcessor.h"

namespace gm
{
class GMasterEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit GMasterEditor (GMasterProcessor&);
    ~GMasterEditor() override;

    void resized() override;
    void poll();                    // pull meters/state from the processor (timer-driven; public for the offline test)
    void showKickBass (bool shouldShow);

    static constexpr int baseW = 1120, baseH = 720;

private:
    void timerCallback() override { poll(); }

    struct Content;
    std::unique_ptr<Content> content;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GMasterEditor)
};
} // namespace gm
