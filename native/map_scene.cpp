#include "map_scene.hpp"
#include <algorithm>
#include <stdexcept>

namespace wolf {
namespace {
constexpr int size = 16;
}

void MapScene::chip(uint32_t tile, int x, int y, uint64_t time) {
    if (tile < 100000) {
        blit(world.set.base, int(tile % 8) * size, int(tile / 8) * size, x, y, size, size);
        return;
    }
    auto index = tile / 100000 - 1;
    if (!index) return;
    const auto& file = world.set.automatic.at(index);
    const auto sheet = dimensions(file);
    if (sheet.x % size || sheet.y != 5 * size) throw std::runtime_error("Unsupported autotile");
    int frame = int((time / 240) % (sheet.x / size));
    constexpr int divisors[] = {1000, 100, 10, 1};
    for (int i = 0; i < 4; ++i) {
        int ox = i % 2 * 8, oy = i / 2 * 8;
        int mode = int(tile / divisors[i] % 10);
        blit(file, frame * size + ox, mode * size + oy, x + ox, y + oy, 8, 8);
    }
}

void MapScene::actor(const std::string& file, int direction, int pattern, int x, int y, uint8_t opacity,
                  const Event* event) {
    const auto sheet = dimensions(file);
    if (sheet.x % 6 || sheet.y % 4) throw std::runtime_error("Expected a 6 by 4 character sheet");
    int w = sheet.x / 6, h = sheet.y / 4;
    // Numpad directions. Cardinal and diagonal poses occupy separate sets of three columns.
    constexpr int rows[] = {0, 0, 0, 1, 1, 0, 2, 2, 3, 3};
    if (direction < 1 || direction > 9) direction = 2;
    int col = (direction % 2) * 3 + std::clamp(pattern, 0, 2);
    const auto& fx = world.effects;
    auto shift = event ? fx.offset(event->id) : Point{};
    blit(file, col * w, rows[direction] * h, x + (size - w) / 2 + shift.x, y + size - h + shift.y,
         w, h, opacity, event && event->id == fx.flashing ? 1 - fx.flash.progress(fx.now) : 0);
}

void MapScene::step(Facing dir, uint64_t now) {
    if (moving) return;
    previous = world.player;
    moving = world.step(dir);
    if (moving) {
        trail.insert(trail.begin(), previous);
        if (trail.size() > world.followers.size() + 1) trail.pop_back();
        started = now;
        stride = 2 - stride;
    }
}

void MapScene::update(uint64_t now) {
    world.update(now);
    if (moving && now - started >= duration) {
        moving = false;
        auto before = world.place.name;
        world.arrive(previous);
        if (world.place.name != before) trail.clear();
    }
}

void MapScene::draw_map(int view_w, int view_h, uint64_t now) {
    const auto& m = world.place.map;
    int px = world.player.x * size, py = world.player.y * size;
    int pattern = 1;
    if (moving) {
        int phase = std::min(int(now - started), int(duration));
        px += (previous.x - world.player.x) * (size - phase * size / int(duration));
        py += (previous.y - world.player.y) * (size - phase * size / int(duration));
        if (phase >= 30 && phase < 130) pattern = stride;
    }
    auto origin = [](int center, int pixels, int extent) {
        if (pixels < extent) return (pixels - extent) / 2;
        return std::clamp(center + size/2 - extent/2, 0, pixels - extent);
    };
    camera = {origin(px, int(m.width)*size, view_w), origin(py, int(m.height)*size, view_h)};
    auto layers = [&](bool above) {
        for (int y = std::max(0, camera.y / size); y < int(m.height) && y*size < camera.y + view_h; ++y) {
            for (int x = std::max(0, camera.x / size); x < int(m.width) && x*size < camera.x + view_w; ++x) {
                bool front = false;
                for (uint32_t l = 0; l < m.layers; ++l) {
                    auto id = m.tile(x, y, l);
                    auto flags = world.set.properties(id);
                    front |= (flags & 0x10) || ((flags & 0x100) && y * size >= py);
                    if (above == front) chip(id, x*size - camera.x, y*size - camera.y, now);
                }
            }
        }
    };
    layers(false);
    // Move each follower along the previous party member's path. After a
    // transfer, reveal them one at a time as the leader leaves the entrance.
    for (size_t i = std::min(world.followers.size(), trail.size()); i > 0; --i) {
        if (world.followers[i-1].empty()) continue;
        const Point end = trail[i-1];
        const Point start = i < trail.size() ? trail[i] : end;
        const auto toward = i > 1 ? trail[i-2] : world.player;
        auto delta = moving && start != end ? Point{end.x-start.x, end.y-start.y}
                                           : Point{toward.x-end.x, toward.y-end.y};
        int direction = delta.x ? (delta.x > 0 ? 6 : 4) : (delta.y > 0 ? 2 : 8);
        int remain = moving ? size - int(std::min(now-started, duration) * size / duration) : 0;
        actor(world.followers[i-1], direction, pattern,
              end.x*size + (start.x-end.x)*remain - camera.x,
              end.y*size + (start.y-end.y)*remain - camera.y, 255);
    }
    bool player_drawn = false;
    auto draw_player = [&] {
        actor(world.hero, int(world.facing), pattern, px - camera.x, py - camera.y, 255);
        player_drawn = true;
    };
    for (uint32_t y = 0; y < m.height; ++y) {
        if (!player_drawn && int(y)*size > py) draw_player();
        for (const auto& event : m.events) {
            if (event.y != y || event.x >= m.width) continue;
            auto active = world.active_page(event);
            if (!active) continue;
            const auto& page = *active;
            int sx = int(event.x) * size - camera.x, sy = int(y) * size - camera.y;
            if (!page.graphic.empty())
                actor(page.graphic, page.direction, page.pattern, sx, sy, page.opacity, &event);
            else if (page.chip >= 0) chip(page.chip, sx, sy, now);
        }
    }
    if (!player_drawn) draw_player();
    layers(true);
}

} // namespace wolf
