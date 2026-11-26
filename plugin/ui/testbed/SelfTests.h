// `UiTestbed --selftest`: juce::UnitTest cases for the UI's pure logic.
#pragma once

#include <juce_core/juce_core.h>

namespace t3k::ui::testbed {

// Runs every "ui" unit test; 0 when all pass.
int runSelfTests(const juce::String& filter = {}, const juce::File& report = {});

}  // namespace t3k::ui::testbed
