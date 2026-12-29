// This test runs in isolation so the same factory can be checked under TSan.
#include <gUIkits/syntax_highlighter.h>

#include <atomic>
#include <iostream>
#include <thread>

namespace {
class LocalHighlighter final : public gUIkits::SyntaxHighlighter {
public:
  std::vector<gUIkits::HighlightToken> highlight(std::string_view text) override {
    if (text.empty()) return {};
    return {{gUIkits::HighlightType::Keyword, 0, text.size()}};
  }
  const char* language() const override { return "contract-local"; }
};
} // namespace

int main() {
  auto& factory = gUIkits::HighlighterFactory::instance();
  auto replace = [&] {
    factory.register_highlighter("contract-local", std::make_unique<LocalHighlighter>());
  };
  replace();
  const auto saved = factory.acquire("contract-local");
  if (!saved) return 1;

  std::atomic<bool> ready{false};
  bool valid = true;
  std::thread writer([&] {
    while (!ready.load()) std::this_thread::yield();
    for (int i = 0; i < 500; ++i) replace();
  });
  ready.store(true);
  for (int i = 0; i < 1000; ++i) {
    auto current = factory.acquire("contract-local");
    if (!current) {
      valid = false;
      break;
    }
    const auto tokens = current->highlight("abc");
    if (tokens.size() != 1 || tokens.front().length != 3) valid = false;
  }
  writer.join();
  if (!valid || saved == factory.acquire("contract-local") || saved->highlight("x").size() != 1) {
    std::cerr << "An acquired highlighter must remain usable across replacement.\n";
    return 1;
  }
  return 0;
}
