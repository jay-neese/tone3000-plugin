#pragma once
#include "HttpClient.h"
#include <optional>

namespace t3k::ui {
// One file per prompt; no keys, prompts, replies, tool arguments or URLs.
// All access is on the message thread, never the audio callback.
class ChatUsage {
public:
  ChatUsage(juce::File directory, juce::String model, juce::var prices)
      : directory_(directory), model_(model), prices_(prices.clone()) {
    file_ = directory_.getChildFile(juce::Time::getCurrentTime().formatted("%Y%m%d-%H%M%S-") +
                                    juce::Uuid().toString() + ".json");
    started_ = juce::Time::getCurrentTime().toISO8601(true);
  }
  int startCall() {
    auto call = make();
    call.getDynamicObject()->setProperty("state", "pending");
    calls_.add(call);
    save();
    return calls_.size() - 1;
  }
  void finish(const juce::String& outcome) {
    if (outcome_ == "running") outcome_ = outcome;
    save();
  }
  void response(int index, const HttpResponse& response) {
    if (!juce::isPositiveAndBelow(index, calls_.size())) return;
    auto& call = calls_.getReference(index);
    if (call["state"].toString() != "pending") return;
    auto* c = call.getDynamicObject();
    c->setProperty("state", response.ok() ? "received" : "http_error");
    c->setProperty("http_status", response.status);
    c->setProperty("elapsed_ms", response.elapsedMs);
    const auto body = response.json();
    const auto usage = body["usage"];
    const auto input = count(usage["input_tokens"]), output = count(usage["output_tokens"]);
    const auto details = usage["input_tokens_details"];
    const auto cached = count(details["cached_tokens"]);
    const auto writes = count(details["cache_write_tokens"]);
    const auto shortWrites = count(details["cache_write_tokens_details"]["ttl_30m_tokens"]);
    const auto longWrites = count(details["cache_write_tokens_details"]["ttl_12h_tokens"]);
    put(*c, "input_tokens", input); put(*c, "output_tokens", output);
    put(*c, "cached_input_tokens", cached); put(*c, "cache_write_tokens", writes);
    put(*c, "cache_write_30m_tokens", shortWrites); put(*c, "cache_write_12h_tokens", longWrites);
    put(*c, "reasoning_tokens", count(usage["output_tokens_details"]["reasoning_tokens"]));
    c->setProperty("usage_available", input.has_value() && output.has_value());
    juce::Array<juce::var> tools;
    if (const auto* items = body["output"].getArray())
      for (const auto& item : *items)
        if (item["type"].toString() == "function_call") {
          const auto name = item["name"].toString();
          tools.add(name == "get_state" || name == "search_tones" || name == "get_models" ||
                            name == "load_tone" || name == "apply_adjustments" ? name : "unknown_tool");
        }
    c->setProperty("requested_tools", tools);
    c->setProperty("response_completed", body["status"].toString() == "completed");
    // Rates are the fetched Standard short-context rates, not an invoice.
    // Missing cache breakdown/rates or a different tier/model => no estimate.
    juce::var estimate;
    const auto actualModel = body["model"].toString();
    const auto tier = body["service_tier"].toString();
    const bool modelMatches = actualModel == model_ || actualModel.startsWith(model_ + "-");
    const bool legacy = model_ == "gpt-5.4-mini";
    const auto w = writes.value_or(0), sw = shortWrites.value_or(0), lw = longWrites.value_or(0);
    if (input && output && cached && *input < 272000 && *cached + w <= *input &&
        (writes || legacy) && (w == 0 || (shortWrites && longWrites && sw + lw == w)) &&
        modelMatches && (tier == "default" || tier == "")) {
      const char* names[] = {"input", "output", "cached", "write_30m", "write_12h"};
      const juce::int64 amounts[] = {*input - *cached - w, *output, *cached, sw, lw};
      double cost = 0; bool known = true;
      for (int i = 0; i < 5; ++i) {
        if (amounts[i] == 0) continue;
        const auto rate = prices_[names[i]];
        if (!(rate.isDouble() || rate.isInt()) || static_cast<double>(rate) < 0) { known = false; break; }
        cost += static_cast<double>(amounts[i]) * static_cast<double>(rate) / 1000000.0;
      }
      if (known) estimate = cost;
    }
    c->setProperty("estimated_usd", estimate);
    save();
  }
private:
  static juce::var make() { return juce::var(new juce::DynamicObject()); }
  static std::optional<juce::int64> count(const juce::var& value) {
    if (!(value.isInt() || value.isInt64())) return {};
    const auto n = static_cast<juce::int64>(value);
    return n >= 0 && n <= 1000000000 ? std::optional<juce::int64>(n) : std::nullopt;
  }
  static void put(juce::DynamicObject& o, const char* key, std::optional<juce::int64> n) {
    o.setProperty(key, n ? juce::var(*n) : juce::var());
  }
  void save() {
    if (directory_ == juce::File()) return;
    auto data = make(); auto* d = data.getDynamicObject();
    d->setProperty("schema_version", 1); d->setProperty("started_at", started_);
    d->setProperty("updated_at", juce::Time::getCurrentTime().toISO8601(true));
    d->setProperty("model", model_); d->setProperty("outcome", outcome_);
    d->setProperty("api_calls", calls_.size()); d->setProperty("calls", calls_);
    d->setProperty("pricing", prices_);
    int known = 0, priced = 0; juce::int64 input = 0, output = 0, cached = 0;
    double cost = 0;
    for (const auto& call : calls_) {
      if (static_cast<bool>(call["usage_available"])) {
        ++known; input += static_cast<juce::int64>(call["input_tokens"]);
        output += static_cast<juce::int64>(call["output_tokens"]);
        cached += static_cast<juce::int64>(call["cached_input_tokens"]);
      }
      if (call["estimated_usd"].isDouble()) { ++priced; cost += static_cast<double>(call["estimated_usd"]); }
    }
    d->setProperty("calls_with_usage", known);
    d->setProperty("calls_with_estimate", priced);
    d->setProperty("usage_complete", known == calls_.size() && outcome_ != "running");
    d->setProperty("known_input_tokens", input); d->setProperty("known_output_tokens", output);
    d->setProperty("known_cached_input_tokens", cached);
    d->setProperty("estimated_usd", priced == calls_.size() && outcome_ != "running" ? juce::var(cost) : juce::var());
    d->setProperty("known_estimated_usd", cost);
    if (directory_.createDirectory().failed() || !file_.replaceWithText(juce::JSON::toString(data)))
      juce::Logger::writeToLog("[Tone Assistant] Could not write usage log.");
  }
  juce::File directory_, file_;
  juce::String model_, started_, outcome_{"running"};
  juce::var prices_;
  juce::Array<juce::var> calls_;
};
} // namespace t3k::ui
