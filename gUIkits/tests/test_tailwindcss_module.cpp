#include <gUIkits/tailwindcss.h>
#include <gUIkits/utility_jit.h>

#include <gUIkits/json_value.h>
#include <tinytest.hpp>

#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

gUIkits::JsonValue catalog() {
  return {{"tokens",
           {{"flex", {{"kind", "decl"}, {"decls", {{"display", "flex"}}}}},
            {"hover:bg-accent",
             {{"kind", "decl"},
              {"when", {{{"type", "state"}, {"name", "hover"}}}},
              {"decls", {{"background", "var(--accent)"}}}}}}}};
}

}  // namespace

spec("gUIkits TailwindCSS module is independently consumable") {
  it("round trips catalog settings through Salts and rejects malformed input") {
    using Json = gUIkits::JsonValue;
    auto settings = catalog();
    settings["enabled"] = true;
    settings["revision"] = 9007199254740993LL;
    settings["label"] = std::string("a\0b", 3);
    std::istringstream stream(settings.dump(2));
    Json loaded;
    stream >> loaded;
    check(loaded == settings);
    check(loaded.at("enabled").get<bool>());
    check(loaded.at("revision").get<long long>() == 9007199254740993LL);
    check(loaded.at("label").get<std::string>().size() == 3);
    check_throws_as(Json::parse("{"), std::runtime_error);
  }

  it("emits escaped selectors and reports unknown tokens") {
    const auto definitions = catalog();
    const std::string css = gUIkits::tailwind::emit_css(
        definitions, {"hover:bg-accent", "flex", "hover:bg-accent"});
    check(css.find(".hover\\:bg-accent:hover {") != std::string::npos);
    check(css.find(".flex {") != std::string::npos);

    const auto missing = gUIkits::tailwind::find_missing_tokens(
        definitions, {"missing", "flex", "missing"});
    check(missing == std::vector<std::string>({"missing"}));
  }

  it("keeps the compatibility header and fail-fast catalog validation") {
    gUIkits::tailwind::UtilityJit jit(catalog());
    const auto result = jit.replace_tokens({"flex"});
    check(result.changed);
    check(result.revision == 1);

    check_throws_as(gUIkits::tailwind::emit_css(gUIkits::JsonValue::object(), {}),
                    std::runtime_error);
  }
}
