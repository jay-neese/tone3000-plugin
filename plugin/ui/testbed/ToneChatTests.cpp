#include "MockBackend.h"
#include "MockSession.h"
#include "services/ToneChat.h"
#include "views/ToneChatPanel.h"

namespace t3k::ui::testbed {
namespace {
juce::var json(const char* text) {
  return juce::JSON::parse(text);
}
juce::var obj(std::initializer_list<std::pair<const char*, juce::var>> values) {
  auto* result = new juce::DynamicObject;
  for (const auto& [key, value] : values)
    result->setProperty(key, value);
  return juce::var(result);
}
void pump(int ms = 20) {
  juce::MessageManager::getInstance()->runDispatchLoopUntil(ms);
}

struct ChatTransport : HttpTransport {
  HttpRequest last;
  int requests = 0;
  std::function<void(HttpResponse)> pending;
  void send(HttpRequest request, std::function<void(HttpResponse)> reply) override {
    last = std::move(request);
    pending = std::move(reply);
    ++requests;
  }
  void answer(juce::var output, int code = 200, const char* status = "completed") {
    auto reply = std::move(pending);
    pending = {};
    if (reply)
      reply({code, juce::JSON::toString(obj({{"status", status}, {"output", output}})), 1});
    pump();
  }
  void call(const char* name, juce::var args) {
    answer(juce::Array<juce::var>{obj({{"type", "function_call"},
                                       {"name", name},
                                       {"call_id", "call_" + juce::String(requests)},
                                       {"arguments", juce::JSON::toString(args)}})});
  }
  juce::var lastResult() const {
    const auto body = juce::JSON::parse(last.body);
    const auto* input = body["input"].getArray();
    return input == nullptr || input->isEmpty()
               ? juce::var()
               : juce::JSON::parse(input->getLast()["output"].toString());
  }
};
struct ChatSession : MockSession {
  Tone tone = Tone::parse(json(R"({"id":101,"title":"Test amp","format":"nam","gear":"amp",
      "a2_models_count":1,"models_count":1,"models":[{"id":1101,"name":"Crunch",
      "model_url":"https://catalog.example/model.nam"}]})"));
  bool failSearch = false, deferAuth = false;
  int modelRequests = 0;
  Done authReply;
  ChatSession() : MockSession(json(R"({"auth":true})"), {}) {}
  void searchTones(const ToneQuery&, int, int, Reply<TonePage> reply) override {
    if (failSearch)
      reply(Result<TonePage>::fail("offline"));
    else
      reply(Result<TonePage>::ok(TonePage{{tone}, 1, 1}));
  }
  void listToneModels(int, const juce::String&, Reply<std::vector<Model>> reply) override {
    ++modelRequests;
    reply(Result<std::vector<Model>>::ok(tone.models));
  }
  void ensureNativeAuth(Done reply) override {
    if (deferAuth)
      authReply = std::move(reply);
    else
      reply({});
  }
};
struct ChatBackend : MockBackend {
  int loads = 0, paramWrites = 0, eqWrites = 0;
  int failParamWrite = 0;
  juce::String loadedJson, lastParam;
  double lastValue = 0;
  ChatBackend() : MockBackend({}) {
    setChain(json(R"({"revision":1,"chain":[{"blockId":"slot","kind":"insert"}]})"));
  }
  std::string loadTone(const juce::String& text, const std::string& target) override {
    if (target != "slot")
      return {};
    ++loads;
    loadedJson = text;
    auto state = getChainState(-1).clone();
    auto* lane = state["chain"].getArray();
    lane->insert(0, obj({{"blockId", "block"},
                         {"kind", "tone"},
                         {"tone", juce::JSON::parse(text)},
                         {"activeModelId", 1101},
                         {"loaded", false},
                         {"modelLoading", true}}));
    setChain(state);
    return "block";
  }
  void complete(bool success) {
    auto state = getChainState(-1).clone();
    auto* block = state["chain"].getArray()->getReference(0).getDynamicObject();
    block->setProperty("loaded", success);
    block->setProperty("modelLoading", false);
    block->setProperty("loadFailed", !success);
    setChain(state);
    pump(250);
  }
  bool setBlockParam(const std::string&, const juce::String& param, double value) override {
    ++paramWrites;
    lastParam = param;
    lastValue = value;
    return paramWrites != failParamWrite;
  }
  bool setBlockEqBand(const std::string&, int, const juce::var&) override {
    ++eqWrites;
    return true;
  }
};
struct Rig {
  ChatBackend backend;
  ChatSession session;
  UiClock clock;
  ChainStore chain{backend, clock};
  ChatTransport http;
  ToneChat chat{backend, chain, session, http};
  void start() { chat.send("Build a Slash-style main riff tone", "test-key", "gpt-5.4"); }
  void search() {
    http.call("search_tones", json(R"({"query":"Marshall","gear":"amp","format":"nam","page":1})"));
  }
  void models() { http.call("get_models", json(R"({"tone_id":101})")); }
  void load() {
    http.call("load_tone",
              json(R"({"tone_id":101,"model_id":1101,"side":"left","replace_block_id":""})"));
  }
};

class ToneChatTests : public juce::UnitTest {
public:
  ToneChatTests() : UnitTest("ToneChat", "ui") {}
  void runTest() override {
    beginTest("Usage logs count cache tokens once and exclude conversation content");
    {
      const auto directory = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                 .getChildFile("tone-usage-test-" + juce::Uuid().toString());
      const auto rates = ChatAccount::usagePricing(
          "### Standard pricing data\n| Model | Input | Output | Cached input |\n"
          "| gpt-5.4-mini | $0.75 | $4.50 | $0.075 |\nBatch\n"
          "| gpt-5.4-mini | $99 | $99 | $99 |", "gpt-5.4-mini");
      expectWithinAbsoluteError(static_cast<double>(rates["cached"]), 0.075, 0.00001);
      ChatUsage usage(directory, "gpt-5.4-mini", rates);
      const auto first = usage.startCall();
      usage.response(first, {200, R"({"model":"gpt-5.4-mini","status":"completed","usage":{
        "input_tokens":1000,"output_tokens":100,"input_tokens_details":{"cached_tokens":800},
        "output_tokens_details":{"reasoning_tokens":20}},"output":[{"type":"function_call",
        "name":"search_tones","arguments":"PRIVATE-PROMPT-AND-KEY"}]})", 20});
      const auto second = usage.startCall();
      usage.finish("cancelled");
      const auto file = directory.findChildFiles(juce::File::findFiles, false, "*.json")[0];
      expect(!static_cast<bool>(juce::JSON::parse(file)["usage_complete"]));
      usage.response(second, {200, R"({"model":"gpt-5.4-mini","status":"completed","usage":{
        "input_tokens":1000,"output_tokens":100,"input_tokens_details":{"cached_tokens":800}}})", 30});
      const auto data = juce::JSON::parse(file);
      expectEquals(static_cast<int>(data["api_calls"]), 2);
      expectEquals(static_cast<int>(data["known_input_tokens"]), 2000);
      expectEquals(static_cast<int>(data["known_output_tokens"]), 200);
      expectEquals(static_cast<int>(data["known_cached_input_tokens"]), 1600);
      expectWithinAbsoluteError(static_cast<double>(data["estimated_usd"]), 0.00132, 0.00000001);
      expect(static_cast<bool>(data["usage_complete"]));
      expectEquals(data["outcome"].toString(), juce::String("cancelled"));
      expect(!file.loadFileAsString().contains("PRIVATE-PROMPT-AND-KEY"));
      expect(directory.deleteRecursively());
    }
    beginTest("Usage logs handle paid cache writes and missing usage without inventing cost");
    {
      const auto directory = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                 .getChildFile("tone-usage-test-" + juce::Uuid().toString());
      ChatUsage usage(directory, "gpt-6-luna", json(R"({"input":0.1,"output":0.5,"cached":0.01,"write_30m":0.125,"write_12h":0.25})"));
      usage.response(usage.startCall(), {200, R"({"model":"gpt-6-luna","usage":{
        "input_tokens":12000,"output_tokens":100,"input_tokens_details":{"cached_tokens":4000,
        "cache_write_tokens":7000,"cache_write_tokens_details":{"ttl_30m_tokens":3000,"ttl_12h_tokens":4000}}}})", 1});
      usage.finish("completed");
      const auto file = directory.findChildFiles(juce::File::findFiles, false, "*.json")[0];
      expectWithinAbsoluteError(static_cast<double>(juce::JSON::parse(file)["estimated_usd"]), 0.001565, 0.00000001);
      usage.response(usage.startCall(), {429, "{\"error\":\"SECRET\"}", 1});
      const auto data = juce::JSON::parse(file);
      expect(!static_cast<bool>(data["usage_complete"]));
      expect(data["estimated_usd"].isVoid());
      expect(!file.loadFileAsString().contains("SECRET"));
      expect(directory.deleteRecursively());
    }
    beginTest("A cancelled turn records late usage without running tools");
    {
      const auto directory = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                 .getChildFile("tone-usage-test-" + juce::Uuid().toString());
      Rig rig;
      rig.chat.setUsageDirectory(directory);
      rig.start();
      rig.chat.cancel();
      auto late = std::move(rig.http.pending);
      late({200, R"({"usage":{"input_tokens":123,"output_tokens":12},"output":[]})", 2});
      const auto files = directory.findChildFiles(juce::File::findFiles, false, "*.json");
      expectEquals(files.size(), 1);
      const auto data = juce::JSON::parse(files[0]);
      expectEquals(static_cast<int>(data["known_input_tokens"]), 123);
      expectEquals(rig.backend.loads, 0);
      expectEquals(data["outcome"].toString(), juce::String("cancelled"));
      expect(!files[0].loadFileAsString().contains("test-key"));
      expect(directory.deleteRecursively());
    }
    beginTest("Saved chats survive editor recreation without keys or chain mutations");
    {
      const auto directory = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                 .getChildFile("tone-chat-test-" + juce::Uuid().toString());
      {
        Rig rig;
        rig.chat.setHistoryDirectory(directory);
        rig.start();
        rig.http.answer(json(R"([{"type":"message","content":[{"type":"output_text","text":"Try this tone."}]}])"));
        expectEquals(static_cast<int>(rig.chat.savedChats().size()), 1);
        rig.chat.clear();
        expect(rig.chat.transcript().isEmpty());
        expectEquals(static_cast<int>(rig.chat.savedChats().size()), 1);
      }
      {
        Rig rig;
        rig.chat.setHistoryDirectory(directory);
        const auto chats = rig.chat.savedChats();
        expectEquals(static_cast<int>(chats.size()), 1);
        if (!chats.empty()) {
          expect(!chats[0].file.loadFileAsString().contains("test-key"));
          expect(rig.chat.openChat(chats[0].file));
          expect(rig.chat.transcript().contains("Try this tone."));
          expectEquals(rig.backend.loads, 0);
          expectEquals(rig.backend.paramWrites, 0);
          rig.chat.send("Less gain", "test-key", "gpt-6-luna");
          expect(rig.http.last.body.contains("Try this tone."));
          expect(!rig.chat.openChat(chats[0].file));
          rig.chat.cancel();
          expectEquals(static_cast<int>(rig.chat.savedChats().size()), 2);
          expect(rig.chat.deleteChat(chats[0].file));
          expectEquals(static_cast<int>(rig.chat.savedChats().size()), 1);
        }
        const auto corrupt = directory.getChildFile("corrupt.json");
        corrupt.replaceWithText("not json");
        const auto before = rig.chat.transcript();
        expect(!rig.chat.openChat(corrupt));
        expectEquals(rig.chat.transcript(), before);
        expect(!rig.chat.openChat(directory.getSiblingFile("outside.json")));
      }
      expect(directory.deleteRecursively());
    }
    beginTest("API settings start collapsed");
    {
      Rig rig;
      ToneChatPanel panel(rig.chat);
      panel.setBounds(0, 0, 320, 650);
      bool foundSettings = false, foundHistory = false;
      for (auto* child : panel.getChildren()) {
        if (auto* button = dynamic_cast<juce::TextButton*>(child)) {
          foundSettings |= button->getButtonText() == "API settings";
          foundHistory |= button->getButtonText() == "History";
        }
        if (child->getName() == "OpenAI API key") expect(!child->isVisible());
      }
      expect(foundSettings && foundHistory);
    }
    beginTest("Only reviewed economical aliases pass the model filter");
    {
      expect(ChatAccount::compatible("gpt-6-luna"));
      expect(ChatAccount::compatible("gpt-5.4-mini"));
      for (const auto* id : {"gpt-4o-mini-tts", "gpt-4o-mini-tts-2025-03-20",
                             "gpt-6-luna-healthcare", "gpt-6.2-astra-healthcare", "gpt-6.2-astra",
                             "gpt-6-sol", "gpt-5.4", "gpt-5.4-pro", "gpt-5.4-mini-2026-03-17",
                             "gpt-5.4-mini-future", "gpt-5-nano", "gpt-4o", "o3", "whisper-1", ""})
        expect(!ChatAccount::compatible(id), juce::String("Must hide: ") + id);
    }
    beginTest("Account verification gates models, filters unsupported IDs and refreshes prices");
    {
      ChatTransport http;
      ChatAccount account(http);
      expect(!account.verified && account.models.empty());
      account.verify("test-key");
      expectEquals(http.last.url.toString(false), juce::String("https://api.openai.com/v1/models"));
      expectEquals(http.last.maxRedirects, 0);
      auto response = std::move(http.pending);
      response(
          {200,
           R"({"data":[{"id":"gpt-5.4-mini"},{"id":"gpt-6-luna"},{"id":"gpt-6-luna"},{"id":"gpt-4o"},{"id":"gpt-4o-mini-tts"},{"id":"gpt-6.2-astra-healthcare"},{"id":"whisper-1"},{"id":"gpt-4o-audio-preview"},{"id":"gpt-5.4-mini-2026-03-17"}]})",
           1});
      expect(account.verified && account.loading);
      expectEquals(static_cast<int>(account.models.size()), 2);
      expect(http.last.headers["Authorization"].isEmpty());
      response = std::move(http.pending);
      response({200,
                "### Standard pricing data\n| Model | Input | Output | Cached |\n| gpt-5.4-mini | "
                "$0.75 | $4.50 | $0.075 |\n| gpt-6-luna | $0.10 | $0.50 | $0.01 |\nBatch\n| "
                "gpt-5.4-mini | $0.01 | $0.02 | $0.001 |",
                1});
      expect(!account.loading);
      expect(account.models[0].price.has_value());
      expectWithinAbsoluteError(account.models[0].price->first, 0.10, 0.0001);
      expect(account.models[1].price.has_value());
      expect(account.models[0].id == "gpt-6-luna");
      expect(account.models[1].id == "gpt-5.4-mini");
      account.verify("old-key");
      response = std::move(http.pending);
      account.reset();
      response({200, R"({"data":[{"id":"gpt-5.4-mini"}]})", 1});
      expect(!account.verified && account.models.empty());
      account.verify("bad-key");
      response = std::move(http.pending);
      response({401, "bad-key", 1});
      expect(!account.verified && !account.message.contains("bad-key"));
    }
    beginTest("Dropdown stays empty before verification and a changed key invalidates selection");
    {
      Rig rig;
      ToneChatPanel panel(rig.chat);
      juce::ComboBox* models = nullptr;
      juce::TextEditor* key = nullptr;
      juce::TextButton* verify = nullptr;
      for (auto* child : panel.getChildren()) {
        if (child->getName() == "OpenAI model")
          models = dynamic_cast<juce::ComboBox*>(child);
        if (child->getName() == "OpenAI API key")
          key = dynamic_cast<juce::TextEditor*>(child);
        if (auto* button = dynamic_cast<juce::TextButton*>(child))
          if (button->getButtonText() == "Verify / refresh")
            verify = button;
      }
      expect(models && key && verify);
      if (models && key && verify) {
        expectEquals(models->getNumItems(), 0);
        expect(!models->isEnabled());
        key->setText("test-key", false);
        verify->onClick();
        auto response = std::move(rig.http.pending);
        response({200, R"({"data":[{"id":"gpt-5.4-mini"}]})", 1});
        response = std::move(rig.http.pending);
        response({503, "offline", 1});
        expectEquals(models->getNumItems(), 1);
        expect(models->getItemText(0).contains("Price unavailable"));
        key->setText("changed-key", true);
        pump();
        expectEquals(models->getNumItems(), 0);
        expect(!models->isEnabled());
      }
    }
    beginTest(
        "Grouped adjustments use one round trip and validate the entire batch before editing");
    {
      Rig rig;
      rig.start();
      rig.search();
      rig.models();
      rig.load();
      rig.backend.complete(true);
      const auto eq = json(
          R"({"block_id":"block","band":5,"type":"highcut","frequency_hz":7000,"gain_db":0,"q":0.7,"pre":false})");
      auto edits =
          obj({{"blocks", json(R"([{"block_id":"block","parameter":"input_db","value":6}])")},
               {"globals", json(R"([{"parameter":"output_db","value":-6}])")},
               {"eq", juce::Array<juce::var>{eq}}});
      auto bad = edits.clone();
      bad["eq"].getArray()->getReference(0).getDynamicObject()->setProperty("band", 2);
      rig.http.call("apply_adjustments", bad);
      expectEquals(rig.backend.paramWrites, 0);
      expectEquals(rig.backend.eqWrites, 0);
      expectWithinAbsoluteError(rig.backend.parameter("outputLevel")->getValue(), 0.5f, 0.00001f);
      expectEquals(static_cast<int>(rig.http.lastResult()["applied"]), 0);
      const auto before = rig.http.requests;
      rig.http.call("apply_adjustments", edits);
      expectEquals(rig.http.requests, before + 1);
      expectEquals(static_cast<int>(rig.http.lastResult()["applied"]), 3);
      expectEquals(rig.backend.paramWrites, 1);
      expectEquals(rig.backend.eqWrites, 1);
      expectWithinAbsoluteError(rig.backend.lastValue, 0.625, 0.00001);
      expectWithinAbsoluteError(rig.backend.parameter("outputLevel")->getValue(), 0.375f, 0.00001f);
      rig.chat.cancel();
    }
    beginTest("Batch backend failure reports partial completion and stops remaining edits");
    {
      Rig rig;
      rig.start();
      rig.search();
      rig.models();
      rig.load();
      rig.backend.complete(true);
      rig.backend.failParamWrite = 2;
      rig.http.call("apply_adjustments", json(R"({"blocks":[
        {"block_id":"block","parameter":"input_db","value":6},
        {"block_id":"block","parameter":"output_db","value":-3},
        {"block_id":"block","parameter":"mix","value":0.5}],"globals":[],"eq":[]})"));
      expectEquals(rig.backend.paramWrites, 2);
      expectEquals(static_cast<int>(rig.http.lastResult()["applied"]), 1);
      expect(rig.http.lastResult()["error"].toString().isNotEmpty());
      rig.http.call("apply_adjustments", json(R"({"blocks":[],"globals":[]})"));
      expect(rig.http.lastResult()["error"].toString().isNotEmpty());
      juce::Array<juce::var> tooMany;
      for (int i = 0; i < 33; ++i)
        tooMany.add(json(R"({"parameter":"output_db","value":0})"));
      rig.http.call("apply_adjustments", obj({{"blocks", juce::Array<juce::var>{}},
                                              {"globals", tooMany},
                                              {"eq", juce::Array<juce::var>{}}}));
      expect(rig.http.lastResult()["error"].toString().isNotEmpty());
      expectWithinAbsoluteError(rig.backend.parameter("outputLevel")->getValue(), 0.5f, 0.00001f);
      rig.chat.cancel();
    }
    beginTest(
        "Compact catalog results retain selected-tone detail and page models without refetching");
    {
      Rig rig;
      rig.session.tone.description = juce::String::repeatedString("description ", 200);
      for (int i = 0; i < 30; ++i) {
        auto model = rig.session.tone.models.front();
        model.id = 2000 + i;
        rig.session.tone.models.push_back(model);
      }
      rig.start();
      rig.search();
      expect(rig.http.lastResult()["tones"][0]["description"].toString().length() <= 360);
      rig.models();
      expectEquals(rig.http.lastResult()["models"].size(), 24);
      expectEquals(rig.http.lastResult()["description"].toString().length(), 1800);
      expectEquals(static_cast<int>(rig.http.lastResult()["total_pages"]), 2);
      rig.http.call("get_models", json(R"({"tone_id":101,"page":2})"));
      expectEquals(rig.http.lastResult()["models"].size(), 7);
      expectEquals(rig.session.modelRequests, 1);
      expect(!juce::JSON::toString(rig.http.lastResult()).contains("https://"));
      rig.chat.cancel();
    }
    beginTest("Request history stays bounded and tool schema exposes grouped edits");
    {
      Rig rig;
      for (int i = 0; i < 12; ++i) {
        rig.start();
        rig.http.answer(
            json(R"([{"type":"message","content":[{"type":"output_text","text":"Done."}]}])"));
      }
      rig.start();
      const auto body = juce::JSON::parse(rig.http.last.body);
      expectEquals(body["input"].size(),
                   10);  // Four prior exchanges, current prompt and current state.
      expectEquals(body["prompt_cache_key"].toString(), juce::String("tone3000-assistant-v2"));
      expectEquals(body["tools"].size(), 5);
      expectEquals(body["tools"][4]["name"].toString(), juce::String("apply_adjustments"));
      expect(body["tools"][4]["parameters"]["properties"]["eq"]["items"]["required"].size() == 7);
      rig.chat.cancel();
    }
    beginTest("Blank chain to searched model, completed load and parameter edits");
    {
      Rig rig;
      rig.start();
      expect(rig.chat.busy());
      expect(!rig.http.last.body.contains("test-key"));
      expectEquals(rig.http.last.maxRedirects, 0);
      expect(!static_cast<bool>(juce::JSON::parse(rig.http.last.body)["store"]));
      rig.search();
      expectEquals(rig.http.lastResult()["tones"].size(), 1);
      expect(!juce::JSON::toString(rig.http.lastResult()).contains("model.nam"));
      rig.models();
      rig.load();
      expectEquals(rig.backend.loads, 1);
      expect(!static_cast<bool>(rig.http.pending), "No success response while download is pending");
      rig.backend.complete(true);
      expect(static_cast<bool>(rig.http.lastResult()["loaded"]));
      expectEquals(rig.http.lastResult()["block_id"].toString(), juce::String("block"));
      rig.http.call("set_block", json(R"({"block_id":"block","parameter":"input_db","value":6})"));
      expectEquals(rig.backend.paramWrites, 1);
      expectWithinAbsoluteError(rig.backend.lastValue, 0.625, 0.00001);
      rig.http.call("set_global", json(R"({"parameter":"output_db","value":-6})"));
      expectWithinAbsoluteError(rig.backend.parameter("outputLevel")->getValue(), 0.375f, 0.00001f);
      rig.http.call("set_global", json(R"({"parameter":"toneEqEnabled","value":1})"));
      expect(static_cast<bool>(rig.http.lastResult()["ok"]));
      rig.http.answer(json(
          R"([{"type":"message","content":[{"type":"output_text","text":"Loaded the test amp."}]}])"));
      expect(!rig.chat.busy());
      expect(rig.chat.transcript().contains("Loaded the test amp."));
    }
    beginTest("Reject invented IDs, mismatched models and out-of-range control values");
    {
      Rig rig;
      rig.start();
      rig.load();
      expectEquals(rig.backend.loads, 0);
      expect(rig.http.lastResult()["error"].toString().isNotEmpty());
      rig.search();
      rig.models();
      rig.http.call("load_tone",
                    json(R"({"tone_id":101,"model_id":9999,"side":"left","replace_block_id":""})"));
      expectEquals(rig.backend.loads, 0);
      rig.load();
      rig.backend.complete(true);
      rig.http.call("set_block", json(R"({"block_id":"block","parameter":"input_db","value":25})"));
      rig.http.call("set_block",
                    json(R"({"block_id":"block","parameter":"input_db","value":"6"})"));
      expectEquals(rig.backend.paramWrites, 0);
      rig.http.call(
          "set_eq",
          json(
              R"({"block_id":"block","band":2,"type":"highcut","frequency_hz":7000,"gain_db":0,"q":0.7,"pre":false})"));
      expectEquals(rig.backend.eqWrites, 0);
      rig.http.call(
          "set_eq",
          json(
              R"({"block_id":"block","band":5,"type":"highcut","frequency_hz":7000,"gain_db":0,"q":0.7,"pre":false})"));
      expectEquals(rig.backend.eqWrites, 1);
      rig.chat.cancel();
    }
    beginTest("Download failure is returned as an error, never success");
    {
      Rig rig;
      rig.start();
      rig.search();
      rig.models();
      rig.load();
      rig.backend.complete(false);
      expect(rig.http.lastResult()["error"].toString().contains("failed"));
      expect(!static_cast<bool>(rig.http.lastResult()["loaded"]));
      rig.chat.cancel();
    }
    beginTest("Cancellation blocks a late authentication reply from loading a tone");
    {
      Rig rig;
      rig.start();
      rig.search();
      rig.models();
      rig.session.deferAuth = true;
      rig.load();
      expect(static_cast<bool>(rig.session.authReply));
      rig.chat.cancel();
      rig.session.authReply({});
      pump();
      expectEquals(rig.backend.loads, 0);
      expect(!rig.chat.busy());
    }
    beginTest("Cancellation and destruction ignore late OpenAI replies");
    {
      Rig rig;
      rig.start();
      rig.chat.cancel();
      rig.http.call("set_global", json(R"({"parameter":"output_db","value":12})"));
      expectWithinAbsoluteError(rig.backend.parameter("outputLevel")->getValue(), 0.5f, 0.00001f);
      auto transient = std::make_unique<ToneChat>(rig.backend, rig.chain, rig.session, rig.http);
      transient->send("test", "test-key", "gpt-5.4");
      transient.reset();
      rig.http.call("get_state", json("{}"));
      expectEquals(rig.http.requests, 2);
    }
    beginTest("Incomplete responses cannot mutate the chain; errors do not echo credentials");
    {
      Rig rig;
      rig.start();
      rig.http.answer(
          juce::Array<juce::var>{obj({{"type", "function_call"}, {"name", "load_tone"}})}, 200,
          "incomplete");
      expectEquals(rig.backend.loads, 0);
      expect(!rig.chat.busy());
      rig.start();
      rig.http.answer(json(R"([{"text":"test-key"}])"), 401);
      expect(!rig.chat.transcript().contains("test-key"));
    }
    beginTest("Missing key or TONE3000 sign-in sends no network request");
    {
      Rig rig;
      rig.chat.send("test", "", "gpt-5.4");
      expectEquals(rig.http.requests, 0);
      SignedOutSession signedOut;
      ToneChat chat(rig.backend, rig.chain, signedOut, rig.http);
      chat.send("test", "test-key", "gpt-5.4");
      expectEquals(rig.http.requests, 0);
    }
  }
} toneChatTests;
}  // namespace
}  // namespace t3k::ui::testbed
