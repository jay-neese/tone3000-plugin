#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "services/ToneChat.h"
#include "services/ChatAccount.h"

namespace t3k::ui {

class ToneChatPanel : public juce::Component {
public:
  explicit ToneChatPanel(ToneChat&);
  ~ToneChatPanel() override;
  void paint(juce::Graphics&) override;
  void resized() override;

private:
  void send();
  void accountChanged();
  void verifyKey();
  void sync();
  void toggleConnection();
  void showHistory();
  ToneChat& chat_;
  ChatAccount account_;
  juce::String savedKey_, saveNotice_;
  struct ModelLookAndFeel : juce::LookAndFeel_V4 {
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
  } modelLookAndFeel_;
  juce::Label title_, subtitle_, keyLabel_, modelLabel_, modelCost_, privacy_, status_,
      accountStatus_;
  juce::TextEditor transcript_, prompt_, key_;
  juce::ComboBox model_;
  juce::TextButton send_{"Send"}, connection_{"API settings"}, clear_{"New chat"}, history_{"History"};
  juce::TextButton verify_{"Verify / refresh"}, forget_{"Forget key"};
  bool connectionShown_ = false;
};

}  // namespace t3k::ui
