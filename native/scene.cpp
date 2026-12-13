#include "scene.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace wolf {
namespace {
constexpr int size = 16;
void check(bool ok) {
    if (!ok) throw std::runtime_error(SDL_GetError());
}
} // namespace

Scene::Scene(SDL_Renderer* r, fs::path data, Destination start)
    : MapScene(std::move(data), std::move(start)), renderer(r) {}

SDL_Texture* Scene::texture(const std::string& name) {
    auto found = textures.find(name);
    if (found != textures.end()) return found->second.get();
    auto file = asset(world.data, name, ".png");
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> pixels(
        SDL_LoadPNG(utf8(file).c_str()), SDL_DestroySurface);
    check(pixels != nullptr);
    Texture t(SDL_CreateTextureFromSurface(renderer, pixels.get()), SDL_DestroyTexture);
    check(t != nullptr);
    check(SDL_SetTextureScaleMode(t.get(), SDL_SCALEMODE_NEAREST));
    return textures.emplace(name, std::move(t)).first->second.get();
}

Point Scene::dimensions(const std::string& file) {
    auto* sheet = texture(file);
    return {sheet->w, sheet->h};
}

void Scene::blit(const std::string& file, int u, int v, int x, int y, int w, int h,
                 uint8_t opacity, float strength) {
    auto* sheet = texture(file);
    if (u < 0 || v < 0 || u + w > sheet->w || v + h > sheet->h)
        throw std::runtime_error("Sprite outside image");
    SDL_FRect src{float(u), float(v), float(w), float(h)};
    SDL_FRect dst{float(x), float(y), float(w), float(h)};
    auto paint = [&] { check(SDL_RenderTexture(renderer, sheet, &src, &dst)); };
    check(SDL_SetTextureAlphaMod(sheet, opacity));
    paint();
    if (strength > 0) {
        const auto& fx = world.effects;
        SDL_BlendMode mode;
        check(SDL_GetTextureBlendMode(sheet, &mode));
        check(SDL_SetTextureBlendMode(sheet, SDL_BLENDMODE_ADD));
        auto tint = [&](int channel) { return uint8_t(fx.tint[channel] * 255 / 100); };
        check(SDL_SetTextureColorMod(sheet, tint(0), tint(1), tint(2)));
        check(SDL_SetTextureAlphaMod(sheet, uint8_t(opacity * strength)));
        paint();
        check(SDL_SetTextureColorMod(sheet, 255, 255, 255));
        check(SDL_SetTextureAlphaMod(sheet, opacity));
        check(SDL_SetTextureBlendMode(sheet, mode));
    }
}

SDL_FRect Scene::projection() const {
    const auto& fx = world.effects;
    const float zoom = fx.scale();
    const auto shift = fx.offset();
    return {2.f * (shift.x + fx.center.x * (1 - zoom)),
            2.f * (shift.y + fx.center.y * (1 - zoom)), 640 * zoom, 480 * zoom};
}

Point Scene::screen_cell(float x, float y) const {
    const auto rect = projection();
    const SDL_FPoint point{x, y};
    if (!SDL_PointInRectFloat(&point, &rect)) return {-1, -1};
    float scale = rect.w / (overview ? 640.f : 320.f);
    return {int(std::floor(((x - rect.x) / scale + camera.x) / size)),
            int(std::floor(((y - rect.y) / scale + camera.y) / size))};
}

void Scene::draw(SDL_FRect viewport, uint64_t now) {
    int scale = overview ? 1 : 2;
    int view_w = int(viewport.w) / scale, view_h = int(viewport.h) / scale;
    // Keep sprite copies at native resolution even when switching zoom levels.
    if (!canvas || canvas->w != view_w || canvas->h != view_h) {
        canvas.reset(SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET,
                                       view_w, view_h));
        check(canvas != nullptr);
        check(SDL_SetTextureScaleMode(canvas.get(), SDL_SCALEMODE_NEAREST));
    }
    check(SDL_SetRenderTarget(renderer, canvas.get()));
    check(SDL_SetRenderDrawColor(renderer, 8, 14, 20, 255));
    check(SDL_RenderClear(renderer));

    draw_map(view_w, view_h, now);
    check(SDL_SetRenderTarget(renderer, nullptr));
    auto target = projection();
    target.x += viewport.x;
    target.y += viewport.y;
    SDL_Rect clip{int(viewport.x), int(viewport.y), int(viewport.w), int(viewport.h)};
    check(SDL_SetRenderClipRect(renderer, &clip));
    check(SDL_RenderTexture(renderer, canvas.get(), nullptr, &target));
    check(SDL_SetRenderClipRect(renderer, nullptr));
}
} // namespace wolf
