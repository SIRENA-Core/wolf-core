#pragma once
#include "world.hpp"
#include <utility>

namespace wolf {
// Scene state, layer ordering and sprite addressing are shared by the two hosts.
class MapScene {
    Point previous{};
    std::vector<Point> trail; // preceding leader cells, newest first
    uint64_t started = 0;
    int stride = 0;
    bool moving = false;
    void chip(uint32_t tile, int x, int y, uint64_t time, uint8_t opacity = 255);
    void actor(const std::string& file, int direction, int pattern, int x, int y, uint8_t opacity,
               std::optional<int64_t> id = {}, bool airborne = false);
protected:
    Point camera{};
    virtual Point dimensions(const std::string& file) = 0;
    virtual void blit(const std::string& file, int u, int v, int x, int y, int w, int h,
                      uint8_t opacity = 255, float flash = 0) = 0;
    void draw_map(int view_w, int view_h, uint64_t now);
public:
    World world;
    static constexpr uint64_t duration = World::step_ms;
    MapScene(fs::path data, Destination start) : world(std::move(data), std::move(start)) {}
    explicit MapScene(World&& session) : world(std::move(session)) {}
    virtual ~MapScene() = default;
    bool walking() const { return moving; }
    void step(Facing dir, uint64_t now);
    void update(uint64_t now);
    void reposition(Point cell) {
        world.player = cell;
        trail.clear();
    }
};
} // namespace wolf
