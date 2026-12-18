#include "PluginEditor.h"

juce::AudioProcessorEditor* ToneDrawLikeProcessor::createEditor() { return new ToneDrawEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ToneDrawLikeProcessor(); }
