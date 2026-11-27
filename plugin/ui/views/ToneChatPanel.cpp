#include "ToneChatPanel.h"

#include "core/Fonts.h"
#include "core/Theme.h"

namespace t3k::ui {
namespace {
void style(juce::TextEditor& editor) {
  editor.setFont(Fonts::sans(13));
  editor.setColour(juce::TextEditor::backgroundColourId, theme::kSurfaceRaised);
  editor.setColour(juce::TextEditor::textColourId, juce::Colours::white);
  editor.setColour(juce::TextEditor::outlineColourId, theme::kBorder);
  editor.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(0xffe5ed65));
  editor.setColour(juce::TextEditor::highlightColourId, juce::Colour(0xff4b512a));
  editor.setColour(juce::CaretComponent::caretColourId, juce::Colour(0xffffff66));
  editor.setIndents(10, 9);
  editor.setScrollbarsShown(true);
}
}  // namespace

juce::Font ToneChatPanel::ModelLookAndFeel::getComboBoxFont(juce::ComboBox&) {
  return Fonts::sans(11);
}
juce::Font ToneChatPanel::ModelLookAndFeel::getPopupMenuFont() {
  return Fonts::sans(13);
}

ToneChatPanel::ToneChatPanel(ToneChat& chat) : chat_(chat), account_(chat.transport()) {
  setName("Tone assistant");
  title_.setText("TONE ASSISTANT", juce::dontSendNotification);
  title_.setFont(Fonts::mono(15, true));
  subtitle_.setText("Powered by OpenAI", juce::dontSendNotification);
  subtitle_.setFont(Fonts::sans(11));
  subtitle_.setColour(juce::Label::textColourId, theme::kMuted);
  keyLabel_.setText("OpenAI API key", juce::dontSendNotification);
  modelLabel_.setText("Model - USD / 1M tokens: input / output", juce::dontSendNotification);
  for (auto* label :
       {&keyLabel_, &modelLabel_, &modelCost_, &privacy_, &status_, &accountStatus_}) {
    label->setFont(Fonts::sans(11));
    label->setColour(juce::Label::textColourId, theme::kMuted);
  }
  privacy_.setText(
      "Verified key saved in Windows Credential Manager. Prompts and tone settings go to OpenAI.",
      juce::dontSendNotification);
  privacy_.setJustificationType(juce::Justification::topLeft);
  for (auto* editor : {&transcript_, &prompt_, &key_})
    style(*editor);
  transcript_.setMultiLine(true, true);
  transcript_.setReadOnly(true);
  transcript_.setCaretVisible(false);
  transcript_.setColour(juce::TextEditor::backgroundColourId, theme::kPanelBg);
  transcript_.setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
  transcript_.setName("Conversation");
  prompt_.setMultiLine(true, true);
  prompt_.setInputRestrictions(6000);
  prompt_.setName("Describe your guitar tone");
  prompt_.setTextToShowWhenEmpty("Describe a tone, artist or song...", theme::kMuted);
  prompt_.onReturnKey = [this] { send(); };
  key_.setPasswordCharacter(juce::CharPointer_UTF8("\xe2\x80\xa2").getAndAdvance());
  key_.setName("OpenAI API key");
  key_.setTextToShowWhenEmpty("Paste your API key", theme::kMuted);
  savedKey_ = readChatKey();
  key_.setText(savedKey_, false);
  model_.setName("OpenAI model");
  model_.setTitle("OpenAI model and token prices");
  model_.setEditableText(false);
  model_.setLookAndFeel(&modelLookAndFeel_);
  model_.setColour(juce::ComboBox::backgroundColourId, theme::kSurfaceRaised);
  model_.setColour(juce::ComboBox::textColourId, juce::Colours::white);
  model_.setColour(juce::ComboBox::outlineColourId, theme::kBorder);
  model_.setTextWhenNothingSelected("Verify an API key first");
  model_.onChange = [this] {
    const auto index = model_.getSelectedItemIndex();
    if (index < 0 || index >= static_cast<int>(account_.models.size()))
      return;
    const auto& selected = account_.models[static_cast<size_t>(index)];
    modelCost_.setText(selected.price
                           ? "Example 10K in + 1K out: ~$" + juce::String(selected.cost() / 1000, 4)
                           : "Price unavailable for this model.",
                       juce::dontSendNotification);
    model_.setTooltip(selected.id + "\n" + account_.priceStatus +
                      "\nStandard short-context rates; usage and caching affect actual cost.");
    sync();
  };
  key_.onTextChange = [this] {
    saveNotice_.clear();
    account_.reset();
  };
  key_.onReturnKey = [this] { verifyKey(); };
  verify_.onClick = [this] { verifyKey(); };
  forget_.onClick = [this] {
    const bool removed = deleteChatKey();
    savedKey_.clear();
    key_.setText({}, false);
    account_.reset();
    accountStatus_.setText(removed ? "Saved key removed." : "Could not remove saved key.",
                           juce::dontSendNotification);
  };
  account_.onChange = [this] { accountChanged(); };
  for (auto* editor : {&transcript_, &prompt_, &key_})
    editor->setTitle(editor->getName());
  connectionShown_ = false;
  send_.onClick = [this] {
    if (chat_.busy())
      chat_.cancel();
    else
      send();
  };
  connection_.onClick = [this] { toggleConnection(); };
  clear_.onClick = [this] { chat_.clear(); };
  history_.onClick = [this] { showHistory(); };
  for (auto* button : {&send_, &connection_, &clear_, &history_, &verify_, &forget_}) {
    button->setColour(juce::TextButton::buttonColourId, theme::kSurfaceRaised);
    button->setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    button->setMouseClickGrabsKeyboardFocus(false);
  }
  send_.setColour(juce::TextButton::buttonColourId, juce::Colour(0xffdce651));
  send_.setColour(juce::TextButton::textColourOffId, juce::Colours::black);
  for (juce::Component* component : std::initializer_list<juce::Component*>{
           &title_, &subtitle_, &keyLabel_, &modelLabel_, &modelCost_, &privacy_, &status_,
           &accountStatus_, &transcript_, &prompt_, &key_, &model_, &send_, &connection_, &clear_,
           &verify_, &forget_, &history_})
    addAndMakeVisible(component);
  chat_.onChange = [this] { sync(); };
  accountChanged();
  sync();
  if (savedKey_.isNotEmpty())
    verifyKey();
}
ToneChatPanel::~ToneChatPanel() {
  account_.onChange = {};
  chat_.onChange = {};
  model_.setLookAndFeel(nullptr);
}

void ToneChatPanel::verifyKey() {
  saveNotice_.clear();
  account_.verify(key_.getText());
}
void ToneChatPanel::accountChanged() {
  const auto selectedId = model_.getTooltip().upToFirstOccurrenceOf("\n", false, false);
  model_.clear(juce::dontSendNotification);
  modelCost_.setText({}, juce::dontSendNotification);
  if (account_.verified && savedKey_ != key_.getText().trim()) {
    if (saveChatKey(key_.getText().trim())) {
      savedKey_ = key_.getText().trim();
      saveNotice_ = " Key saved.";
    } else
      saveNotice_ = " Key could not be saved.";
  }
  accountStatus_.setText(account_.message + saveNotice_, juce::dontSendNotification);
  accountStatus_.setTooltip(account_.message + saveNotice_ + "\n" + account_.priceStatus);
  if (account_.verified && !account_.loading) {
    int choice = -1;
    for (size_t i = 0; i < account_.models.size(); ++i) {
      const auto& option = account_.models[i];
      model_.addItem(option.label(), static_cast<int>(i) + 1);
      if (choice < 0)
        choice = static_cast<int>(i);
      if (option.id == selectedId || (selectedId.isEmpty() && option.id == "gpt-6-luna"))
        choice = static_cast<int>(i);
    }
    model_.setSelectedItemIndex(choice, juce::dontSendNotification);
    if (choice >= 0)
      model_.onChange();
    if (choice < 0)
      accountStatus_.setText("No compatible models available for this key.",
                             juce::dontSendNotification);
  }
  sync();
}

void ToneChatPanel::toggleConnection() {
  connectionShown_ = !connectionShown_;
  resized();
}
void ToneChatPanel::showHistory() {
  const auto chats = chat_.savedChats();
  juce::PopupMenu menu;
  if (chats.empty()) menu.addItem(1, "No saved conversations yet", false);
  for (size_t i = 0; i < chats.size(); ++i) {
    juce::PopupMenu actions;
    actions.addItem(static_cast<int>(i * 2 + 2), "Open conversation");
    actions.addItem(static_cast<int>(i * 2 + 3), "Delete conversation");
    menu.addSubMenu(chats[i].file.getLastModificationTime().formatted("%Y-%m-%d %H:%M") +
                       "  " + chats[i].title, actions);
  }
  menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&history_),
      [safe = juce::Component::SafePointer<ToneChatPanel>(this), chats](int choice) {
        if (safe == nullptr || choice < 2) return;
        const auto index = static_cast<size_t>((choice - 2) / 2);
        if (index >= chats.size()) return;
        const bool ok = choice % 2 == 0 ? safe->chat_.openChat(chats[index].file)
                                        : safe->chat_.deleteChat(chats[index].file);
        if (!ok) safe->status_.setText("Could not open or delete that saved chat.", juce::dontSendNotification);
      });
}
void ToneChatPanel::send() {
  if (chat_.busy())
    return;
  const auto index = model_.getSelectedItemIndex();
  if (!account_.verified || account_.loading || index < 0 ||
      index >= static_cast<int>(account_.models.size()))
    return;
  chat_.setUsagePrices(account_.models[static_cast<size_t>(index)].usagePrices);
  chat_.send(prompt_.getText(), key_.getText(), account_.models[static_cast<size_t>(index)].id);
  if (chat_.busy()) {
    prompt_.clear();
    connectionShown_ = false;
    resized();
  }
}
void ToneChatPanel::sync() {
  const auto text =
      chat_.transcript().isEmpty()
          ? juce::String(
                "Start with a sound in mind.\n\nTry:\n\"Set up a signal chain like Slash's guitar "
                "in Sweet Child O' Mine.\"\n\nI'll search TONE3000, download compatible captures, "
                "and shape the tone.\n\nThen try \"less gain\" or \"more bite\".\n\nSign in to "
                "TONE3000 using the account menu before sending.")
          : chat_.transcript();
  if (transcript_.getText() != text) {
    transcript_.setText(text, false);
    if (chat_.transcript().isEmpty())
      transcript_.moveCaretToTop(false);
    else
      transcript_.moveCaretToEnd();
  }
  status_.setText(chat_.status(), juce::dontSendNotification);
  status_.setTooltip(chat_.status());
  send_.setButtonText(chat_.busy() ? "Stop" : "Send");
  clear_.setEnabled(!chat_.busy());
  history_.setEnabled(!chat_.busy());
  connection_.setEnabled(!chat_.busy());
  key_.setEnabled(!chat_.busy());
  model_.setEnabled(!chat_.busy() && account_.verified && !account_.loading);
  verify_.setEnabled(!chat_.busy() && !account_.loading);
  forget_.setEnabled(!chat_.busy());
  send_.setEnabled(chat_.busy() ||
                   (account_.verified && !account_.loading && model_.getSelectedItemIndex() >= 0));
  prompt_.setReadOnly(chat_.busy());
  resized();
}
void ToneChatPanel::paint(juce::Graphics& g) {
  g.fillAll(theme::kPanelBg);
  g.setColour(theme::kBorder);
  g.fillRect(0, 0, 1, getHeight());
}
void ToneChatPanel::resized() {
  auto area = getLocalBounds().reduced(16, 14);
  title_.setBounds(area.removeFromTop(24));
  subtitle_.setBounds(area.removeFromTop(20));
  area.removeFromTop(6);
  auto actions = area.removeFromTop(26);
  connection_.setBounds(actions.removeFromLeft(104));
  clear_.setBounds(actions.removeFromRight(80));
  history_.setBounds(actions.reduced(4, 0));
  area.removeFromTop(10);
  for (juce::Component* component : std::initializer_list<juce::Component*>{
           &keyLabel_, &key_, &modelLabel_, &model_, &modelCost_, &privacy_, &verify_, &forget_,
           &accountStatus_})
    component->setVisible(connectionShown_);
  if (connectionShown_) {
    keyLabel_.setBounds(area.removeFromTop(18));
    key_.setBounds(area.removeFromTop(32));
    area.removeFromTop(5);
    auto keyActions = area.removeFromTop(24);
    verify_.setBounds(keyActions.removeFromLeft(125));
    forget_.setBounds(keyActions.removeFromRight(100));
    accountStatus_.setBounds(area.removeFromTop(32));
    modelLabel_.setBounds(area.removeFromTop(18));
    model_.setBounds(area.removeFromTop(32));
    modelCost_.setBounds(area.removeFromTop(20));
    area.removeFromTop(6);
    privacy_.setBounds(area.removeFromTop(48));
    area.removeFromTop(8);
  }
  auto buttons = area.removeFromBottom(30);
  send_.setBounds(buttons.removeFromRight(76));
  area.removeFromBottom(8);
  prompt_.setBounds(area.removeFromBottom(78));
  area.removeFromBottom(6);
  status_.setBounds(area.removeFromBottom(28));
  area.removeFromBottom(6);
  transcript_.setBounds(area);
}

}  // namespace t3k::ui
