#ifndef GUIKITS_CARD_WIDGET_H
#define GUIKITS_CARD_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <string>

namespace gUIkits {

class GUIKITS_API RenderCommandList;

class GUIKITS_API CardWidget : public Widget {
public:
    CardWidget() = default;

    // Widget interface
    void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
    bool handle_event(const Event&, Element&) override { return false; }
    const char* type_name() const override { return "CardWidget"; }
    bool paints_host_box() const override { return true; }

    bool needs_frame_update(const Element&) const override { return false; }

    void sync_host_semantics_for_layout(Element& elem) override;

    // Properties
    const std::string& title() const { return title_; }
    void set_title(const std::string& title) { title_ = title; sync_host_semantics(); }

    const std::string& subtitle() const { return subtitle_; }
    void set_subtitle(const std::string& subtitle) { subtitle_ = subtitle; sync_host_semantics(); }

    bool has_header() const { return has_header_; }
    void set_has_header(bool has) { has_header_ = has; sync_host_semantics(); }

    bool has_footer() const { return has_footer_; }
    void set_has_footer(bool has) { has_footer_ = has; sync_host_semantics(); }

    float header_height() const { return header_height_; }
    void set_header_height(float h) { header_height_ = h; sync_host_semantics(); }

    float footer_height() const { return footer_height_; }
    void set_footer_height(float h) { footer_height_ = h; sync_host_semantics(); }

private:
    void build_semantic_tree() override;
    void sync_host_semantics() override;

    // State
    std::string title_;
    std::string subtitle_;
    bool has_header_ = false;
    bool has_footer_ = false;
    float header_height_ = 60.0f;
    float footer_height_ = 50.0f;
};

} // namespace gUIkits

#endif // GUIKITS_CARD_WIDGET_H
