#include <tinytest.hpp>
#include <gChart/gChart.h>
#include <gChart/guikits_chart.h>
#include <gChart/markdown_chart.h>
#include <gChart/scale/scale.h>
#include <gChart/util/format.h>
#include <gChart/zrender/shapes.h>
#include "chart/3d/charts_3d_zbuffer.h"
#include <gUIkits/core/box.h>
#include <gUIkits/core/element.h>
#include <gUIkits/render_command.h>
#include <gUIkits/core/widget.h>
#include <gcanvas/context.hpp>
#include <gcanvas/shader.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace {

class RecordingGCanvasContext final : public ::gcanvas::Context {
public:
    RecordingGCanvasContext() {
        _width = 640;
        _height = 420;
    }

    ::gcanvas::Backend backend() const noexcept override { return ::gcanvas::Backend::OpenGL; }

    void stroke_rect(float, float, float, float) override { ++draws; }
    void stroke_rounded_rect(float, float, float, float, float) override { ++draws; }
    void stroke_rounded_rect(float, float, float, float, float, float, float, float) override { ++draws; }
    void stroke_circle(float, float, float) override { ++draws; }
    void stroke_ellipse(float, float, float, float) override { ++draws; }

    void fill_rect(float, float, float, float) override { ++draws; }
    void fill_rounded_rect(float, float, float, float, float) override { ++draws; }
    void fill_rounded_rect(float, float, float, float, float, float, float, float) override { ++draws; }
    void fill_circle(float, float, float) override { ++draws; }
    void fill_ellipse(float, float, float, float) override { ++draws; }

    void draw_text(float, float, std::string) override { ++texts; }
    void draw_text(float, float, std::u32string) override { ++texts; }
    void draw_text(float, float, std::string, const ::gcanvas::Transform&) override { ++texts; }
    void draw_text(float, float, std::u32string, const ::gcanvas::Transform&) override { ++texts; }

    void draw_image(float, float, float, float, ::gcanvas::Image&, bool) override { ++draws; }
    void draw_image(float, float, float, float, ::gcanvas::Image&, float, float, float, float, bool) override { ++draws; }
    void draw_rounded_image(float, float, float, float, ::gcanvas::Image&, float, bool) override { ++draws; }
    void draw_rounded_image(float, float, float, float, ::gcanvas::Image&, float, float, float, float, bool) override { ++draws; }
    void draw_rounded_image(float, float, float, float, ::gcanvas::Image&, float, float, float, float, float, float, float, float, bool) override { ++draws; }
#if defined(GCANVAS_ENABLE_SHADER_RUNTIME)
    void draw_image(float, float, float, float, ::gcanvas::Image&, ::gcanvas::Material&, const ::gcanvas::Transform&) override {}
    void draw_image(float, float, float, float, ::gcanvas::Image&, ::gcanvas::Material&, float, float, float, float, const ::gcanvas::Transform&) override {}
    ::gcanvas::Shader& create_shader(const ::gcanvas::ShaderAsset&) override { throw std::logic_error("unused"); }
    ::gcanvas::Material& create_material(::gcanvas::Shader&) override { throw std::logic_error("unused"); }
    ::gcanvas::ShaderRuntimeStats shader_runtime_stats() const override { return {}; }
#endif

    void draw_circle_shadow(float, float, float, float) override {}
    void draw_rect_shadow(float, float, float, float, float) override {}
    void draw_rounded_rect_shadow(float, float, float, float, float, float) override {}
    void draw_rounded_rect_shadow(float, float, float, float, float, float, float, float, float) override {}

    void set_clear_color(::gcanvas::color) override {}
    void set_rect_mask(float, float, float, float) override {}
    void remove_rect_mask() override {}
    void draw_frame() override {}
    void present_frame() override {}
    std::vector<std::uint8_t> read_pixels() override { return {}; }
    void resize_context(int w, int h) override { _width = w; _height = h; }
    void set_vsync(bool) override {}

    ::gcanvas::Image& create_image(const std::string&, ::gcanvas::ImageConfig) override { throw std::logic_error("unused"); }
    ::gcanvas::Image& create_image(int w, int h, int c, const unsigned char* data, std::size_t size, ::gcanvas::ImageConfig cfg) override {
        auto img = std::make_unique<RecordingImage>(this, w, h, c, data, size, cfg);
        auto& ref = *img;
        recordedImages.push_back(std::move(img));
        ++imagesCreated;
        return ref;
    }
    ::gcanvas::Font& create_font(const std::string&) override { throw std::logic_error("unused"); }
    ::gcanvas::Font& create_font(const unsigned char*, std::size_t) override { throw std::logic_error("unused"); }

    int draws = 0;
    int paths = 0;
    int texts = 0;
    int imagesCreated = 0;
    int imagesUpdated = 0;

private:
    class RecordingImage final : public ::gcanvas::Image {
    public:
        RecordingImage(::gcanvas::Context* owner, int w, int h, int c,
                       const unsigned char* data, std::size_t size, ::gcanvas::ImageConfig cfg) {
            _owner = owner;
            _width = w;
            _height = h;
            _components = c;
            _imageConfig = cfg;
            if (data && size > 0) {
                _pixels.assign(data, data + size);
                _data = _pixels.data();
            }
        }
    };

    std::vector<std::unique_ptr<RecordingImage>> recordedImages;
    void register_image(::gcanvas::Image*) override {}
    void register_font(::gcanvas::Font*) override {}
    void update_image(::gcanvas::Image*) override { ++imagesUpdated; }
    void draw_tessellated_path(const ::gcanvas::Path&, const ::gcanvas::Paint&, float, const ::gcanvas::Transform&) override { ++paths; }
    void submit_path_geometry(const ::gcanvas::detail::PathGeometry&) override { ++paths; }
    void draw_tessellated_path_blur(const ::gcanvas::Path&, const ::gcanvas::Paint&, float, const ShadowKernel&, float, const ::gcanvas::Transform&) override {}
    void draw_text_alpha_mask(float, float, std::u32string, float, const ::gcanvas::Transform&) override {}
    void draw_image_alpha_mask(float, float, float, float, ::gcanvas::Image&, float, const ::gcanvas::Transform&) override {}
    void draw_tessellated_path_eroded_shadow(const ::gcanvas::Path&, float, const ShadowKernel&, const ::gcanvas::Transform&) override {}
    void draw_tessellated_path_inset_shadow(const ::gcanvas::Path&, float, float, float, const ShadowKernel&, float, const ::gcanvas::Transform&) override {}
    void draw_text_inset_alpha_mask(float, float, std::u32string, float, float, float, const ::gcanvas::Transform&) override {}
    void draw_image_inset_alpha_mask(float, float, float, float, ::gcanvas::Image&, float, float, float, const ::gcanvas::Transform&) override {}
    void draw_inset_shadow(const InsetShadow&) override {}
    void prepare() override {}
};

bool hasDrawCommand(const gUIkits::RenderCommandList& cmds) {
    return std::any_of(cmds.commands().begin(), cmds.commands().end(), [](const auto& cmd) {
        return std::holds_alternative<gUIkits::FillPathCommand>(cmd) ||
               std::holds_alternative<gUIkits::StrokePathCommand>(cmd) ||
               std::holds_alternative<gUIkits::DrawRectCommand>(cmd) ||
               std::holds_alternative<gUIkits::DrawCircleCommand>(cmd) ||
               std::holds_alternative<gUIkits::DrawLineCommand>(cmd);
    });
}

} // namespace

spec("echarts_core") {
    describe("option parsing and merging") {
        it("should parse valid ECharts JSON option") {
            gChart::Option opt;
            std::string error;
            const bool ok = gChart::parse_option(R"json({
                "title": { "text": "Monthly Revenue" },
                "xAxis": { "type": "category", "data": ["Jan", "Feb", "Mar"] },
                "yAxis": { "type": "value" },
                "series": [{ "name": "Sales", "type": "bar", "data": [120, 200, 150] }]
            })json", opt, error);
            check(ok);
            check(error.empty());
            check(opt["title"]["text"].get<std::string>() == "Monthly Revenue");
        }

        it("should reject malformed JSON, non-objects, and embedded NUL") {
            gChart::Option opt;
            std::string error;
            check(!gChart::parse_option("[1, 2, 3]", opt, error));
            check(!gChart::parse_option("{ bad json", opt, error));
            std::string nulStr("{\"series\":[]}", 13);
            nulStr.push_back('\0');
            check(!gChart::parse_option(nulStr, opt, error));
        }

        it("should merge incremental setOption calls and reset on notMerge") {
            gChart::ECharts ec(600, 400);
            ec.setOption(gChart::Option{
                {"title", {{"text", "Initial"}}},
                {"xAxis", {{"type", "category"}, {"data", {"A", "B"}}}},
                {"yAxis", {{"type", "value"}}},
                {"series", {{{"name", "S1"}, {"type", "bar"}, {"data", {10, 20}}}}}
            });
            ec.setOption(gChart::Option{
                {"title", {{"subtext", "Subtitle"}}},
                {"series", {{{"data", {30, 40}}}}}
            }, false);
            check(ec.getOption()["title"]["text"].get<std::string>() == "Initial");
            check(ec.getOption()["title"]["subtext"].get<std::string>() == "Subtitle");
            check(ec.getOption()["series"][0]["data"][0].get<int>() == 30);

            ec.setOption(gChart::Option{{"title", {{"text", "Fresh"}}}}, true);
            check(!ec.getOption()["title"].contains("subtext"));
        }
    }

    describe("scales and zrender geometry") {
        it("should calculate nice interval ticks and log ticks") {
            gChart::IntervalScale scale;
            scale.unionExtent(0.0, 87.0);
            scale.calcNiceExtent(5);
            const auto ticks = scale.getTicks();
            check(ticks.size() >= 4);
            check(scale.min() <= 0.0);
            check(scale.max() >= 87.0);

            gChart::LogScale logScale(10.0);
            logScale.unionExtent(1.0, 1000.0);
            logScale.calcNiceExtent(4);
            check(logScale.getTicks().size() == 4);
        }

        it("scales horizontal stacks and radial categories by their values") {
            gChart::ECharts ec(480, 360);
            std::string error;
            check(ec.setOptionJson(R"({
                "xAxis":{"type":"value"}, "yAxis":{"type":"category","data":["A"]},
                "series":[{"type":"bar","stack":"s","data":[12]},
                          {"type":"bar","stack":"s","data":[18]},
                          {"type":"bar","stack":"s","data":[9]}]
            })", error));
            (void)ec.toSvg();
            const auto cart = ec.coordManager().getCartesian(0, 0);
            check(cart && cart->xAxis->scale()->max() >= 39);
            check(ec.setOptionJson(R"({
                "polar":{}, "radiusAxis":{"type":"category","data":["A","B","C"]},
                "angleAxis":{"type":"value"},
                "series":[{"type":"bar","coordinateSystem":"polar","data":[12,18,9]}]
            })", error, true));
            (void)ec.toSvg();
            const auto* polar = ec.coordManager().getPolar(0);
            check(polar && polar->angleAxis->scale()->max() >= 18);
            check(ec.setOptionJson(R"({"angleAxis":{"min":0,"max":100}})", error));
            (void)ec.toSvg();
            polar = ec.coordManager().getPolar(0);
            check(polar && polar->angleAxis->scale()->max() == 100);
        }

        it("should exclude the inner hole when hit-testing a donut Sector") {
            gChart::zr::Sector sec;
            sec.cx = 100.0f;
            sec.cy = 100.0f;
            sec.r0 = 40.0f;
            sec.r = 80.0f;
            sec.startAngle = 0.0f;
            sec.endAngle = 3.14159f;
            sec.clockwise = true;
            check(!sec.contain(100.0f, 100.0f));
            check(sec.contain(100.0f, 160.0f));
            check(!sec.contain(100.0f, 40.0f));
        }
    }

    describe("chart types, components, and backends") {
        it("locates scalar geo markers on registered regions through zoom, pan and resize") {
            using gChart::Option;
            const auto* world = gChart::util::getRegisteredMap("world");
            check(world != nullptr);
            const auto region = std::find_if(world->regions.begin(), world->regions.end(),
                [](const auto& r) { return r.name == "Singapore"; });
            check(region != world->regions.end());
            const auto center = region->centroid;
            const Option geo = {{"geoIndex", 0}};
            const Option bySeries = {{"seriesIndex", 0}};
            for (const auto* projection : {"equirectangular", "mercator"}) {
                gChart::ECharts ec(640, 340);
                auto opt = Option::parse(R"({
                    "animation":false,
                    "geo":{"map":"world","center":"Singapore","zoom":1.6,"roam":true},
                    "series":[{"type":"effectScatter","coordinateSystem":"geo","symbolSize":12,
                        "data":[{"id":"sg","name":"Singapore","value":46},
                                {"name":"unknown-region","value":77},{"value":4},89,
                                {"id":"explicit","name":"Japan","value":[111,12,9]}]}]
                })");
                opt["geo"]["projection"] = projection;
                ec.setOption(opt, true);
                auto verify = [&](float x, float y) {
                    const auto pt = ec.convertToPixel(bySeries, "Singapore");
                    const auto numeric = ec.convertToPixel(geo, Option::array({center.x, center.y}));
                    check(pt && numeric);
                    check(std::abs(pt->x - x) < 0.01f && std::abs(pt->y - y) < 0.01f);
                    check(std::abs(pt->x - numeric->x) < 0.01f && std::abs(pt->y - numeric->y) < 0.01f);
                    const auto pos = ec.convertFromPixel(bySeries, *pt);
                    check(pos && std::abs((*pos)[0].get<double>() - center.x) < 0.0001 &&
                          std::abs((*pos)[1].get<double>() - center.y) < 0.0001);
                    const auto hit = ec.hitTest(x, y);
                    check(hit && hit->id == "sg" && hit->name == "Singapore" && hit->value == 46);
                    const auto coords = ec.convertToPixel(bySeries, Option::array({111,12}));
                    check(coords.has_value());
                    const auto other = ec.hitTest(coords->x, coords->y);
                    check(other && other->id == "explicit" && other->value == 9);
                };
                verify(320,170);
                int points = 0;
                for (auto* el : ec.preparedStorage().getDisplayList()) if (el->ecData.hasDatum) ++points;
                check(points == 2);
                check(!ec.convertToPixel(geo, "unknown-region"));
                check(!ec.convertFromPixel({{"geoIndex", 1}}, {0,0}));
                check(!ec.handleWheel(320,170,0));
                check(ec.handleWheel(320,170,-120));
                verify(320,170);
                check(ec.handlePointerMove(320,170) && ec.hovered());
                check(ec.handlePointerDown(320,170) && ec.handlePointerMove(340,180));
                check(ec.isRoamDragging() && !ec.hovered() && ec.handlePointerUp(340,180));
                verify(340,180);
                ec.resize(340,240);
                verify(190,130);
                const auto anchor = ec.convertToPixel(geo,"Japan");
                check(anchor && ec.handleWheel(anchor->x,anchor->y,-120));
                const auto zoomed = ec.convertToPixel(geo,"Japan");
                check(zoomed && std::abs(zoomed->x - anchor->x) < 0.001f &&
                      std::abs(zoomed->y - anchor->y) < 0.001f);
                opt["series"][0]["data"][0]["value"] = 51;
                ec.setOption(opt,true);
                const auto refreshed = ec.convertToPixel(bySeries,"Japan");
                check(refreshed && std::abs(refreshed->x - anchor->x) < 0.001f &&
                      std::abs(refreshed->y - anchor->y) < 0.001f);
                opt["series"][0]["data"][0]["value"] = 46;
                opt["geo"]["center"] = "Japan";
                ec.setOption(opt,true);
                const auto selected = ec.convertToPixel(bySeries,"Japan");
                check(selected && std::abs(selected->x - 170) < 0.01f && std::abs(selected->y - 120) < 0.01f);
                opt["geo"]["center"] = "Singapore";
                ec.setOption(opt,true);
                check(ec.handleWheel(72,60,-120));
                ec.dispatchAction({{"type","restore"}});
                verify(170,120);
            }
        }

        it("distinguishes region columns from explicit geo coordinates in gCharts datasets") {
            using gChart::Option;
            gChart::ECharts ec(640, 340);
            const Option bySeries = {{"seriesIndex",0}};
            auto chart = Option::parse(R"({
                "animation":false,"geo":{"map":"world"},
                "xAxis":{"type":"category","data":["unknown-region","Singapore"]},"dataset":{},
                "series":[{"type":"scatter","coordinateSystem":"geo","symbolSize":10}]
            })");
            auto inspect = [&](const Option& location, const std::string& name, double value, int count = 1) {
                const auto point = ec.convertToPixel(bySeries,location);
                check(point.has_value());
                const auto hit = ec.hitTest(point->x,point->y);
                check(hit && hit->name == name && hit->value == value);
                int markers = 0;
                for (auto* el : ec.preparedStorage().getDisplayList()) if (el->ecData.hasDatum) ++markers;
                check(markers == count);
            };
            auto& series = chart["series"][0];
            auto& rows = chart["dataset"]["source"];
            rows = Option::parse(R"([["region","p95"],["Singapore",46],["unknown-region",72],["Japan",null]])");
            ec.setOption(chart,true);
            inspect("Singapore","Singapore",46);
            rows = Option::parse(R"([[111,12,9],["Singapore",46],[null,72]])");
            ec.setOption(chart,true);
            inspect(Option::array({111,12}),"111",9,2);
            inspect("Singapore","Singapore",46,2);
            series["seriesLayoutBy"] = "row";
            rows = Option::parse(R"([["region","Singapore","unknown-region"],["p95",46,72]])");
            ec.setOption(chart,true);
            inspect("Singapore","Singapore",46);
            series.erase("seriesLayoutBy");
            rows = Option::parse(R"([{"region":"Singapore","p95":46},{"region":"unknown-region","p95":72}])");
            ec.setOption(chart,true);
            inspect("Singapore","Singapore",46);
            series["encode"] = {{"itemName","region"},{"value","p95"}};
            ec.setOption(chart,true);
            inspect("Singapore","Singapore",46);
            rows = Option::parse(R"([["p95","region","size"],[46,"Singapore",11],[72,"unknown-region",8]])");
            series["encode"]["size"] = "size";
            ec.setOption(chart,true);
            inspect("Singapore","Singapore",46);
            rows = Option::parse(R"([{"name":"Japan","lon":111,"lat":12,"value":9},
                                     {"name":"Singapore","lat":12,"value":8}])");
            series["encode"] = {{"x","lon"},{"y","lat"},{"z","value"}};
            ec.setOption(chart,true);
            inspect(Option::array({111,12}),"Japan",9);
            series.erase("encode");
            series["data"] = Option::parse(R"([["Singapore",46],["unknown-region",72],{"name":"Japan","value":[111,12]}])");
            ec.setOption(chart,true);
            inspect("Singapore","Singapore",46,2);
            inspect(Option::array({111,12}),"Japan",12,2);
            ec.setTypedSeriesData(0,{{{33}},{}});
            ec.appendTypedData(0,{{{46,72}},{"Singapore","unknown-region"}});
            inspect("Singapore","Singapore",46);
            ec.appendTypedData(0,{{{132}},{"Japan"}});
            inspect("Japan","Japan",132,2);
        }

        it("keeps multilingual region labels clear of other labels, markers and plot edges") {
            gChart::zr::Text label;
            label.style.fontSize = 12;
            for (const auto* text : {"日","🇯🇵","👍🏽","👩🏽‍💻"}) {
                label.text = text;
                check(std::abs(label.estimatedWidth() - 12.0f) < 0.001f);
            }
            label.text = "e\xcc\x81";
            check(std::abs(label.estimatedWidth() - 12.0f * 0.56f) < 0.001f);

            gChart::ECharts ec(272,280);
            ec.setOption(gChart::Option::parse(R"({
                "geo":{"map":"world","center":"Singapore","zoom":1.65,"aspectScale":1,"roam":true},
                "series":[{"type":"effectScatter","coordinateSystem":"geo","symbolSize":11,
                           "label":{"show":true,"fontSize":12},"labelLayout":{"hideOverlap":true},
                           "data":[{"name":"Singapore","labelText":"新加坡 46","value":46},
                                   {"name":"Japan","labelText":"日本 132","value":132},
                                   {"name":"Australia","labelText":"澳大利亚 57","value":57},
                                   {"name":"India","labelText":"印度 108","value":108}]}]
            })"), true);
            auto inspect = [&](float width) {
                ec.resize(width,280);
                std::vector<gChart::zr::BoundingRect> labels, markers;
                for (const auto* el : ec.preparedStorage().getDisplayList()) {
                    if (el->type() != gChart::zr::ElementType::Text || !el->ecData.isSeriesLabel) continue;
                    const auto& text = static_cast<const gChart::zr::Text&>(*el);
                    check(text.labelAnchor.has_value());
                    markers.push_back(*text.labelAnchor);
                    if (!el->invisible) labels.push_back(el->getBoundingRect());
                }
                check(labels.size() == 4 && markers.size() == 4);
                for (const auto& bounds : labels) {
                    check(bounds.x >= 0 && bounds.right() <= width && bounds.y >= 0 && bounds.bottom() <= 280);
                    for (const auto& marker : markers) check(!bounds.intersect(marker));
                    for (const auto& other : labels) check(&other == &bounds || !bounds.intersect(other));
                }
            };
            inspect(272);
            inspect(736);
        }

        it("keeps short category names visible on a narrow chart without overlapping long ones") {
            gChart::ECharts ec(272,152);
            auto opt = gChart::Option::parse(R"({
                "grid":{"left":64,"right":32},
                "xAxis":{"type":"category","data":["四川","北京","广东","上海"]},
                "yAxis":{"type":"value"},
                "series":[{"type":"bar","data":[64,100,80,100]}]
            })");
            auto measure = [&] {
                ec.setOption(opt,true);
                std::vector<gChart::zr::BoundingRect> labels;
                for (const auto* el : ec.preparedStorage().getDisplayList()) {
                    if (el->type() != gChart::zr::ElementType::Text || el->invisible) continue;
                    const auto& text = static_cast<const gChart::zr::Text&>(*el);
                    for (const auto& item : opt["xAxis"]["data"]) {
                        if (item != text.text) continue;
                        const auto box = text.getBoundingRect();
                        for (const auto& prior : labels) check(!box.intersect(prior));
                        labels.push_back(box);
                    }
                }
                return labels.size();
            };
            check(measure() == 4);
            opt["xAxis"]["inverse"] = true;
            opt["xAxis"]["data"] = gChart::Option::array({"🇸🇬","👍🏽","👩🏽‍💻","🇯🇵"});
            check(measure() == 4);
            opt["xAxis"]["data"] = gChart::Option::array({"四川发布进度","北京发布进度","广东发布进度","上海发布进度"});
            check(measure() == 2);
        }

        it("uses the selected geo table and Chinese region aliases for name lookup") {
            gChart::ECharts ec(620, 360);
            ec.setOption(gChart::Option::parse(R"({
                "geo":[{"map":"world"},{"map":"china","center":"北京"}],
                "series":[{"type":"scatter","coordinateSystem":"geo","geoIndex":1,
                           "data":[{"name":"北京","value":0},{"name":"Singapore","value":58}]}]
            })"), true);
            const auto pt = ec.convertToPixel({{"seriesIndex",0}}, "北京市");
            check(pt && std::abs(pt->x - 310) < 0.01f && std::abs(pt->y - 180) < 0.01f);
            check(!ec.convertToPixel({{"geoIndex",0}}, "北京"));
            check(!ec.convertToPixel({{"geoIndex",1}}, "Singapore"));
            const auto hit = ec.hitTest(310,180);
            check(hit && hit->name == "北京" && hit->value == 0);
        }

        it("uses one Motion sample for matched geometry and leaves other series independent") {
            gChart::ECharts ec(480.0f, 320.0f);
            auto options = [](int value) {
                return gChart::Option{
                    {"xAxis", {{"type", "category"}, {"data", {"A"}}}},
                    {"yAxis", {{"type", "value"}, {"min", 0}, {"max", 100}}},
                    {"series", gChart::Option::array({
                        {{"type", "bar"}, {"universalTransition", true},
                         {"data", gChart::Option::array({{{"id", "a"}, {"value", value}}})}},
                        {{"type", "bar"},
                         {"data", gChart::Option::array({{{"id", "b"}, {"value", 90}}})}}
                    })}
                };
            };
            auto height = [&](int series) {
                for (auto* el : ec.preparedStorage().getDisplayList()) {
                    if (el->ecData.hasDatum && el->ecData.seriesIndex == series &&
                        el->type() == gChart::zr::ElementType::Rect)
                        return static_cast<const gChart::zr::Rect&>(*el).height;
                }
                throw std::runtime_error("Expected a chart bar");
            };
            ec.setOption(options(20), true);
            const float previous = height(0);
            ec.setRenderOptions(ec.renderOptions());
            ec.setOption(options(80), true);
            ec.setMotionProgress(0.0f);
            check(std::abs(height(0) - previous) < 0.01f);
            ec.setMotionProgress(0.5f);
            const float middle = height(0);
            const float entrance = height(1);
            ec.update(500.0f);
            check(!ec.needsFrameUpdate());
            check(ec.animationProgress() == 0.5f);
            check(std::abs(height(0) - middle) < 0.01f);
            ec.finishAnimation();
            const float finalHeight = height(0);
            check(finalHeight > previous);
            check(std::abs(middle - (previous + finalHeight) * 0.5f) < 0.01f);
            check(std::abs(entrance - height(1) * 0.5f) < 0.01f);
            ec.setMotionProgress(0.5f);
            check(std::abs(height(0) - middle) < 0.01f);
        }

        it("expands bullish and bearish candlesticks from their opening price") {
            gChart::ECharts ec(480.0f, 320.0f);
            ec.setOption(gChart::Option::parse(R"({
                "xAxis":{"type":"category","data":["A","B"]},
                "yAxis":{"type":"value","min":0,"max":100},
                "series":[{"type":"candlestick","data":[[20,60,10,70],[80,40,30,90]]}]
            })"), true);
            auto bodies = [&](float progress) {
                ec.setMotionProgress(progress);
                std::vector<float> heights;
                for (auto* el : ec.preparedStorage().getDisplayList()) {
                    if (el->ecData.hasDatum && el->type() == gChart::zr::ElementType::Rect)
                        heights.push_back(static_cast<const gChart::zr::Rect&>(*el).height);
                }
                return heights;
            };
            const auto half = bodies(0.5f);
            const auto full = bodies(1.0f);
            check(half.size() == 2 && full.size() == 2);
            for (std::size_t i = 0; i < half.size(); ++i) {
                check(full.at(i) > 0.0f);
                check(std::abs(half[i] - full.at(i) * 0.5f) < 0.01f);
            }
        }

        it("should render every major ECharts series type cleanly to native gCanvas, gUIkits, and SVG") {
            const std::vector<gChart::Option> specs = {
                gChart::Option::parse(R"({"title":{"text":"Stacked Bar"},"legend":{"show":true},"xAxis":{"type":"category","data":["A","B","C"]},"yAxis":{"type":"value"},"series":[{"name":"S1","type":"bar","stack":"t","data":[10,20,30]},{"name":"S2","type":"bar","stack":"t","data":[15,25,10]}]})"),
                gChart::Option::parse(R"({"xAxis":{"type":"category","data":["Mon","Tue","Wed","Thu"]},"yAxis":{"type":"value"},"series":[{"name":"Trend","type":"line","smooth":true,"areaStyle":{"opacity":0.3},"markLine":{"data":[{"type":"average"}]},"data":[12,34,26,48]}]})"),
                gChart::Option::parse(R"({"xAxis":{"type":"value"},"yAxis":{"type":"value"},"series":[{"type":"scatter","data":[[10,20],[25,40],[40,30]]},{"type":"effectScatter","data":[[30,50]]}]})"),
                gChart::Option::parse(R"({"series":[{"type":"pie","radius":["40%","70%"],"data":[{"name":"A","value":40},{"name":"B","value":60}]}]})"),
                gChart::Option::parse(R"({"radar":{"indicator":[{"name":"Speed","max":100},{"name":"Power","max":100},{"name":"Range","max":100}]},"series":[{"type":"radar","data":[{"name":"Model X","value":[80,65,90]}]}]})"),
                gChart::Option::parse(R"({"xAxis":{"type":"category","data":["G1","G2"]},"yAxis":{"type":"value"},"series":[{"type":"boxplot","data":[[10,20,30,40,55],[15,25,38,48,62]]}]})"),
                gChart::Option::parse(R"({"xAxis":{"type":"category","data":["D1","D2","D3"]},"yAxis":{"type":"value","scale":true},"series":[{"type":"candlestick","data":[[20,30,15,35],[30,25,22,33],[25,40,24,42]]}]})"),
                gChart::Option::parse(R"({"xAxis":{"type":"category","data":["Mon","Tue"]},"yAxis":{"type":"category","data":["AM","PM"]},"visualMap":{"min":0,"max":100},"series":[{"type":"heatmap","data":[[0,0,20],[1,0,80],[0,1,50],[1,1,95]]}]})"),
                gChart::Option::parse(R"({"series":[{"type":"funnel","data":[{"name":"Visit","value":100},{"name":"Cart","value":50},{"name":"Order","value":20}]}]})"),
                gChart::Option::parse(R"({"series":[{"type":"gauge","data":[{"name":"Score","value":74}]}]})"),
                gChart::Option::parse(R"({"series":[{"type":"treemap","data":[{"name":"A","value":40,"children":[{"name":"A1","value":25},{"name":"A2","value":15}]},{"name":"B","value":30}]}]})"),
                gChart::Option::parse(R"({"series":[{"type":"sunburst","data":[{"name":"Root","children":[{"name":"X","value":10},{"name":"Y","value":20}]}]}]})"),
                gChart::Option::parse(R"({"series":[{"type":"sankey","data":[{"name":"A"},{"name":"B"},{"name":"C"}],"links":[{"source":"A","target":"B","value":10},{"source":"B","target":"C","value":8}]}]})"),
                gChart::Option::parse(R"({"series":[{"type":"graph","layout":"force","data":[{"name":"N1"},{"name":"N2"},{"name":"N3"}],"links":[{"source":"N1","target":"N2"},{"source":"N2","target":"N3"}]}]})"),
                gChart::Option::parse(R"({"series":[{"type":"map","data":[{"name":"RegionA","value":75,"geometry":"{\"type\":\"Polygon\",\"coordinates\":[[[0,0],[10,0],[10,10],[0,10],[0,0]]]}"}]}]})"),
                gChart::Option::parse(R"({"polar":{},"angleAxis":{"type":"category","data":["N","E","S","W"]},"radiusAxis":{},"series":[{"type":"bar","coordinateSystem":"polar","data":[30,50,40,60]}]})"),
                gChart::Option::parse(R"({"dataset":[{"source":[{"name":"A","val":40},{"name":"B","val":10},{"name":"C","val":70}]},{"fromDatasetIndex":0,"transform":{"type":"filter","config":{"dimension":"val",">":15}}}],"xAxis":{"type":"category"},"yAxis":{"type":"value"},"dataZoom":[{"type":"slider","start":0,"end":100}],"series":[{"type":"bar","datasetIndex":1,"encode":{"x":"name","y":"val"}}]})")
            };

            for (const auto& spec : specs) {
                gChart::ECharts ec(640, 420);
                ec.setOption(spec, true);

                // 1. Direct native gCanvas backend
                RecordingGCanvasContext gcanvasCtx;
                ec.paint(gcanvasCtx);
                check(gcanvasCtx.draws + gcanvasCtx.paths > 0);

                // 2. Direct gUIkits RenderCommandList backend
                gUIkits::RenderCommandList cmds(gUIkits::graphics::RendererCapabilities{});
                ec.paint(cmds);
                check(hasDrawCommand(cmds));

                // 3. Standalone SVG backend
                const std::string svg = ec.toSvg();
                check(svg.find("<svg") == 0);
                check(svg.find("</svg>") != std::string::npos);
            }
        }

        it("should support interactive legend toggling and dataZoom actions") {
            gChart::ECharts ec(600, 400);
            ec.setOption(gChart::Option::parse(R"({
                "legend": { "show": true },
                "xAxis": { "type": "category", "data": ["A", "B", "C", "D"] },
                "yAxis": { "type": "value" },
                "dataZoom": [{ "type": "slider", "start": 0, "end": 100 }],
                "series": [
                    { "name": "Alpha", "type": "bar", "data": [10, 20, 30, 40] },
                    { "name": "Beta", "type": "bar", "data": [15, 25, 35, 45] }
                ]
            })"));

            bool legendChanged = false;
            ec.on("legendselectchanged", [&](const gChart::EventParams& ev) {
                if (ev.name == "Alpha") legendChanged = true;
            });
            ec.dispatchAction({{"type", "legendToggleSelect"}, {"name", "Alpha"}});
            check(legendChanged);
            check(!ec.globalModel().isLegendSelected("Alpha"));

            ec.dispatchAction({{"type", "dataZoom"}, {"dataZoomIndex", 0}, {"start", 25}, {"end", 75}});
            check(std::abs(ec.globalModel().zoomWindows()[0].start - 25.0) < 1e-6);
            check(std::abs(ec.globalModel().zoomWindows()[0].end - 75.0) < 1e-6);
        }

        it("should render all 6 extended ECharts 6.1.0 chart types across gCanvas, gUIkits, and SVG") {
            const std::vector<std::string> extendedSpecs = {
                // 1. Tree (orthogonal LR)
                R"({"title":{"text":"Org Tree"},"series":[{"type":"tree","orient":"LR","data":[{"name":"Root","children":[{"name":"A","children":[{"name":"A1"},{"name":"A2"}]},{"name":"B"}]}]}]})",
                // 2. Tree (radial)
                R"({"series":[{"type":"tree","layout":"radial","data":[{"name":"Core","children":[{"name":"X"},{"name":"Y"},{"name":"Z"}]}]}]})",
                // 3. Lines (cartesian2d curved + effect)
                R"({"xAxis":{"type":"value","min":0,"max":100},"yAxis":{"type":"value","min":0,"max":100},"series":[{"type":"lines","coordinateSystem":"cartesian2d","effect":{"show":true,"symbol":"arrow","symbolSize":6},"lineStyle":{"curveness":0.25},"data":[{"name":"Route1","coords":[[10,20],[80,75]]},{"name":"Route2","coords":[[20,80],[90,25]]}]}]})",
                // 4. Parallel coordinates
                R"({"parallelAxis":[{"dim":0,"name":"Price"},{"dim":1,"name":"Weight"},{"dim":2,"name":"Score","type":"category","data":["Low","Mid","High"]}],"series":[{"type":"parallel","smooth":true,"data":[[12,50,"Low"],[25,70,"Mid"],[40,90,"High"]]}]})",
                // 5. PictorialBar (with path:// custom SVG symbol & symbolRepeat)
                R"({"xAxis":{"type":"category","data":["A","B","C"]},"yAxis":{"type":"value"},"series":[{"type":"pictorialBar","symbol":"path://M 0 10 L 5 0 L 10 10 Z","symbolRepeat":true,"symbolClip":true,"symbolSize":[18,12],"data":[35,70,50]}]})",
                // 6. ThemeRiver on singleAxis
                R"({"singleAxis":{"type":"value"},"legend":{"show":true},"series":[{"type":"themeRiver","data":[[1,10,"Alpha"],[2,20,"Alpha"],[3,15,"Alpha"],[1,12,"Beta"],[2,18,"Beta"],[3,25,"Beta"]]}]})",
                // 7. Chord (ECharts 6.1.0)
                R"({"title":{"text":"Chord Flow"},"legend":{"show":true},"series":[{"type":"chord","padAngle":4,"lineStyle":{"color":"gradient"},"data":[{"name":"A"},{"name":"B"},{"name":"C"},{"name":"D"}],"links":[{"source":"A","target":"B","value":12},{"source":"B","target":"C","value":18},{"source":"C","target":"D","value":9},{"source":"D","target":"A","value":15}]}]})"
            };

            for (const auto& json : extendedSpecs) {
                gChart::ECharts ec(640, 400);
                std::string err;
                check(ec.setOptionJson(json, err));
                check(err.empty());

                RecordingGCanvasContext gc;
                ec.paint(gc);
                check(gc.draws + gc.paths > 0);

                gUIkits::RenderCommandList cmds(gUIkits::graphics::RendererCapabilities{});
                ec.paint(cmds);
                check(hasDrawCommand(cmds));

                const std::string svg = ec.toSvg();
                check(svg.find("<svg") == 0);
                check(svg.find("</svg>") != std::string::npos);
            }
        }

        it("should render calendar and ECharts 6.1.0 matrix coordinate systems with heatmap and scatter") {
            // Calendar heatmap
            {
                gChart::ECharts ec(700, 260);
                std::string err;
                check(ec.setOptionJson(R"({
                    "title": { "text": "2025 Activity" },
                    "visualMap": { "min": 0, "max": 100, "orient": "horizontal", "left": "center", "bottom": 8 },
                    "calendar": { "range": ["2025-01-01", "2025-03-31"], "cellSize": [16, 16] },
                    "series": [{
                        "type": "heatmap",
                        "coordinateSystem": "calendar",
                        "data": [["2025-01-05", 20], ["2025-02-14", 85], ["2025-03-20", 60]]
                    }]
                })", err));
                RecordingGCanvasContext gc;
                ec.paint(gc);
                check(gc.draws + gc.paths > 30);
                check(ec.coordManager().calendars().size() == 1);
                check(ec.coordManager().getCalendar(0)->dateToCell("2025-02-14").has_value());
            }

            // Matrix (ECharts 6.1.0) with nested headers + heatmap + scatter
            {
                gChart::ECharts ec(640, 400);
                std::string err;
                check(ec.setOptionJson(R"({
                    "title": { "text": "ECharts 6 Matrix" },
                    "matrix": {
                        "x": { "data": [{ "value": "G1", "children": ["C1", "C2"] }, "C3"] },
                        "y": { "data": [{ "value": "RGroup", "children": ["R1", "R2"] }] }
                    },
                    "series": [
                        {
                            "type": "heatmap",
                            "coordinateSystem": "matrix",
                            "label": { "show": true },
                            "data": [["C1", "R1", 42], ["C2", "R1", 88], ["C3", "R2", 65]]
                        },
                        {
                            "type": "scatter",
                            "coordinateSystem": "matrix",
                            "symbolSize": 14,
                            "data": [["C1", "R2", 10]]
                        }
                    ]
                })", err));
                const std::string svg = ec.toSvg();
                check(svg.find("G1") != std::string::npos);
                check(svg.find("RGroup") != std::string::npos);
                const auto* mat = ec.coordManager().getMatrix(0);
                check(mat != nullptr);
                check(mat->colCount == 3);
                check(mat->rowCount == 2);
                check(mat->getCellRect(gChart::Option("C2"), gChart::Option("R1")).has_value());
            }
        }

        it("should support ECharts 6.1.0 axisBreak, timeline, toolbox, brush, axisPointer, aria/decal, thumbnail, rich text, and labelLayout") {
            // 1. AxisBreak + aria + decal + rich title + labelLayout
            {
                gChart::ECharts ec(640, 400);
                std::string err;
                check(ec.setOptionJson(R"({
                    "aria": { "enabled": true, "decal": { "show": true } },
                    "title": {
                        "text": "{badge|LIVE} Revenue",
                        "textStyle": {
                            "rich": {
                                "badge": { "color": "#ffffff", "backgroundColor": "#ef4444", "borderRadius": 4, "padding": [2, 6], "fontSize": 12 }
                            }
                        }
                    },
                    "axisPointer": { "show": true, "type": "cross" },
                    "thumbnail": { "show": true },
                    "xAxis": { "type": "category", "data": ["A", "B", "C"] },
                    "yAxis": { "type": "value", "breaks": [{ "start": 100, "end": 900, "gap": "8%" }] },
                    "series": [{
                        "name": "Sales",
                        "type": "bar",
                        "label": { "show": true },
                        "labelLayout": { "hideOverlap": true },
                        "data": [50, 80, 1000]
                    }]
                })", err));
                check(err.empty());

                // Verify axisBreak compresses [100, 900] range
                auto cart = ec.coordManager().getCartesian(0, 0);
                check(!cart.has_value()); // not prepared yet
                const std::string aria = ec.ariaLabel();
                check(aria.find("Sales") != std::string::npos);
                cart = ec.coordManager().getCartesian(0, 0);
                check(cart.has_value());
                check(cart->yAxis->scale()->hasBreaks());
                const float y50 = cart->yAxis->dataToCoord(50.0);
                const float y100 = cart->yAxis->dataToCoord(100.0);
                const float y900 = cart->yAxis->dataToCoord(900.0);
                const float y1000 = cart->yAxis->dataToCoord(1000.0);
                // Gap between 100 and 900 should be compressed smaller than normal linear proportion
                check(std::abs(y900 - y100) < std::abs(y1000 - y50) * 0.35f);

                const std::string svg = ec.toSvg();
                check(svg.find("LIVE") != std::string::npos);
                check(svg.find("Revenue") != std::string::npos);
            }

            // 2. Timeline baseOption + options[] + autoPlay + toolbox magicType/restore + brush
            {
                gChart::ECharts ec(640, 420);
                std::string err;
                check(ec.setOptionJson(R"({
                    "baseOption": {
                        "timeline": { "data": ["2023", "2024", "2025"], "autoPlay": true, "playInterval": 500 },
                        "toolbox": { "show": true, "feature": { "magicType": { "type": ["line", "bar", "stack"] }, "dataView": { "show": true }, "restore": { "show": true }, "saveAsImage": { "show": true } } },
                        "xAxis": { "type": "category", "data": ["Q1", "Q2"] },
                        "yAxis": { "type": "value" },
                        "series": [{ "name": "Rev", "type": "bar" }]
                    },
                    "options": [
                        { "title": { "text": "Year 2023" }, "series": [{ "data": [10, 20] }] },
                        { "title": { "text": "Year 2024" }, "series": [{ "data": [30, 40] }] },
                        { "title": { "text": "Year 2025" }, "series": [{ "data": [50, 60] }] }
                    ]
                })", err));
                check(err.empty());
                check(ec.timelineIndex() == 0);
                check(ec.toSvg().find("Year 2023") != std::string::npos);

                // Advance timeline via autoPlay
                ec.update(550.0f);
                check(ec.timelineIndex() == 1);
                check(ec.toSvg().find("Year 2024") != std::string::npos);

                // Dispatch brush + magicType + restore actions
                ec.dispatchAction({{"type", "brush"}, {"areas", gChart::Option::array({{{"brushType", "rect"}, {"range", {{100, 240}, {80, 200}}}}})}});
                check(ec.globalModel().brushAreas().size() == 1);

                ec.dispatchAction({{"type", "magicType"}, {"currentType", "line"}});
                check(ec.globalModel().magicTypeOverride() == "line");
                check(ec.toSvg().find("<path") != std::string::npos);

                ec.dispatchAction({{"type", "restore"}});
                check(ec.globalModel().magicTypeOverride().empty());
                check(ec.globalModel().brushAreas().empty());
            }
        }

        it("should support deep parity: 2D dataset compound transforms, axis features, multi-series axis tooltip, polar line, matrix pie, geo roam, brush drag, and universalTransition") {
            // 1. 2D array dataset + compound filter (and/or/not) + sort + auto column encoding
            {
                gChart::ECharts ec(600, 360);
                std::string err;
                check(ec.setOptionJson(R"({
                    "dataset": [
                        {
                            "source": [
                                ["product", "year", "sales"],
                                ["Matcha", 2024, 43],
                                ["Milk", 2025, 86],
                                ["Cheese", 2025, 72],
                                ["Walnut", 2023, 55]
                            ]
                        },
                        {
                            "fromDatasetIndex": 0,
                            "transform": [
                                { "type": "filter", "config": { "and": [{ "dimension": "year", "gte": 2024 }, { "dimension": "sales", "gt": 50 }] } },
                                { "type": "sort", "config": { "dimension": "sales", "order": "desc" } }
                            ]
                        }
                    ],
                    "xAxis": { "type": "category", "axisLabel": { "rotate": 30, "formatter": "{value}!" }, "splitArea": { "show": true }, "minorTick": { "show": true } },
                    "yAxis": { "type": "value", "axisLabel": { "formatter": "{value}k" }, "splitArea": { "show": true }, "minorSplitLine": { "show": true } },
                    "tooltip": { "trigger": "axis" },
                    "legend": { "show": true, "icon": "circle", "selectedMode": "single" },
                    "graphic": [{
                        "type": "group", "left": 20, "top": 20,
                        "children": [
                            { "type": "polygon", "shape": { "points": [[0,0],[20,0],[10,16]] }, "style": { "fill": "#3b82f6" } },
                            { "type": "path", "shape": { "d": "M 0 0 L 12 12" }, "style": { "stroke": "#10b981", "lineWidth": 2 } }
                        ]
                    }],
                    "series": [
                        { "name": "Sales", "type": "bar", "datasetIndex": 1, "encode": { "x": "product", "y": "sales" } }
                    ]
                })", err));
                check(err.empty());
                const std::string svg = ec.toSvg();
                check(ec.globalModel().series()[0]->data().count() == 2); // Milk(86), Cheese(72)
                check(ec.globalModel().series()[0]->data().item(0).name == "Milk");
                check(svg.find("Milk!") != std::string::npos);
                check(svg.find("k</text>") != std::string::npos);

                // Hover a bar -> multi-series axis tooltip renders header + series row
                const auto& dl = ec.zrenderStorage().getDisplayList();
                bool hovered = false;
                for (const auto* el : dl) {
                    if (el && el->ecData.hasDatum && el->ecData.dataName == "Milk") {
                        const auto br = el->getWorldTransform().transformRect(el->getBoundingRect());
                        hovered = ec.handlePointerMove(br.cx(), br.cy());
                        break;
                    }
                }
                check(hovered);
                check(ec.toSvg().find("Sales: 86") != std::string::npos);
            }

            // 2. Polar line + connectNulls + endLabel + Pie inside Matrix cell
            {
                gChart::ECharts ec(600, 400);
                std::string err;
                check(ec.setOptionJson(R"({
                    "polar": {},
                    "angleAxis": { "type": "value", "min": 0, "max": 360 },
                    "radiusAxis": { "min": 0, "max": 10 },
                    "series": [{ "name": "Spiral", "type": "line", "coordinateSystem": "polar", "data": [[1,0],[4,90],[7,180],[9,270]] }]
                })", err));
                check(err.empty());
                check(ec.toSvg().find("<path") != std::string::npos);

                check(ec.setOptionJson(R"({
                    "matrix": { "x": { "data": ["A", "B"] }, "y": { "data": ["R1"] } },
                    "series": [{
                        "type": "pie", "coordinateSystem": "matrix", "center": ["A", "R1"],
                        "padAngle": 4, "roseType": "radius",
                        "label": { "formatter": "{b}: {d}%" },
                        "data": [{ "name": "X", "value": 30 }, { "name": "Y", "value": 70 }]
                    }]
                })", err, true));
                check(err.empty());
                const std::string svg = ec.toSvg();
                check(svg.find("X: 30%") != std::string::npos);
            }

            // 3. Interactive Geo Roam (wheel zoom + drag pan + restore) & Brush drag & universalTransition
            {
                gChart::ECharts ec(600, 400);
                std::string err;
                check(ec.setOptionJson(R"({
                    "series": [{
                        "type": "map", "roam": true,
                        "data": [{ "name": "R1", "value": 50, "geometry": "{\"type\":\"Polygon\",\"coordinates\":[[[0,0],[10,0],[10,10],[0,10],[0,0]]]}" }]
                    }]
                })", err));
                check(err.empty());
                (void)ec.toSvg();
                check(ec.handleWheel(300.0f, 200.0f, -120.0f));
                check(ec.globalModel().roamState().zoom > 1.05f);
                check(ec.handlePointerDown(300.0f, 200.0f));
                check(ec.handlePointerMove(340.0f, 225.0f));
                check(ec.handlePointerUp(340.0f, 225.0f));
                check(std::abs(ec.globalModel().roamState().panX - 40.0f) < 1e-3f);
                ec.dispatchAction({{"type", "restore"}});
                check(std::abs(ec.globalModel().roamState().zoom - 1.0f) < 1e-3f);

                // Interactive brush drag inside cartesian grid + universalTransition morph
                gChart::RenderOptions ro;
                ro.animate = true;
                ro.animationDurationMs = 400.0f;
                ec.setRenderOptions(ro);
                check(ec.setOptionJson(R"({
                    "brush": { "toolbox": ["rect"] },
                    "xAxis": { "type": "category", "data": ["A", "B"] },
                    "yAxis": { "type": "value" },
                    "series": [{ "type": "bar", "universalTransition": true, "data": [20, 60] }]
                })", err, true));
                ec.finishAnimation();
                (void)ec.toSvg();
                check(ec.handlePointerDown(120.0f, 100.0f));
                check(ec.handlePointerMove(260.0f, 220.0f));
                check(ec.handlePointerUp(260.0f, 220.0f));
                check(ec.globalModel().brushAreas().size() == 1);

                // Trigger universalTransition update
                check(ec.setOptionJson(R"({ "series": [{ "type": "bar", "universalTransition": true, "data": [80, 30] }] })", err, false));
                check(ec.needsFrameUpdate());
                ec.update(200.0f);
                check(ec.toSvg().find("<svg") == 0);
                ec.update(300.0f);
                check(!ec.needsFrameUpdate());
            }
        }

        it("should support SVG gradient defs, rounded donut corners, dashed lines, convertToPixel/FromPixel, multi-chart connect, alignTicks, markLine median/coord, and vertical dataZoom") {
            // 1. SVG <defs><linearGradient>, rounded Sector cornerRadius, dashed line, markLine median/category/coord, alignTicks, vertical dataZoom
            {
                gChart::ECharts ec(640, 420);
                std::string err;
                check(ec.setOptionJson(R"({
                    "xAxis": { "type": "category", "data": ["Mon", "Tue", "Wed", "Thu"] },
                    "yAxis": [
                        { "type": "value", "min": 0, "max": 100 },
                        { "type": "value", "alignTicks": true }
                    ],
                    "dataZoom": [{ "type": "slider", "orient": "vertical", "yAxisIndex": 0, "start": 0, "end": 100 }],
                    "graphic": [{
                        "type": "rect", "left": 10, "top": 10,
                        "shape": { "width": 40, "height": 14 },
                        "style": {
                            "fill": {
                                "type": "linear", "x": 0, "y": 0, "x2": 1, "y2": 0,
                                "colorStops": [{ "offset": 0, "color": "#3b82f6" }, { "offset": 1, "color": "#10b981" }]
                            }
                        }
                    }],
                    "series": [
                        {
                            "name": "Temp", "type": "line", "yAxisIndex": 0,
                            "lineStyle": { "type": "dashed", "width": 2 },
                            "areaStyle": { "origin": "start", "opacity": 0.2 },
                            "markLine": {
                                "data": [
                                    { "type": "median", "name": "Med" },
                                    { "xAxis": "Wed" },
                                    [{ "coord": ["Mon", 20] }, { "coord": ["Thu", 80] }]
                                ]
                            },
                            "data": [20, 40, 60, 80]
                        },
                        { "name": "Volume", "type": "bar", "yAxisIndex": 1, "data": [5, 18, 27, 42] }
                    ]
                })", err));
                check(err.empty());
                const std::string svg = ec.toSvg();
                check(svg.find("<defs>") != std::string::npos);
                check(svg.find("<linearGradient") != std::string::npos);
                check(svg.find("stroke-dasharray=\"6,4\"") != std::string::npos);
                check(svg.find("Med: 50") != std::string::npos);

                // alignTicks: both Y axes have identical tick count
                check(ec.coordManager().yAxes().size() == 2);
                check(ec.coordManager().yAxes()[0]->scale()->getTicks().size() ==
                      ec.coordManager().yAxes()[1]->scale()->getTicks().size());

                // convertToPixel / convertFromPixel round-trip
                auto px = ec.convertToPixel({{"seriesIndex", 0}}, gChart::Option::array({"Tue", 40}));
                check(px.has_value());
                auto back = ec.convertFromPixel({{"seriesIndex", 0}}, *px);
                check(back.has_value() && back->is_array() && back->size() == 2);
                check(std::abs((*back)[1].get<double>() - 40.0) < 0.5);
            }

            // 2. Rounded Sector cornerRadius produces Q curves
            {
                gChart::ECharts ec(400, 400);
                std::string err;
                check(ec.setOptionJson(R"({
                    "series": [{
                        "type": "pie", "radius": ["45%", "75%"],
                        "itemStyle": { "borderRadius": 8 },
                        "data": [{ "name": "A", "value": 40 }, { "name": "B", "value": 60 }]
                    }]
                })", err));
                check(err.empty());
                check(ec.toSvg().find(" Q ") != std::string::npos);
            }

            // 3. Multi-chart connect() + highlight/downplay/showTip/hideTip + legendAllSelect/InverseSelect
            {
                gChart::ECharts c1(400, 300), c2(400, 300);
                const char* opt = R"({
                    "legend": { "show": true },
                    "xAxis": { "type": "category", "data": ["A", "B"] },
                    "yAxis": { "type": "value" },
                    "series": [
                        { "name": "S1", "type": "bar", "data": [10, 20] },
                        { "name": "S2", "type": "bar", "data": [15, 25] }
                    ]
                })";
                std::string err;
                check(c1.setOptionJson(opt, err) && c2.setOptionJson(opt, err));
                gChart::connect({&c1, &c2});

                c1.dispatchAction({{"type", "legendUnSelect"}, {"name", "S1"}});
                check(!c1.globalModel().isLegendSelected("S1"));
                check(!c2.globalModel().isLegendSelected("S1"));

                c1.dispatchAction({{"type", "highlight"}, {"seriesIndex", 1}, {"dataIndex", 0}});
                check(c1.hovered().has_value() && c2.hovered().has_value());
                c1.dispatchAction({{"type", "downplay"}});
                check(!c1.hovered().has_value() && !c2.hovered().has_value());

                c1.dispatchAction({{"type", "legendInverseSelect"}});
                check(c1.globalModel().isLegendSelected("S1"));
                check(!c1.globalModel().isLegendSelected("S2"));
                c1.dispatchAction({{"type", "legendAllSelect"}});
                check(c1.globalModel().isLegendSelected("S1") && c1.globalModel().isLegendSelected("S2"));
                gChart::disconnect(c1.connectGroup());
            }
        }

        it("should support responsive media queries, dashed polylines on gCanvas/gUIkits, scrollable legend pagination, visualMap outOfRange, and vertical sankey") {
            // 1. Responsive media queries reacting to resize()
            {
                gChart::ECharts ec(900, 500);
                std::string err;
                check(ec.setOptionJson(R"({
                    "baseOption": {
                        "title": { "text": "Desktop View" },
                        "xAxis": { "type": "category", "data": ["A", "B"] },
                        "yAxis": { "type": "value" },
                        "series": [{ "type": "line", "lineStyle": { "type": "dashed" }, "data": [10, 40] }]
                    },
                    "media": [
                        { "query": { "maxWidth": 480 }, "option": { "title": { "text": "Compact Mobile" } } },
                        { "option": { "title": { "text": "Wide Desktop" } } }
                    ]
                })", err));
                check(err.empty());
                check(ec.toSvg().find("Wide Desktop") != std::string::npos);

                // Verify dashed polyline emits multiple dash strokes on gCanvas & gUIkits
                RecordingGCanvasContext gc;
                ec.paint(gc);
                check(gc.paths > 0);
                gUIkits::RenderCommandList cmds(gUIkits::graphics::RendererCapabilities{});
                ec.paint(cmds);
                check(hasDrawCommand(cmds));

                ec.resize(360.0f, 300.0f);
                check(ec.toSvg().find("Compact Mobile") != std::string::npos);
            }

            // 2. Scrollable legend pagination + formatter
            {
                gChart::ECharts ec(320, 260);
                std::string err;
                check(ec.setOptionJson(R"({
                    "legend": { "show": true, "type": "scroll", "formatter": "[{name}]" },
                    "xAxis": { "type": "category", "data": ["Q1"] },
                    "yAxis": { "type": "value" },
                    "series": [
                        { "name": "AlphaSeries", "type": "bar", "data": [10] },
                        { "name": "BetaSeries", "type": "bar", "data": [20] },
                        { "name": "GammaSeries", "type": "bar", "data": [30] },
                        { "name": "DeltaSeries", "type": "bar", "data": [40] },
                        { "name": "EpsilonSeries", "type": "bar", "data": [50] }
                    ]
                })", err));
                check(err.empty());
                const std::string p1 = ec.toSvg();
                check(p1.find("[AlphaSeries]") != std::string::npos);
                check(p1.find("1/") != std::string::npos);

                ec.dispatchAction({{"type", "legendScroll"}, {"scrollDataIndex", 1}});
                check(ec.toSvg().find("2/") != std::string::npos);
            }

            // 3. VisualMap outOfRange + seriesIndex[] + vertical Sankey
            {
                gChart::ECharts ec(600, 400);
                std::string err;
                check(ec.setOptionJson(R"({
                    "visualMap": {
                        "min": 10, "max": 50,
                        "seriesIndex": [0],
                        "inRange": { "color": ["#22c55e", "#ef4444"] },
                        "outOfRange": { "color": "#999999" }
                    },
                    "xAxis": { "type": "category", "data": ["Low", "Mid", "High"] },
                    "yAxis": { "type": "value" },
                    "series": [{ "type": "bar", "data": [5, 30, 80] }]
                })", err));
                check(err.empty());
                (void)ec.toSvg();
                const auto& items = ec.globalModel().series()[0]->data().items();
                check(items[0].visualColor.has_value());
                check(std::abs(items[0].visualColor->r - items[0].visualColor->g) < 0.02f); // #999999 gray outOfRange

                check(ec.setOptionJson(R"({
                    "series": [{
                        "type": "sankey", "orient": "vertical",
                        "lineStyle": { "color": "gradient", "opacity": 0.4 },
                        "data": [{ "name": "Top" }, { "name": "MidA" }, { "name": "MidB" }, { "name": "Bot" }],
                        "links": [
                            { "source": "Top", "target": "MidA", "value": 10 },
                            { "source": "Top", "target": "MidB", "value": 8 },
                            { "source": "MidA", "target": "Bot", "value": 10 },
                            { "source": "MidB", "target": "Bot", "value": 8 }
                        ]
                    }]
                })", err, true));
                check(err.empty());
                check(ec.toSvg().find("Top") != std::string::npos);
            }
        }

        it("should support ISO-8601 TimeScale data, bounded gCanvas gradients, barGap/barMinHeight, multi-zone gauge, and rotated sunburst labels") {
            // 1. ISO-8601 dates on xAxis: { type: "time" }
            {
                gChart::ECharts ec(640, 360);
                std::string err;
                check(ec.setOptionJson(R"({
                    "xAxis": { "type": "time" },
                    "yAxis": { "type": "value" },
                    "series": [{
                        "type": "line",
                        "data": [["2025-01-01", 12], ["2025-02-15", 38], ["2025-04-01", 29]]
                    }]
                })", err));
                check(err.empty());
                const std::string svg = ec.toSvg();
                check(svg.find("2025") != std::string::npos || svg.find("01-") != std::string::npos ||
                      svg.find("02-") != std::string::npos || svg.find("03-") != std::string::npos);
                check(ec.globalModel().series()[0]->data().item(0).values[0] > 1.7e12);
            }

            // 2. barGap, barCategoryGap, barMinHeight, backgroundStyle, and bounded gradient on gCanvas
            {
                gChart::ECharts ec(600, 360);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "xAxis": { "type": "category", "data": ["Tiny", "Huge"] },
                    "yAxis": { "type": "value" },
                    "series": [{
                        "type": "bar",
                        "barGap": "0%",
                        "barCategoryGap": "40%",
                        "barMinHeight": 12,
                        "showBackground": true,
                        "backgroundStyle": { "color": "rgba(180,180,180,0.2)", "borderRadius": 4 },
                        "itemStyle": {
                            "color": {
                                "type": "linear", "x": 0, "y": 0, "x2": 0, "y2": 1,
                                "colorStops": [{ "offset": 0, "color": "#60a5fa" }, { "offset": 1, "color": "#2563eb" }]
                            }
                        },
                        "data": [0.1, 1000]
                    }]
                })json", err));
                check(err.empty());
                RecordingGCanvasContext gc;
                ec.paint(gc);
                check(gc.draws + gc.paths > 0);
                // Verify tiny bar respects barMinHeight >= 12px
                bool foundTiny = false;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->ecData.hasDatum && el->ecData.dataName == "Tiny") {
                        check(el->getBoundingRect().height >= 11.9f);
                        foundTiny = true;
                    }
                }
                check(foundTiny);
            }

            // 3. Multi-zone gauge (axisLine.lineStyle.color segments + sub-ticks) & radial sunburst labels
            {
                gChart::ECharts ec(480, 420);
                std::string err;
                check(ec.setOptionJson(R"({
                    "series": [{
                        "type": "gauge",
                        "axisLine": {
                            "lineStyle": {
                                "width": 16,
                                "color": [[0.3, "#67e0e3"], [0.7, "#37a2da"], [1, "#fd666d"]]
                            }
                        },
                        "axisTick": { "show": true, "splitNumber": 4 },
                        "data": [{ "name": "Speed", "value": 64 }]
                    }]
                })", err));
                check(err.empty());
                const std::string gsvg = ec.toSvg();
                check(gsvg.find("#67e0e3") != std::string::npos);
                check(gsvg.find("#37a2da") != std::string::npos);
                check(gsvg.find("#fd666d") != std::string::npos);

                check(ec.setOptionJson(R"({
                    "series": [{
                        "type": "sunburst",
                        "label": { "rotate": "radial" },
                        "data": [{ "name": "Root", "children": [{ "name": "Alpha", "value": 30 }, { "name": "Beta", "value": 70 }] }]
                    }]
                })", err, true));
                check(err.empty());
                check(ec.toSvg().find("transform=\"matrix(") != std::string::npos);
            }
        }

        it("should support axis-trigger grid whitespace hover snapping, directed curved graph with categories, stacked polar bars, treemap breadcrumb, and drop shadows") {
            // 1. Axis-trigger grid hover snapping over empty space + SVG <feDropShadow>
            {
                gChart::ECharts ec(600, 360);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "tooltip": { "trigger": "axis" },
                    "xAxis": { "type": "category", "data": ["Jan", "Feb", "Mar"] },
                    "yAxis": { "type": "value", "min": 0, "max": 100 },
                    "series": [
                        {
                            "name": "Alpha", "type": "bar",
                            "itemStyle": { "shadowBlur": 6, "shadowOffsetY": 2, "shadowColor": "rgba(0,0,0,0.3)" },
                            "data": [20, 30, 40]
                        },
                        { "name": "Beta", "type": "line", "data": [15, 25, 35] }
                    ]
                })json", err));
                check(err.empty());
                (void)ec.toSvg();
                const auto& grid = ec.coordManager().grids()[0].rect;
                // Move pointer into empty top region of the grid (above all bars)
                check(ec.handlePointerMove(grid.cx(), grid.y + 8.0f));
                check(ec.hovered().has_value());
                check(ec.hovered()->name == "Feb");
                const std::string svg = ec.toSvg();
                check(svg.find("Alpha: 30") != std::string::npos);
                check(svg.find("Beta: 25") != std::string::npos);
                check(svg.find("<feDropShadow") != std::string::npos);
            }

            // 2. Directed & curved graph with edgeSymbol arrows, edgeLabel, and categories in legend
            {
                gChart::ECharts ec(540, 380);
                std::string err;
                check(ec.setOptionJson(R"({
                    "legend": { "show": true },
                    "series": [{
                        "type": "graph",
                        "layout": "circular",
                        "edgeSymbol": ["none", "arrow"],
                        "edgeLabel": { "show": true },
                        "lineStyle": { "curveness": 0.2 },
                        "categories": [
                            { "name": "Frontend", "itemStyle": { "color": "#3b82f6" } },
                            { "name": "Backend", "itemStyle": { "color": "#10b981" } }
                        ],
                        "data": [
                            { "name": "UI", "category": 0 },
                            { "name": "API", "category": 1 },
                            { "name": "DB", "category": 1 }
                        ],
                        "links": [
                            { "source": "UI", "target": "API", "name": "HTTPS", "value": 10 },
                            { "source": "API", "target": "DB", "name": "SQL", "value": 8 }
                        ]
                    }]
                })", err));
                check(err.empty());
                const std::string svg = ec.toSvg();
                check(svg.find("Frontend") != std::string::npos);
                check(svg.find("Backend") != std::string::npos);
                check(svg.find("HTTPS") != std::string::npos);
                check(svg.find(" C ") != std::string::npos); // curved Bezier edge
            }

            // 3. Stacked polar bars with roundCap + treemap breadcrumb
            {
                gChart::ECharts ec(480, 420);
                std::string err;
                check(ec.setOptionJson(R"({
                    "polar": {},
                    "angleAxis": { "type": "value", "max": 100 },
                    "radiusAxis": { "type": "category", "data": ["A", "B"] },
                    "series": [
                        { "name": "P1", "type": "bar", "coordinateSystem": "polar", "stack": "s", "roundCap": true, "data": [30, 40] },
                        { "name": "P2", "type": "bar", "coordinateSystem": "polar", "stack": "s", "roundCap": true, "data": [25, 35] }
                    ]
                })", err));
                check(err.empty());
                check(ec.toSvg().find(" Q ") != std::string::npos); // roundCap rounded sector

                check(ec.setOptionJson(R"({
                    "series": [{
                        "name": "Disk Usage",
                        "type": "treemap",
                        "breadcrumb": { "show": true },
                        "data": [{ "name": "Apps", "value": 60 }, { "name": "Media", "value": 40 }]
                    }]
                })", err, true));
                check(err.empty());
                check(ec.toSvg().find("Disk Usage") != std::string::npos);
            }

            // 5. Treemap drill-down & breadcrumb navigation
            {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "series": [{
                        "name": "Codebase",
                        "type": "treemap",
                        "breadcrumb": { "show": true },
                        "data": [
                            {
                                "name": "Frontend",
                                "value": 60,
                                "children": [
                                    { "name": "ReactUI", "value": 35 },
                                    { "name": "Styles", "value": 25 }
                                ]
                            },
                            { "name": "Backend", "value": 40 }
                        ]
                    }]
                })json", err));
                check(err.empty());
                const std::string rootSvg = ec.toSvg();
                check(rootSvg.find("Backend") != std::string::npos);

                // Drill into Frontend via action
                ec.dispatchAction(gChart::Option{{"type", "treemapRootToNode"}, {"targetNodeId", "Frontend"}});
                const std::string subSvg = ec.toSvg();
                check(subSvg.find("ReactUI") != std::string::npos);
                check(subSvg.find("Backend") == std::string::npos); // sibling hidden when drilled in
                check(subSvg.find("&gt;") != std::string::npos || subSvg.find(">") != std::string::npos);

                // Click the root ("Codebase") breadcrumb pill to navigate back
                float bcX = -1.0f, bcY = -1.0f;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->ecData.isTreemapBreadcrumb && el->ecData.dataId.empty()) {
                        const auto br = el->getBoundingRect();
                        bcX = br.cx(); bcY = br.cy();
                        break;
                    }
                }
                check(bcX > 0.0f);
                check(ec.handlePointerUp(bcX, bcY));
                check(ec.toSvg().find("Backend") != std::string::npos);
            }

            // 6. Tree interactive node expand/collapse
            {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "series": [{
                        "type": "tree",
                        "expandAndCollapse": true,
                        "data": [{
                            "name": "Root",
                            "children": [{
                                "name": "BranchA",
                                "children": [
                                    { "name": "Leaf1" },
                                    { "name": "Leaf2" }
                                ]
                            }]
                        }]
                    }]
                })json", err));
                check(err.empty());
                check(ec.toSvg().find("Leaf1") != std::string::npos);

                float bx = -1.0f, by = -1.0f;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->ecData.isTreeCollapsible && el->ecData.dataId == "BranchA") {
                        const auto br = el->getBoundingRect();
                        bx = br.cx(); by = br.cy();
                        break;
                    }
                }
                check(bx > 0.0f);
                // Click BranchA -> collapses its children
                check(ec.handlePointerUp(bx, by));
                check(ec.toSvg().find("Leaf1") == std::string::npos);
                // Re-query BranchA position after collapsed tree re-layout, then click again -> expands back
                bx = -1.0f; by = -1.0f;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->ecData.isTreeCollapsible && el->ecData.dataId == "BranchA") {
                        const auto br = el->getBoundingRect();
                        bx = br.cx(); by = br.cy();
                        break;
                    }
                }
                check(bx > 0.0f);
                check(ec.handlePointerUp(bx, by));
                check(ec.toSvg().find("Leaf1") != std::string::npos);
            }

            // 7. Interactive VisualMap (piecewise click filter & continuous calculable handle drag)
            {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "xAxis": { "type": "category", "data": ["A", "B"] },
                    "yAxis": { "type": "value" },
                    "visualMap": {
                        "type": "piecewise",
                        "pieces": [
                            { "min": 0, "max": 50, "label": "Low", "color": "#5470c6" },
                            { "min": 51, "max": 100, "label": "High", "color": "#ee6666" }
                        ]
                    },
                    "series": [{ "type": "bar", "data": [20, 80] }]
                })json", err));
                check(err.empty());
                (void)ec.toSvg();
                float px = -1.0f, py = -1.0f;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->ecData.isVisualMapPiece && el->ecData.dataIndex == 0) {
                        const auto br = el->getBoundingRect();
                        px = br.cx(); py = br.cy();
                        break;
                    }
                }
                check(px > 0.0f);
                check(ec.handlePointerUp(px, py));
                (void)ec.toSvg();
                check(ec.globalModel().series()[0]->data().item(0).filteredOut);
                check(!ec.globalModel().series()[0]->data().item(1).filteredOut);

                // Continuous calculable drag
                check(ec.setOptionJson(R"json({
                    "xAxis": { "type": "category", "data": ["A", "B", "C"] },
                    "yAxis": { "type": "value" },
                    "visualMap": {
                        "type": "continuous",
                        "min": 0,
                        "max": 100,
                        "calculable": true
                    },
                    "series": [{ "type": "scatter", "data": [[0, 10], [1, 50], [2, 90]] }]
                })json", err, true));
                check(err.empty());
                (void)ec.toSvg();
                float hx = -1.0f, hy = -1.0f;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->ecData.isVisualMapHandle && el->ecData.visualMapHandleKind == 1) {
                        const auto br = el->getBoundingRect();
                        hx = br.cx(); hy = br.cy();
                        break;
                    }
                }
                check(hx > 0.0f);
                check(ec.handlePointerDown(hx, hy));
                check(ec.handlePointerMove(hx, hy - 44.0f)); // drag min handle upward ~40%
                check(ec.handlePointerUp(hx, hy - 44.0f));
                (void)ec.toSvg();
                check(ec.globalModel().visualMapStates()[0].rangeMin > 25.0);
                check(ec.globalModel().series()[0]->data().item(0).filteredOut);
                check(!ec.globalModel().series()[0]->data().item(2).filteredOut);
            }

            // 8. Vertical DataZoom drag
            {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "xAxis": { "type": "category", "data": ["A", "B", "C"] },
                    "yAxis": { "type": "value" },
                    "dataZoom": [{ "type": "slider", "orient": "vertical", "start": 10, "end": 90 }],
                    "series": [{ "type": "bar", "data": [10, 50, 90] }]
                })json", err));
                check(err.empty());
                (void)ec.toSvg();
                float hx = -1.0f, hy = -1.0f;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->ecData.isDataZoomHandle && el->ecData.isDataZoomVertical &&
                        el->ecData.dataZoomHandleKind == 2) {
                        const auto br = el->getBoundingRect();
                        hx = br.cx(); hy = br.cy();
                        break;
                    }
                }
                check(hx > 0.0f);
                const double beforeEnd = ec.globalModel().zoomWindows()[0].end;
                check(ec.handlePointerDown(hx, hy));
                check(ec.handlePointerMove(hx, hy + 50.0f)); // drag top handle down -> reduces end%
                check(ec.handlePointerUp(hx, hy + 50.0f));
                check(ec.globalModel().zoomWindows()[0].end < beforeEnd - 5.0);
            }

            // 9. Pie avoidLabelOverlap & selectedMode exploded slices
            {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "series": [{
                        "type": "pie",
                        "radius": "55%",
                        "avoidLabelOverlap": true,
                        "selectedMode": "single",
                        "selectedOffset": 16,
                        "data": [
                            { "name": "S1", "value": 2 },
                            { "name": "S2", "value": 2 },
                            { "name": "S3", "value": 2 },
                            { "name": "S4", "value": 2 },
                            { "name": "Big", "value": 92 }
                        ]
                    }]
                })json", err));
                check(err.empty());
                (void)ec.toSvg();

                std::vector<float> rightYs;
                float s1cx0 = 0.0f, s1cy0 = 0.0f;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (!el) continue;
                    if (el->type() == gChart::zr::ElementType::Text) {
                        const auto& t = static_cast<const gChart::zr::Text&>(*el);
                        if (t.text == "S1" || t.text == "S2" || t.text == "S3" || t.text == "S4") {
                            rightYs.push_back(t.ty);
                        }
                    } else if (el->type() == gChart::zr::ElementType::Sector && el->ecData.dataName == "Big") {
                        const auto& s = static_cast<const gChart::zr::Sector&>(*el);
                        s1cx0 = s.cx; s1cy0 = s.cy;
                    }
                }
                check(rightYs.size() == 4);
                std::sort(rightYs.begin(), rightYs.end());
                for (std::size_t i = 1; i < rightYs.size(); ++i) {
                    check(rightYs[i] - rightYs[i - 1] >= 12.0f);
                }

                // Trigger pieToggleSelect on "Big" -> exploded offset ~16px
                ec.dispatchAction(gChart::Option{{"type", "pieToggleSelect"}, {"seriesIndex", 0}, {"name", "Big"}});
                (void)ec.toSvg();
                float s1cx1 = 0.0f, s1cy1 = 0.0f;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Sector && el->ecData.dataName == "Big") {
                        const auto& s = static_cast<const gChart::zr::Sector&>(*el);
                        s1cx1 = s.cx; s1cy1 = s.cy;
                    }
                }
                const float dist = std::hypot(s1cx1 - s1cx0, s1cy1 - s1cy0);
                check(dist > 14.0f && dist < 18.0f);
            }

            // 10. Bar realtimeSort (Bar Race) & horizontal bar label.position
            {
                gChart::ECharts ec(520.0f, 340.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "xAxis": { "type": "value" },
                    "yAxis": { "type": "category", "inverse": true, "data": ["Alpha", "Beta", "Gamma"] },
                    "series": [{
                        "type": "bar",
                        "realtimeSort": true,
                        "label": { "show": true, "position": "right" },
                        "data": [20, 90, 55]
                    }]
                })json", err));
                check(err.empty());
                const std::string svg = ec.toSvg();
                const auto cart = ec.coordManager().getCartesian(0, 0);
                check(cart.has_value() && cart->yAxis != nullptr);
                const auto* ord = static_cast<const gChart::OrdinalScale*>(cart->yAxis->scale());
                check(ord->meta().size() == 3);
                check(ord->meta().categories()[0] == "Beta");
                check(ord->meta().categories()[1] == "Gamma");
                check(ord->meta().categories()[2] == "Alpha");
                check(svg.find(">90<") != std::string::npos);
            }

            // 11. Stacked step="middle" area line
            {
                gChart::ECharts ec(520.0f, 340.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "xAxis": { "type": "category", "data": ["A", "B", "C"] },
                    "yAxis": { "type": "value" },
                    "series": [
                        { "name": "L1", "type": "line", "stack": "s", "step": "middle", "areaStyle": {}, "data": [10, 30, 20] },
                        { "name": "L2", "type": "line", "stack": "s", "step": "middle", "areaStyle": {}, "data": [15, 25, 10] }
                    ]
                })json", err));
                check(err.empty());
                (void)ec.toSvg();
                int steppedLines = 0, steppedAreas = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (!el) continue;
                    if (el->type() == gChart::zr::ElementType::Polyline &&
                        static_cast<const gChart::zr::Polyline*>(el)->points.size() == 7) {
                        ++steppedLines;
                    }
                    if (el->type() == gChart::zr::ElementType::Polygon &&
                        static_cast<const gChart::zr::Polygon*>(el)->points.size() == 14) {
                        ++steppedAreas;
                    }
                }
                check(steppedLines == 2);
                check(steppedAreas == 2);
            }

            // 12. Sunburst click drill-down & center go-up
            {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "series": [{
                        "type": "sunburst",
                        "data": [
                            {
                                "name": "Drink",
                                "children": [
                                    { "name": "Coffee", "value": 40 },
                                    { "name": "Tea", "value": 30 }
                                ]
                            },
                            { "name": "Food", "value": 30 }
                        ]
                    }]
                })json", err));
                check(err.empty());
                check(ec.toSvg().find("Food") != std::string::npos);

                // Drill into Drink
                ec.dispatchAction(gChart::Option{{"type", "sunburstRootToNode"}, {"targetNodeId", "Drink"}});
                const std::string subSvg = ec.toSvg();
                check(subSvg.find("Coffee") != std::string::npos);
                check(subSvg.find("Food") == std::string::npos);

                // Click center go-up button
                float backX = -1.0f, backY = -1.0f;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->ecData.isSunburstBack) {
                        const auto br = el->getBoundingRect();
                        backX = br.cx(); backY = br.cy();
                        break;
                    }
                }
                check(backX > 0.0f);
                check(ec.handlePointerUp(backX, backY));
                check(ec.toSvg().find("Food") != std::string::npos);
            }

            // 13. Radar axisName.formatter & per-indicator color + markArea category string & label
            {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "radar": {
                        "axisName": { "formatter": "[{value}]" },
                        "indicator": [
                            { "name": "Speed", "max": 100, "color": "#ff0000" },
                            { "name": "Power", "max": 100 },
                            { "name": "Range", "max": 100 }
                        ]
                    },
                    "series": [{ "type": "radar", "data": [{ "name": "A", "value": [80, 70, 90] }] }]
                })json", err));
                check(err.empty());
                const std::string rSvg = ec.toSvg();
                check(rSvg.find("[Speed]") != std::string::npos);
                check(rSvg.find("rgb(255,0,0)") != std::string::npos || rSvg.find("#ff0000") != std::string::npos);

                check(ec.setOptionJson(R"json({
                    "xAxis": { "type": "category", "data": ["Mon", "Tue", "Wed", "Thu"] },
                    "yAxis": { "type": "value" },
                    "series": [{
                        "type": "line",
                        "data": [10, 40, 35, 20],
                        "markArea": {
                            "data": [[
                                { "name": "Peak Window", "xAxis": "Tue" },
                                { "xAxis": "Wed" }
                            ]]
                        }
                    }]
                })json", err, true));
                check(err.empty());
                const std::string maSvg = ec.toSvg();
                check(maSvg.find("Peak Window") != std::string::npos);
            }

            // 14. Multi-line tooltip formatter (<br/>, {d}%, axis {a0}/{c0}), vertical legend avoidance, markPoint & candlestick
            {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "tooltip": { "formatter": "{a}<br/>{b}: {c} ({d}%)" },
                    "series": [{
                        "name": "Share",
                        "type": "pie",
                        "data": [
                            { "name": "A", "value": 25 },
                            { "name": "B", "value": 75 }
                        ]
                    }]
                })json", err));
                check(err.empty());
                ec.dispatchAction(gChart::Option{{"type", "showTip"}, {"seriesIndex", 0}, {"dataIndex", 0}});
                const std::string pieTipSvg = ec.toSvg();
                check(pieTipSvg.find(">Share<") != std::string::npos);
                check(pieTipSvg.find("A: 25 (25%)") != std::string::npos);
                check(pieTipSvg.find("<br/>") == std::string::npos);

                // Vertical legend on right + axis tooltip formatter
                check(ec.setOptionJson(R"json({
                    "legend": { "orient": "vertical", "right": 12, "top": "middle", "formatter": "Series {name}" },
                    "tooltip": { "trigger": "axis", "formatter": "{b}<br/>{a0}={c0} | {a1}={c1}" },
                    "xAxis": { "type": "category", "data": ["Q1", "Q2"] },
                    "yAxis": { "type": "value" },
                    "series": [
                        { "name": "S1", "type": "bar", "data": [10, 30] },
                        { "name": "S2", "type": "bar", "data": [20, 40] }
                    ]
                })json", err, true));
                check(err.empty());
                ec.dispatchAction(gChart::Option{{"type", "showTip"}, {"seriesIndex", 0}, {"dataIndex", 0}});
                const std::string legTipSvg = ec.toSvg();
                check(legTipSvg.find("Series S1") != std::string::npos);
                check(legTipSvg.find("S1=10 | S2=20") != std::string::npos);
                check(ec.coordManager().grids()[0].rect.right() <= 420.0f);

                // Candlestick barWidth, borderColorDoji & enhanced markPoint (average, category coord, diamond symbol)
                check(ec.setOptionJson(R"json({
                    "xAxis": { "type": "category", "data": ["D1", "D2", "D3"] },
                    "yAxis": { "type": "value" },
                    "series": [{
                        "type": "candlestick",
                        "barWidth": 14,
                        "itemStyle": { "borderColorDoji": "#ffcc00" },
                        "data": [
                            [40, 52, 38, 56],
                            [50, 50, 45, 55],
                            [54, 46, 42, 58]
                        ],
                        "markPoint": {
                            "symbol": "diamond",
                            "data": [
                                { "type": "average", "name": "Avg" },
                                { "coord": ["D2", 58], "value": "Peak" }
                            ]
                        }
                    }]
                })json", err, true));
                check(err.empty());
                const std::string csSvg = ec.toSvg();
                check(csSvg.find("Peak") != std::string::npos);
                check(csSvg.find("rgb(255,204,0)") != std::string::npos || csSvg.find("#ffcc00") != std::string::npos);
                bool foundWidth14 = false;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Rect && el->ecData.hasDatum &&
                        std::abs(static_cast<const gChart::zr::Rect*>(el)->width - 14.0f) < 0.5f) {
                        foundWidth14 = true;
                        break;
                    }
                }
                check(foundWidth14);
            }

            // 15. Half-donut pie (endAngle, padAngle, minAngle, roseType:true), axis arrows & nameLocation, horizontal funnel
            {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "series": [{
                        "type": "pie",
                        "radius": ["40%", "70%"],
                        "startAngle": 180,
                        "endAngle": 360,
                        "padAngle": 4,
                        "minAngle": 15,
                        "data": [
                            { "name": "A", "value": 50 },
                            { "name": "B", "value": 49 },
                            { "name": "Tiny", "value": 1 }
                        ]
                    }]
                })json", err));
                check(err.empty());
                (void)ec.toSvg();
                std::vector<const gChart::zr::Sector*> secs;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Sector && el->ecData.hasDatum) {
                        secs.push_back(static_cast<const gChart::zr::Sector*>(el));
                    }
                }
                check(secs.size() == 3);
                const float totalSpan = secs.back()->endAngle - secs.front()->startAngle;
                check(totalSpan > 3.0f && totalSpan < 3.25f); // ~pi semicircle
                check((secs[1]->startAngle - secs[0]->endAngle) > 0.05f); // padAngle gap
                check((secs[2]->endAngle - secs[2]->startAngle) > 0.2f);  // minAngle enforced

                // Rose chart with boolean roseType: true
                check(ec.setOptionJson(R"json({
                    "series": [{
                        "type": "pie",
                        "roseType": true,
                        "data": [{ "name": "Small", "value": 10 }, { "name": "Large", "value": 100 }]
                    }]
                })json", err, true));
                check(err.empty());
                (void)ec.toSvg();
                float rSmall = 0.0f, rLarge = 0.0f;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Sector) {
                        const auto* s = static_cast<const gChart::zr::Sector*>(el);
                        if (s->ecData.dataName == "Small") rSmall = s->r;
                        if (s->ecData.dataName == "Large") rLarge = s->r;
                    }
                }
                check(rLarge > rSmall + 10.0f);

                // Axis arrow symbols & Y-axis middle rotated name
                check(ec.setOptionJson(R"json({
                    "xAxis": {
                        "type": "category",
                        "name": "Time",
                        "nameLocation": "end",
                        "axisLine": { "show": true, "symbol": ["none", "arrow"] },
                        "data": ["T1", "T2", "T3"]
                    },
                    "yAxis": {
                        "type": "value",
                        "name": "Load (%)",
                        "nameLocation": "middle",
                        "nameGap": 36,
                        "axisLine": { "show": true, "symbol": ["none", "arrow"] }
                    },
                    "series": [{ "type": "line", "data": [10, 40, 30] }]
                })json", err, true));
                check(err.empty());
                (void)ec.toSvg();
                int arrowPolys = 0;
                bool rotatedYName = false;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (!el) continue;
                    if (el->type() == gChart::zr::ElementType::Polygon &&
                        static_cast<const gChart::zr::Polygon*>(el)->points.size() == 3) {
                        ++arrowPolys;
                    }
                    if (el->type() == gChart::zr::ElementType::Text) {
                        const auto* t = static_cast<const gChart::zr::Text*>(el);
                        if (t->text == "Load (%)" && std::abs(t->rotation) > 1.0f) rotatedYName = true;
                    }
                }
                check(arrowPolys == 2);
                check(rotatedYName);

                // Horizontal funnel with ascending sort
                check(ec.setOptionJson(R"json({
                    "series": [{
                        "type": "funnel",
                        "orient": "horizontal",
                        "sort": "ascending",
                        "gap": 4,
                        "data": [
                            { "name": "StepC", "value": 80 },
                            { "name": "StepA", "value": 20 },
                            { "name": "StepB", "value": 50 }
                        ]
                    }]
                })json", err, true));
                check(err.empty());
                (void)ec.toSvg();
                float xA = 0.0f, xB = 0.0f, xC = 0.0f;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Polygon && el->ecData.hasDatum) {
                        const float cx = el->getBoundingRect().cx();
                        if (el->ecData.dataName == "StepA") xA = cx;
                        if (el->ecData.dataName == "StepB") xB = cx;
                        if (el->ecData.dataName == "StepC") xC = cx;
                    }
                }
                check(xA > 0.0f && xA < xB && xB < xC);
            }

            // 16. Multi-pointer gauge (roundCap, overlap:false, anchor), map emphasis.areaColor & label.formatter, heatmap borderRadius/formatter
            {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "series": [{
                        "type": "gauge",
                        "progress": { "show": true, "roundCap": true, "overlap": false, "width": 16 },
                        "anchor": { "show": true, "size": 16, "itemStyle": { "borderColor": "#ff5500", "borderWidth": 3 } },
                        "data": [
                            { "name": "CPU", "value": 68 },
                            { "name": "Mem", "value": 42 }
                        ]
                    }]
                })json", err));
                check(err.empty());
                const std::string gSvg = ec.toSvg();
                check(gSvg.find("CPU") != std::string::npos);
                check(gSvg.find("Mem") != std::string::npos);
                int needles = 0, roundedProgs = 0;
                bool hasAnchor = false;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (!el) continue;
                    if (el->type() == gChart::zr::ElementType::Polygon && el->ecData.hasDatum) ++needles;
                    if (el->type() == gChart::zr::ElementType::Sector && el->ecData.hasDatum &&
                        static_cast<const gChart::zr::Sector*>(el)->cornerRadius > 0.5f) ++roundedProgs;
                    if (el->type() == gChart::zr::ElementType::Circle &&
                        std::abs(static_cast<const gChart::zr::Circle*>(el)->r - 8.0f) < 0.1f) hasAnchor = true;
                }
                check(needles == 2);
                check(roundedProgs == 2);
                check(hasAnchor);

                // Map emphasis.itemStyle.areaColor & label.formatter
                check(ec.setOptionJson(R"json({
                    "series": [{
                        "type": "map",
                        "label": { "show": true, "formatter": "{b}: {c}" },
                        "emphasis": { "itemStyle": { "areaColor": "#ff8800" } },
                        "data": [{
                            "name": "Alpha",
                            "value": 42,
                            "geometry": "{\"type\":\"Polygon\",\"coordinates\":[[[0,0],[20,0],[20,20],[0,20],[0,0]]]}"
                        }]
                    }]
                })json", err, true));
                check(err.empty());
                ec.dispatchAction(gChart::Option{{"type", "highlight"}, {"name", "Alpha"}});
                const std::string mSvg = ec.toSvg();
                check(mSvg.find("Alpha: 42") != std::string::npos);
                check(mSvg.find("rgb(255,136,0)") != std::string::npos || mSvg.find("#ff8800") != std::string::npos);

                // Heatmap borderRadius, borderColor, borderWidth & label.formatter
                check(ec.setOptionJson(R"json({
                    "xAxis": { "type": "category", "data": ["X1", "X2"] },
                    "yAxis": { "type": "category", "data": ["Y1"] },
                    "series": [{
                        "type": "heatmap",
                        "itemStyle": { "borderRadius": 6, "borderWidth": 2, "borderColor": "#112233" },
                        "label": { "show": true, "formatter": "{c}%" },
                        "data": [[0, 0, 85], [1, 0, 40]]
                    }]
                })json", err, true));
                check(err.empty());
                const std::string hmSvg = ec.toSvg();
                check(hmSvg.find("85%") != std::string::npos);
                bool foundStyledCell = false;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Rect && el->ecData.hasDatum) {
                        const auto* r = static_cast<const gChart::zr::Rect*>(el);
                        if (std::abs(r->r[0] - 6.0f) < 0.1f && std::abs(r->style.lineWidth - 2.0f) < 0.1f) {
                            foundStyledCell = true;
                            break;
                        }
                    }
                }
                check(foundStyledCell);
            }

            // 17. Line LTTB downsampling, polar bar showBackground, circular graph rotateLabel, dataset dimensions/sourceHeader
            {
                // LTTB downsampling on 2000-point line
                gChart::Option bigData = gChart::Option::array();
                for (int i = 0; i < 2000; ++i) {
                    bigData.push_back(gChart::Option::array({i, 50.0 + 40.0 * std::sin(static_cast<double>(i) * 0.05)}));
                }
                gChart::Option lttbOpt = {
                    {"xAxis", {{"type", "value"}}},
                    {"yAxis", {{"type", "value"}}},
                    {"series", gChart::Option::array({{
                        {"type", "line"},
                        {"sampling", "lttb"},
                        {"showSymbol", false},
                        {"data", bigData}
                    }})}
                };
                gChart::ECharts ec(400.0f, 280.0f);
                ec.setOption(lttbOpt, true);
                (void)ec.toSvg();
                std::size_t linePts = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Polyline) {
                        linePts = static_cast<const gChart::zr::Polyline*>(el)->points.size();
                        break;
                    }
                }
                check(linePts > 50 && linePts <= 360);

                // Polar bar showBackground
                std::string err;
                check(ec.setOptionJson(R"json({
                    "polar": {},
                    "angleAxis": { "type": "value", "max": 100 },
                    "radiusAxis": { "type": "category", "data": ["A", "B"] },
                    "series": [{
                        "type": "bar",
                        "coordinateSystem": "polar",
                        "showBackground": true,
                        "data": [40, 75]
                    }]
                })json", err, true));
                check(err.empty());
                (void)ec.toSvg();
                int polarSectors = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Sector) ++polarSectors;
                }
                check(polarSectors >= 4);

                // Circular graph with circular.rotateLabel: true
                check(ec.setOptionJson(R"json({
                    "series": [{
                        "type": "graph",
                        "layout": "circular",
                        "circular": { "rotateLabel": true },
                        "data": [
                            { "name": "N1" }, { "name": "N2" }, { "name": "N3" },
                            { "name": "N4" }, { "name": "N5" }, { "name": "N6" }
                        ],
                        "links": [{ "source": "N1", "target": "N4" }]
                    }]
                })json", err, true));
                check(err.empty());
                (void)ec.toSvg();
                int rotatedNodeLabels = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Text && std::abs(el->rotation) > 0.05f) {
                        ++rotatedNodeLabels;
                    }
                }
                check(rotatedNodeLabels >= 4);

                // Dataset explicit dimensions + sourceHeader: false + encode by name
                check(ec.setOptionJson(R"json({
                    "dataset": {
                        "sourceHeader": false,
                        "dimensions": ["quarter", "rev", "cost"],
                        "source": [
                            ["Q1", 100, 42],
                            ["Q2", 140, 68]
                        ]
                    },
                    "xAxis": { "type": "category" },
                    "yAxis": { "type": "value" },
                    "series": [{
                        "type": "bar",
                        "encode": { "x": "quarter", "y": "cost" }
                    }]
                })json", err, true));
                check(err.empty());
                (void)ec.toSvg();
                const auto& s0 = ec.globalModel().series()[0]->data();
                check(s0.count() == 2);
                check(std::abs(s0.item(0).values[1] - 42.0) < 1e-6);
                check(std::abs(s0.item(1).values[1] - 68.0) < 1e-6);
            }

            // 18. appendData, clear, built-in ECharts themes (vintage/macarons/custom registerTheme), horizontal boxplot
            {
                gChart::ECharts ec(480.0f, 320.0f, "vintage");
                std::string err;
                check(ec.setOptionJson(R"json({
                    "xAxis": { "type": "category", "data": ["A", "B", "C", "D", "E"] },
                    "yAxis": { "type": "value" },
                    "series": [{ "type": "line", "data": [10, 20] }]
                })json", err));
                check(err.empty());
                ec.appendData(0, gChart::Option::array({35, 50}));
                ec.appendData(gChart::Option{{"seriesIndex", 0}, {"data", gChart::Option::array({65})}});
                const std::string vSvg = ec.toSvg();
                check(ec.globalModel().series()[0]->data().count() == 5);
                check(std::abs(ec.globalModel().series()[0]->data().item(4).values[1] - 65.0) < 1e-6);
                // Vintage background (#fef8ef -> rgb(254,248,239)) and primary color (#d87c7c -> rgb(216,124,124))
                check(vSvg.find("rgb(254,248,239)") != std::string::npos || vSvg.find("#fef8ef") != std::string::npos);
                check(vSvg.find("rgb(216,124,124)") != std::string::npos || vSvg.find("#d87c7c") != std::string::npos);

                // Custom registerTheme
                gChart::registerTheme("neon_test", gChart::Option{{"color", {"#00ffcc"}}});
                ec.setThemeName("neon_test");
                const std::string nSvg = ec.toSvg();
                check(nSvg.find("rgb(0,255,204)") != std::string::npos || nSvg.find("#00ffcc") != std::string::npos);

                // clear() resets series and scene
                ec.clear();
                (void)ec.toSvg();
                check(ec.globalModel().series().empty());

                // Horizontal boxplot
                check(ec.setOptionJson(R"json({
                    "xAxis": { "type": "value" },
                    "yAxis": { "type": "category", "data": ["Group A", "Group B"] },
                    "series": [{
                        "type": "boxplot",
                        "data": [
                            [10, 25, 40, 60, 80],
                            [20, 35, 55, 75, 95]
                        ]
                    }]
                })json", err, true));
                check(err.empty());
                (void)ec.toSvg();
                int horizBoxes = 0;
                int vertMedians = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (!el) continue;
                    if (el->type() == gChart::zr::ElementType::Rect && el->ecData.hasDatum) {
                        const auto* r = static_cast<const gChart::zr::Rect*>(el);
                        if (r->width > r->height) ++horizBoxes;
                    }
                    if (el->type() == gChart::zr::ElementType::Line && el->style.lineWidth > 2.0f) {
                        const auto* ln = static_cast<const gChart::zr::Line*>(el);
                        if (std::abs(ln->x1 - ln->x2) < 0.1f && std::abs(ln->y1 - ln->y2) > 5.0f) ++vertMedians;
                    }
                }
                check(horizBoxes == 2);
                check(vertMedians == 2);
            }
        }

        it("should render all ECharts-GL 3D chart types (bar3D, scatter3D, line3D, surface, map3D, globe+lines3D) across gCanvas, gUIkits, and SVG with interactive 3D orbit & zoom") {
            const char* specs3d[] = {
                R"json({
                    "xAxis3D": { "type": "category", "name": "Day", "data": ["Mon", "Tue", "Wed"] },
                    "yAxis3D": { "type": "category", "name": "Zone", "data": ["US", "EU"] },
                    "zAxis3D": { "type": "value", "name": "Load" },
                    "grid3D": { "viewControl": { "alpha": 25, "beta": 35 } },
                    "visualMap": { "min": 0, "max": 100 },
                    "series": [{ "name": "Load", "type": "bar3D", "data": [[0,0,40],[1,0,80],[2,0,60],[0,1,30],[1,1,95],[2,1,50]] }]
                })json",
                R"json({
                    "xAxis3D": { "type": "value" },
                    "yAxis3D": { "type": "value" },
                    "zAxis3D": { "type": "value" },
                    "grid3D": {},
                    "series": [{ "name": "Wave", "type": "surface", "wireframe": { "show": true }, "data": [[0,0,1],[1,0,3],[2,0,2],[0,1,4],[1,1,6],[2,1,5],[0,2,2],[1,2,4],[2,2,3]] }]
                })json",
                R"json({
                    "xAxis3D": { "type": "value" },
                    "yAxis3D": { "type": "value" },
                    "zAxis3D": { "type": "value" },
                    "grid3D": {},
                    "series": [{ "name": "Pts", "type": "scatter3D", "symbolSize": 12, "data": [[10,20,30],[40,50,80],[70,30,60]] }]
                })json",
                R"json({
                    "xAxis3D": { "type": "value" },
                    "yAxis3D": { "type": "value" },
                    "zAxis3D": { "type": "value" },
                    "grid3D": {},
                    "series": [{ "name": "Helix", "type": "line3D", "data": [[1,0,0],[0,1,20],[-1,0,40],[0,-1,60],[1,0,80]] }]
                })json",
                R"json({
                    "series": [{
                        "name": "Geo3D",
                        "type": "map3D",
                        "data": [{
                            "name": "RegionA",
                            "value": 85,
                            "geometry": "{\"type\":\"Polygon\",\"coordinates\":[[[0,0],[25,0],[25,20],[0,20],[0,0]]]}"
                        }]
                    }]
                })json",
                R"json({
                    "globe": { "viewControl": { "alpha": 16, "beta": 12 } },
                    "series": [
                        { "name": "Arcs", "type": "lines3D", "coordinateSystem": "globe", "data": [{ "coords": [[-74,40],[0,51]] }, { "coords": [[0,51],[31,30]] }] },
                        { "name": "Pins", "type": "scatter3D", "coordinateSystem": "globe", "data": [{ "name": "London", "value": [0,51,90] }, { "name": "NYC", "value": [-74,40,85] }] },
                        { "name": "Spikes", "type": "bar3D", "coordinateSystem": "globe", "data": [{ "name": "Cairo", "value": [31,30,72] }] }
                    ]
                })json"
            };

            for (const char* json : specs3d) {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(json, err));
                check(err.empty());

                const std::string svg0 = ec.toSvg();
                check(ec.globalModel().has3DScene());
                check(svg0.find("<svg") != std::string::npos);
                check(svg0.size() > 300);

                RecordingGCanvasContext gc;
                ec.paint(gc);
                check(gc.draws + gc.paths > 0);

                gUIkits::RenderCommandList cmds(gUIkits::graphics::RendererCapabilities{});
                ec.paint(cmds);
                check(!cmds.commands().empty());

                // Verify interactive 3D orbit drag & wheel zoom mutate camera & SVG output
                const float beta0 = ec.globalModel().view3DState().beta;
                const float dist0 = ec.globalModel().view3DState().distance;
                check(ec.handlePointerDown(260.0f, 180.0f));
                check(ec.handlePointerMove(320.0f, 210.0f));
                check(ec.handlePointerUp(320.0f, 210.0f));
                check(ec.globalModel().view3DState().beta != beta0);
                check(ec.toSvg() != svg0);

                check(ec.handleWheel(260.0f, 180.0f, -120.0f));
                check(ec.globalModel().view3DState().distance < dist0);

                // Verify programmatic view3D action
                ec.dispatchAction(gChart::Option{{"type", "view3D"}, {"alpha", 42.0}, {"beta", -25.0}, {"distance", 4.5}});
                check(std::abs(ec.globalModel().view3DState().alpha - 42.0f) < 0.01f);
                check(std::abs(ec.globalModel().view3DState().beta - (-25.0f)) < 0.01f);
            }

            // Equation-driven 3D surface (math expression parser)
            {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "grid3D": {},
                    "xAxis3D": { "type": "value" },
                    "yAxis3D": { "type": "value" },
                    "zAxis3D": { "type": "value" },
                    "series": [{
                        "type": "surface",
                        "wireframe": { "show": true },
                        "equation": {
                            "x": { "min": -2.0, "max": 2.0, "step": 0.5 },
                            "y": { "min": -2.0, "max": 2.0, "step": 0.5 },
                            "expr": "sin(x) * cos(y) + 0.5"
                        }
                    }]
                })json", err));
                check(err.empty());
                (void)ec.toSvg();
                int surfaceQuads = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Polygon && el->ecData.hasDatum) {
                        ++surfaceQuads;
                    }
                }
                check(surfaceQuads == 64); // 9x9 grid -> 8x8 = 64 shaded quad facets
            }

            // Globe autoRotate + lines3D animated flight pulses
            {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "globe": { "viewControl": { "alpha": 16, "beta": 0, "autoRotate": true, "autoRotateSpeed": 30 } },
                    "series": [{
                        "type": "lines3D",
                        "coordinateSystem": "globe",
                        "effect": { "show": true, "symbolSize": 7, "trailLength": 0.25 },
                        "data": [{ "coords": [[-74, 40], [0, 51]] }]
                    }]
                })json", err));
                check(err.empty());
                const std::string before = ec.toSvg();
                check(ec.needsFrameUpdate());
                const float betaBefore = ec.globalModel().view3DState().beta;
                ec.update(500.0f); // 0.5s * 30 deg/s = +15 deg
                check(std::abs((ec.globalModel().view3DState().beta - betaBefore) - 15.0f) < 0.2f);
                check(ec.globalModel().view3DState().effectPhase > 0.05f);
                check(ec.toSvg() != before);
            }

            // Stacked bar3D + top-cap value labels
            {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "grid3D": {},
                    "xAxis3D": { "type": "category", "data": ["Q1", "Q2"] },
                    "yAxis3D": { "type": "category", "data": ["Edge"] },
                    "zAxis3D": { "type": "value" },
                    "series": [
                        { "name": "A", "type": "bar3D", "stack": "s", "data": [[0, 0, 30], [1, 0, 40]] },
                        { "name": "B", "type": "bar3D", "stack": "s", "label": { "show": true }, "data": [[0, 0, 50], [1, 0, 20]] }
                    ]
                })json", err));
                check(err.empty());
                const std::string svg = ec.toSvg();
                check(svg.find(">50<") != std::string::npos);
                float minY0 = 1e9f, minY1 = 1e9f;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->ecData.hasDatum && el->ecData.dataIndex == 0) {
                        const float topY = el->getBoundingRect().y;
                        if (el->ecData.seriesIndex == 0) minY0 = (std::min)(minY0, topY);
                        if (el->ecData.seriesIndex == 1) minY1 = (std::min)(minY1, topY);
                    }
                }
                check(minY1 < minY0 - 10.0f); // Series 1 stacked cleanly above Series 0
            }

            // Parametric 3D Torus + Mobius + custom light.main.shadow + graph3D force/spherical
            {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "grid3D": { "light": { "main": { "alpha": 50, "beta": 40, "intensity": 1.2, "shadow": true } } },
                    "xAxis3D": { "type": "value" },
                    "yAxis3D": { "type": "value" },
                    "zAxis3D": { "type": "value" },
                    "series": [{
                        "type": "surface",
                        "parametric": true,
                        "parametricEquation": {
                            "u": { "min": 0, "max": 6.283, "step": 0.6283 },
                            "v": { "min": 0, "max": 6.283, "step": 1.0472 },
                            "x": "(2 + 0.6 * cos(v)) * cos(u)",
                            "y": "(2 + 0.6 * cos(v)) * sin(u)",
                            "z": "0.6 * sin(v)"
                        }
                    }]
                })json", err));
                check(err.empty());
                (void)ec.toSvg();
                int paramQuads = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Polygon && el->ecData.hasDatum) {
                        ++paramQuads;
                    }
                }
                check(paramQuads >= 50);

                // bar3D with cast ground shadows enabled via light.main.shadow
                check(ec.setOptionJson(R"json({
                    "grid3D": { "light": { "main": { "alpha": 45, "beta": 30, "shadow": true } } },
                    "xAxis3D": { "type": "category", "data": ["A", "B"] },
                    "yAxis3D": { "type": "category", "data": ["X"] },
                    "zAxis3D": { "type": "value" },
                    "series": [{ "type": "bar3D", "data": [[0, 0, 50], [1, 0, 80]] }]
                })json", err, true));
                check(err.empty());
                (void)ec.toSvg();
                int shadowPolys = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Polygon && !el->ecData.hasDatum &&
                        el->style.fill.type == gChart::zr::Paint::Type::Solid &&
                        el->style.fill.color.r == 0.0f && el->style.fill.color.g == 0.0f &&
                        el->style.fill.color.b == 0.0f && el->style.fill.color.a > 0.1f) {
                        ++shadowPolys;
                    }
                }
                check(shadowPolys == 2);

                // graph3D 3D force-directed network across SVG, gCanvas, and gUIkits
                check(ec.setOptionJson(R"json({
                    "series": [{
                        "type": "graph3D",
                        "layout": "force",
                        "data": [
                            { "name": "NodeA", "value": 50 },
                            { "name": "NodeB", "value": 80 },
                            { "name": "NodeC", "value": 65 },
                            { "name": "NodeD", "value": 40 }
                        ],
                        "links": [
                            { "source": "NodeA", "target": "NodeB" },
                            { "source": "NodeB", "target": "NodeC" },
                            { "source": "NodeC", "target": "NodeD" },
                            { "source": "NodeD", "target": "NodeA" }
                        ]
                    }]
                })json", err, true));
                check(err.empty());
                const std::string g3dSvg = ec.toSvg();
                check(ec.globalModel().has3DScene());
                check(g3dSvg.find("NodeA") != std::string::npos);
                check(g3dSvg.find("NodeD") != std::string::npos);
                RecordingGCanvasContext gc;
                ec.paint(gc);
                check(gc.draws + gc.paths > 0);
            }

            // Round 4 3D: orthographic projection, bar3D bevelSize, scatter3D 3D polyhedra,
            // globe.environment starfield + interactive lines3D routes, and flowGL streamlines
            {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "grid3D": {
                        "viewControl": { "projection": "orthographic", "orthographicSize": 95, "alpha": 30, "beta": 40 }
                    },
                    "xAxis3D": { "type": "category", "data": ["A", "B"] },
                    "yAxis3D": { "type": "category", "data": ["X"] },
                    "zAxis3D": { "type": "value" },
                    "series": [
                        { "name": "BevelBars", "type": "bar3D", "bevelSize": 0.4, "data": [[0, 0, 70], [1, 0, 90]] },
                        { "name": "Cubes", "type": "scatter3D", "symbol": "cube", "symbolSize": 14, "data": [[0, 0, 80]] },
                        { "name": "Octs", "type": "scatter3D", "symbol": "octahedron", "symbolSize": 14, "data": [[1, 0, 95]] },
                        { "name": "Pyrs", "type": "scatter3D", "symbol": "pyramid", "symbolSize": 14, "data": [[0.5, 0, 85]] }
                    ]
                })json", err));
                check(err.empty());
                (void)ec.toSvg();
                check(ec.globalModel().view3DState().orthographic);
                // 2 beveled bars (9 faces each = 18) + cube (6) + octahedron (8) + pyramid (5) = 37 datum polygons
                int datumPolys = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Polygon && el->ecData.hasDatum) {
                        ++datumPolys;
                    }
                }
                check(datumPolys >= 37);

                // Toggle projection via view3D action
                ec.dispatchAction(gChart::Option{{"type", "view3D"}, {"projection", "perspective"}});
                check(!ec.globalModel().view3DState().orthographic);

                // Globe with starfield environment + interactive named lines3D route hit-testing
                check(ec.setOptionJson(R"json({
                    "globe": { "environment": "starfield", "viewControl": { "alpha": 16, "beta": 10 } },
                    "series": [{
                        "name": "Routes",
                        "type": "lines3D",
                        "coordinateSystem": "globe",
                        "lineStyle": { "width": 3.0 },
                        "data": [
                            { "name": "NYC-LON", "value": 98, "coords": [[-74, 40], [0, 51]] }
                        ]
                    }]
                })json", err, true));
                check(err.empty());
                (void)ec.toSvg();
                int starCircles = 0;
                int interactiveRouteSegs = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (!el) continue;
                    if (el->type() == gChart::zr::ElementType::Circle && el->silent) ++starCircles;
                    if (el->type() == gChart::zr::ElementType::Line && el->ecData.hasDatum &&
                        el->ecData.dataName == "NYC-LON") {
                        ++interactiveRouteSegs;
                    }
                }
                check(starCircles >= 50);
                check(interactiveRouteSegs >= 6);

                // flowGL RK2 vector field streamlines + animated flow particles
                check(ec.setOptionJson(R"json({
                    "series": [{
                        "name": "Flow",
                        "type": "flowGL",
                        "gridX": 6,
                        "gridY": 5,
                        "steps": 8,
                        "equation": { "preset": "dipole" }
                    }]
                })json", err, true));
                check(err.empty());
                const std::string flowSvg = ec.toSvg();
                check(ec.globalModel().has3DScene());
                check(ec.needsFrameUpdate());
                check(flowSvg.find("<svg") != std::string::npos);
                int flowSegs = 0;
                int flowHeads = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (!el || !el->ecData.hasDatum) continue;
                    if (el->type() == gChart::zr::ElementType::Line) ++flowSegs;
                    if (el->type() == gChart::zr::ElementType::Circle) ++flowHeads;
                }
                check(flowSegs >= 100);
                check(flowHeads >= 20);
                RecordingGCanvasContext gc;
                ec.paint(gc);
                check(gc.draws + gc.paths > 0);
            }

            // Round 5 3D: polygons3D extruded buildings (single + multiPolygon + shadows),
            // surface groundProjection contour floor, grid3D splitArea, and grid3D axisPointer crosshair on hover
            {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "geo3D": { "light": { "main": { "alpha": 50, "beta": 35, "shadow": true } } },
                    "series": [{
                        "name": "Blocks",
                        "type": "polygons3D",
                        "label": { "show": true },
                        "data": [
                            { "name": "TowerA", "height": 90, "coords": [[0, 0], [2, 0], [2, 2], [0, 2]] },
                            {
                                "name": "ComplexB",
                                "height": 45,
                                "coords": [
                                    [[3, 0], [4, 0], [4, 1], [3, 1]],
                                    [[3, 2], [4, 2], [4, 3], [3, 3]]
                                ]
                            }
                        ]
                    }]
                })json", err));
                check(err.empty());
                const std::string p3dSvg = ec.toSvg();
                check(ec.globalModel().has3DScene());
                check(p3dSvg.find("TowerA") != std::string::npos);
                check(p3dSvg.find("ComplexB") != std::string::npos);
                int bldgPolys = 0;
                int bldgShadows = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (!el || el->type() != gChart::zr::ElementType::Polygon) continue;
                    if (el->ecData.hasDatum) ++bldgPolys;
                    else if (el->style.fill.type == gChart::zr::Paint::Type::Solid &&
                             el->style.fill.color.r == 0.0f && el->style.fill.color.g == 0.0f &&
                             el->style.fill.color.b == 0.0f && el->style.fill.color.a > 0.1f) {
                        ++bldgShadows;
                    }
                }
                // 3 extruded quad rings => 3 * (4 walls + 1 roof) = 15 datum polygons, 3 shadow footprints
                check(bldgPolys == 15);
                check(bldgShadows == 3);
                RecordingGCanvasContext gc;
                ec.paint(gc);
                check(gc.draws + gc.paths > 0);

                // surface with groundProjection + grid3D splitArea + hover axisPointer 3D crosshair
                check(ec.setOptionJson(R"json({
                    "grid3D": {
                        "splitArea": { "show": true },
                        "axisPointer": { "show": true, "lineStyle": { "color": "#ef4444", "width": 1.6 } }
                    },
                    "xAxis3D": { "type": "value" },
                    "yAxis3D": { "type": "value" },
                    "zAxis3D": { "type": "value" },
                    "series": [{
                        "name": "Wave",
                        "type": "surface",
                        "groundProjection": { "show": true, "opacity": 0.45 },
                        "equation": { "preset": "wave", "x": { "min": -2, "max": 2, "step": 1 }, "y": { "min": -2, "max": 2, "step": 1 } }
                    }]
                })json", err, true));
                check(err.empty());
                (void)ec.toSvg();
                int surfaceDatumQuads = 0;
                int floorProjQuads = 0;
                gChart::zr::Vec2 hoverPt{};
                bool hasHoverPt = false;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (!el || el->type() != gChart::zr::ElementType::Polygon) continue;
                    if (el->ecData.hasDatum) {
                        ++surfaceDatumQuads;
                        if (!hasHoverPt) {
                            const auto br = el->getBoundingRect();
                            hoverPt = {br.x + br.width * 0.5f, br.y + br.height * 0.5f};
                            hasHoverPt = true;
                        }
                    } else if (el->z == 3) {
                        ++floorProjQuads; // baseZ(2) + layer(1) groundProjection quads
                    }
                }
                check(surfaceDatumQuads == 16); // 4x4 quads from 5x5 grid
                check(floorProjQuads == 16);
                check(hasHoverPt);

                // Trigger real pointer hover on a surface quad and verify 5 axisPointer 3D crosshair lines appear
                ec.handlePointerMove(hoverPt.x, hoverPt.y);
                (void)ec.toSvg();
                int ptrLines = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Line && el->z == 6) {
                        ++ptrLines; // baseZ(2) + layer(4) crosshair lines
                    }
                }
                check(ptrLines == 5);
            }

            // Round 6 3D: dataset + encode {x,y,z} on 3D series, viewControl presets/pan/clamps,
            // globe.atmosphere customization, and map3D rooftop labels + hover emphasis
            {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "dataset": {
                        "source": [
                            ["svc", "reg", "rps"],
                            ["API", "US", 80],
                            ["API", "EU", 60],
                            ["Search", "US", 95]
                        ]
                    },
                    "xAxis3D": { "type": "category", "data": ["API", "Search"] },
                    "yAxis3D": { "type": "category", "data": ["US", "EU"] },
                    "zAxis3D": { "type": "value" },
                    "grid3D": {
                        "viewControl": { "preset": "isometric", "panX": 12, "panY": -6, "minAlpha": 10, "maxAlpha": 70 }
                    },
                    "series": [{
                        "name": "Load",
                        "type": "bar3D",
                        "encode": { "x": "svc", "y": "reg", "z": "rps", "itemName": "svc" }
                    }]
                })json", err));
                check(err.empty());
                (void)ec.toSvg();
                const auto& v3 = ec.globalModel().view3DState();
                check(v3.orthographic);
                check(std::abs(v3.beta - 45.0f) < 0.1f);
                check(std::abs(v3.panX - 12.0f) < 0.1f);
                check(std::abs(v3.panY + 6.0f) < 0.1f);
                // 3 bars * 5 faces = 15 datum polygons resolved cleanly from dataset + encode
                int dsBarPolys = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Polygon && el->ecData.hasDatum) ++dsBarPolys;
                }
                check(dsBarPolys == 15);
                // Test view3D action preset & alpha clamp
                ec.dispatchAction(gChart::Option{{"type", "view3D"}, {"alpha", 99.0f}, {"panX", -20.0f}});
                check(ec.globalModel().view3DState().alpha <= 70.01f);
                check(std::abs(ec.globalModel().view3DState().panX + 20.0f) < 0.1f);
                ec.dispatchAction(gChart::Option{{"type", "view3D"}, {"preset", "top"}});
                check(std::abs(ec.globalModel().view3DState().alpha - 82.0f) < 0.1f);

                // globe.atmosphere show: false removes atmosphere halo
                check(ec.setOptionJson(R"json({
                    "globe": {
                        "baseColor": "#7c2d12",
                        "landColor": "#b45309",
                        "atmosphere": { "show": false }
                    },
                    "series": []
                })json", err, true));
                check(err.empty());
                (void)ec.toSvg();
                int globeCircles = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Circle) ++globeCircles;
                }
                check(globeCircles == 1); // Only the planet sphere (atmosphere halo hidden)

                // map3D rooftop labels + shadows + hover emphasis color
                check(ec.setOptionJson(R"json({
                    "geo3D": { "light": { "main": { "alpha": 55, "beta": 30, "shadow": true } } },
                    "series": [{
                        "name": "Geo",
                        "type": "map3D",
                        "label": { "show": true },
                        "emphasis": { "itemStyle": { "areaColor": "#ef4444" } },
                        "data": [
                            { "name": "AlphaZone", "value": 90, "geometry": { "type": "Polygon", "coordinates": [[[0, 0], [4, 0], [4, 4], [0, 4], [0, 0]]] } }
                        ]
                    }]
                })json", err, true));
                check(err.empty());
                const std::string m3dSvg = ec.toSvg();
                check(m3dSvg.find("AlphaZone") != std::string::npos);
            }

            // Round 7 3D: log/inverse 3D axes + formatter, bar3D cylinder/hex/cone shapes,
            // line3D smooth Catmull-Rom + curtain ribbon, globe radial 3D pillars, and convertToPixel3D
            {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "xAxis3D": { "type": "category", "data": ["A", "B"] },
                    "yAxis3D": { "type": "category", "data": ["Y0", "Y1"], "inverse": true },
                    "zAxis3D": { "type": "log", "min": 1, "max": 1000, "splitNumber": 3, "axisLabel": { "formatter": "{value}ms" } },
                    "grid3D": { "viewControl": { "alpha": 26, "beta": 35 } },
                    "series": [
                        { "name": "Hex", "type": "bar3D", "shape": "hex", "data": [[0, 0, 10], [1, 1, 1000]] },
                        { "name": "Cone", "type": "bar3D", "shape": "cone", "data": [[0, 1, 100]] }
                    ]
                })json", err));
                check(err.empty());
                const std::string hexSvg = ec.toSvg();
                check(hexSvg.find("ms") != std::string::npos);
                // 2 hex columns (7 faces each = 14) + 1 cone (8 faces) = 22 datum polygons
                int shapePolys = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Polygon && el->ecData.hasDatum) ++shapePolys;
                }
                check(shapePolys == 22);

                // convertToPixel for grid3D [x, y, z]
                const auto pLow = ec.convertToPixel(gChart::Option{{"grid3DIndex", 0}}, gChart::Option::array({"A", "Y0", 10}));
                const auto pHigh = ec.convertToPixel(gChart::Option{{"grid3DIndex", 0}}, gChart::Option::array({"A", "Y0", 1000}));
                check(pLow.has_value() && pHigh.has_value());
                check(pHigh->y < pLow->y); // Higher Z maps to smaller screen Y

                // line3D smooth Catmull-Rom + curtain ribbon areaStyle
                check(ec.setOptionJson(R"json({
                    "xAxis3D": { "type": "value" },
                    "yAxis3D": { "type": "value" },
                    "zAxis3D": { "type": "value" },
                    "grid3D": {},
                    "series": [{
                        "name": "Curve",
                        "type": "line3D",
                        "smooth": true,
                        "areaStyle": { "opacity": 0.3 },
                        "data": [[0, 0, 10], [1, 1, 50], [2, 0, 80], [3, 1, 40]]
                    }]
                })json", err, true));
                check(err.empty());
                (void)ec.toSvg();
                int ribbonQuads = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Polygon && !el->ecData.hasDatum && el->z == 4) {
                        ++ribbonQuads; // baseZ(2) + layer(2) vertical curtain quads
                    }
                }
                // 3 segments * 4 Catmull-Rom sub-steps = 12 smooth curtain quads
                check(ribbonQuads == 12);

                // globe radial 3D bar3D pillars + convertToPixel on globe
                check(ec.setOptionJson(R"json({
                    "globe": { "viewControl": { "alpha": 15, "beta": 0 } },
                    "series": [{
                        "name": "Spikes",
                        "type": "bar3D",
                        "coordinateSystem": "globe",
                        "data": [
                            { "name": "HubA", "value": [0, 10, 100] },
                            { "name": "HubB", "value": [20, 20, 60] }
                        ]
                    }]
                })json", err, true));
                check(err.empty());
                (void)ec.toSvg();
                int pillarFaces = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Polygon && el->ecData.hasDatum) ++pillarFaces;
                }
                check(pillarFaces == 10); // 2 radial pillars * 5 faces each
                const auto gPx = ec.convertToPixel(gChart::Option{{"globeIndex", 0}}, gChart::Option::array({0, 10}));
                check(gPx.has_value());
                check(gPx->x > 50.0f && gPx->x < 470.0f);
            }

            // Round 8 3D: pie3D extruded donut with click-explode, 3D markPoint/markLine, and grid3D dataZoom
            {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "series": [{
                        "name": "Mix",
                        "type": "pie3D",
                        "radius": ["40%", "75%"],
                        "depth": 0.35,
                        "selectedMode": "single",
                        "data": [
                            { "name": "Alpha", "value": 40, "selected": true },
                            { "name": "Beta", "value": 35 },
                            { "name": "Gamma", "value": 25 }
                        ]
                    }]
                })json", err));
                check(err.empty());
                const std::string pie3dSvg = ec.toSvg();
                check(ec.globalModel().has3DScene());
                check(pie3dSvg.find("Alpha") != std::string::npos);
                check(ec.globalModel().isPieSliceSelected(0, "Alpha"));
                int pie3dSlicePolys = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Polygon && el->ecData.isPieSlice) {
                        ++pie3dSlicePolys;
                    }
                }
                check(pie3dSlicePolys >= 30);
                ec.dispatchAction(gChart::Option{{"type", "pieToggleSelect"}, {"seriesIndex", 0}, {"id", "Beta"}});
                check(ec.globalModel().isPieSliceSelected(0, "Beta"));
                check(!ec.globalModel().isPieSliceSelected(0, "Alpha"));
                RecordingGCanvasContext gc;
                ec.paint(gc);
                check(gc.draws + gc.paths > 0);

                // 3D markPoint + 3D markLine + grid3D dataZoom X slicing
                check(ec.setOptionJson(R"json({
                    "dataZoom": [{ "type": "slider", "start": 0, "end": 50 }],
                    "xAxis3D": { "type": "category", "data": ["D1", "D2", "D3", "D4"] },
                    "yAxis3D": { "type": "category", "data": ["R1"] },
                    "zAxis3D": { "type": "value" },
                    "grid3D": {},
                    "series": [{
                        "name": "Perf",
                        "type": "bar3D",
                        "data": [[0, 0, 30], [1, 0, 90], [2, 0, 60], [3, 0, 40]],
                        "markPoint": { "data": [{ "type": "max", "name": "Top" }] },
                        "markLine": { "data": [{ "zAxis": 70, "name": "Limit70" }] }
                    }]
                })json", err, true));
                check(err.empty());
                const std::string mkSvg = ec.toSvg();
                check(mkSvg.find("Top: 90") != std::string::npos);
                check(mkSvg.find("Limit70") != std::string::npos);
                // dataZoom [0..50%] keeps only first 2 of 4 bars => 2 * 5 = 10 datum faces
                int zoomedBarFaces = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Polygon && el->ecData.hasDatum) ++zoomedBarFaces;
                }
                check(zoomedBarFaces == 10);
            }

            // Round 9 3D: voxel3D/heatmap3D volumetric cubes + threshold filtering,
            // 3D markArea bounding box & zAxis slab, and pie3D per-slice legend toggling
            {
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "xAxis3D": { "type": "value" },
                    "yAxis3D": { "type": "value" },
                    "zAxis3D": { "type": "value" },
                    "grid3D": {},
                    "series": [{
                        "name": "Volume",
                        "type": "voxel3D",
                        "threshold": 50,
                        "data": [
                            [0, 0, 0, 20],
                            [1, 0, 1, 65],
                            [2, 1, 2, 90]
                        ],
                        "markArea": {
                            "itemStyle": { "color": "#ef4444", "opacity": 0.16 },
                            "data": [
                                [{ "name": "AlertBox", "coord": [0.5, 0, 0.5] }, { "coord": [2.5, 1.5, 2.5] }]
                            ]
                        }
                    }]
                })json", err));
                check(err.empty());
                const std::string voxSvg = ec.toSvg();
                check(ec.globalModel().has3DScene());
                check(voxSvg.find("AlertBox") != std::string::npos);
                int voxelFaces = 0;
                int markAreaFaces = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (!el || el->type() != gChart::zr::ElementType::Polygon) continue;
                    if (el->ecData.hasDatum) ++voxelFaces;
                    else if (el->z == 5) ++markAreaFaces; // baseZ(2) + layer(3) markArea volume faces
                }
                // 2 voxels above threshold 50 => 2 * 6 = 12 datum faces; 1 markArea 3D box => 6 faces
                check(voxelFaces == 12);
                check(markAreaFaces == 6);
                RecordingGCanvasContext gc;
                ec.paint(gc);
                check(gc.draws + gc.paths > 0);

                // pie3D collects per-slice legend entries and hides slice on legendToggleSelect
                check(ec.setOptionJson(R"json({
                    "legend": { "show": true },
                    "series": [{
                        "name": "Mix3D",
                        "type": "pie3D",
                        "data": [
                            { "name": "SliceOne", "value": 60 },
                            { "name": "SliceTwo", "value": 40 }
                        ]
                    }]
                })json", err, true));
                check(err.empty());
                (void)ec.toSvg();
                check(ec.legendItems().size() == 2);
                ec.dispatchAction(gChart::Option{{"type", "legendToggleSelect"}, {"name", "SliceTwo"}});
                const std::string legSvg = ec.toSvg();
                check(legSvg.find("SliceOne 100%") != std::string::npos);
            }

            // Built-in real World/China maps, UTF8Encoding GeoJSON decoder, exact 3D Globe horizon clipping,
            // and full Stock/Financial charting (OHLC, dataset+encode, horizontal candlestick, multi-pane Volume + linked crosshair)
            {
                // 1. Built-in real "world" and "china" maps + Chinese short province alias matching
                const auto* worldMap = gChart::util::getRegisteredMap("world");
                const auto* chinaMap = gChart::util::getRegisteredMap("china");
                check(worldMap != nullptr && worldMap->regions.size() >= 180);
                check(chinaMap != nullptr && chinaMap->regions.size() >= 34);
                check(gChart::util::matchGeoRegionName("北京市", "北京"));
                check(gChart::util::matchGeoRegionName("新疆维吾尔自治区", "新疆"));

                // 2. ECharts UTF8Encoding compressed GeoJSON decoding
                const auto utf8Geo = gChart::util::parseGeoJson(gChart::Option::parse(R"json({
                    "type": "FeatureCollection",
                    "UTF8Encoding": true,
                    "UTF8Scale": 100,
                    "features": [{
                        "type": "Feature",
                        "properties": { "name": "EncodedBox", "cp": [10.5, 20.5] },
                        "geometry": {
                            "type": "Polygon",
                            "coordinates": ["@@B@A@?@"],
                            "encodeOffsets": [[1000, 2000]]
                        }
                    }]
                })json"), "utf8_test");
                check(utf8Geo.regions.size() == 1);
                check(utf8Geo.regions[0].name == "EncodedBox");
                check(utf8Geo.regions[0].polygons.size() == 1);
                check(utf8Geo.regions[0].polygons[0].size() == 4);
                check(std::abs(utf8Geo.regions[0].centroid.x - 10.5f) < 0.01f);

                // 3. 3D Globe exact perspective silhouette clipping (no coastline vertex overhangs outside Earth circle!)
                gChart::ECharts ec(520.0f, 360.0f);
                std::string err;
                check(ec.setOptionJson(R"json({
                    "globe": { "viewControl": { "alpha": 18, "beta": 20 } },
                    "series": []
                })json", err));
                check(err.empty());
                (void)ec.toSvg();
                float globeCx = 0.0f, globeCy = 0.0f, globeR = 0.0f;
                int landPolys = 0;
                float maxLandDist = 0.0f;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (!el) continue;
                    if (el->type() == gChart::zr::ElementType::Circle && el->silent && globeR <= 0.0f) {
                        // First circle is atmosphere halo, second is Earth sphere
                    }
                    if (el->type() == gChart::zr::ElementType::Circle && el->silent) {
                        const auto& c = static_cast<const gChart::zr::Circle&>(*el);
                        // Earth sphere has stroke width > 0; halo has no stroke
                        if (c.style.hasStroke()) {
                            globeCx = c.cx; globeCy = c.cy; globeR = c.r;
                        }
                    }
                    if (el->type() == gChart::zr::ElementType::Polygon) {
                        ++landPolys;
                        const auto& pg = static_cast<const gChart::zr::Polygon&>(*el);
                        for (const auto& pt : pg.points) {
                            maxLandDist = (std::max)(maxLandDist, std::hypot(pt.x - globeCx, pt.y - globeCy));
                        }
                    }
                }
                check(globeR > 40.0f);
                check(landPolys >= 30);
                check(maxLandDist <= globeR + 2.5f); // Strictly bounded inside Earth silhouette!

                // 4. Built-in China 3D map renders with equirectangular proportions & back-face culled walls
                check(ec.setOptionJson(R"json({
                    "geo3D": { "viewControl": { "alpha": 36, "beta": 10 } },
                    "series": [{
                        "type": "map3D",
                        "map": "china",
                        "data": [{ "name": "北京", "value": 95 }, { "name": "广东", "value": 88 }]
                    }]
                })json", err, true));
                check(err.empty());
                (void)ec.toSvg();
                int map3dCaps = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Polygon && el->ecData.hasDatum && el->z == 5) {
                        ++map3dCaps; // baseZ(2) + layer(3) rooftop caps
                    }
                }
                check(map3dCaps >= 34);

                // 5. Stock K-Line + Volume 2-pane synced DataZoom + linked crosshair + OHLC tooltip + valueDim markers
                check(ec.setOptionJson(R"json({
                    "tooltip": { "trigger": "axis", "axisPointer": { "type": "cross" } },
                    "axisPointer": { "link": [{ "xAxisIndex": "all" }] },
                    "grid": [
                        { "left": "12%", "right": "6%", "top": "10%", "height": "48%" },
                        { "left": "12%", "right": "6%", "top": "66%", "height": "18%" }
                    ],
                    "xAxis": [
                        { "type": "category", "gridIndex": 0, "data": ["D1","D2","D3","D4"] },
                        { "type": "category", "gridIndex": 1, "data": ["D1","D2","D3","D4"] }
                    ],
                    "yAxis": [
                        { "type": "value", "gridIndex": 0, "scale": true },
                        { "type": "value", "gridIndex": 1 }
                    ],
                    "dataZoom": [{ "type": "slider", "xAxisIndex": [0, 1], "start": 0, "end": 100 }],
                    "series": [
                        {
                            "name": "StockK",
                            "type": "k",
                            "xAxisIndex": 0,
                            "yAxisIndex": 0,
                            "data": [[100,108,98,112],[108,104,101,110],[104,116,103,120],[116,112,110,118]],
                            "markPoint": { "data": [{ "type": "max", "valueDim": "highest", "name": "Peak" }] }
                        },
                        {
                            "name": "Vol",
                            "type": "bar",
                            "xAxisIndex": 1,
                            "yAxisIndex": 1,
                            "data": [500, 320, 740, 410]
                        }
                    ]
                })json", err, true));
                check(err.empty());
                (void)ec.toSvg();
                // Hover first candlestick bar and verify linked vertical crosshair across BOTH grids + OHLC tooltip
                gChart::zr::Vec2 candlePt{};
                bool foundCandle = false;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Rect && el->ecData.hasDatum &&
                        el->ecData.seriesName == "StockK") {
                        const auto br = el->getBoundingRect();
                        candlePt = {br.x + br.width * 0.5f, br.y + br.height * 0.5f};
                        foundCandle = true;
                        break;
                    }
                }
                check(foundCandle);
                ec.handlePointerMove(candlePt.x, candlePt.y);
                const std::string stockSvg = ec.toSvg();
                check(stockSvg.find("O:100") != std::string::npos);
                check(stockSvg.find("H:112") != std::string::npos);
                int crosshairLines = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Line && el->z == 14) ++crosshairLines;
                }
                // Grid 0 vertical + Grid 0 horizontal + Grid 1 linked vertical = 3 crosshair lines
                check(crosshairLines == 3);

                // 6. Western OHLC with dataset + array encode + Horizontal Candlestick
                check(ec.setOptionJson(R"json({
                    "dataset": {
                        "source": [
                            ["dt", "o", "c", "l", "h"],
                            ["01-02", 50, 56, 48, 58],
                            ["01-03", 56, 52, 50, 57]
                        ]
                    },
                    "xAxis": { "type": "category", "data": ["01-02", "01-03"] },
                    "yAxis": { "type": "value", "scale": true },
                    "series": [{ "name": "OHLC", "type": "ohlc", "encode": { "x": 0, "y": [1, 2, 3, 4] } }]
                })json", err, true));
                check(err.empty());
                (void)ec.toSvg();
                int ohlcHits = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Rect && el->ecData.hasDatum) ++ohlcHits;
                }
                check(ohlcHits == 2);

                check(ec.setOptionJson(R"json({
                    "xAxis": { "type": "value", "scale": true },
                    "yAxis": { "type": "category", "data": ["Q1", "Q2"] },
                    "series": [{ "type": "candlestick", "layout": "horizontal", "data": [[20, 35, 15, 40], [35, 28, 24, 38]] }]
                })json", err, true));
                check(err.empty());
                (void)ec.toSvg();
                int horizBodies = 0;
                for (const auto* el : ec.zrenderStorage().getDisplayList()) {
                    if (el && el->type() == gChart::zr::ElementType::Rect && el->ecData.hasDatum) ++horizBodies;
                }
                check(horizBodies == 2);
            }
        }
    }

    describe("public gUIkits and markdown contracts") {
        it("builds a Box-owned utility styled interactive chart") {
            gChart::Option opt;
            std::string error;
            check(gChart::parse_option(R"json({
                "title": { "text": "Quarterly Revenue" },
                "legend": { "show": true },
                "xAxis": { "type": "category", "data": ["Q1", "Q2"] },
                "yAxis": { "type": "value" },
                "series": [
                    { "name": "Direct", "type": "bar", "data": [40, 75] }
                ]
            })json", opt, error));

            gUIkits::Box box(nullptr);
            const auto view = gChart::api::create_guikits_chart(
                box, opt, {600.0f, 360.0f, "rev", "Quarterly Revenue"});
            check(static_cast<bool>(view));
            check(view.root != nullptr);
            check(view.plot != nullptr);
            check(view.plot->widget != nullptr);
        }

        it("does not expose a partial chart tree for invalid view options") {
            gChart::Option opt = gChart::Option::parse(
                R"({"xAxis":{"type":"category","data":["A"]},"yAxis":{"type":"value"},"series":[{"type":"bar","data":[10]}]})");
            gUIkits::Box box(nullptr);
            const auto bad = gChart::api::create_guikits_chart(box, opt, {-10.0f, 300.0f, "bad", "Bad"});
            check(!static_cast<bool>(bad));
            check(box.root() == nullptr);
        }

        it("appends only a verified series suffix and keeps one Markdown plot") {
            using gChart::api::PlotUpdate;
            std::unique_ptr<gUIkits::Widget> plot;
            const auto submit = [&](std::string_view text) {
                return gChart::api::update_markdown_chart(plot, text, 480, 300, {});
            };
            check(submit(R"({"series":[{"type":"line","data":[1,2]}]})") == PlotUpdate::Created);
            auto* identity = plot.get();
            const auto more = R"({"series":[{"type":"line","data":[1,2,3,4]}]})";
            check(submit(more) == PlotUpdate::Appended);
            check(submit(more) == PlotUpdate::Unchanged);
            check(submit(R"({"series":[{"type":"line","data":[1,5,3,4,6]}]})") == PlotUpdate::Replaced);
            check(submit(R"({"series":[{"type":"bar","data":[1,5,3,4,6,8]}]})") == PlotUpdate::Replaced);
            check(submit(R"({"animation":false,"series":{"type":"line","data":[1]}})") == PlotUpdate::Replaced);
            check(submit(R"({"animation":false,"series":{"type":"line","data":[1,2]}})") == PlotUpdate::Appended);
            check(plot.get() == identity);
            check(plot->motion_progress().value_or(-1) == 1.0f);
            check_throws_as(submit(R"({"series":[{"type":"line","data":[)"), std::invalid_argument);
            check(plot.get() == identity);
        }

        it("builds a markdown chart widget from ECharts JSON and rejects image symbols") {
            auto widget = gChart::api::create_markdown_chart(
                R"({"xAxis":{"type":"category","data":["A","B"]},"yAxis":{"type":"value"},"series":[{"type":"bar","data":[10,25]}]})",
                480.0f, 300.0f);
            check(widget != nullptr);

            bool rejected = false;
            try {
                (void)gChart::api::create_markdown_chart(
                    R"({"xAxis":{"type":"category","data":["A"]},"yAxis":{"type":"value"},"series":[{"type":"scatter","symbol":"image://local.png","data":[[0,10]]}]})",
                    480.0f, 300.0f);
            } catch (const std::invalid_argument&) {
                rejected = true;
            }
            check(rejected);
        }
    }

    context("declarative pipe formatters, C++ callbacks, and zero-JSON typed column fast-path") {
        it("formats declarative pipe templates and invokes custom C++ tooltip and axis label formatters") {
            check_equal(gChart::util::formatTemplate("{c|fixed(2)}", "S", "B", "12.3"), std::string("12.30"));
            check_equal(gChart::util::formatTemplate("{c|comma(2)}", "S", "B", "12345.6"), std::string("12,345.60"));
            check_equal(gChart::util::formatTemplate("{value|compact}", "", "", "2500000"), std::string("2.5M"));
            check_equal(gChart::util::formatTemplate("{c|currency($,2)}", "", "", "-1234.5"), std::string("-$1,234.50"));
            check_equal(gChart::util::formatTemplate("{c|percent(1)}", "", "", "42.56"), std::string("42.6%"));
            check_equal(gChart::util::formatTemplate("{c|sign(1)}", "", "", "8.25"), std::string("+8.2"));

            auto chart = gChart::init(640.0f, 360.0f);
            chart->setOption(gChart::Option::parse(R"json({
                "xAxis": { "type": "category", "data": ["Q1", "Q2", "Q3"] },
                "yAxis": { "type": "value", "axisLabel": { "formatter": "{value|compact}" } },
                "tooltip": { "trigger": "item" },
                "series": [{ "name": "Rev", "type": "bar", "data": [1500, 2800, 4200] }]
            })json"));
            const std::string svgPipe = chart->toSvg();
            check(svgPipe.find("K</text>") != std::string::npos);

            chart->setAxisLabelFormatter([](std::string_view dim, int, double v, std::string_view defLbl) {
                if (dim == "y") return "USD " + gChart::util::formatCompact(v, 0);
                return std::string(defLbl);
            });
            chart->setTooltipFormatter([](const gChart::HoverInfo& h) {
                return "CUSTOM:" + h.name + "=" + gChart::util::formatNumber(h.value, 0);
            });
            const std::string svgCb = chart->toSvg();
            check(svgCb.find("USD ") != std::string::npos);

            // Trigger hover on a bar and verify custom tooltip callback renders
            bool hovered = false;
            for (float y = 80.0f; y < 300.0f && !hovered; y += 10.0f) {
                for (float x = 80.0f; x < 580.0f && !hovered; x += 12.0f) {
                    if (chart->hitTest(x, y)) {
                        chart->handlePointerMove(x, y);
                        hovered = true;
                    }
                }
            }
            check(hovered);
            const std::string svgTip = chart->toSvg();
            check(svgTip.find("CUSTOM:") != std::string::npos);
        }

        it("ingests 100,000 typed numeric rows and incremental appends with zero JSON overhead") {
            auto chart = gChart::init(720.0f, 360.0f);
            chart->setOption(gChart::Option::parse(R"json({
                "xAxis": { "type": "value" },
                "yAxis": { "type": "value" },
                "series": [{ "name": "HighFreq", "type": "line", "sampling": "lttb", "showSymbol": false, "data": [] }]
            })json"));

            constexpr std::size_t kCount = 100000;
            gChart::TypedSeriesData bulk;
            bulk.columns.resize(2);
            bulk.columns[0].resize(kCount);
            bulk.columns[1].resize(kCount);
            for (std::size_t i = 0; i < kCount; ++i) {
                bulk.columns[0][i] = static_cast<double>(i);
                bulk.columns[1][i] = 100.0 + std::sin(static_cast<double>(i) * 0.01) * 25.0;
            }
            chart->setTypedSeriesData(0, std::move(bulk));
            const std::string svgBulk = chart->toSvg();
            check(svgBulk.find("<path") != std::string::npos);
            check_equal(chart->globalModel().getSeriesByIndex(0)->data().count(), kCount);

            gChart::TypedSeriesData extra;
            extra.columns = {{100000.0, 100001.0}, {132.0, 136.0}};
            chart->appendTypedData(0, extra);
            const std::string svgAppended = chart->toSvg();
            check(svgAppended.find("<path") != std::string::npos);
            check_equal(chart->globalModel().getSeriesByIndex(0)->data().count(), kCount + 2);

            // 4-column OHLC typed candlestick fast-path
            auto kline = gChart::init(640.0f, 360.0f);
            kline->setOption(gChart::Option::parse(R"json({
                "xAxis": { "type": "category" },
                "yAxis": { "type": "value", "scale": true },
                "series": [{ "name": "AAPL", "type": "candlestick", "data": [] }]
            })json"));
            gChart::TypedSeriesData ohlc;
            ohlc.columns = {
                {100.0, 106.0, 104.0},
                {106.0, 104.0, 112.0},
                {98.0,  101.0, 103.0},
                {109.0, 110.0, 115.0}
            };
            ohlc.labels = {"D1", "D2", "D3"};
            kline->setTypedSeriesData(0, std::move(ohlc));
            const std::string svgOhlc = kline->toSvg();
            check(svgOhlc.find("D1") != std::string::npos);
            check(svgOhlc.find("D3") != std::string::npos);
        }

        it("resolves intersecting 3D triangles via per-pixel ZBuffer3D and paints RasterSurface to gCanvas") {
            gChart::chart::detail3d::ZBuffer3D zb(120, 120);
            // Draw near green triangle first, then far red quad behind it, then intersecting blue triangle
            // True Z-buffer must keep green in front of red regardless of draw order!
            zb.rasterizePolygon(
                {{30.0f, 30.0f}, {90.0f, 30.0f}, {60.0f, 90.0f}},
                {5.0f, 5.0f, 5.0f},
                gChart::zr::Color{0.0f, 1.0f, 0.0f, 1.0f}, true, {}, 0.0f, 10);
            zb.rasterizePolygon(
                {{10.0f, 10.0f}, {110.0f, 10.0f}, {110.0f, 110.0f}, {10.0f, 110.0f}},
                {1.0f, 1.0f, 1.0f, 1.0f},
                gChart::zr::Color{1.0f, 0.0f, 0.0f, 1.0f}, true, {}, 0.0f, 20);
            // Center pixel (60, 50) must belong to near green triangle (id=10), corner (15, 15) to red (id=20)
            check_equal(zb.pick(60.0f, 50.0f), 10);
            check_equal(zb.pick(15.0f, 15.0f), 20);
            const std::size_t cp = (50U * 120U + 60U) * 4U;
            check_equal(zb.rgba()[cp + 0], static_cast<std::uint8_t>(0));
            check_equal(zb.rgba()[cp + 1], static_cast<std::uint8_t>(255));

            // Full ECharts-GL 3D scene emits a RasterSurface Z-buffer layer painted to gCanvas
            gChart::ECharts ec3d(320, 240);
            ec3d.setOption(gChart::Option::parse(R"json({
                "grid3D": { "boxWidth": 100, "boxDepth": 80 },
                "xAxis3D": { "type": "category", "data": ["A", "B"] },
                "yAxis3D": { "type": "category", "data": ["X", "Y"] },
                "zAxis3D": { "type": "value" },
                "series": [{ "type": "bar3D", "data": [[0, 0, 12], [1, 0, 28], [0, 1, 18], [1, 1, 35]] }]
            })json"));
            RecordingGCanvasContext gctx;
            ec3d.paint(gctx);
            const gChart::zr::RasterSurface* raster = nullptr;
            for (const auto* el : ec3d.zrenderStorage().getDisplayList()) {
                if (el && el->type() == gChart::zr::ElementType::RasterSurface) {
                    raster = static_cast<const gChart::zr::RasterSurface*>(el);
                    break;
                }
            }
            check(raster != nullptr);
            check(raster->pixelWidth > 0);
            check(raster->pixelHeight > 0);
            check_equal(raster->rgba.size(),
                        static_cast<std::size_t>(raster->pixelWidth) *
                            static_cast<std::size_t>(raster->pixelHeight) * 4U);
            check(!raster->invisible);
            check(!raster->ignore);
            check(!raster->zbufBacked);
            check(raster->getWorldOpacity() * raster->resolvedStyle().opacity > 0.001f);
            check(gctx.draws > 0);
            check_equal(gctx.imagesUpdated, 0);
            check_equal(gctx.imagesCreated, 1);
            // Second frame reuses the same GPU texture via update_data instead of allocating a new one
            ec3d.paint(gctx);
            check_equal(gctx.imagesCreated, 1);
            check(gctx.imagesUpdated >= 1);
        }
    }
}
