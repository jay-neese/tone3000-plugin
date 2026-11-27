#pragma once

#include <map>

#include "ChainStore.h"
#include "HttpClient.h"
#include "ToneSession.h"
#include "ChatUsage.h"

namespace t3k::ui {

// Per-editor assistant. All tools execute on the message thread through the
// existing backend; HTTP and model loading stay off the audio thread. No keys,
// API responses are written to presets, preferences or logs. Conversations
// are saved separately when the editor supplies a history directory.
class ToneChat : private juce::Timer {
public:
  ToneChat(Backend&, ChainStore&, ToneSession&, HttpTransport&);
  ~ToneChat() override;

  std::function<void()> onChange;
  bool busy() const { return busy_; }
  HttpTransport& transport() { return http_; }
  const juce::String& transcript() const { return transcript_; }
  const juce::String& status() const { return status_; }
  void send(const juce::String& prompt, const juce::String& apiKey, const juce::String& model);
  void cancel();
  void clear();
  struct SavedChat { juce::File file; juce::String title; };
  void setHistoryDirectory(const juce::File& directory) { historyDirectory_ = directory; }
  std::vector<SavedChat> savedChats() const;
  bool openChat(const juce::File&);
  bool deleteChat(const juce::File&);
  void setUsageDirectory(const juce::File& directory) { usageDirectory_ = directory; }
  void setUsagePrices(juce::var prices) { usagePrices_ = std::move(prices); }

  static juce::var toolDefinitions();
  juce::var currentState() const;

private:
  using Reply = std::function<void(juce::var)>;
  void request();
  void runNextTool();
  void execute(const juce::String& name, const juce::var& args, Reply);
  juce::var adjust(const juce::String& name, const juce::var& args, bool validateOnly);
  void load(const juce::var& args, Reply);
  void timerCallback() override;
  void finish(const juce::String& message, bool failed = false);
  void progress(const juce::String&);
  void append(const juce::String& who, const juce::String& message);
  bool saveHistory();
  bool active(int generation) const { return busy_ && generation_ == generation; }

  Backend& backend_;
  ChainStore& chain_;
  ToneSession& session_;
  HttpTransport& http_;
  juce::String transcript_, status_{"Describe the sound you want."}, apiKey_, model_;
  juce::Array<juce::var> conversation_, input_, calls_;
  std::map<int, Tone> tones_;
  std::map<int, std::vector<Model>> models_;
  bool busy_ = false;
  int generation_ = 0, rounds_ = 0, toolIndex_ = 0;
  juce::int64 deadline_ = 0;
  std::string loadingBlock_;
  int loadingModel_ = 0;
  Reply loadingReply_;
  juce::File historyDirectory_, historyFile_;
  juce::String historyTitle_;
  juce::File usageDirectory_;
  juce::var usagePrices_;
  std::shared_ptr<ChatUsage> usage_;
  JUCE_DECLARE_WEAK_REFERENCEABLE(ToneChat)
};

}  // namespace t3k::ui
