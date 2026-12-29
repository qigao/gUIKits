#ifndef GUIKITS_AVATAR_WIDGET_H
#define GUIKITS_AVATAR_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <gUIkits/render_command.h>
#include <string>

namespace gUIkits {

class GUIKITS_API AvatarWidget : public Widget {
public:
    enum class Status { None, Online, Offline, Away, Busy };
    enum class AvatarShape { Circle, Square, Rounded };

    explicit AvatarWidget(const std::string& name = "", const std::string& image_url = "");

    // Widget interface
    void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
    bool handle_event(const Event&, Element&) override { return false; }
    bool paints_part_box(std::string_view name) const override;
    bool emit_part_render_commands(const Element& host, const Element& child,
                                   std::string_view name, RenderCommandList& commands) override;
    bool needs_frame_update(const Element& elem) const override {
        (void)elem;
        return false;
    }
    bool state_affects_paint(Symbol state) const override {
        (void)state;
        return false;
    }
    const char* type_name() const override { return "AvatarWidget"; }
    bool paints_host_box() const override { return true; }

    void sync_host_semantics_for_layout(Element& elem) override;

    // Properties
    const std::string& name() const { return name_; }
    void set_name(const std::string& name);

    const std::string& image_url() const { return image_url_; }
    void set_image_url(const std::string& url);

    Status status() const { return status_; }
    void set_status(Status status) { status_ = status; sync_host_semantics(); }

    AvatarShape avatar_shape() const { return avatar_shape_; }
    void set_avatar_shape(AvatarShape shape) { avatar_shape_ = shape; sync_host_semantics(); }

private:
    void build_semantic_tree() override;
    void sync_host_semantics() override;
    std::string get_initials() const;
    void draw_layer(const Element& host, const Element* child, std::string_view name,
                    float size, RenderCommandList& commands) const;

    // State
    std::string name_;
    std::string image_url_;
    std::string initials_;
    Status status_ = Status::None;
    AvatarShape avatar_shape_ = AvatarShape::Circle;
};

} // namespace gUIkits

#endif // GUIKITS_AVATAR_WIDGET_H
