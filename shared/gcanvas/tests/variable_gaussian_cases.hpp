#pragma once

#include <gcanvas/context.hpp>
#include <gcanvas/shader_assets.hpp>
#include <nlohmann/json.hpp>
#include <array>
#include <cmath>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace gcanvas::test
{
inline ShaderAsset load_variable_gaussian_asset()
{
    const std::string root = GCANVAS_GAUSSIAN17_GPU_ASSET_DIR;
    const auto read = [&](const std::string& relative) {
        std::ifstream file(root + "/" + relative, std::ios::binary);
        if (!file) throw std::runtime_error("Missing actual compiled Gaussian17 asset: " + relative);
        return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    };
    const auto manifest = read("manifest.json");
    const auto parsed = nlohmann::json::parse(manifest);
    const auto payload = [&](const char* name) {
        return read(parsed.at("artifacts").at(name).at("path").get<std::string>());
    };
    const auto spv = payload("fragment.spv"), gl = payload("fragment.glsl410"),
               es = payload("fragment.essl300");
    return ShaderAsset::from_memory(manifest, {spv, gl, es});
}

template<class Render, class Expect>
void verify_variable_gaussian_frames(Context& canvas, const ShaderAsset& asset,
                                     Render render, Expect expect)
{
    if (!canvas.layer_limits().gaussian17)
        throw std::runtime_error("Variable Gaussian capability missing");
    const auto reject = [&](const ShaderAsset& candidate, int radius, double sigma) {
        bool denied = false;
        try { canvas.begin_gaussian_layer(1.0f, candidate, radius, sigma); }
        catch (const std::invalid_argument&) { denied = true; }
        if (!denied) throw std::runtime_error("Invalid variable Gaussian accepted");
    };
    reject(shader::gaussian5_asset(), 2, 1.0);
    reject(asset, -1, 1.0);
    reject(asset, 9, 1.0);
    reject(asset, 2, 0.0);
    reject(asset, 2, 9.0);
    struct Impulse { int x, y, radius; double sigma; };
    const std::array<Impulse, 2> impulses{{{0, 5, 2, 1.0}, {24, 23, 8, 3.0}}};
    canvas.set_clear_color(color(0, 0, 0, 0));
    for (const auto& impulse : impulses)
    {
        canvas.begin_gaussian_layer(1.0f, asset, impulse.radius, impulse.sigma);
        canvas.set_fill_color(color(255, 255, 255, 255));
        canvas.fill_rect(impulse.x, impulse.y, 1, 1);
        canvas.end_layer();
    }
    bool budget_rejected = false;
    try { canvas.begin_gaussian_layer(1.0f, asset, 0, 1.0); }
    catch (const std::length_error&) { budget_rejected = true; }
    if (!budget_rejected) throw std::runtime_error("Variable Gaussian worst-case work not enforced");
    const auto pixels = render();
    // Independent full-frame impulse oracle with RGBA8 rounding after each
    // axis. The disjoint footprints also detect stale or shared parameters.
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x)
        {
            int expected = 0;
            for (const auto& impulse : impulses)
            {
                const int dx = std::abs(x - impulse.x), dy = std::abs(y - impulse.y);
                if (dx > impulse.radius || dy > impulse.radius) continue;
                const auto weight = [&](int d) {
                    const double q = static_cast<double>(d) / impulse.sigma;
                    return std::exp(-0.5 * q * q);
                };
                double total = 0.0;
                for (int k = -impulse.radius; k <= impulse.radius; ++k) total += weight(k);
                const auto h = std::lround(255.0 * weight(dx) / total);
                expected += static_cast<int>(std::lround(h * weight(dy) / total));
            }
            expect(pixels, x, y, {expected, expected, expected, expected});
        }

    // A later frame may change radius without changing shader identity.
    // An empty filtered sibling must not leak stale scratch color.
    canvas.begin_gaussian_layer(1.0f, asset, 0, 1.0);
    canvas.set_fill_color(color(255, 255, 255, 255));
    canvas.fill_rect(12, 12, 1, 1);
    canvas.end_layer();
    canvas.begin_gaussian_layer(1.0f, asset, 8, 3.0);
    canvas.end_layer();
    const auto identity = render();
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x)
        {
            const int value = x == 12 && y == 12 ? 255 : 0;
            expect(identity, x, y, {value, value, value, value});
        }
}

} // namespace gcanvas::test
