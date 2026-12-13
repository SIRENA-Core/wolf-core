#include "world.hpp"

#include <stdexcept>
#include <utility>

namespace wolf {
uint32_t TileSet::properties(uint32_t tile) const {
    if (tile < 100000) return flags.at(tile + 32);
    auto index = tile / 100000 - 1;
    if (index >= automatic.size()) throw std::runtime_error("Invalid automatic tile slot");
    return index ? flags.at(index) : 0x200; // transparent tile inherits the layer below
}

namespace {
Point adjacent(Point p, Facing direction) {
    switch (direction) {
    case Facing::up: --p.y; break;
    case Facing::down: ++p.y; break;
    case Facing::left: --p.x; break;
    case Facing::right: ++p.x; break;
    }
    return p;
}

uint32_t edge(Facing direction) {
    switch (direction) {
    case Facing::down: return 1;
    case Facing::left: return 2;
    case Facing::right: return 4;
    case Facing::up: return 8;
    }
    throw std::runtime_error("Invalid facing");
}

bool inside(const Map& m, Point p) {
    return p.x >= 0 && p.y >= 0 && uint32_t(p.x) < m.width && uint32_t(p.y) < m.height;
}

uint32_t blocked(const Map& m, const TileSet& set, Point p) {
    for (auto layer = m.layers; layer > 0; --layer) {
        auto bits = set.properties(m.tile(p.x, p.y, layer - 1));
        if (bits & 0x200) continue;
        // Whole-cell movement only. Require all four subcells on quarter tiles.
        if (bits & 0x20) return (bits & 15) == 15 ? 0 : 15;
        return bits & 15;
    }
    return 0;
}
} // namespace

World::World(fs::path root, Destination destination)
    : data(std::move(root)), place(std::move(destination)),
      set(read_tileset(data, place.map.tileset)), db(data),
      hero(db.state.at(0).strings.at(db.state.at(6).numbers.at(0).at(1)).at(2)),
      player{int(place.x), int(place.y)} {}

void World::enable_sample_quest() {
    auto& state = db.state;
    if (place.name != "SampleMapA.mps" || state.at(0).name != "主人公ステータス" ||
        state.at(6).name != "パーティー情報" || state.at(6).numbers.at(0).at(1) != 12)
        throw std::runtime_error("Quest preview requires the official sample");
    state.at(0).numbers.at(12).at(0) = 10;
    state.at(6).numbers.at(0).at(0) = 1;
}

const Event* World::event_at(Point p) const {
    for (const auto& e : place.map.events) {
        if (e.x == uint32_t(p.x) && e.y == uint32_t(p.y) && active_page(e)) return &e;
    }
    return nullptr;
}

bool World::can_stand(Point p) const {
    if (!inside(place.map, p) || blocked(place.map, set, p) == 15) return false;
    const auto* e = event_at(p);
    if (!e) return true;
    const auto& page = *active_page(*e);
    return page.chip < 0 && page.graphic.empty();
}

bool World::can_move(Point from, Facing dir) const {
    auto to = adjacent(from, dir);
    auto reverse = Facing(10 - int(dir));
    const auto& m = place.map;
    return inside(m, from) && can_stand(to) &&
           !(blocked(m, set, from) & edge(dir)) && !(blocked(m, set, to) & edge(reverse));
}

bool World::step(Facing dir) {
    if (talking()) return false;
    facing = dir;
    if (!can_move(player, dir)) return false;
    player = adjacent(player, dir);
    return true;
}

void World::dismiss() {
    shop_result = -1;
    wake = 0;
    pictures.clear();
    frames.clear();
    speaker.clear();
    message.clear();
    options.clear();
    selection = 0;
    unsupported = 0;
}

void World::trigger(const Event& event) {
    dismiss();
    speaker = event.name;
    event_id = event.id;
    frames.push_back({active_page(event)->commands, 0, 0});
    resume();
}

void World::update(uint64_t milliseconds) {
    clock = milliseconds * 60;
    effects.now = clock;
    if (waiting() && clock >= wake) {
        // Keep fractional frame time across waits, but never replay a backlog
        // of sounds after the window has been suspended.
        const auto current = clock;
        if (clock - wake < 1000) clock = wake;
        wake = 0;
        resume();
        clock = current;
    }
}

void World::resume() {
    message.clear();
    if (unsupported) return dismiss();
    if (!options.empty()) {
        const int indent = frames.back().indent + 1;
        frames.push_back({std::move(options.at(selection).commands), 0, indent});
        options.clear();
        selection = 0;
    }
    unsigned budget = 10000;
    while (!frames.empty()) {
        auto& frame = frames.back();
        if (frame.pc == frame.program.size() || !frame.program[frame.pc].opcode) {
            if (frame.repeats == -1 || frame.repeats > 1) {
                if (!budget--) {
                    unsupported = frame.repeats == -1 ? 170 : 179;
                    return;
                }
                if (frame.repeats > 1) --frame.repeats;
                frame.pc = 0;
                continue;
            }
            finish_frame();
            continue;
        }
        const auto& cmd = frame.program[frame.pc];
        if (!budget-- || frames.size() > 64 || cmd.indent != frame.indent) {
            unsupported = cmd.opcode;
            return;
        }
        if (cmd.opcode == 102) {
            options = read_choices(frame.program, frame.pc);
            try {
                for (auto& option : options) option.label = expand(option.label);
            } catch (const std::invalid_argument&) {
                options.clear();
                unsupported = cmd.opcode;
            }
            return;
        }
        ++frame.pc;
        const auto opcode = cmd.opcode;
        if (opcode == 101) {
            try {
                if (!cmd.texts.empty()) message = expand(cmd.texts.front());
            } catch (const std::invalid_argument&) {
                unsupported = opcode;
                return;
            }
            if (!message.empty()) return;
            continue;
        }
        if (opcode == 130) {
            auto next = transfer(data, cmd.args);
            if (next.map.tileset != place.map.tileset) set = read_tileset(data, next.map.tileset);
            place = std::move(next);
            effects = {};
            effects.now = clock;
            player = {int(place.x), int(place.y)};
            return dismiss();
        }
        if (!execute(cmd)) {
            unsupported = opcode;
            return;
        }
        if (waiting() || shopping()) return;
    }
    dismiss();
}

void World::arrive(Point from) {
    for (const auto& e : place.map.events) {
        const auto* active = active_page(e);
        if (!active || active->trigger != 3) continue;
        const auto& page = *active;
        // Sample trigger extents are in half steps. Fire once on entering the area.
        auto covers = [&](Point p) {
            auto x = uint32_t(p.x), y = uint32_t(p.y);
            return (x > e.x ? x - e.x : e.x - x) <= page.range_x / 2u &&
                   (y > e.y ? y - e.y : e.y - y) <= page.range_y / 2u;
        };
        if (covers(player) && !covers(from)) return trigger(e);
    }
}

void World::interact() {
    if (waiting()) return;
    if (shopping()) {
        auto* dest = variable(shop_result);
        if (!dest) return dismiss();
        if (selection + 1 == options.size()) *dest = -100;
        else {
            const auto& entry = db.state.at(19).numbers.at(selection);
            if (!entry.at(1) || entry.at(2) > money()) return;
            db.state.at(18).numbers.at(61).at(0) = int(selection);
            *dest = int(selection);
        }
        shop_result = -1;
        options.clear();
        selection = 0;
    }
    if (talking()) return resume();
    auto target = adjacent(player, facing);
    auto e = event_at(target);
    if (!e && inside(place.map, target)) {
        const auto& m = place.map;
        for (uint32_t l = 0; l < m.layers; ++l) {
            if (set.properties(m.tile(target.x, target.y, l)) & 0x80) {
                e = event_at(adjacent(target, facing));
                break;
            }
        }
    }
    if (e && active_page(*e)->trigger == 0) trigger(*e);
}
} // namespace wolf
