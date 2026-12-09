#include <flexUI.h>
#include <flexUI/tailwind_native.h>

#include <tinytest.hpp>

#include <string>

using flexUI::UiDocumentErrorCode;

namespace {

constexpr const char *kXmlDocument = R"(
<ui name="MainWindow"
    xmlns:on="urn:flexui:event"
    xmlns:bind="urn:flexui:binding"
    xmlns:attr="urn:flexui:attribute">
  <resources>
    <resource type="image" id="logo" path="images/logo.png"
              preload="true" scale="2" />
  </resources>
  <div id="root" class="app-shell" utility="flex" role="application">
    <button id="save" text="Save" focusable="true" tab_index="2"
            attr:label="Save document" on:click="save_document"
            bind:class_active="${enabled}" disabled="false" />
  </div>
</ui>
)";

} // namespace

spec("FlexUI XML adapter produces the shared immutable UI program") {
  it("compiles bounded native raster paint before mounting a Box") {
    const auto compiled = flexUI::compile_ui_xml(R"xml(
      <ui name="NativeImage">
        <image id="preview" src="fixture.png"
               native-paint="image-tint-strength-0 hover:image-tint-strength-100 image-tint-color-[#3366ff80]"/>
      </ui>
    )xml");
    check_true(bool(compiled));
    if (!compiled) return;
    const auto& definition = compiled.program->definition().root;
    check_not_null(definition.native_paint.get());
    check_equal(definition.native_paint->rules().size(), std::size_t{3});
    const auto registry = flexUI::WidgetRegistry::builtins();
    // Even the identity base is an authored effect. Headless/no-effect
    // target must reject it before changing ownership or ID generation.
    flexUI::Box box(nullptr);
    const auto before = box.owned_element_count();
    const auto denied = flexUI::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry);
    check_false(bool(denied));
    check(denied.error.code == UiDocumentErrorCode::UnsupportedNativePaintTarget);
    check_null(box.root());
    check_null(box.get_by_id("preview"));
    check_equal(box.owned_element_count(), before);

    const auto raw = flexUI::parse_ui_xml(
        R"xml(<ui name="Raw"><image id="preview" src="fixture.png" native-paint="image-tint-strength-50"/></ui>)xml");
    check_true(bool(raw));
    if (!raw) return;
    const auto legacy = flexUI::UiDocumentInstantiator::instantiate(
        box, *raw.definition, registry);
    check_false(bool(legacy));
    check(legacy.error.code == UiDocumentErrorCode::InvalidNativePaint);
    check_null(box.root());
  }

  it("rejects wrong native effect grammar, target and aggregate budgets") {
    for (const auto* xml : {
      R"xml(<ui name="Bad"><image src="a.png" native-paint="image-tint-strength-[1.1]"/></ui>)xml",
      R"xml(<ui name="Bad"><image src="a.png" native-paint="bg-[#123456]"/></ui>)xml",
      R"xml(<ui name="Bad"><image src="a.png" native-paint="dark:image-tint-strength-100"/></ui>)xml",
      R"xml(<ui name="Bad"><div native-paint="image-tint-strength-50"/></ui>)xml",
      R"xml(<ui name="Bad"><image src="a.png" native-paint=" "/></ui>)xml",
      R"xml(<ui name="Bad"><image src="a.png" native-paint="image-tint-color-missing"/></ui>)xml"
    }) {
      const auto result = flexUI::compile_ui_xml(xml);
      check_false(bool(result));
      check(result.error.code == UiDocumentErrorCode::InvalidNativePaint);
      check_true(result.error.line > 0);
    }
    constexpr const char* one = R"xml(<ui name="One"><image src="a.png" native-paint="image-tint-strength-50"/></ui>)xml";
    const auto compiled = flexUI::compile_ui_xml(one);
    check_true(bool(compiled));
    if (!compiled) return;
    flexUI::UiDocumentLimits limits;
    limits.max_native_paint_bytes = compiled.program->definition().root.native_paint->retained_bytes();
    check_true(bool(flexUI::compile_ui_xml(one, limits)));
    const auto too_many = flexUI::compile_ui_xml(R"xml(
      <ui name="Two"><div><image src="a.png" native-paint="image-tint-strength-50"/>
      <image src="b.png" native-paint="image-tint-strength-50"/></div></ui>
    )xml", limits);
    check_false(bool(too_many));
    check(too_many.error.code == UiDocumentErrorCode::ResourceLimitExceeded);
  }


  it("lowers structure events bindings and resources") {
    const auto compiled = flexUI::compile_ui_xml(kXmlDocument);
    check(static_cast<bool>(compiled));
    check_equal(compiled.program->name(), "MainWindow");
    check_equal(compiled.program->definition().root.tag, "div");
    check_equal(compiled.program->definition().root.id, "root");
    check_equal(compiled.program->definition().root.children.size(), 1);

    const auto &button = compiled.program->definition().root.children.front();
    check_equal(button.tag, "button");
    check_equal(std::get<bool>(button.properties.at("focusable")), true);
    check_equal(std::get<float>(button.properties.at("tab_index")), 2.0F);
    check_equal(std::get<std::string>(button.properties.at("attr.label")), "Save document");

    check_equal(compiled.program->event_bindings().size(), 1);
    check_equal(compiled.program->event_bindings().front().handler, "save_document");
    check(compiled.program->event_bindings().front().source.line > 0);
    check_equal(compiled.program->bindings().size(), 1);
    check_equal(compiled.program->bindings().front().target_name, "active");
    check_equal(compiled.program->bindings().front().dependencies.front(), "enabled");

    check_equal(compiled.program->resources().size(), 1);
    const auto &resource = compiled.program->resources().front();
    check_equal(resource.type, "image");
    check_equal(resource.id, "logo");
    check_equal(resource.path, "images/logo.png");
    check_equal(std::get<bool>(resource.options.at("preload")), true);
    check_equal(std::get<float>(resource.options.at("scale")), 2.0F);
  }

  it("matches legacy frontend semantic lowering") {
    const auto legacy = flexUI::compile_ui_document(R"(
      assets { image logo: "images/logo.png" { preload: true scale: 2 } }
      ui MainWindow {
        div root {
          class: "app-shell", utility: "flex", role: "application",
          button save {
            text: "Save", focusable: true, tab_index: 2,
            attr.label: "Save document", on.click: "save_document",
            bind.class_active: "${enabled}", disabled: false
          }
        }
      }
    )");
    const auto xml = flexUI::compile_ui_xml(kXmlDocument);
    check(static_cast<bool>(legacy));
    check(static_cast<bool>(xml));

    check_equal(xml.program->definition().root.id, legacy.program->definition().root.id);
    check_equal(xml.program->event_bindings().size(), legacy.program->event_bindings().size());
    check_equal(xml.program->event_bindings().front().handler,
                legacy.program->event_bindings().front().handler);
    check_equal(xml.program->bindings().size(), legacy.program->bindings().size());
    check_equal(xml.program->bindings().front().expression,
                legacy.program->bindings().front().expression);
    check_equal(xml.program->resources().size(), legacy.program->resources().size());
  }

  it("returns a parser-independent definition") {
    const auto parsed = flexUI::parse_ui_xml(kXmlDocument);
    check(static_cast<bool>(parsed));
    check_equal(parsed.definition->name, "MainWindow");
    check_equal(parsed.definition->root.children.front().id, "save");
  }

  it("accepts anonymous structural nodes but keeps explicit ids distinct") {
    const auto compiled = flexUI::compile_ui_xml(R"(
      <ui name="Anonymous">
        <main class="page">
          <div class="panel">
            <label id="title" text="Settings"/>
          </div>
        </main>
      </ui>
    )");
    check(static_cast<bool>(compiled));
    check(compiled.program->definition().root.id.empty());
    check(compiled.program->definition().root.children.front().id.empty());
    check_equal(
        compiled.program->definition().root.children.front().children.front().id,
        "title");

    const auto empty_id =
        flexUI::compile_ui_xml("<ui name=\"Empty\"><div id=\"\"/></ui>");
    check_false(static_cast<bool>(empty_id));
    check(empty_id.error.code == UiDocumentErrorCode::InvalidNode);
  }

  it("requires explicit ids only for event and binding targets") {
    const auto event = flexUI::compile_ui_xml(
        "<ui name=\"Event\" xmlns:on=\"urn:flexui:event\">"
        "<button on:click=\"save\"/></ui>");
    check_false(static_cast<bool>(event));
    check(event.error.code == UiDocumentErrorCode::RequiredElementId);

    const auto binding = flexUI::compile_ui_xml(
        "<ui name=\"Binding\" xmlns:bind=\"urn:flexui:binding\">"
        "<label bind:text=\"$title\"/></ui>");
    check_false(static_cast<bool>(binding));
    check(binding.error.code == UiDocumentErrorCode::RequiredElementId);
  }

  it("lowers text-only XML content while preserving Unicode bytes") {
    const auto compiled = flexUI::compile_ui_xml(
        u8"<ui name=\"Natural\"><label>"
        u8"  \u4FDD\u5B58\U0001F600e\u0301  "
        u8"</label></ui>");
    check(static_cast<bool>(compiled));
    const auto &root = compiled.program->definition().root;
    check(root.id.empty());
    check_equal(std::get<std::string>(root.properties.at("text")),
                u8"\u4FDD\u5B58\U0001F600e\u0301");
    const auto span = root.property_spans.at("text");
    check(span.line > 0);
    check(span.column > 0);
  }

  it("rejects malformed and truncated sources") {
    const auto malformed = flexUI::compile_ui_xml("<ui name=\"Bad\"><div id=\"root\"></ui>");
    check_false(static_cast<bool>(malformed));
    check(malformed.error.code == UiDocumentErrorCode::ParseError);
    check(malformed.error.line > 0);

    std::string embedded_nul = "<ui name=\"A\"><div id=\"root\"/></ui>";
    embedded_nul.push_back('\0');
    embedded_nul += "<ui name=\"Hidden\"><div id=\"hidden\"/></ui>";
    const auto truncated = flexUI::compile_ui_xml(embedded_nul);
    check_false(static_cast<bool>(truncated));
    check(truncated.error.code == UiDocumentErrorCode::ParseError);
  }


  it("rejects malformed UTF-8 before XML parsing with source location") {
    std::string invalid =
        "<ui name=\"Bad\">\n"
        "  <div id=\"root\" text=\"";
    invalid.push_back(static_cast<char>(0xFF));
    invalid += "\"/>\n</ui>";

    const auto compiled = flexUI::compile_ui_xml(invalid);
    check_false(static_cast<bool>(compiled));
    check(compiled.error.code == UiDocumentErrorCode::InvalidUtf8);
    check_equal(compiled.error.line, 2);
    check_equal(compiled.error.column, 24);

    const auto parsed = flexUI::parse_ui_xml(invalid);
    check_false(static_cast<bool>(parsed));
    check(parsed.error.code == UiDocumentErrorCode::InvalidUtf8);
    check_equal(parsed.error.line, 2);
    check_equal(parsed.error.column, 24);
  }

  it("validates the complete XML byte view after an otherwise complete document") {
    std::string invalid_suffix = "<ui name=\"A\"><div id=\"root\"/></ui>";
    invalid_suffix.push_back(static_cast<char>(0xE2));
    invalid_suffix.push_back(static_cast<char>(0x82));

    const auto compiled = flexUI::compile_ui_xml(invalid_suffix);
    check_false(static_cast<bool>(compiled));
    check(compiled.error.code == UiDocumentErrorCode::InvalidUtf8);
    check_equal(compiled.error.line, 1);
    check(compiled.error.column > 1);
  }

  it("rejects invalid structure duplicate ids and ambiguous mixed text") {
    const auto roots =
        flexUI::compile_ui_xml("<ui name=\"Two\"><div id=\"a\"/><div id=\"b\"/></ui>");
    check_false(static_cast<bool>(roots));
    check(roots.error.code == UiDocumentErrorCode::InvalidRootCount);

    const auto duplicate =
        flexUI::compile_ui_xml("<ui name=\"Dup\"><div id=\"same\"><span id=\"same\"/></div></ui>");
    check_false(static_cast<bool>(duplicate));
    check(duplicate.error.code == UiDocumentErrorCode::DuplicateElementId);

    const auto mixed = flexUI::compile_ui_xml(
        "<ui name=\"Mixed\"><div id=\"root\">before<span id=\"child\"/>after</div></ui>");
    check_false(static_cast<bool>(mixed));
    check(mixed.error.code == UiDocumentErrorCode::InvalidNode);

    const auto conflict = flexUI::compile_ui_xml(
        "<ui name=\"Conflict\"><label text=\"Attribute\">Content</label></ui>");
    check_false(static_cast<bool>(conflict));
    check(conflict.error.code == UiDocumentErrorCode::InvalidProperty);

    const auto duplicate_attribute =
        flexUI::compile_ui_xml("<ui name=\"Attr\"><div id=\"root\" class=\"a\" class=\"b\"/></ui>");
    check_false(static_cast<bool>(duplicate_attribute));
    check(duplicate_attribute.error.code == UiDocumentErrorCode::ParseError ||
          duplicate_attribute.error.code == UiDocumentErrorCode::InvalidProperty);

    const auto unknown_namespace = flexUI::compile_ui_xml(
        "<ui name=\"Ns\" xmlns:x=\"urn:unknown\"><div id=\"root\" x:value=\"1\"/></ui>");
    check_false(static_cast<bool>(unknown_namespace));
    check(unknown_namespace.error.code == UiDocumentErrorCode::InvalidProperty);
  }

  it("applies document resource and property limits") {
    flexUI::UiDocumentLimits source_limits;
    source_limits.max_source_bytes = 8;
    const auto source = flexUI::compile_ui_xml(kXmlDocument, source_limits);
    check_false(static_cast<bool>(source));
    check(source.error.code == UiDocumentErrorCode::SourceTooLarge);

    flexUI::UiDocumentLimits resource_limits;
    resource_limits.max_resources = 0;
    const auto resource = flexUI::compile_ui_xml(kXmlDocument, resource_limits);
    check_false(static_cast<bool>(resource));
    check(resource.error.code == UiDocumentErrorCode::ResourceLimitExceeded);

    flexUI::UiDocumentLimits property_limits;
    property_limits.max_properties_per_node = 1;
    const auto property = flexUI::compile_ui_xml(kXmlDocument, property_limits);
    check_false(static_cast<bool>(property));
    check(property.error.code == UiDocumentErrorCode::PropertyLimitExceeded);
  }
}


spec("FlexUI natural XML text is bounded and unambiguous") {
  it("preserves internal whitespace across comments CDATA and entity decoding") {
    const auto parsed = flexUI::compile_ui_xml(
      "<ui name=\"Text\"><label>  A<!--split--> \t<!--split--><![CDATA[B & C]]>&amp;D  </label></ui>");
    check(static_cast<bool>(parsed));
    if (!parsed) return;
    check_equal(std::get<std::string>(parsed.program->definition().root.properties.at("text")), "A \tB & C&D");
    const auto unicode = flexUI::compile_ui_xml(u8"<ui name=\"Text\"><label> \u00A0é\u00A0 </label></ui>");
    check(static_cast<bool>(unicode));
    if (unicode) check_equal(std::get<std::string>(unicode.program->definition().root.properties.at("text")), u8"\u00A0é\u00A0");
  }

  it("checks decoded text bytes and generated property count before allocation") {
    flexUI::UiDocumentLimits limits;
    limits.max_string_bytes = 8;
    const auto exact = flexUI::compile_ui_xml(
      "<ui name=\"Text\"><label>   1234<![CDATA[5678]]>   </label></ui>", limits);
    check(static_cast<bool>(exact));
    const auto oversized = flexUI::compile_ui_xml(
      "<ui name=\"Text\"><label>1234<![CDATA[56789]]></label></ui>", limits);
    check_false(static_cast<bool>(oversized));
    check(oversized.error.code == UiDocumentErrorCode::StringLimitExceeded);
    limits.max_properties_per_node = 0;
    const auto property = flexUI::compile_ui_xml("<ui name=\"Text\"><label>Hello</label></ui>", limits);
    check_false(static_cast<bool>(property));
    check(property.error.code == UiDocumentErrorCode::PropertyLimitExceeded);
  }

  it("ignores formatting-only content and anchors decoded text to its original XML node") {
    const auto empty = flexUI::compile_ui_xml("<ui name=\"Text\"><label> \n<![CDATA[ \t ]]></label></ui>");
    check(static_cast<bool>(empty));
    if (empty) check_true(empty.program->definition().root.properties.empty());
    const auto parsed = flexUI::compile_ui_xml("<ui name=\"Text\">\n  <label>\n    Hello &amp; <![CDATA[world]]>\n  </label>\n</ui>");
    check(static_cast<bool>(parsed));
    if (!parsed) return;
    const auto &root = parsed.program->definition().root;
    check_equal(std::get<std::string>(root.properties.at("text")), "Hello & world");
    check_equal(root.property_spans.at("text").line, 2);
    check_equal(root.property_spans.at("text").column, 10);
    check_equal(root.property_spans.at("text").length, 0);
  }

  it("rejects an explicit content conflict and preserves initial text alongside a binding") {
    const auto conflict = flexUI::compile_ui_xml("<ui name=\"Text\"><label content=\"\">Caption</label></ui>");
    check_false(static_cast<bool>(conflict));
    check(conflict.error.code == UiDocumentErrorCode::InvalidProperty);
    const auto bound = flexUI::compile_ui_xml("<ui name=\"Text\" xmlns:bind=\"urn:flexui:binding\"><label id=\"a\" bind:text=\"$value\">Caption</label></ui>");
    check(static_cast<bool>(bound));
    if (!bound) return;
    check_equal(std::get<std::string>(bound.program->definition().root.properties.at("text")), "Caption");
    check_equal(bound.program->bindings().size(), 1);
    flexUI::Box box(nullptr);
    box.bindings().inputs().set_string("value", "Updated");
    const auto registry = flexUI::WidgetRegistry::builtins();
    const auto instantiated = flexUI::UiDocumentInstantiator::instantiate(box, *bound.program, registry);
    check(static_cast<bool>(instantiated));
    if (!instantiated) return;
    check_true(box.bindings().update());
    check_equal(box.get_by_id("a")->text(), "Updated");
  }
}

spec("FlexUI XML components support prop defaults, implicit default slot, and optional slots") {
  it("applies typed prop defaults, direct default-slot children, and optional named slots") {
    const auto registry = flexUI::WidgetRegistry::builtins();
    const auto compiled = flexUI::compile_ui_xml(R"(
      <ui name="ComponentDefaults">
        <components>
          <component name="Card">
            <interface>
              <prop name="title" type="string" required="true"/>
              <prop name="tone" type="string" required="false" default="card-neutral"/>
              <slot/>
              <slot name="footer" required="false"/>
            </interface>
            <template>
              <section id="frame" class="$props.tone">
                <span id="heading">$props.title</span>
                <slot/>
                <slot name="footer"/>
              </section>
            </template>
          </component>
        </components>
        <main id="root">
          <Card id="summary" title="Summary">
            <span id="summary-body">Default child content</span>
          </Card>
          <Card id="alert" title="Alert" tone="card-warn">
            <fill name="default"><span id="alert-body">Warning details</span></fill>
            <fill name="footer"><button id="alert-ack">Acknowledge</button></fill>
          </Card>
        </main>
      </ui>
    )", registry, flexUI::UiDocumentLimits{});
    check(static_cast<bool>(compiled));
    if (!compiled) return;

    flexUI::Box box(nullptr);
    const auto mounted =
        flexUI::UiDocumentInstantiator::instantiate(box, *compiled.program, registry);
    check(static_cast<bool>(mounted));
    if (!mounted) return;

    auto *summary_frame = box.get_by_id("summary::frame");
    auto *summary_heading = box.get_by_id("summary::heading");
    auto *summary_body = box.get_by_id("summary-body");
    check_not_null(summary_frame);
    check_not_null(summary_heading);
    check_not_null(summary_body);
    if (!summary_frame || !summary_heading || !summary_body) return;
    check_true(summary_frame->has_class("card-neutral"));
    check_equal(summary_heading->text(), "Summary");
    check_equal(summary_body->text(), "Default child content");
    // Unfilled optional footer slot was erased cleanly: frame has heading + summary-body only.
    check_equal(summary_frame->child_count(), std::size_t{2});

    auto *alert_frame = box.get_by_id("alert::frame");
    auto *alert_ack = box.get_by_id("alert-ack");
    check_not_null(alert_frame);
    check_not_null(alert_ack);
    if (!alert_frame || !alert_ack) return;
    check_true(alert_frame->has_class("card-warn"));
    check_equal(alert_frame->child_count(), std::size_t{3});
  }

  it("rejects required prop with default value and mismatched default type") {
    const auto registry = flexUI::WidgetRegistry::builtins();
    const auto conflict = flexUI::compile_ui_xml(R"(
      <ui name="BadComp">
        <components>
          <component name="Bad">
            <interface>
              <prop name="title" type="string" required="true" default="nope"/>
            </interface>
            <template><div id="inner"/></template>
          </component>
        </components>
        <div id="root"/>
      </ui>
    )", registry, flexUI::UiDocumentLimits{});
    check_false(static_cast<bool>(conflict));
    check(conflict.error.code == UiDocumentErrorCode::InvalidProperty);

    const auto bad_type = flexUI::compile_ui_xml(R"(
      <ui name="BadComp2">
        <components>
          <component name="Bad2">
            <interface>
              <prop name="count" type="integer" required="false" default="not-a-number"/>
            </interface>
            <template><div id="inner"/></template>
          </component>
        </components>
        <div id="root"/>
      </ui>
    )", registry, flexUI::UiDocumentLimits{});
    check_false(static_cast<bool>(bad_type));
    check(bad_type.error.code == UiDocumentErrorCode::InvalidProperty);
  }
}
