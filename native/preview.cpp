#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3_ttf/SDL_ttf.h>
#include "scene.hpp"
#include "audio.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <memory>
#include <source_location>
#include <stdexcept>
#include <utility>

namespace {
namespace fs = std::filesystem;
using namespace wolf;

constexpr SDL_Color ink{238, 243, 248, 255}, muted{165, 183, 203, 255};
constexpr SDL_Color bg{14, 23, 33, 255}, panel{25, 39, 54, 255};
constexpr SDL_Color mint{110, 227, 190, 255}, gold{255, 193, 100, 255};
constexpr SDL_FRect viewport{28, 78, 640, 480};

void check(bool ok) {
    if (!ok) throw std::runtime_error(SDL_GetError());
}

template<auto release, class T>
auto own(T* p) {
    check(p != nullptr);
    return std::unique_ptr<T, decltype(release)>(p, release);
}

auto font(float size) {
    const char* file = SDL_getenv("WOLF_FONT");
    if (!file) file = "C:/Windows/Fonts/msyh.ttc";
    return own<TTF_CloseFont>(TTF_OpenFont(file, size));
}

auto load_title(SDL_Renderer* renderer, const fs::path& path) {
    auto image = own<SDL_DestroySurface>(SDL_LoadPNG(utf8(path).c_str()));
    if (image->w > 640 || image->h > 480) throw std::runtime_error("Title exceeds viewport");
    auto texture = own<SDL_DestroyTexture>(SDL_CreateTextureFromSurface(renderer, image.get()));
    check(SDL_SetTextureScaleMode(texture.get(), SDL_SCALEMODE_NEAREST));
    return texture;
}

class Preview {
    SDL_Renderer* renderer;
    fs::path data;
    Title title;
    decltype(font(16)) normal = font(17), small = font(15), heading = font(23);
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> image;
    std::optional<Branch> branch;
    std::optional<Scene> scene;
    Audio audio;
    bool quest_preview = false;
    decltype(font(16)) caption = font(24);
    uint64_t now = 0;
    size_t selected = 0, position = 0;
    std::string hover;
    bool exploring() const { return scene && position >= branch->messages.size(); }

    void color(SDL_Color c) {
        check(SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a));
    }
    void fill(SDL_FRect rect, SDL_Color c) {
        color(c);
        check(SDL_RenderFillRect(renderer, &rect));
    }
    void text(float x, float y, const std::string& s, SDL_Color c,
              TTF_Font* face, int wrap = 0) {
        if (s.empty()) return;
        auto surface = own<SDL_DestroySurface>(
            TTF_RenderText_Blended_Wrapped(face, s.data(), s.size(), c, wrap));
        auto texture = own<SDL_DestroyTexture>(SDL_CreateTextureFromSurface(renderer, surface.get()));
        SDL_FRect dest{x, y, float(surface->w), float(surface->h)};
        check(SDL_RenderTexture(renderer, texture.get(), nullptr, &dest));
    }
    static SDL_FRect menu_button(size_t i) {
        return {718, 190 + float(i) * 57, 278, 47};
    }
    static constexpr SDL_FRect next_button{718, 486, 278, 48};
    static constexpr size_t page_size = 6;
    static constexpr SDL_FRect prev_page{848, 143, 68, 35}, next_page{928, 143, 68, 35};

    void button(SDL_FRect r, const std::string& label, bool active) {
        fill(r, active ? mint : bg);
        auto* face = label.size() > 39 ? small.get() : normal.get();
        text(r.x + 12, r.y + (label.size() > 45 ? 2 : 11), label, active ? bg : ink, face, 230);
        if (active) text(r.x + r.w - 36, r.y + 10, "→", bg, normal.get());
    }
    void play_sounds() {
        auto& sounds = scene->world.sounds;
        for (const auto& effect : sounds) {
            try {
                audio.play(data, effect);
            } catch (const std::exception& ex) {
                SDL_Log("Sound playback failed: %s", ex.what());
            }
        }
        sounds.clear();
    }
    void draw_pictures() {
        if (scene->world.pictures.empty()) return;
        SDL_Rect area{int(viewport.x), int(viewport.y), int(viewport.w), int(viewport.h)};
        check(SDL_SetRenderClipRect(renderer, &area));
        for (const auto& [id, picture] : scene->world.pictures) {
            if (picture.text.empty()) continue;
            auto surface = own<SDL_DestroySurface>(TTF_RenderText_Blended_Wrapped(
                caption.get(), picture.text.data(), picture.text.size(), ink, 0));
            auto label = own<SDL_DestroyTexture>(SDL_CreateTextureFromSurface(renderer, surface.get()));
            SDL_FRect rect{viewport.x + 2.f * picture.position.x - surface->w / 2.f,
                           viewport.y + 2.f * picture.position.y - surface->h / 2.f,
                           float(surface->w), float(surface->h)};
            fill({rect.x - 8, rect.y - 3, rect.w + 16, rect.h + 6}, bg);
            check(SDL_RenderTexture(renderer, label.get(), nullptr, &rect));
        }
        check(SDL_SetRenderClipRect(renderer, nullptr));
    }
    void draw_explorer() {
        auto& world = scene->world;
        const auto& m = world.place.map;
        text(718, 104, world.talking() ? world.speaker : world.place.name, mint,
             world.talking() && world.speaker.size() > 33 ? normal.get() : heading.get(), 278);
        if (!world.options.empty()) {
            size_t start = (world.selection / page_size) * page_size;
            text(718, 154, "选项   " + std::to_string(world.selection + 1) + " / " +
                 std::to_string(world.options.size()), muted, small.get());
            if (world.options.size() > page_size) {
                fill(prev_page, bg);
                fill(next_page, bg);
                text(prev_page.x + 11, prev_page.y + 7, "上一页", start ? mint : muted, small.get());
                text(next_page.x + 11, next_page.y + 7, "下一页",
                     start + page_size < world.options.size() ? mint : muted, small.get());
            }
            for (size_t i = start; i < std::min(start + page_size, world.options.size()); ++i)
                button(menu_button(i - start), world.options[i].label, i == world.selection);
            return;
        }
        if (world.waiting()) {
            text(718, 166, "事件播放中", ink, normal.get());
            text(718, 206, "Esc / X    结束事件", muted, small.get());
            return;
        }
        if (!world.message.empty()) {
            text(718, 166, world.message, ink, normal.get(), 276);
        } else if (world.unsupported) {
            text(718, 166, "已停在指令 " + std::to_string(world.unsupported) +
                 "。\n后续事件尚未执行。", muted, normal.get(), 276);
        } else {
            text(718, 161, "方向键 / WASD    行走\nEnter / Z    面向角色交谈\nTab    切换全图\nEsc / X    返回标题",
                 ink, normal.get(), 276);
            text(718, 273, "Ctrl + 单击    调试定位", muted, small.get());
            text(718, 319, "位置    " + std::to_string(world.player.x) + ", " +
                 std::to_string(world.player.y), gold, normal.get());
            text(718, 360, "地图    " + std::to_string(m.width) + " × " +
                 std::to_string(m.height) + "    /    " + std::to_string(m.events.size()) +
                 " 个事件", muted, small.get());
            auto item = world.inventory();
            if (!item.empty()) text(718, 406, "持有    " + item, mint, normal.get(), 270);
        }
        button(next_button, world.talking() ? "继续" : (scene->overview ? "跟随角色" : "查看全图"), true);
    }

public:
    Preview(SDL_Renderer* r, fs::path root)
        : renderer(r), data(std::move(root)), title(read_title(data)),
          image(load_title(renderer, title.image)) {
        if (title.choices.size() > 6) throw std::runtime_error("Too many choices for preview");
        TTF_SetFontWrapAlignment(caption.get(), TTF_HORIZONTAL_ALIGN_CENTER);
    }

    void draw() {
        color(bg);
        check(SDL_RenderClear(renderer));
        text(28, 21, "WOLF", mint, heading.get());
        text(126, 27, scene ? "地图预览    /    " + scene->world.place.name :
             "标题事件预览    /    TitleMap.mps", ink, normal.get());
        text(775, 29, quest_preview ? "任务调试    /    10 级开局 · 只读" :
             "C++   /   SDL3    ·    只读", quest_preview ? gold : muted, small.get());
        fill(viewport, {8, 14, 20, 255});
        fill({692, 78, 330, 480}, panel);
        if (scene) {
            scene->draw(viewport, now);
            draw_pictures();
        } else {
            const float scale = std::floor(std::min(viewport.w / float(image->w),
                                                     viewport.h / float(image->h)));
            const float w = float(image->w) * scale, h = float(image->h) * scale;
            SDL_FRect dest{viewport.x + (viewport.w-w)/2, viewport.y + (viewport.h-h)/2, w, h};
            check(SDL_RenderTexture(renderer, image.get(), nullptr, &dest));
        }
        if (exploring()) {
            draw_explorer();
        } else if (!branch) {
            text(718, 104, "选择分支", ink, heading.get());
            text(718, 145, "指令 102    /    显示选项", muted, small.get());
            for (size_t i = 0; i < title.choices.size(); ++i)
                button(menu_button(i), title.choices[i].label, i == selected);
        } else {
            text(718, 104, title.choices[selected].label, mint, heading.get());
            if (position < branch->messages.size()) {
                text(718, 152, "对白    " + std::to_string(position+1) + " / " +
                     std::to_string(branch->messages.size()), muted, small.get());
                text(718, 193, branch->messages[position], ink, normal.get(), 276);
            } else if (branch->common_call) {
                std::string args;
                for (auto arg : *branch->common_call) args += "  " + std::to_string(arg);
                text(718, 174, "公共事件调用\n" + args + "\n\n尚未执行公共事件，未读取存档。", ink,
                     normal.get(), 276);
            } else {
                text(718, 174, "此分支没有可预览的对白。", muted, normal.get());
            }
            button(next_button, position + 1 < branch->messages.size() ? "下一句" :
                   (scene ? "进入地图" : "返回标题"), true);
        }
        text(28, 582, exploring() && scene->world.waiting() ? "Esc   结束事件" :
             exploring() && scene->world.talking() ?
             "↑ ↓   选择       Z   确认       Esc   结束交谈" :
             exploring() ? "方向键   行走       Z   交互       Tab   视图" :
             branch ? "Enter / Z   继续       Esc / X   返回标题"
                             : "↑ ↓   选择       Enter / Z   确认       鼠标点击选项", muted, small.get());
        if (scene)
            text(425, 582, hover.empty() ? "悬停查看事件" : hover, gold, small.get());
    }

    void back() {
        audio.stop();
        scene.reset();
        branch.reset();
        position = 0;
        hover.clear();
    }
    bool advance() {
        if (!branch) {
            branch = preview_branch(data, title.choices.at(selected));
            if (branch->target) {
                scene.emplace(renderer, data, std::move(*branch->target));
                if (quest_preview) scene->world.enable_sample_quest();
                branch->target.reset();
            }
            return !branch->quit;
        }
        if (exploring()) {
            if (!scene->walking()) scene->world.interact();
            play_sounds();
        } else if (++position >= branch->messages.size() && !scene) back();
        return true;
    }
    void tick(uint64_t time, bool held = false) {
        now = time;
        if (!exploring()) return;
        scene->update(now);
        play_sounds();
        if (!held || scene->walking() || scene->world.talking()) return;
        auto keys = SDL_GetKeyboardState(nullptr);
        if (keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_W]) key(SDLK_UP);
        else if (keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A]) key(SDLK_LEFT);
        else if (keys[SDL_SCANCODE_DOWN] || keys[SDL_SCANCODE_S]) key(SDLK_DOWN);
        else if (keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D]) key(SDLK_RIGHT);
    }
    bool animated() const { return scene.has_value(); }
    int next_frame_ms() const {
        if (scene && (scene->walking() || scene->world.waiting() || scene->world.effects.animated()))
            return 16;
        return int(240 - now % 240);
    }
    bool key(SDL_Keycode k) {
        if (k == SDLK_ESCAPE || k == SDLK_X) {
            if (exploring() && scene->world.talking()) {
                scene->world.dismiss();
                audio.stop();
            }
            else back();
            return true;
        }
        if (k == SDLK_RETURN || k == SDLK_Z || k == SDLK_SPACE) return advance();
        if (exploring()) {
            auto& world = scene->world;
            if (!world.options.empty()) {
                const auto count = world.options.size();
                if (k == SDLK_DOWN || k == SDLK_S) world.selection = (world.selection + 1) % count;
                if (k == SDLK_UP || k == SDLK_W) world.selection = (world.selection + count - 1) % count;
                return true;
            }
            if (k == SDLK_TAB) scene->overview = !scene->overview;
            if (k == SDLK_UP || k == SDLK_W) scene->step(Facing::up, now);
            if (k == SDLK_DOWN || k == SDLK_S) scene->step(Facing::down, now);
            if (k == SDLK_LEFT || k == SDLK_A) scene->step(Facing::left, now);
            if (k == SDLK_RIGHT || k == SDLK_D) scene->step(Facing::right, now);
            hover.clear();
        }
        if (!branch && (k == SDLK_DOWN || k == SDLK_UP)) {
            const auto n = title.choices.size();
            selected = (selected + (k == SDLK_DOWN ? 1 : n - 1)) % n;
        }
        return true;
    }
    bool mouse(SDL_FPoint p, bool click, bool control = false) {
        if (!branch) {
            for (size_t i = 0; i < title.choices.size(); ++i) {
                const auto rect = menu_button(i);
                if (SDL_PointInRectFloat(&p, &rect)) {
                    selected = i;
                    return !click || advance();
                }
            }
        } else if (exploring() && !scene->world.options.empty()) {
            auto& world = scene->world;
            size_t start = world.selection / page_size * page_size;
            if (click && start && SDL_PointInRectFloat(&p, &prev_page)) {
                world.selection = start - page_size;
                return true;
            }
            if (click && start + page_size < world.options.size() && SDL_PointInRectFloat(&p, &next_page)) {
                world.selection = start + page_size;
                return true;
            }
            for (size_t i = start; i < std::min(start + page_size, world.options.size()); ++i) {
                auto rect = menu_button(i - start);
                if (SDL_PointInRectFloat(&p, &rect)) {
                    world.selection = i;
                    return !click || advance();
                }
            }
        } else if (click && SDL_PointInRectFloat(&p, &next_button)) {
            if (exploring() && !scene->world.talking()) return key(SDLK_TAB);
            return advance();
        } else if (scene) {
            hover.clear();
            if (SDL_PointInRectFloat(&p, &viewport)) {
                auto cell = scene->screen_cell(p.x - viewport.x, p.y - viewport.y);
                if (click && control && exploring() && !scene->walking() &&
                    !scene->world.talking() && scene->world.can_stand(cell)) {
                    scene->reposition(cell);
                    return true;
                }
                const auto& map = scene->world.place.map;
                if (cell.x >= 0 && cell.y >= 0 && cell.x < int(map.width) && cell.y < int(map.height)) {
                    hover = "(" + std::to_string(cell.x) + ", " + std::to_string(cell.y) + ")";
                    if (auto* e = scene->world.event_at(cell))
                        hover += "    #" + std::to_string(e->id) + "   " + e->name;
                }
            }
        }
        return true;
    }

    bool move(SDL_FPoint p) {
        auto old_selection = selected;
        auto old_choice = exploring() ? scene->world.selection : 0;
        auto old_hover = hover;
        mouse(p, false);
        return old_selection != selected || old_hover != hover ||
               (exploring() && old_choice != scene->world.selection);
    }

    void enable_quest_preview() { quest_preview = true; }

    void quest_test() {
        back();
        selected = 0;
        auto require = [&](bool ok, std::source_location where = std::source_location::current()) {
            if (ok) return;
            const auto& w = scene->world;
            throw std::runtime_error("Quest test failed at line " + std::to_string(where.line()) +
                " position " + std::to_string(w.player.x) + "," + std::to_string(w.player.y) +
                " opcode " + std::to_string(w.unsupported) + " " + w.message);
        };
        auto confirm = [&](int count) {
            for (int i = 0; i < count; ++i) {
                key(SDLK_Z);
                require(!scene->world.unsupported);
            }
        };
        auto walk = [&](SDL_Keycode direction, int steps) {
            for (int i = 0; i < steps; ++i) {
                key(direction);
                tick(now + Scene::duration);
                require(!scene->world.talking());
            }
        };
        auto approach = [&] {
            confirm(6);
            walk(SDLK_RIGHT, 12);
            walk(SDLK_UP, 8);
            walk(SDLK_RIGHT, 5);
            walk(SDLK_UP, 7);
            require(scene->world.player == Point{32,7});
        };
        approach();
        require(scene->world.db.state[0].numbers[12][0] == 5 &&
                scene->world.db.state[6].numbers[0][0] == 0);
        confirm(4);
        require(!scene->world.talking() && !scene->world.event_at({18,10}));
        key(SDLK_ESCAPE);
        enable_quest_preview();
        approach();
        auto& w = scene->world;
        confirm(4);
        require(w.message.find("10") != std::string::npos);
        confirm(3);
        require(!w.talking() && !w.event_at({32,6}) && w.event_at({18,10}));
        require(w.db.state[6].numbers[0][2] == 13);
        draw();
        walk(SDLK_DOWN, 5);
        walk(SDLK_LEFT, 9);
        walk(SDLK_UP, 1);
        walk(SDLK_LEFT, 5);
        walk(SDLK_UP, 1);
        require(w.player == Point{18,11});
        confirm(2);
        require(w.options.size() == 2);
        key(SDLK_DOWN);
        confirm(1);
        require(w.waiting());
        tick(now + 151);
        require(w.shopping() && w.options.size() == 2 && w.money() == 1);
        draw();
        confirm(1);
        require(w.shopping() && w.money() == 0 && w.db.state[7].numbers[17][0] == 1);
        confirm(1);
        require(w.money() == 0 && w.db.state[7].numbers[17][0] == 1);
        key(SDLK_DOWN);
        confirm(1);
        tick(now + 167);
        require(!w.talking());
        walk(SDLK_LEFT, 6);
        walk(SDLK_DOWN, 2);
        walk(SDLK_LEFT, 1);
        walk(SDLK_DOWN, 2);
        walk(SDLK_LEFT, 2);
        require(w.player == Point{10,15});
        confirm(3);
        require(w.options.size() == 2);
        confirm(2);
        require(w.message.find(w.db.user[2].strings[17][0]) != std::string::npos);
        confirm(1);
        require(!w.event_at({9,15}) && w.followers.size() == 2 && w.db.state[6].numbers[0][3] == 14);
        require(w.db.state[7].numbers[17][0] == 0);
        confirm(1);
        tick(now + 167);
        confirm(2);
        walk(SDLK_LEFT, 3);
        require(w.player == Point{8,15});
        confirm(2);
        require(w.db.state[7].numbers[19][0] == 1);
        walk(SDLK_RIGHT, 19);
        walk(SDLK_UP, 2);
        walk(SDLK_RIGHT, 7);
        walk(SDLK_UP, 2);
        require(w.player == Point{34,12});
        confirm(1);
        require(w.place.name == "Dungeon.mps" && w.player == Point{7,27});
        draw();
    }

    void smoke_test() {
        auto require = [](bool ok, std::source_location where = std::source_location::current()) {
            if (!ok) throw std::runtime_error("Sample test failed at line " + std::to_string(where.line()));
        };
        draw();
        require(mouse({760, 205}, true) && branch && branch->messages.size() == 5);
        require(scene && scene->world.player == Point{15, 21});
        for (int i = 0; i < 5; ++i) {
            draw();
            require(key(SDLK_RETURN));
        }
        // Check actual pixels after a zoom change and after transfers. Map data alone
        // cannot detect a lost base layer in the software renderer.
        auto verify_ground = [&] {
            draw();
            SDL_Rect area{int(viewport.x), int(viewport.y), int(viewport.w), int(viewport.h)};
            auto pixels = own<SDL_DestroySurface>(SDL_RenderReadPixels(renderer, &area));
            int grass = 0;
            for (int y = 8; y < pixels->h; y += 16) {
                for (int x = 8; x < pixels->w; x += 16) {
                    Uint8 r, g, b, a;
                    check(SDL_ReadSurfacePixel(pixels.get(), x, y, &r, &g, &b, &a));
                    if (g > 100 && g > r && g > b) ++grass;
                }
            }
            require(grass > 200);
        };
        require(exploring());
        verify_ground();
        key(SDLK_TAB);
        verify_ground();
        require(move({180, 326}) && !hover.empty());
        require(move({0, 0}) && hover.empty());
        key(SDLK_TAB);
        auto walk = [&](SDL_Keycode k) {
            key(k);
            tick(now + Scene::duration / 2);
            draw();
            check(SDL_RenderPresent(renderer));
            tick(now + Scene::duration / 2);
        };
        auto& world = scene->world;
        require(!world.can_move({0,0}, Facing::up));
        require(!world.can_move({1,1}, Facing::left));
        require(world.place.map.tile(34,11,1) == 463);
        for (int i = 0; i < 5; ++i) walk(SDLK_RIGHT);
        for (int i = 0; i < 3; ++i) walk(SDLK_UP);
        require(world.player == Point{20,19}); // NPC blocks the last step
        key(SDLK_Z);
        require(world.talking() && !world.message.empty());
        verify_ground();
        require(!world.step(Facing::left));
        for (int i = 0; i < 3; ++i) key(SDLK_Z);
        require(!world.talking());
        // Reach the sound demonstration on foot, then let its own four loops run.
        for (int i = 0; i < 3; ++i) walk(SDLK_RIGHT);
        walk(SDLK_UP);
        require(world.player == Point{23,19});
        auto start_pan = [&] {
            key(SDLK_Z);
            key(SDLK_Z);
            require(world.options.size() == 1);
            key(SDLK_Z);
            key(SDLK_Z);
            require(world.waiting() && world.pictures.size() == 1);
        };
        start_pan();
        require(world.pictures.at(12).position == Point{18,110});
        key(SDLK_Z);
        tick(now + 83);
        require(world.waiting() && audio.played == 1 && !world.step(Facing::down));
        key(SDLK_ESCAPE);
        tick(now + 1000);
        require(!world.talking() && !world.waiting() && world.pictures.empty() && audio.played == 1);
        start_pan();
        const auto begin = now;
        for (int i = 0; i < 72; ++i) {
            tick(begin + (i * 5000 + 59) / 60);
            int n = i % 36;
            int step = n < 18 ? n + 1 : 35 - n;
            require(world.waiting() && !world.unsupported && audio.played == size_t(i+2));
            auto [left, right] = audio.last_peak;
            require(std::max(left, right) > 0);
            float balance = (right - left) / std::max(left, right);
            require(std::abs(balance * 255 - std::clamp(step * 30 - 255, -255, 255)) < 0.01f);
            require(world.pictures.at(12).position == Point{step * 18,110});
            if (i == 8) draw();
        }
        tick(begin + 6000);
        require(world.waiting() && !world.pictures.empty());
        tick(begin + 6417);
        require(world.pictures.empty() && !world.message.empty() && !world.unsupported);
        key(SDLK_Z);
        require(!world.talking());
        for (int i = 0; i < 4; ++i) walk(SDLK_LEFT);
        for (int i = 0; i < 4; ++i) walk(SDLK_DOWN);
        require(world.player == Point{19,22});
        auto choose_effect = [&](int index) {
            key(SDLK_Z);
            key(SDLK_Z);
            require(world.options.size() == 5);
            for (int i = 0; i < index; ++i) key(SDLK_DOWN);
            draw();
            key(SDLK_Z);
            require(!world.unsupported);
        };
        // Read the actual NPC pixels so the test also catches unsupported blend modes.
        auto npc_pixels = [&] {
            draw();
            SDL_Rect area{int(viewport.x) + 294, int(viewport.y) + 242, 52, 46};
            auto surface = own<SDL_DestroySurface>(SDL_RenderReadPixels(renderer, &area));
            std::vector<int> result;
            for (int y = 0; y < area.h; ++y) {
                for (int x = 0; x < area.w; ++x) {
                    Uint8 r, g, b, a;
                    check(SDL_ReadSurfacePixel(surface.get(), x, y, &r, &g, &b, &a));
                    result.push_back(r + g + b);
                }
            }
            return result;
        };
        auto baseline = npc_pixels();
        choose_effect(0);
        require(world.waiting() && npc_pixels() == baseline);
        tick(now + 84);
        auto lit = npc_pixels();
        require(!world.talking() && world.effects.animated());
        int brighter = 0;
        for (size_t i = 0; i < lit.size(); ++i)
            if (lit[i] > baseline[i]) ++brighter;
        require(brighter > 20);
        tick(now + 667);
        require(!world.effects.animated() && npc_pixels() == baseline);
        choose_effect(1);
        require(!world.talking() && npc_pixels() != baseline);
        tick(now + 1700);
        require(!world.effects.animated() && npc_pixels() == baseline);
        const auto anchor = scene->screen_cell(400, 280);
        choose_effect(2);
        tick(now + 84);
        require(world.effects.scale() > 1 && world.effects.scale() < 2);
        draw();
        tick(now + 84);
        require(world.effects.scale() == 2 && !world.effects.animated());
        require(npc_pixels() != baseline && scene->screen_cell(480, 320) == anchor);
        choose_effect(3);
        tick(now + 167);
        require(world.effects.scale() == 1 && npc_pixels() == baseline);
        choose_effect(4);
        require(npc_pixels() != baseline && scene->screen_cell(408, 280) == anchor);
        tick(now + 500);
        require(!world.effects.animated() && npc_pixels() == baseline);
        walk(SDLK_UP);
        for (int i = 0; i < 4; ++i) walk(SDLK_LEFT);
        require(world.player == Point{15,21});
        // Climb the stairs from the south. The raised platform blocks side entry.
        for (int i = 0; i < 2; ++i) walk(SDLK_DOWN);
        for (int i = 0; i < 4; ++i) walk(SDLK_LEFT);
        for (int i = 0; i < 3; ++i) walk(SDLK_UP);
        require(world.player == Point{11,21});
        key(SDLK_Z);
        key(SDLK_Z);
        require(world.waiting() && world.options.empty());
        tick(now + 17);
        require(world.options.size() == 7 && world.selection == 0);
        require(mouse({950, 158}, true) && world.selection == 6);
        draw();
        require(mouse({860, 158}, true) && world.selection == 0);
        require(move({760, 265}) && world.selection == 1);
        draw();
        require(mouse({760, 265}, true) && !world.message.empty());
        key(SDLK_Z);
        require(world.waiting());
        tick(now + 67);
        require(!world.message.empty());
        for (int i = 0; i < 4; ++i) key(SDLK_Z);
        require(world.waiting());
        tick(now + 67);
        key(SDLK_Z);
        key(SDLK_Z);
        require(!world.talking());
        for (int i = 0; i < 2; ++i) walk(SDLK_DOWN);
        for (int i = 0; i < 4; ++i) walk(SDLK_RIGHT);
        for (int i = 0; i < 2; ++i) walk(SDLK_UP);
        // A regular walk to the pirate tests self variables and dynamic menu labels.
        for (int i = 0; i < 5; ++i) walk(SDLK_UP);
        walk(SDLK_RIGHT);
        walk(SDLK_RIGHT);
        require(world.player == Point{16,16});
        key(SDLK_Z);
        require(!world.message.empty() && !world.unsupported);
        key(SDLK_Z);
        require(world.options.size() == 2 && !world.options[0].label.empty() &&
                world.options[0].label.front() != '\\');
        key(SDLK_DOWN);
        key(SDLK_Z);
        require(!world.talking());
        walk(SDLK_LEFT);
        for (int i = 0; i < 5; ++i) walk(SDLK_DOWN);
        require(world.player == Point{15,21});
        for (int i = 0; i < 21; ++i) walk(SDLK_UP);
        require(scene->world.place.name == "SampleMapB.mps");
        require(world.player == Point{12,24});
        verify_ground();
        key(SDLK_TAB);
        verify_ground();
        key(SDLK_TAB);
        // Return one square to the right of the event origin, within its extended range.
        walk(SDLK_DOWN);
        walk(SDLK_DOWN);
        require(scene->world.place.name == "SampleMapA.mps");
        require(scene->world.player == Point{15, 1});
        verify_ground();
        require(world.db.common.size() == 225);
        size_t command_count = 0;
        for (const auto& common : world.db.common) command_count += common.program.size();
        require(command_count == 26865);
        auto locate = [&](int x, int y) {
            require(scene->overview);
            draw();
            require(mouse({viewport.x + float(x*16+8), viewport.y + float(y*16+8)}, true, true));
            require(world.player == Point{x,y});
        };
        key(SDLK_TAB);
        locate(34,12);
        walk(SDLK_UP);
        key(SDLK_Z);
        require(!world.unsupported && !world.message.empty());
        key(SDLK_Z);
        require(!world.talking() && world.place.name == "SampleMapA.mps");
        // Debug positioning isolates the chest from the separate party recruitment quest.
        locate(8,15);
        walk(SDLK_LEFT);
        key(SDLK_Z);
        require(!world.unsupported && !world.message.empty());
        require(world.db.state.at(7).numbers.at(19).at(0) == 1);
        require(audio.played == 74 && audio.last_peak[0] > 0 && audio.last_peak[0] == audio.last_peak[1]);
        require(!world.inventory().empty());
        key(SDLK_Z);
        key(SDLK_Z);
        require(!world.talking() && world.db.state.at(7).numbers.at(19).at(0) == 1);
        locate(34,12);
        walk(SDLK_UP);
        key(SDLK_Z);
        require(world.place.name == "Dungeon.mps" && world.player == Point{7,27});
        draw();
        walk(SDLK_DOWN);
        walk(SDLK_DOWN);
        require(world.place.name == "SampleMapA.mps" && world.player == Point{34,12});
        require(world.active_page(world.place.map.events.at(12))->chip == 871);
        key(SDLK_TAB);
        key(SDLK_ESCAPE);
        require(!branch && key(SDLK_Z) && scene && scene->world.inventory().empty());
        require(scene->world.active_page(scene->world.place.map.events.at(12))->chip == 863);
        key(SDLK_ESCAPE);
        require(!branch && key(SDLK_DOWN) && key(SDLK_Z) && branch && branch->common_call);
        draw();
        require(key(SDLK_ESCAPE) && key(SDLK_DOWN) && !key(SDLK_SPACE));
    }
};

void run(const fs::path& game, bool test, bool quest) {
    auto window = own<SDL_DestroyWindow>(SDL_CreateWindow("WOLF  /  地图预览", 1050, 628,
                                                        test ? SDL_WINDOW_HIDDEN : 0));
    const char* driver = SDL_getenv("SDL_RENDER_DRIVER");
    auto renderer = own<SDL_DestroyRenderer>(SDL_CreateRenderer(window.get(),
                                               test && !driver ? "software" : nullptr));
    Preview preview(renderer.get(), game / "Data");
    if (quest) preview.enable_quest_preview();
    if (test) {
        preview.smoke_test();
        preview.quest_test();
        std::cout << SDL_GetRendererName(renderer.get())
                  << " title / movement / 72 pan steps / 5 effects / paged choices / A-B-A / locked door"
                     " / chest / dungeon roundtrip / recruitment / purchase / bread quest OK\n";
        return;
    }
    bool running = true;
    bool redraw = true;
    while (running) {
        preview.tick(SDL_GetTicks(), true);
        redraw |= preview.animated();
        if (redraw) {
            preview.draw();
            check(SDL_RenderPresent(renderer.get()));
            redraw = false;
        }
        SDL_Event event;
        if (preview.animated()) {
            if (!SDL_WaitEventTimeout(&event, preview.next_frame_ms())) continue;
        } else check(SDL_WaitEvent(&event));
        preview.tick(SDL_GetTicks()); // a key can arrive after a long idle wait
        do {
            if (event.type == SDL_EVENT_QUIT) running = false;
            else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                running = preview.key(event.key.key);
                redraw = true;
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT) {
                running = preview.mouse({event.button.x, event.button.y}, true,
                                        (SDL_GetModState() & SDL_KMOD_CTRL) != 0);
                redraw = true;
            } else if (event.type == SDL_EVENT_MOUSE_MOTION) {
                redraw |= preview.move({event.motion.x, event.motion.y});
            } else if (event.type == SDL_EVENT_WINDOW_EXPOSED) {
                redraw = true;
            }
        } while (running && SDL_PollEvent(&event));
    }
}
} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    int status = 0;
    SDL_SetMainReady();
    try {
        const auto mode = argc == 3 ? wolf::utf8(argv[2]) : "";
        if (argc < 2 || argc > 3 || (argc == 3 && mode != "--smoke-test" && mode != "--quest-preview"))
            throw std::runtime_error("Usage: wolf-preview GAME [--smoke-test | --quest-preview]");
        if (mode == "--smoke-test") check(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
        check(SDL_Init(SDL_INIT_VIDEO));
        check(TTF_Init());
        run(argv[1], mode == "--smoke-test", mode == "--quest-preview");
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << '\n';
        status = 1;
    }
    if (TTF_WasInit()) TTF_Quit();
    SDL_Quit();
    return status;
}
