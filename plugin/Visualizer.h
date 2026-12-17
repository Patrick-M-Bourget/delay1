#pragma once

#include "PluginProcessor.h"
#include "plugkit/ui/DelayVisualizer.h"

namespace delay1
{
class Visualizer final : public plugkit::ui::DelayVisualizer
{
public:
    explicit Visualizer (PluginProcessor& processor);
    PluginProcessor::View view() const { return static_cast<PluginProcessor::View> (DelayVisualizer::view()); }
    void setView (PluginProcessor::View next) { DelayVisualizer::setView (static_cast<DelayVisualizer::View> (next)); }
    void update (const PluginProcessor::Levels& levels, double seconds)
    {
        DelayVisualizer::update ({ levels.inputDb, levels.keyDb, levels.echoDb }, seconds);
    }
};
} // namespace delay1
