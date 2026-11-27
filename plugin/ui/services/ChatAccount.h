#pragma once
#include "HttpClient.h"
#include <algorithm>
#include <map>
#include <optional>

namespace t3k::ui {
struct ChatModelOption {
  juce::String id;
  std::optional<std::pair<double, double>> price;
  bool supported = false;
  juce::var usagePrices;
  double cost() const { return price ? price->first * 10 + price->second : 1.0e30; }
  juce::String label() const {
    return id +
           (price ? "  $" + juce::String(price->first, 2) + " / $" + juce::String(price->second, 2)
                  : "  Price unavailable") +
           (supported ? "" : " (not compatible)");
  }
};

// No credential reaches the public pricing host. Late replies cannot verify a changed key.
class ChatAccount {
public:
  explicit ChatAccount(HttpTransport& transport) : http(transport) {}
  ~ChatAccount() { masterReference.clear(); }
  std::function<void()> onChange;
  bool verified = false, loading = false;
  juce::String message, priceStatus;
  std::vector<ChatModelOption> models;
  void reset() {
    ++generation;
    verified = false;
    loading = false;
    models.clear();
    message.clear();
    priceStatus.clear();
    changed();
  }
  static bool compatible(const juce::String& id) {
    // Exact, reviewed aliases only. Both support Responses, strict function
    // calling, low reasoning and text verbosity. Do not infer capabilities
    // from a prefix: that admitted speech and specialist models previously.
    // Budget ceiling: GPT-5.4 mini; Luna is the economy choice. Dated copies,
    // deprecated families and unreviewed future variants stay hidden.
    // https://developers.openai.com/api/docs/models/gpt-6-luna
    // https://developers.openai.com/api/docs/models/gpt-5.4-mini
    return id == "gpt-6-luna" || id == "gpt-5.4-mini";
  }

  static std::map<juce::String, std::pair<double, double>> prices(const juce::String& markdown) {
    std::map<juce::String, std::pair<double, double>> result;
    bool standard = false;
    for (auto line : juce::StringArray::fromLines(markdown)) {
      line = line.trim();
      if (line == "### Standard pricing data") {
        standard = true;
        continue;
      }
      if (!standard)
        continue;
      if (line == "Batch" || line.startsWith("### Batch"))
        break;
      if (!line.startsWith("|"))
        continue;
      auto cells = juce::StringArray::fromTokens(line, "|", "");
      cells.trim();
      if (cells.size() < 5)
        continue;
      const auto id = cells[1].upToFirstOccurrenceOf(" ", false, false);
      const auto parse = [](const juce::String& value) -> std::optional<double> {
        if (!value.startsWith("$") || value.length() < 2)
          return {};
        auto digits = value.substring(1);
        if (!digits.containsOnly("0123456789.") || digits == ".")
          return {};
        auto amount = digits.getDoubleValue();
        return amount > 0 && amount < 10000 ? std::optional<double>(amount) : std::nullopt;
      };
      auto input = parse(cells[2]), output = parse(cells[3]);
      if (id.isNotEmpty() && input && output)
        result[id] = {*input, *output};
    }
    return result;
  }
  static juce::var usagePricing(const juce::String& markdown, const juce::String& model) {
    bool standard = false;
    for (auto line : juce::StringArray::fromLines(markdown)) {
      line = line.trim();
      if (line == "### Standard pricing data") { standard = true; continue; }
      if (!standard) continue;
      if (line == "Batch" || line.startsWith("###")) break;
      if (!line.startsWith("|")) continue;
      auto cells = juce::StringArray::fromTokens(line, "|", ""); cells.trim();
      if (cells.size() < 6 || cells[1] != model) continue;
      auto* data = new juce::DynamicObject;
      data->setProperty("source", "https://developers.openai.com/api/docs/pricing.md");
      data->setProperty("fetched_at", juce::Time::getCurrentTime().toISO8601(true));
      data->setProperty("basis", "Standard short-context USD per million tokens");
      const char* names[] = {"input", "output", "cached", "write_30m", "write_12h"};
      for (int i = 0; i < 5 && i + 2 < cells.size() - 1; ++i) {
        const auto cell = cells[i + 2];
        const auto digits = cell.substring(1);
        if (cell.startsWith("$") && digits.isNotEmpty() && digits != "." &&
            digits.containsOnly("0123456789.") && digits.getDoubleValue() >= 0 && digits.getDoubleValue() < 10000)
          data->setProperty(names[i], digits.getDoubleValue());
      }
      return juce::var(data);
    }
    return {};
  }
  void verify(juce::String key) {
    reset();
    key = key.trim();
    if (key.isEmpty() || key.containsAnyOf("\r\n")) {
      message = "Enter a valid single-line API key.";
      changed();
      return;
    }
    loading = true;
    message = "Verifying key...";
    changed();
    const auto current = generation;
    HttpRequest request;
    request.url = juce::URL("https://api.openai.com/v1/models");
    request.headers.set("Authorization", "Bearer " + key);
    request.maxRedirects = 0;
    http.send(std::move(request), [weak = juce::WeakReference<ChatAccount>(this),
                                   current](HttpResponse response) {
      if (!weak || weak->generation != current)
        return;
      weak->loading = false;
      const auto body = response.json();
      if (!response.ok() || !body["data"].isArray()) {
        weak->message = "Verification failed (HTTP " + juce::String(response.status) +
                        "). Check key, permissions or connection.";
        weak->changed();
        return;
      }
      juce::StringArray seen;
      for (const auto& row : *body["data"].getArray()) {
        const auto id = row["id"].toString();
        if (id.isEmpty() || seen.contains(id) || !compatible(id))
          continue;
        seen.add(id);
        weak->models.push_back({id, {}, compatible(id)});
      }
      weak->verified = true;
      weak->message = "Key verified. Refreshing prices...";
      weak->loading = true;
      weak->changed();
      HttpRequest pricing;
      pricing.url = juce::URL("https://developers.openai.com/api/docs/pricing.md");
      weak->http.send(std::move(pricing), [weak, current](HttpResponse response) {
        if (!weak || weak->generation != current)
          return;
        const auto rates = response.ok() ? prices(response.body)
                                         : std::map<juce::String, std::pair<double, double>>{};
        for (auto& model : weak->models) {
          model.usagePrices = response.ok() ? usagePricing(response.body, model.id) : juce::var();
          auto match = rates.find(model.id);
          if (match != rates.end())
            model.price = match->second;
        }
        std::sort(weak->models.begin(), weak->models.end(), [](const auto& a, const auto& b) {
          return a.cost() == b.cost() ? a.id < b.id : a.cost() < b.cost();
        });
        weak->loading = false;
        weak->message = "Key verified.";
        weak->priceStatus =
            rates.empty()
                ? "Pricing unavailable; refresh to retry."
                : "Prices fetched " + juce::Time::getCurrentTime().formatted("%Y-%m-%d %H:%M");
        weak->changed();
      });
    });
  }

private:
  void changed() {
    if (onChange)
      onChange();
  }
  HttpTransport& http;
  int generation = 0;
  JUCE_DECLARE_WEAK_REFERENCEABLE(ChatAccount)
};

juce::String readChatKey();
bool saveChatKey(const juce::String&);
bool deleteChatKey();
}  // namespace t3k::ui
