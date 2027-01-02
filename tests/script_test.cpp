#include "world.hpp"
#include "map_scene.hpp"
#include "desktop_data.hpp"
#include <iostream>
#include <fstream>
#include <random>
#include <source_location>
#include <stdexcept>
#include <utility>

namespace {
using namespace wolf;
void require(bool ok, std::source_location location = std::source_location::current()) {
    if (!ok) throw std::runtime_error("VM test failed at line " + std::to_string(location.line()));
}

void test(const fs::path& root) {
#ifdef _WIN32
    // A valid archive path can exceed MAX_PATH even when each component
    // is short.  It must remain accessible and removable without the
    // embedding executable opting into long paths.
    {
        auto cache = fs::temp_directory_path() /
            ("wolf-long-path-" + std::to_string(std::random_device{}()));
        require(fs::create_directory(cache));
        try {
            auto deep = cache;
            for (int i = 0; i < 8; ++i)
                deep /= "asset-directory-with-a-long-name-" + std::to_string(i);
            require(deep.native().size() > 260);
            auto io = archive_io_path(deep / "asset.bin");
            require(fs::create_directories(io.parent_path()));
            { std::ofstream out(io, std::ios::binary); out << "WOLF"; require(bool(out)); }
            std::ifstream in(io, std::ios::binary);
            std::string contents;
            in >> contents;
            require(contents == "WOLF");
            in.close();
            require(fs::remove_all(archive_io_path(cache)) > 0);
            require(!fs::exists(cache));
        } catch (...) {
            std::error_code ec;
            fs::remove_all(archive_io_path(cache), ec);
            throw;
        }
    }
#endif
    // A false first branch must not leak its image into the selected block.
    std::vector<Table> system(14);
    system[12].numbers = {{11,22,33}, {99,88,77}};
    system[13].numbers = {{-7,13,2}};
    system[13].strings = {{"sky.png"}};
    // Legacy engines cancel temporary erasure on a same-frame page switch.
    auto erase_case = [&](int version, bool legacy, bool change, bool delay, bool erased) {
        Event e{7, "switch", 0, 0, {Page{},Page{}}};
        auto& first = e.pages[0];
        first.trigger = 1;
        first.commands = {{102,0,{1},{"start"}},{401,0,{2}}};
        if (change) first.commands.push_back({121,1,{2000172,1,0,0}});
        if (delay) first.commands.push_back({180,1,{1}});
        first.commands.push_back({173,1,{-2,0}});
        first.commands.push_back({499,0});
        auto& next = e.pages[1];
        next.trigger = 0;
        next.conditions[0] = 0x21;
        next.variables[0] = 2000172;
        next.thresholds[0] = 1;
        next.commands = {{101,0,{},{"page1"}}};
        auto t = World::title_event(e,system,{}, {e});
        auto live = std::make_unique<World>(*t.continuation);
        live->config.version = version;
        live->config.legacy_page_switch_erase = legacy;
        auto result = World::choose_title(t,0,0,std::move(live));
        if (delay) result.advance_title(2);
        require(!result.unsupported && result.erased(7) == erased);
        if (change) require(result.global_number(172) == 1);
        if (!erased) require(result.active_page(e) == &next);
    };
    erase_case(210,false,true,false,false);
    erase_case(210,false,false,false,true);
    erase_case(210,false,true,true,true);
    erase_case(323,false,true,false,true);
    erase_case(0,true,true,false,false);
    erase_case(0,false,true,false,true);
    Event startup{8, "boot", 0, 0, {Page{}}};
    auto& page = startup.pages.front();
    page.trigger = 1;
    page.commands = {
        {121,0,{1100003,1,0,0}}, {121,0,{9000061,0,0,0}},
        {121,0,{9000007,1,0,0}}, {121,0,{9000004,55,0,0}}, {180,0,{8}},
        {140,0,{0x2000000,0,0,0,87,95,0},{"BGM/theme.ogg"}},
        {140,0,{0x00ffff10,0,0,0}},
        {111,0,{2,1100003,0,2,1100003,1,2}},
        {401,0,{1}}, {150,1,{0,1,0,1,1,1,255,0,0,100,0},{"wrong.png"}},
        {401,0,{2}}, {150,1,{0x3100,2,20,1,1,1,255,40,50,100,0},{"actual.png"}},
        {499,0}, {102,0,{2},{"first",R"(\c[\self[3]]second)"}},
        {401,0,{2}}, {111,1,{17,1100003,0,2}}, {401,1,{1}},
        {130,2,{-1,0,0,99}}, {420,1}, {101,2,{},{"locked"}}, {499,1},
        {401,0,{3}}, {499,0}
    };
    const auto title = World::title_event(startup, system);
    require(title.sounds.size() == 2 && title.sounds[0].frame == 8);
    require(title.sounds[0].channel == SoundChannel::music && title.sounds[0].pitch == 95 &&
            title.sounds[0].volume == 87 && title.sounds[0].file == "BGM/theme.ogg");
    require(title.sounds[1].channel == SoundChannel::ambience && title.sounds[1].file.empty());
    require(title.initial_pictures.size() == 1 && title.initial_pictures[0].file == "actual.png");
    const auto& layer = title.initial_pictures[0];
    require(layer.start == 8 && layer.duration == 20 && layer.anchor == 3 && layer.blend == 1);
    require(title.choices[0].commands.size() == 1 && title.choices[0].commands[0].opcode == 101);
    require(title.selection == 1 && title.menu_y == 55 && title.choices[1].label == "second");
    require(title.choices[1].color == 0x63584d && title.fog.file == "sky.png");
    require(title.fog.speed_x == -7 && title.fog.speed_y == 13 && title.fog.blend == 2);

    Event caller{9,"caller",0,0,{Page{}}};
    caller.pages.front().trigger = 1;
    caller.pages.front().commands = {{210,0,{500012,0}},{101,0,{},{"returned"}}};
    Common nested{12,"nested",0,0,-1,{
        {180,0,{1}},{151,0,{0x1000000,4}},{121,0,{9000003,-800,0,0}},
        {102,0,{2},{"one","two"}},{401,0,{2}},{101,1,{},{"first"}},
        {401,0,{3}},{101,1,{},{"second"}},{499,0}}};
    {
        auto styled = caller;
        styled.pages.front().commands = {
            {102,0,{1},{"start"}},{401,0,{2}},
            {121,1,{9000003,-40,0,0}}, {121,1,{9000008,15,0,0}},
            {102,1,{1},{R"(\c[1]color)"}},{401,1,{2}},{101,2,{},{"ok"}},{499,1},{499,0}};
        Event timer{43,"timer",0,0,{Page{}}};
        timer.pages.front().trigger = 2;
        timer.pages.front().commands = {{180,0,{1}},{121,0,{9000003,50,0,0}},
            {121,0,{9000005,10,0,0}},{121,0,{9000014,0,0,0}},{180,0,{60}}};
        auto skins = system;
        skins[10].strings = {{"wait.png"},{"window.png"},{"cursor.png"}};
        skins[10].numbers = {{6},{7},{0}};
        auto visual = World::title_event(styled,skins,{}, {timer});
        require(visual.window_art.configured && visual.window_art.pause.frames == 6 &&
                visual.window_art.frame.frames == 1 && visual.window_art.cursor.frames == 1);
        auto menu = World::choose_title(visual,0);
        require(!menu.unsupported && menu.options.size() == 1 && menu.options[0].color == 0x63584d &&
                menu.options[0].label == "color" && menu.choice_size() == 15 && menu.choice_window());
        menu.advance_title(3);
        require(menu.choice_origin() == Point{-40,-1} && menu.pause_offset() == Point{10,-1} &&
                menu.choice_window());
        auto blank = system;
        blank[10].strings = {{},{},{}};
        auto no_art = World::title_event(startup,blank);
        require(!no_art.window_art.configured && no_art.window_art.pause.file.empty());
    }
    auto nested_title = World::title_event(caller,system,{nested});
    require(nested_title.choices.size() == 2 && nested_title.menu_frame == 1);
    require(nested_title.deferred.empty() && nested_title.menu_x == -800);
    auto chosen = World::choose_title(nested_title,1);
    require(chosen.message == "second");
    chosen.interact();
    require(chosen.message == "returned");
    // The foreground call stack must resume only once after a parallel 105.
    // A second interrupt in the same pulse cannot dismiss the new message.
    {
        Event timer{43,"timer",0,0,{Page{}}};
        timer.pages.front().trigger = 2;
        timer.pages.front().commands = {{180,0,{2}}, {105,0}, {105,0}, {180,0,{30}}};
        auto timed = World::title_event(caller,system,{nested},{timer});
        auto interrupted = World::choose_title(timed,1);
        interrupted.advance_title(1);
        require(interrupted.message == "second");
        interrupted.advance_title(2,10);
        require(!interrupted.unsupported && interrupted.parallel_issues.empty() &&
                interrupted.message == "returned" && interrupted.current_event() == caller.id);
        interrupted.interact();
        require(!interrupted.talking());

        Common timer_task{44,"timer",0,0,-1,{{105,0},{180,0,{30}}},3};
        auto immediate = caller;
        immediate.pages.front().commands = {
            {102,0,{1},{"ok"}},{401,0,{2}}, {101,1,{},{"<C>first"}},
            {180,1,{3}}, {105,1}, {101,1,{},{"next"}}, {499,0}};
        auto waiting = World::choose_title(World::title_event(immediate,system,{timer_task}),0);
        require(waiting.message_centered);
        waiting.advance_title(1);
        require(waiting.waiting() && waiting.message.empty() && !waiting.message_centered);
        waiting.advance_title(3);
        require(waiting.message.empty() && waiting.waiting());
        waiting.advance_title(4);
        require(!waiting.unsupported && waiting.parallel_issues.empty() && waiting.message == "next");
        timer_task.program = {{105,0,{1}}};
        auto invalid = World::choose_title(World::title_event(immediate,system,{timer_task}),0);
        invalid.advance_title(1);
        require(invalid.parallel_issues.size() == 1 && invalid.parallel_issues[0].opcode == 105 &&
                invalid.message == "first");
        timer_task.program = {{105,0}};
        immediate.pages.front().commands = {
            {102,0,{1},{"ok"}},{401,0,{2}}, {123,1,{2000000,0x90}},
            {101,1,{},{"confirmed"}}, {499,0}};
        auto key = World::choose_title(World::title_event(immediate,system,{timer_task}),0);
        key.advance_title(4);
        require(key.awaiting_key() && key.parallel_issues.empty());
        key.press(10);
        require(key.message == "confirmed");
    }
    // A timed choice is interrupted only by a separate parallel event. Its
    // forced-stop branch sees the selected cursor in Sys20, never a normal branch.
    {
        auto select = caller;
        select.pages.front().commands = {
            {102,0,{1},{"start"}}, {401,0,{2}},
            {102,1,{0x412},{"dodge","stay"}},
            {401,1,{2}}, {121,2,{2000050,1,0,4}},
            {401,1,{3}}, {121,2,{2000050,2,0,4}},
            {402,1,{102}}, {121,2,{2000050,9,0,4}},
            {121,2,{2000051,9000020,0,0}}, {499,1},
            {101,1,{},{"after"}}, {499,0}};
        Event timer{43,"choice timer",0,0,{Page{}}};
        timer.pages.front().trigger = 2;
        timer.pages.front().commands = {{180,0,{2}}, {104,0}, {104,0}, {180,0,{30}}};
        auto timed = World::title_event(select,system,{}, {timer});
        auto interrupted = World::choose_title(timed,0);
        require(interrupted.options.size() == 2);
        interrupted.selection = 1;
        interrupted.advance_title(3);
        require(!interrupted.unsupported && interrupted.parallel_issues.empty() &&
                interrupted.options.empty() && interrupted.global_number(50) == 9 &&
                interrupted.global_number(51) == 1 && interrupted.message == "after");
    }
    Event cursor{42,"cursor",0,0,{Page{}}};
    cursor.pages.front().trigger = 2;
    cursor.pages.front().commands = {{210,0,{500013,0}}};
    Common art{13,"draw",0,0,-1,{
        {150,0,{0,8,0,1,1,1,255,9000020,0,100,0},{"cursor.png"}},
        {180,0,{1}}}};
    auto dynamic = World::title_event(caller,system,{nested,art},{cursor});
    std::unique_ptr<World> live;
    World::update_menu(dynamic,live,0,2);
    require(live && live->layers().size() == 1 && live->layers()[0].x == 0);
    World::update_menu(dynamic,live,1,5);
    require(live->layers()[0].x == 1 && live->current_event() == caller.id);
    auto resumed = World::choose_title(dynamic,1,5,std::move(live));
    require(resumed.message == "second" && resumed.layers()[0].x == 1);
    require(dynamic.continuation->title_frame() == 1 && dynamic.initial_pictures.size() == 1);
    require(dynamic.initial_pictures[0].x == -1 && dynamic.continuation->layers()[0].x == -1);
    auto blackout = caller;
    blackout.pages[0].commands = {
        {140,0,{0x2000000,0,0,0,100,90,0},{"music.mp3"}},
        {151,0,{0x1000000,8}},{102,0,{1},{"go"}},{401,0,{2}},
        {151,1,{0,3}},{180,1,{3}},{160,1,{-1,0x1000a}},{161,1},
        {151,1,{0x646464,0}},{180,1,{4}},{162,1},{101,1,{},{"done"}},{499,0}};
    auto fade_menu = World::title_event(blackout,system);
    require(fade_menu.sounds.size() == 1 && fade_menu.sounds[0].pitch == 90);
    auto hold = World::choose_title(fade_menu,0);
    hold.advance_title(4);
    require(!hold.unsupported && hold.title_tone()[0] == 0 && hold.effects.screen_tone()[0] == 100);
    hold.advance_title(8);
    require(hold.title_tone()[0] == 100 && hold.message == "done");

    // A selected branch resumes the real stack at the original indent.
    // The call can schedule pictures, return into the branch, then wait for a key.
    Event show{15,"screen",0,0,{Page{}}};
    show.pages[0].trigger = 1;
    show.pages[0].commands = {
        {121,0,{1100000,7,0,0}},
        {150,0,{0,10,20,1,1,1,255,0,0,100,0},{"boot.png"}},
        {102,0,{2},{"one","two"}}, {401,0,{2}}, {999,1},
        {401,0,{3}}, {210,1,{500050,0}}, {123,1,{1100001,0x90}},
        {499,0}, {101,0,{}, {R"(\self[0] \self[1] \v[2])"}}
    };
    auto menu = World::title_event(show,system,{{50,"fade",0,0,-1,{
        {150,0,{2,10,6}}, {180,0,{4}}, {121,0,{2000002,45,0,0}},
        {150,0,{0,9,0,1,1,1,255,0,0,100,0,0,33554432,4,0,100,100,100},{"next.png"}}
    }}});
    auto vm = World::choose_title(menu,1,20);
    require(vm.waiting() && vm.layers().front().alpha(0) == 255);
    vm.advance_title(3,10);
    require(vm.layers().front().alpha(3) == 127 && !vm.awaiting_key());
    vm.advance_title(6);
    require(vm.awaiting_key() && vm.layers().empty());
    vm.advance_title(8,11);
    require(vm.awaiting_key() && vm.layers().size() == 1 && vm.layers()[0].file == "next.png");
    vm.advance_title(9,10);
    require(vm.message == "7 10 45" && !vm.unsupported);
    auto other = World::choose_title(menu,0);
    require(other.unsupported == 999 && other.layers().front().file == "boot.png");

    // Window dimensions are display pixels, not the sprite sheet grid.
    auto window = World::title_event(show,system,{{50,"dialog",0,0,-1,{
        {150,0,{0x1030,20,0,70,50,1,255,40,30,100,0},{"skin.png"}},
        {150,0,{0x1030,22,0,120,-16,1,255,40,30,100,0},{"skin.png"}},
        {150,0,{0x1020,21,0,1,1,1,255,40,30,100,0},{R"(\E\f[15]text)"}}
    }}});
    auto dialog = World::choose_title(window,1);
    require(!dialog.unsupported && dialog.layers().size() == 4);
    const auto& skin = dialog.layers()[1];
    require(skin.simple_window && !skin.empty_shape() &&
            skin.window_width == 70 && skin.window_height == 50 && skin.columns == 1);
    const auto& caption = dialog.layers()[2];
    require(caption.outline && caption.font_size == 15 && caption.text == "text");
    const auto& collapsed = dialog.layers()[3];
    require(collapsed.id == 22 && collapsed.simple_window &&
            collapsed.window_width == 120 && collapsed.window_height == 0 && collapsed.empty_shape());
    // Formatting can arrive via a string variable. Expand numeric parameters
    // before reading style and positioning commands.
    auto labels = World::title_event(show,system,{{50,"labels",0,0,-1,{
        {121,0,{1600017,11,0,0}}, {121,0,{1600018,9,0,0}},
        {122,0,{1600007,0},{R"(\-[1]<C>\E\space[0]\f[\cself[17]]name)"}},
        {150,0,{0x1020,20,0,1,1,1,255,0,0,100,0},{R"(\cself[7])"}},
        {150,0,{0x2020,21,0,1,1,1,255,0,0,100,0},
            {R"(\f[\cself[17]]\EHP\ax[44]
<R>\-[1]\f[\cself[18]]\ay[0]\my[-2]60\my[2])"}}
    }}});
    auto hud = World::choose_title(labels,1);
    require(!hud.unsupported && hud.layers().size() == 3);
    const auto& name = hud.layers()[1];
    require(name.text == "name" && name.font_size == 11 && name.outline && name.centered);
    require(hud.layers()[2].text == "HP\n60");
    const auto& stats = hud.layers()[2];
    require(stats.caption_width == 44 && stats.caption_height == 11 &&
            stats.rows_text[1].align == 2 && stats.rows_text[1].spacing == -1 &&
            stats.rows_text[1].size == 9 && stats.rows_text[1].y == -2);
    // Text pictures are rasterized into the same textured layers as image pictures.
    // Old WOLF projects use angle and RGB tone on their credit captions.
    auto rotated = World::title_event(show,system,{{50,"rotated-caption",0,0,-1,{
        {150,0,{32,23,60,1,1,1,255,10,10,100,100,0,33554432,0,0,200,100,100},{"credits"}}
    }}});
    auto rotated_world = World::choose_title(rotated,1);
    require(!rotated_world.unsupported && rotated_world.layers().size() == 2);
    const auto& rotated_text = rotated_world.layers().back();
    require(rotated_text.angle == 100 && rotated_text.text == "credits" &&
            rotated_text.tone == std::array<int,3>{200,100,100} && rotated_text.alpha(0) == 0);
    auto icons = World::title_event(show,system,{{50,"inline",0,0,-1,{
        {122,0,{1600007,0},{R"(\i[007]gem\I[12])"}},
        {150,0,{0x1020,22,0,1,1,1,255,0,0,100,0},{R"(\cself[7] x3)"}}
    }}});
    auto item = World::choose_title(icons,1);
    require(!item.unsupported && item.layers().back().text == "gem x3");
    const auto& runs = item.layers().back().rows_text.at(0).runs;
    require(runs.size() == 4 && runs[0].icon == 7 && runs[1].text == "gem" &&
            runs[2].icon == 12 && runs[3].text == " x3");
    require(inline_text(R"(\i[-1]\i[1234567]\i[?])").at(0).text == R"(\i[-1]\i[1234567]\i[?])");
    require(inline_text(R"(\i[0]\i[999])").size() == 2);
    {
        const auto dir = fs::temp_directory_path() / "wolf-font-test";
        std::error_code ec;
        fs::remove_all(dir, ec);
        fs::create_directories(dir, ec);
        std::vector<uint8_t> font(28, 0);
        auto put16 = [&](size_t at, uint16_t value) {
            font[at] = uint8_t(value >> 8);
            font[at + 1] = uint8_t(value);
        };
        auto put32 = [&](size_t at, uint32_t value) {
            font[at] = uint8_t(value >> 24); font[at + 1] = uint8_t(value >> 16);
            font[at + 2] = uint8_t(value >> 8); font[at + 3] = uint8_t(value);
        };
        put32(0, 0x00010000u);
        put16(4, 1);
        font[12] = 'n'; font[13] = 'a'; font[14] = 'm'; font[15] = 'e';
        put32(20, 28);
        const std::array<uint8_t, 4> family{0x6d, 0x4b, 0x8b, 0xd5}; // UTF-16BE "测试"
        const uint32_t table_length = 18 + uint32_t(family.size());
        put32(24, table_length);
        font.resize(28 + table_length, 0);
        put16(28, 0); put16(30, 1); put16(32, 18);
        put16(34, 3); put16(36, 1); put16(38, 0x0804); put16(40, 1);
        put16(42, uint16_t(family.size())); put16(44, 0);
        std::copy(family.begin(), family.end(), font.begin() + 46);
        { std::ofstream out(dir / "font.ttf", std::ios::binary);
          out.write(reinterpret_cast<const char*>(font.data()), std::streamsize(font.size())); }
        const auto faces = resolve_font_faces({dir}, {"测试", "missing", "", ""});
        require(faces[0] == dir / "font.ttf" && faces[1].empty());
        fs::remove_all(dir, ec);
    }
    {
        const auto styled_runs = inline_text(R"(\font[2]ab\i[7]c)");
        require(styled_runs.size() == 3 && styled_runs[0].text == "ab" && styled_runs[0].font == 2 &&
                styled_runs[1].icon == 7 && styled_runs[1].font == 2 &&
                styled_runs[2].text == "c" && styled_runs[2].font == 2);
        require(plain_text(R"(\font[2]ab)") == R"(\font[2]ab)");
        Event timed{52,"time",0,0,{Page{}}};
        auto& timed_page = timed.pages.front();
        timed_page.trigger = 1;
        timed_page.commands = {
            {102,0,{1},{"go"}},{401,0,{2}},
            {180,1,{120}},
            {121,1,{2000000,9000029,0,0}},{121,1,{2000001,9000030,0,0}},
            {180,1,{60}},{121,1,{2000002,9000029,0,0}},
            {121,1,{9000029,40,0,0}},{180,1,{60}},
            {121,1,{2000003,9000029,0,0}},
            {121,1,{2000004,9000077,0,0}},{121,1,{2000005,9000078,0,0}},
            {121,1,{2000006,9000079,0,0}},{101,1,{},{"done"}},{499,0}};
        auto clock_title = World::title_event(timed,system);
        auto clock_world = World::choose_title(clock_title,0);
        clock_world.advance_title(120);
        require(clock_world.global_number(0) == 2 && clock_world.global_number(1) == 0);
        clock_world.advance_title(180);
        require(clock_world.global_number(2) == 3);
        clock_world.advance_title(240);
        require(clock_world.global_number(3) == 41);
        require(clock_world.global_number(4) >= 2024 && clock_world.global_number(5) >= 1 &&
                clock_world.global_number(5) <= 12 && clock_world.global_number(6) >= 1);
    }
    auto credit_title = World::title_event(show,system,{{50,"scroll",0,0,-1,{
        {150,0,{0x1020,22,0,1,1,1,255,0,0,100,0},
            {R"(<C>\space[0]\m[18]\c[1]name\c[0]
\m[50]
role)"}}
    }}});
    auto credits = World::choose_title(credit_title,1);
    const auto& roll = credits.layers().back();
    require(!credits.unsupported && roll.text == "name\n\nrole" &&
            roll.rows_text.at(2).y == 68 && roll.caption_height == 78);
    require(roll.rows_text.front().color == 0x63584d && roll.rows_text.back().color == 0x0b1621);
    const WindowAxis axis(9,70);
    require(axis.sample(0) == 0 && axis.sample(2) == 2 && axis.sample(3) == 3 &&
            axis.sample(35) == 4 && axis.sample(67) == 6 && axis.sample(69) == 8);
    require(WindowAxis(9,6).sample(3) == 6);
    require(WindowAxis(9,5).border == 2 && WindowAxis(9,5).sample(4) == 8);
    bool rejected = false;
    try { WindowAxis invalid(9,0); } catch (const std::invalid_argument&) { rejected = true; }
    require(rejected);

    auto slide = World::title_event(show,system,{{50,"slide",0,0,-1,{
        {122,0,{1600009,0},{"box.png"}},
        {150,0,{0x1040,20,6,70,50,1,240,30,60,100,0,1600009}},
        {150,0,{0x400f01,20,4,0,0,-1000000,-1000000,50,20,-1000000,-1000000,0,16777216}},
        {150,0,{0x410f01,20,50,0,0,-1000000,-1000000,0,0,-1000000,-1000000}},
        {150,0,{0x400f01,20,2,0,0,-1000000,-1000000,20,10,-1000000,-1000000,0,16777216,2}}
    }}});
    auto moving = World::choose_title(slide,1);
    moving.advance_title(2);
    require(!moving.unsupported && moving.layers().size()==2);
    const auto& box = moving.layers().back();
    require(box.file=="box.png" && box.window_width==70 && box.x==40 && box.y==40 && box.alpha(2)==80);
    moving.advance_title(3);
    require(box.x==30 && box.y==25 && box.alpha(3)==120);
    moving.advance_title(6);
    require(box.x==20 && box.y==10 && box.alpha(6)==240);

    // A queued frame switch and tint keep the atlas, anchor and opacity clock.
    auto cells = World::title_event(show,system,{{50,"cells",0,0,-1,{
        {150,0,{0x1000,20,8,3,2,1,240,30,60,100,0},{"sheet.png"}},
        {150,0,{0x411001,20,0,0,0,2,-1000000,0,0,-1000000,-1000000,0,16777216}},
        {150,0,{0x410001,20,0,0,0,6,-1000000,0,0,-1000000,-1000000,0,16777216,2}},
        {150,0,{0x410f01,20,4,0,0,-1000000,-1000000,0,0,-1000000,-1000000,0,33554432,2,0,20,40,60}}
    }}});
    auto swap = World::choose_title(cells,1);
    require(!swap.unsupported && swap.layers().back().pattern == 2);
    swap.advance_title(4);
    const auto& sheet = swap.layers().back();
    require(sheet.pattern == 6 && sheet.anchor == 1 && sheet.alpha(4) == 120 &&
            sheet.x == 30 && sheet.y == 60 && sheet.tone == std::array<int,3>{60,70,80});
    swap.advance_title(8);
    require(sheet.tone == std::array<int,3>{20,40,60} && sheet.alpha(8) == 240);

    // Move may select any of the four Show blend modes, including subtract.
    // The move still interpolates coordinates and keeps the existing file.
    auto subtract = World::title_event(show,system,{{50,"subtract",0,0,-1,{
        {150,0,{0,20,0,1,1,1,50,0,0,100,0},{"rain.png"}},
        {150,0,{0x201,20,120,0,0,1,50,0,60,100,0}}
    }}});
    auto sub = World::choose_title(subtract,1);
    sub.advance_title(60);
    require(!sub.unsupported && sub.layers().back().blend == 2 &&
            sub.layers().back().file == "rain.png" && sub.layers().back().y == 30);
    sub.advance_title(120);
    require(sub.layers().back().blend == 2 && sub.layers().back().y == 60);
    // Older picture commands store RGB percentages in one word before the delay.
    auto packed = World::title_event(show,system,{{50,"packed",0,0,-1,{
        {150,0,{0x1000,20,0,2,1,1,255,3,4,100,0,0,0x503214},{"sheet.png"}},
        {150,0,{0xf01,20,0,0,0,2,255,3,4,-1000000,0,0,0x646464,3}}
    }}});
    auto legacy = World::choose_title(packed,1);
    require(!legacy.unsupported && legacy.layers().back().tone == std::array<int,3>{20,50,80});
    legacy.advance_title(2);
    require(legacy.layers().back().pattern == 1);
    legacy.advance_title(3);
    require(legacy.layers().back().pattern == 2 &&
            legacy.layers().back().tone == std::array<int,3>{100,100,100});

    // An erase may retain the editor's relative-coordinate bit after a
    // picture move. Its operands are still just an ID and a duration.
    auto erase = World::title_event(show,system,{{50,"erase",0,0,-1,{
        {150,0,{0x10f02,10,6}}
    }}});
    auto fade = World::choose_title(erase,1,20);
    fade.advance_title(3);
    require(!fade.unsupported && fade.layers().front().alpha(3) == 127);
    fade.advance_title(6);
    require(fade.layers().empty());

    auto delayed = World::title_event(show,system,{{50,"cancel",0,0,-1,{
        {150,0,{0,11,0,1,1,1,255,0,0,100,0},{"left.png"}},
        {150,0,{0,12,0,1,1,1,255,0,0,100,0},{"right.png"}},
        {150,0,{0x1000002,10,0,5,0,12}},
        {150,0,{3,11}}
    }}});
    auto cancel = World::choose_title(delayed,1);
    cancel.advance_title(6);
    require(!cancel.unsupported && cancel.layers().size() == 1 && cancel.layers()[0].id == 11);

    // A parallel event can fade a range during a wait before the menu.
    Event fade_boot{17,"fade",0,0,{Page{}}};
    fade_boot.pages.front().trigger = 1;
    fade_boot.pages.front().commands = {
        {150,0,{0,10,0,1,1,1,255,0,0,100,0},{"first.png"}},
        {150,0,{0,11,0,1,1,1,255,0,0,100,0},{"last.png"}},
        {180,0,{5}}, {102,0,{1},{"ok"}}, {401,0,{2}}, {499,0}
    };
    auto fading = World::title_event(fade_boot,system,{{18,"cleanup",0,0,-1,{
        {180,0,{1}}, {150,0,{0x1000002,10,3,0,6579300,10}}, {180,0,{10}}
    },3}});
    require(fading.parallel_issues.empty() && fading.initial_pictures.size() == 1 &&
            fading.initial_pictures.front().id == 11);

    // Each parallel event owns its own clock and call locals. The payload
    // written through a named slot must also be visible to a numbered read.
    Event boot{32,"clock",0,0,{Page{}}};
    auto& boot_page = boot.pages.front();
    boot_page.trigger = 1;
    boot_page.commands = {
        {180,0,{3}}, {221,0,{1100001,7,2000051,0}},
        {221,0,{1100002,8,2000051,0}}, {221,0,{3000008,7,3000004,0}},
        {102,0,{2},{R"(\self[1] \self[2] \s[8])", R"(\v[34])"}},
        {401,0,{2}}, {401,0,{3}}, {499,0}
    };
    std::vector<Common> tasks{
        {11,"writer",0,0,-1,{
            {122,0,{1600005,0},{"Save/SaveData07.sav"}},
            {121,0,{1600000,42,0,0}}, {180,0,{2}},
            {222,0,{1600000,1600005,2000051,0}},
            {122,0,{1600006,0},{"named"}}, {222,0,{1600006,7,3000004,0}},
            {121,0,{9000007,1,0,0}},
        },0x22,2000000,0},
        {12,"counter",0,0,-1,{{121,0,{1600000,1,0,256}},{121,0,{2000034,1600000,0,0}}},0x23},
        {13,"inactive",0,0,-1,{{121,0,{9000007,0,0,0}}},0x22,2000000,1},
        {14,"late",0,0,-1,{{180,0,{3}},{121,0,{9000007,0,0,0}}},0x23},
        {15,"unknown",0,0,-1,{{111,0,{1,0,0,2}}, {401,0,{1}},
            {999,1,{1234},{},std::nullopt,2}, {499,0}},0x23}
    };
    const auto result = World::title_event(boot, system, tasks);
    require(result.selection == 1 && result.choices[0].label == "42 0 named");
    require(result.choices[1].label == "3");
    require(result.parallel_issues.size() == 1 && result.parallel_issues[0].common_id == 15 &&
            result.parallel_issues[0].opcode == 999 && result.parallel_issues[0].pc == 2 &&
            result.parallel_issues[0].args == Args{1234});

    // Use the sample only to initialize the map and database. All programs below
    // are synthetic, installed into one adjacent event in memory.
    auto data = root / "Data";
    World w(data, transfer(data, {-1, 1, 1, 1}));
    // The sample stores fewer temporary status rows than party records.
    require(w.db.state.at(17).linked_state == 0);
    require(w.db.state.at(17).numbers.size() == w.db.state.at(0).numbers.size());
    Event event{0, "test", 1, 2, {Page{}}};
    w.place.map.events = {event};
    auto run = [&](std::vector<Command> program) {
        w.dismiss();
        w.place.map.events.front().pages.front().commands = std::move(program);
        w.interact();
    };
    constexpr int count = 2000000;
    // A push script reads the first reserved destination immediately after
    // op 201. The sprite still starts at the old pixel, not the final tile.
    {
        auto scene = w;
        std::fill(scene.place.map.tiles.begin(),scene.place.map.tiles.end(),100000);
        scene.config.step_width = 1;
        auto& box = scene.place.map.events.front();
        box.pages.front().route.settings[1] = 3;
        scene.config.event_speeds.fill(scene.config.tile_size/2);
        box.pages.front().commands = {
            {121,0,{count,9190003,0,0}},
            {201,0,{-1},{},Route{{},{{0,{}},{0,{}}}}},
            {121,0,{count+1,9190003,0,0}},
            {201,0,{-2},{},Route{{},{{0,{}}}}},
            {121,0,{count+2,9180003,0,0}},
            {124,0,{count+4,0x1000,-2,17}}, // player moving
            {124,0,{count+5,0x1000,-1,17}}, // event moving
            {202,0},
            {121,0,{count+3,9190003,0,0}},
            {124,0,{count+6,0x1000,-2,17}},
            {124,0,{count+7,0x1000,-1,17}},
            {101,0,{},{"done"}}};
        scene.interact();
        require(!scene.unsupported && scene.waiting());
        require(scene.global_number(0) == 4 && scene.global_number(1) == 5);
        require(scene.global_number(2) == 3);
        require(scene.global_number(4) == 1 && scene.global_number(5) == 1);
        require(scene.player_pixels().y == scene.config.tile_size);
        require(scene.event_pose(box,box.pages.front()).pixels.y == 2*scene.config.tile_size);
        scene.update(1000);
        require(scene.message == "done" && scene.global_number(3) == 6);
        require(scene.global_number(6) == 0 && scene.global_number(7) == 0);
    }
    // A delayed route assignment to a global does not need an event target.
    {
        auto scene = w;
        scene.place.map.events.front().pages.front().commands = {
            {121,0,{count,4,0,0}},
            {201,0,{-2},{},Route{{},{{47,{6}},{28,{count,9}}}}},
            {121,0,{count+1,count,0,0}},
            {202,0},
            {201,0,{-1},{},Route{{},{{28,{count+2,7}},{28,{1100000,8}}}}},
            {121,0,{count+3,1100000,0,0}},
            {101,0,{},{R"(\v[0] \v[1] \v[2] \v[3])"}}};
        scene.interact();
        require(!scene.unsupported && scene.waiting());
        scene.update(100);
        require(!scene.unsupported && scene.message == "9 4 7 8");
        require(scene.global_number(0) == 9 && scene.global_number(99999) == 0);
    }
    {
        auto scene = w;
        auto shake = [&](int settings, int duration) {
            scene.place.map.events.front().pages.front().commands = {
                {280,0,{settings,duration}}};
            scene.interact();
        };
        shake(0x42,12);
        const auto start = scene.effects.offset();
        require(!scene.unsupported && start.x == 0 && start.y > 0);
        scene.update(67);
        require(scene.effects.offset().y == -start.y);
        scene.update(200);
        require(scene.effects.offset() == Point{});
        shake(0x104,60);
        const auto horizontal = scene.effects.offset();
        require(!scene.unsupported && horizontal.y == 0 && horizontal.x > start.y);
        scene.update(267);
        require(scene.effects.offset().x > 0);
        shake(0x200,60);
        require(!scene.unsupported && scene.effects.offset() == Point{});
        shake(0x07,30);
        require(scene.unsupported == 280 && scene.effects.offset() == Point{});
    }
    // Frequency belongs to autonomous movement. A forced wait still lasts
    // the specified number of frames, including at the slowest frequency.
    {
        auto scene = w;
        auto& route_page = scene.place.map.events.front().pages.front();
        route_page.commands = {
            {201,0,{-2},{},Route{{},{{30,{6}},{47,{6}},{45,{80}}}}},
            {202,0}, {101,0,{},{"done"}}};
        scene.interact();
        require(!scene.unsupported && scene.waiting());
        scene.update(99);
        require(scene.player_opacity() == 255);
        scene.update(100);
        require(scene.player_opacity() == 80 && scene.message == "done");
        scene.dismiss();
        route_page.commands = {{201,0,{-2},{},Route{{},{{45,{-1}},{47,{6}},{45,{1000}}}}},
                               {202,0}, {101,0,{},{"fade"}}};
        scene.interact();
        require(!scene.unsupported && scene.player_opacity() == 0);
        scene.update(200);
        require(scene.player_opacity() == 255 && scene.message == "fade");
        scene.dismiss();
        route_page.commands = {{201,0,{-2},{},Route{{},{{45,{11}},{30,{7}}}}}};
        scene.interact();
        require(scene.unsupported == 201 && scene.player_opacity() == 255);
    }
    {
        auto scene = w;
        auto& route_page = scene.place.map.events.front().pages.front();
        route_page.commands = {{201,0,{-2},{},Route{{0,0,0,0,0,3},
            {{50,{}},{47,{6}},{52,{}},{47,{6}}}}}};
        scene.interact();
        require(!scene.unsupported && scene.player_pattern(1) == 0);
        scene.update(100);
        require(scene.player_pattern(1) == 2);
        scene.update(225);
        require(scene.player_pattern(1) == 0);
        scene.update(10000);
        require(scene.player_pattern(1) == 0);
        route_page.commands = {{201,0,{-2},{},Route{{},{{51,{}}}}}};
        scene.interact();
        scene.update(11000);
        require(!scene.unsupported && scene.player_pattern(1) == 1);
        route_page.commands = {{201,0,{-2},{},Route{{0,0,0,0,0,1},{{52,{}}}}}};
        scene.interact();
        require(scene.unsupported == 201 && scene.player_pattern(1) == 1);
        // A repeating turn-in-place route (code 8..11 without explicit wait)
        // paces each cycle by one frame instead of rejecting with unsupported=201.
        auto spin = w;
        spin.place.map.events.front().pages.front().commands = {
            {201,0,{-2},{},Route{{3,3,3,0,3,3},{{11,{}},{10,{}},{8,{}},{9,{}}}}}};
        spin.interact();
        require(!spin.unsupported);
        spin.update(50);
        require(!spin.unsupported);
        // Common-event menu toggles lock movement with an empty repeating
        // route and release it with an empty one-shot route.
        auto hold_route = w;
        hold_route.place.map.layers = 1;
        hold_route.place.map.tiles.assign(size_t(hold_route.place.map.width)*hold_route.place.map.height,0);
        hold_route.set.flags.at(hold_route.set.tile_index(0)) = 0;
        hold_route.place.map.events.front().pages.front().commands = {
            {201,0,{-2},{},Route{{3,3,3,0,3,1},{}}}};
        hold_route.interact();
        require(!hold_route.unsupported);
        hold_route.update(100);
        require(!hold_route.step(Facing::right));
        hold_route.place.map.events.front().pages.front().commands = {
            {201,0,{-2},{},Route{{3,3,3,0,3,0},{}}}};
        hold_route.interact();
        require(!hold_route.unsupported && hold_route.step(Facing::right));
        // A repeating approach route (code 17, flags=1) starting when already on
        // the player's tile waits 1 frame and retries instead of failing op=201.
        auto chase_same = w;
        chase_same.place.map.events.front().x = uint32_t(chase_same.player.x);
        chase_same.place.map.events.front().y = uint32_t(chase_same.player.y);
        chase_same.place.map.events.front().pages.front().commands = {
            {201,0,{-1},{},Route{{3,3,3,0,3,1},{{17,{}}}}}};
        chase_same.interact();
        require(!chase_same.unsupported);
        chase_same.update(50);
        require(!chase_same.unsupported);
        // Overlapping touch events on the same tile prefer the later/higher-ID event.
        World overlap(data, transfer(data, {-1, 1, 1, 1}));
        overlap.place.map.layers = 1;
        overlap.place.map.tiles.assign(size_t(overlap.place.map.width)*overlap.place.map.height, 0);
        overlap.set.flags.at(overlap.set.tile_index(0)) = 0;
        Event base_door{1, "door", 2, 1, {Page{}}};
        base_door.pages.front().trigger = 3;
        base_door.pages.front().commands = {{101, 0, {}, {"door"}}};
        Event guard_ev{9, "guard", 2, 1, {Page{}}};
        guard_ev.pages.front().trigger = 3;
        guard_ev.pages.front().commands = {{101, 0, {}, {"guard"}}};
        overlap.place.map.events = {base_door, guard_ev};
        require(overlap.step(Facing::right));
        overlap.arrive({1, 1});
        require(overlap.message == "guard");
        // Parallel op=101 waits while foreground is busy, then promotes to foreground
        // and runs subsequent commands once the player confirms the message.
        Event par_msg_boot{1,"par_msg_boot",0,0,{Page{}}};
        par_msg_boot.pages.front().trigger = 1;
        par_msg_boot.pages.front().commands = {
            {102,0,{1},{"go"}}, {401,0,{2}},
            {121,1,{2000070,1,0,4}},
            {101,1,{},{"fg"}},
            {499,0,{}}};
        Common par_msg_ce;
        par_msg_ce.id = 0;
        par_msg_ce.name = "par_msg";
        par_msg_ce.trigger = 34; // equal, conditional parallel
        par_msg_ce.condition_address = 2000070;
        par_msg_ce.condition_value = 1;
        par_msg_ce.program = {
            {101,0,{},{"from_parallel"}},
            {121,0,{2000070,2,0,4}},
            {121,0,{2000071,42,0,4}}};
        auto pt = World::title_event(par_msg_boot, system, {par_msg_ce});
        auto pw = World::choose_title(pt, 0);
        pw.advance_title(2);
        require(pw.parallel_issues.empty() && pw.message == "fg");
        pw.interact(); // dismiss foreground message
        pw.advance_title(5);
        require(pw.parallel_issues.empty() && pw.message == "from_parallel");
        pw.interact(); // confirm promoted parallel message
        require(!pw.talking() && pw.global_number(71) == 42);
        // op=290 character auto-flash (a[0] == 33 / 0x21) starts and clears cleanly.
        auto cf = w;
        cf.place.map.events.front().pages.front().commands = {
            {290, 0, {33, 25, -2, 0, 100, 0, 0}},
            {290, 0, {33, 0, -2, 0, 0, 0, 0}},
            {101, 0, {}, {"flashed"}}};
        cf.interact();
        require(!cf.unsupported && cf.message == "flashed");
        // op=122 keyboard string input with 0x1003 (half-width/digits mode) awaits text cleanly.
        auto kb = w;
        kb.place.map.events.front().pages.front().commands = {
            {122, 0, {3000000, 0x1003, 8}},
            {101, 0, {}, {R"(\s[0])"}}};
        kb.interact();
        require(!kb.unsupported && kb.awaiting_text() && kb.text_input_max() == 8);
        require(kb.submit_text("19860904") && kb.message == "19860904");
        // op=150 simple window (type 3) with non-positive dynamic dimensions clamps to 0
        // instead of failing (e.g. off-screen lantern darkness border strips).
        Event neg_boot{1, "neg_boot", 0, 0, {Page{}}};
        neg_boot.pages.front().trigger = 1;
        neg_boot.pages.front().commands = {
            {102, 0, {1}, {"go"}}, {401, 0, {2}},
            {150, 1, {48, 10, 0, 320, -40, 1, 255, 0, 240, 100, 0}, {"black.png"}},
            {101, 1, {}, {"clamped"}},
            {499, 0, {}}};
        auto nt = World::title_event(neg_boot, system);
        auto negpic = World::choose_title(nt, 0);
        require(!negpic.unsupported && negpic.message == "clamped");
        // op=124 character properties 11 (IsOnScreen), 13 (trigger), 14/15 (range X/Y).
        auto cprop = w;
        auto& cp_ev = cprop.place.map.events.front();
        cp_ev.pages.front().range_x = 3;
        cp_ev.pages.front().range_y = 2;
        cp_ev.pages.front().commands = {
            {124, 0, {2000021, 0x1000, -1, 11}},
            {124, 0, {2000022, 0x1000, -1, 13}},
            {124, 0, {2000023, 0x1000, -1, 14}},
            {124, 0, {2000024, 0x1000, -1, 15}},
            {101, 0, {}, {R"(\v[21],\v[22],\v[23],\v[24])"}}};
        cprop.interact();
        require(!cprop.unsupported && cprop.message == "1,0,3,2");
    }
    {
        // Character properties use the target event's current page, not the caller's.
        auto scene = w;
        auto& events = scene.place.map.events;
        events.push_back(Event{923,"target",0,0,{Page{},Page{}}});
        events.back().pages.back().shadow = 4;
        events.push_back(Event{924,"empty",0,0,{}});
        events.front().pages.front().commands = {
            {124,0,{2000021,0x1000,923,12}},
            {124,0,{2000022,0x1000,923,8}},
            {124,0,{2000023,0x1000,924,12}},
            {124,0,{2000024,0x1000,924,8}},
            {173,0,{923,0}},
            {124,0,{2000025,0x1000,923,12}},
            {101,0,{},{R"(\v[21],\v[22],\v[23],\v[24],\v[25])"}}};
        scene.interact();
        require(!scene.unsupported && scene.message == "2,4,0,0,-1");
    }
    {
        auto zoom = w;
        zoom.place.map.events.front().pages.front().commands = {
            {121,0,{count,500,0,0}}, {290,0,{2,12,0,0,40,50,count}},
            {180,0,{12}}, {290,0,{2,12,0,0,40,50,100}}};
        zoom.interact();
        require(!zoom.unsupported && zoom.effects.center == Point{40,50});
        zoom.update(100);
        require(zoom.effects.scale() == 3.f);
        zoom.update(200);
        require(zoom.effects.scale() == 5.f);
        zoom.update(400);
        require(zoom.effects.scale() == 1.f);
        zoom.place.map.events.front().pages.front().commands = {{290,0,{2,0,0,0,0,0,0}}};
        zoom.interact();
        require(zoom.unsupported == 290 && zoom.effects.scale() == 1.f);
    }

    // A replacement route takes over at the next step boundary. Finish the
    // step in flight, discard the pending tail and wait for the new endpoint.
    {
        auto redirect = w;
        redirect.place.map.events.front().pages.front().commands = {
            {201,0,{-2},{},Route{{},{{38,{}},{48,{}},{2,{}},{45,{0}},{2,{}}}}},
            {201,0,{-2},{},Route{{},{{0,{}}}}}, {202,0}, {101,0,{},{"arrived"}}};
        redirect.interact();
        require(!redirect.unsupported && redirect.waiting() && redirect.player_moving());
        redirect.update(2000);
        require(redirect.message == "arrived" && redirect.player_half() == Point{3,3} &&
                redirect.player_opacity() == 255 && redirect.facing == Facing::down);
    }

    // Opcode 210 selects a page by zero-based index, independent of the
    // currently active page. A nested return must restore the caller's self.
    {
        auto pages = w;
        auto& source = pages.place.map.events.front();
        source.pages.front().commands = {
            {121,0,{1100000,3,0,0}}, {210,0,{-1,1}},
            {101,0,{},{R"(\self[0] \v[1] \v[2])"}}};
        Page hidden{};
        hidden.conditions[0] = 0x21;
        hidden.variables[0] = 1100000;
        hidden.thresholds[0] = 100;
        hidden.commands = {{121,0,{count,7,0,0}}, {210,0,{count,0}},
                           {121,0,{count+1,1100000,0,0}}, {172,0}, {175,0}};
        source.pages.push_back(hidden);
        Event callee{7,"other",4,4,{Page{}}};
        callee.pages.front().commands = {{121,0,{1100000,8,0,0}}, {180,0,{1}},
                                         {121,0,{count+2,1100000,0,0}}};
        pages.place.map.events.push_back(callee);
        pages.interact();
        require(!pages.unsupported && pages.waiting() && pages.current_event() == 7);
        pages.update(50);
        require(!pages.unsupported && pages.current_event() == 0 && pages.message == "3 3 8");
        pages.dismiss();
        pages.place.map.events.front().pages.front().commands = {{210,0,{7,1}}};
        pages.interact();
        require(pages.unsupported == 210 && pages.current_event() == 0);
    }

    // A transfer does not end the caller. Self still belongs to the source
    // event, while numbered event addresses refer to the displayed map.
    {
        auto travel = w;
        travel.place.map.events.front().pages.front().commands = {
            {121,0,{1100000,7,0,0}},
            {130,0,{-1,1,1,2}}, {180,0,{1}},
            {121,0,{count,1100000,0,0}},
            {121,0,{1100000,9,0,0}},
            {121,0,{count+1,1000000,0,0}},
            {130,0,{-1,1,1,1}}, {121,0,{count+2,1000000,0,0}},
            {101,0,{},{R"(\v[0] \v[1] \v[2])"}}};
        travel.interact();
        require(!travel.unsupported && travel.place.map_id == 2 && travel.waiting());
        travel.update(50);
        require(!travel.unsupported && travel.place.map_id == 1 && travel.message == "7 9 9");
    }

    // Suspending a background patrol must not turn the rest of its planned
    // duration into a forced route that holds up an unrelated cutscene.
    {
        auto scene = w;
        Page patrol;
        patrol.route.settings[3] = 1;
        patrol.route.steps = {{47,{120}}};
        scene.place.map.events.push_back({5,"patrol",3,3,{patrol}});
        scene.place.map.events.front().pages.front().commands = {
            {201,0,{-2},{},Route{{},{{47,{3}}}}}, {202,0},
            {101,0,{},{"ready"}}};
        scene.update(10);
        scene.interact();
        scene.update(30);
        require(!scene.unsupported && scene.waiting() && scene.message.empty());
        scene.update(80);
        require(!scene.unsupported && scene.message == "ready");
    }

    // Custom routes dispatch after the configured idle interval. Each
    // movement observes the positions at dispatch, even on the first lap.
    {
        auto scene_with_route = [&](std::vector<Step> steps, int frequency = 0, int flags = 0) {
            auto scene = w;
            std::fill(scene.place.map.tiles.begin(),scene.place.map.tiles.end(),100000);
            scene.config.directions = 4;
            scene.config.step_width = 2;
            scene.config.event_speeds[3] = 4 * scene.config.tile_size;
            Page walk;
            walk.route.settings = {3,3,uint8_t(frequency),1,2,uint8_t(flags)};
            walk.route.steps = std::move(steps);
            scene.place.map.events.push_back({7,"walker",3,3,{walk}});
            return scene;
        };
        // A map step and the moving flag follow the game's quarter-pixel
        // speed table. The hero and autonomous event have separate rates.
        auto manual = scene_with_route({});
        manual.config.hero_speeds[3] = manual.config.tile_size / 2;
        require(manual.step(Facing::right));
        manual.update(133);
        require(manual.player_moving());
        manual.update(134);
        require(!manual.player_moving());

        // A graphicless doorway is walkable for the hero but reserves its
        // cell against another map event, unless either route allows passage.
        auto doorway = [&](bool through, bool bypass) {
            auto scene = scene_with_route({{2,{}}});
            Page trigger;
            trigger.trigger = 3;
            if (through) trigger.route.settings[4] |= 8;
            if (bypass) scene.place.map.events[1].pages.front().route.settings[4] |= 8;
            scene.place.map.events.push_back({8,"door",4,3,{trigger}});
            require(scene.can_move({3,3}, Facing::right));
            scene.update(10);
            scene.update(40);
            require(!scene.unsupported);
            return scene.place.map.events[1].x;
        };
        require(doorway(false,false) == 3);
        require(doorway(true,false) == 4);
        require(doorway(false,true) == 4);

        auto path = scene_with_route({{60,{5,3}},{28,{count,7}}});
        Event obstacle{8,"obstacle",4,3,{Page{}}};
        obstacle.pages.front().graphic = "solid.png";
        path.place.map.events.push_back(obstacle);
        for (int ms = 10; ms <= 130; ms += 20) {
            path.update(ms);
            require(!path.unsupported);
            const auto& walker = path.place.map.events[1];
            require(walker.x != 4 || walker.y != 3);
        }
        require(path.place.map.events[1].x == 5 && path.place.map.events[1].y == 3 &&
                path.global_number(0) == 7);
        auto paced = scene_with_route({{2,{}},{2,{}}},1);
        paced.update(10);
        paced.update(100);
        require(paced.place.map.events.back().x == 3);
        paced.update(350);
        paced.update(370);
        paced.update(400);
        require(paced.place.map.events.back().x == 4);
        paced.update(710);
        paced.update(740);
        require(paced.place.map.events.back().x == 5);

        auto chase = scene_with_route({{17,{}},{17,{}}});
        chase.player = {1,3};
        chase.update(10);
        chase.player = {2,6};
        chase.update(30);
        chase.update(50);
        require(chase.place.map.events.back().x == 2 && chase.place.map.events.back().y == 4);
        auto flee = scene_with_route({{18,{}}});
        flee.player = {1,3};
        flee.update(10);
        flee.update(30);
        require(!flee.unsupported && flee.place.map.events.back().x == 4);
        auto wander = scene_with_route({{16,{}}});
        wander.update(10);
        wander.update(30);
        const auto& actor = wander.place.map.events.back();
        require(!wander.unsupported && std::abs(int(actor.x)-3) + std::abs(int(actor.y)-3) == 1);

        auto contact = scene_with_route({{17,{}}},0,2);
        auto& patrol = contact.place.map.events.back().pages.front();
        patrol.trigger = 4;
        patrol.commands = {{101,0,{},{"caught"}}};
        contact.player = {2,3};
        contact.update(10);
        require(contact.message == "caught" && contact.current_event() == 7);
        require(contact.place.map.events.back().x == 3);
        auto loop = scene_with_route({{55,{count,1}}},0,1);
        loop.update(10);
        loop.update(30);
        loop.update(50);
        require(!loop.unsupported && loop.global_number(0) == 3);
        auto invalid = scene_with_route({{47,{2}},{255,{42}}});
        invalid.update(10);
        invalid.update(100);
        const auto issue = invalid.issue();
        require(invalid.unsupported == 201 && issue && issue->common_id == 7 &&
                issue->pc == 1 && issue->args == Args{0,255,42});
    }

    // Two actors can walk in single file. Each step reserves its destination,
    // not the previous cell or the endpoint of the entire route.
    {
        auto tandem = [&](int steps) {
            auto scene = w;
            std::fill(scene.place.map.tiles.begin(),scene.place.map.tiles.end(),100000);
            Page solid;
            solid.graphic = "actor.png";
            solid.route.settings[1] = 3;
            scene.place.map.events.push_back({5,"front",3,3,{solid}});
            scene.place.map.events.push_back({6,"rear",2,3,{solid}});
            Route lead{{},{{49,{}},{2,{}}}};
            if (steps == 2) lead.steps.push_back({2,{}});
            scene.place.map.events.front().pages.front().commands = {
                {201,0,{5},{},lead}, {201,0,{6},{},Route{{},{{49,{}},{2,{}},{2,{}}}}},
                {202,0}, {101,0,{},{"done"}}};
            scene.interact();
            scene.update(2000);
            return scene;
        };
        auto pair = tandem(2);
        require(!pair.unsupported && pair.message == "done" &&
                pair.place.map.events[1].x == 5 && pair.place.map.events[2].x == 4);
        auto occupied = tandem(1);
        // A non-skippable stride retries at the obstruction. The following
        // wait must not finish just because the first retry time has passed.
        require(!occupied.unsupported && occupied.waiting() && occupied.message.empty());
        require(occupied.place.map.events[1].x == 4 && occupied.place.map.events[2].x == 3);
        occupied.place.map.events[1].y = 4;
        occupied.update(2050);
        require(occupied.waiting() && occupied.message.empty());
        occupied.update(3000);
        require(!occupied.unsupported && occupied.message == "done" &&
                occupied.place.map.events[2].x == 4);
    }
    // Approach-position takes one step per route command, even for distant
    // destinations. The destination uses tile units in half-step mode too.
    {
        auto approach = [&](Route route, int directions = 4, bool obstacle = false) {
            auto scene = w;
            scene.config.directions = directions;
            std::fill(scene.place.map.tiles.begin(),scene.place.map.tiles.end(),100000);
            scene.place.map.events.front().pages.front().commands = {
                {201,0,{-2},{},std::move(route)}, {202,0}, {101,0,{},{"done"}}};
            if (obstacle) {
                Event wall{7,"wall",2,1,{Page{}}};
                wall.pages.front().graphic = "wall.png";
                scene.place.map.events.push_back(wall);
            }
            scene.interact();
            scene.update(2000);
            return scene;
        };
        auto half = approach(Route{{},{{48,{}},{54,{1,6}}}});
        require(!half.unsupported && half.message == "done" && half.player_half() == Point{2,3});
        auto sequence = approach(Route{{},{{49,{}},{54,{1,1}},{54,{3,1}},{54,{3,1}},{54,{3,4}}}});
        require(sequence.message == "done" && sequence.player == Point{3,2});
        auto diagonal = approach(Route{{},{{49,{}},{54,{5,2}}}},8);
        require(diagonal.message == "done" && diagonal.player == Point{2,2});
        auto detour = approach(Route{{},{{49,{}},{54,{5,2}}}},4,true);
        require(detour.message == "done" && detour.player == Point{1,2});
        auto blocked = approach(Route{{0,0,0,0,0,2},{{49,{}},{54,{5,1}},{54,{1,3}}}},4,true);
        require(blocked.message == "done" && blocked.player == Point{1,2});
        auto bad = approach(Route{{},{{54,{1,3}},{54,{1}}}});
        require(bad.unsupported == 201 && bad.player == Point{1,1});
    }
    // A script converts a logical width to absolute pen coordinates using Sys119.
    {
        auto scaled = World::choose_title(read_title(data), 0);
        scaled.dismiss();
        scaled.player = {1,1};
        scaled.facing = Facing::down;
        scaled.place.map.events = {event};
        scaled.place.map.events.front().pages.front().commands = {
            {121,0,{count,42,9000119,8192}},
            {150,0,{0x20,1,0,1,1,1,255,0,0,100,0},{R"(label\ax[\v[0]]
<R>\ay[4]10)"}},
            {101,0,{}, {R"(\v[0])"}}
        };
        scaled.interact();
        require(!scaled.unsupported && scaled.message == "84" && !scaled.layers().empty());
        const auto& scaled_label = scaled.layers().back();
        require(scaled_label.caption_width == 42 && scaled_label.rows_text.at(1).y == 2);
    }
    run({{121,0,{count,100,0,0,0,0,0}},{101,0,{}, {R"(\v[0])"}}});
    require(w.message == "100");
    run({{121,0,{count,100,0,0,0,1,0}}});
    require(w.unsupported == 121);
    {
        auto scene = w;
        scene.dismiss();
        auto& table = scene.db.state.at(1);
        table.fields = {2000,1001,1000};
        table.numbers = {{1,2},{3,4}};
        scene.place.map.events.front().pages.front().commands = {
            {121,0,{count,1,0,0}},
            {121,0,{1100000000,9,2,0x100,1,count,1}},
            {121,0,{1100000000,6,0,0,1,0,2}}};
        scene.interact();
        require(!scene.unsupported && table.numbers[1] == Args{3,15} &&
                table.numbers[0] == Args{6,2});
        scene.place.map.events.front().pages.front().commands = {
            {121,0,{1100000000,8,0,0,1,1,0}}};
        scene.interact();
        require(scene.unsupported == 121 && table.numbers[1] == Args{3,15});
    }
    run({{121,0,{count,6,0,0x10000,2}},{121,0,{count+1,2,0,0x100}},
         {121,0,{count,-3,0,0x10300,1}},{121,0,{count,2,0,0x10400,2}},
         {101,0,{}, {R"(\v[0] \v[1] \v[2])"}}});
    require(w.message == "-9 -12 3");
    run({{121,0,{count+1,2147483647,0,4}},{121,0,{count,2,0,0x10300,1}}});
    require(w.unsupported == 121);
    run({{101,0,{}, {R"(\v[0])"}}});
    require(w.message == "-9");
    run({
        {121, 0, {count, 3, 0, 0}},
        {179, 0, {0}}, {999, 1}, {498, 0},
        {179, 0, {count}},
            {170, 1},
                {121, 2, {count, 1, 0, 256}},
                {111, 2, {1, count, 3, 0}},
                {401, 2, {1}}, {171, 3}, {499, 2},
                {999, 2},
            {498, 1},
        {498, 0},
        {180, 0, {count}}, {101, 0, {}, {"done"}}
    });
    require(w.waiting());
    w.update(99);
    w.interact();
    require(w.waiting() && w.message.empty());
    w.update(100); // 3 initial + 3 increments, six frames at 60 Hz
    require(w.message == "done" && !w.unsupported);

    // Basic key waits yield without consuming the next instruction or time.
    run({{123,0,{count,0x21}}, {123,0,{count+1,0xb0}},
         {123,0,{count+2,0x87}}, {101,0,{}, {R"(\v[0] \v[1] \v[2])"}}});
    require(w.waiting() && !w.unsupported);
    w.update(150);
    require(w.waiting() && w.message.empty());
    w.press(4);
    require(w.waiting() && w.message.empty());
    w.press(11);
    require(w.waiting() && w.message.empty());
    w.press(8);
    require(!w.waiting() && w.message == "0 11 8");
    // A specific raw keyboard key retains its WOLF physical code when supplied
    // by a mapped virtual control. Unrelated logical controls must not wake it.
    run({{123,0,{count,0x1181,145}},
         {101,0,{}, {R"(\v[0])"}}});
    require(w.waiting() && !w.unsupported && w.key_wait_accepts(11));
    w.press(10);
    require(w.waiting() && w.message.empty());
    w.set_keyboard_key(135,true); // explicit physical key is authoritative
    w.press(11);
    require(w.waiting() && w.message.empty());
    w.set_keyboard_key(135,false);
    w.press(11);
    require(!w.waiting() && w.message == "145");
    w.set_held_keys(1u << 11);
    run({{123,0,{count,0x1100,145}},
         {101,0,{}, {R"(\v[0])"}}});
    require(!w.unsupported && w.message == "145");
    w.set_held_keys(0);
    run({{123,0,{count,0x1100,145}},
         {101,0,{}, {R"(\v[0])"}}});
    require(!w.unsupported && w.message == "0");
    run({{124,0,{count,0x3000,0}}, {121,0,{count+1,999995,10,1}},
         {121,0,{count+2,-999995,-10,1}}, {101,0,{}, {R"(\v[0] \v[1] \v[2])"}}});
    require(w.message == "1 999999 -999999");
    // A missing map event has no coordinates. Resolve the selector before
    // arithmetic, without treating it as an index or a party slot.
    run({{121,0,{count,137,0,0}}, {124,0,{count+1,0x1000,count,2}},
         {124,0,{count+2,0x1000,137,3}}, {124,0,{count+3,0x1000,137,5}},
         {101,0,{}, {R"(\v[1] \v[2] \v[3])"}}});
    require(!w.unsupported && w.message == "-1 -1 -1");
    // An empty event page can share a cell with an actionable page.
    {
        auto overlap = w;
        overlap.dismiss();
        Page empty, pickup;
        empty.commands = {{0,0}};
        empty.route.settings[4] = 8;
        pickup.commands = {{101,0,{},{"found"}}};
        overlap.place.map.events = {
            {4,"decoration",1,1,{empty}}, {8,"pickup",1,1,{pickup}}};
        overlap.interact();
        require(!overlap.unsupported && overlap.message == "found");
    }
    // Position queries distinguish a walkable tile from an occupied cell.
    {
        auto& occupier = w.place.map.events.front().pages.front();
        occupier.graphic = "actor.png";
        occupier.route.settings[4] &= ~8;
        const auto original_tiles = w.place.map.tiles;
        for (uint32_t l = 0; l < w.place.map.layers; ++l)
            w.place.map.tiles[(size_t(l)*w.place.map.width+1)*w.place.map.height+2] = 100000;
        run({{121,0,{count,1,0,0}}, {124,0,{count+1,0x22000,count,2}},
             {124,0,{count+2,0x32000,count,2}}, {124,0,{count+3,0x32000,-1,2}},
             {101,0,{}, {R"(\v[1] \v[2] \v[3])"}}});
        require(!w.unsupported && w.message == "0 1 1");
        run({{124,0,{count+1,0x12000,count,2}}, {124,0,{count+2,0x12000,-1,2}},
             {101,0,{},{R"(\v[1] \v[2])"}}});
        require(!w.unsupported && w.message == "0 -1");
        run({{124,0,{count,0x32000,1}}});
        require(w.unsupported == 124);
        w.place.map.tiles = original_tiles;
        occupier = event.pages.front();
    }
    run({{150,0,{0x1020,2,0,1,1,1,255,0,0,100,0},{"a"}},
         {150,0,{0x1020,3,0,1,1,1,255,0,0,100,0},{"b"}},
         {150,0,{0x1000032,1,0,0,0,2}}, {101,0,{},{"after"}}});
    require(w.message == "after" && w.pictures.size() == 1 && w.pictures.contains(3));

    // 10AABBBBCC addresses use the field order, not the numeric column order.
    Table mixed;
    mixed.fields = {2000,1001,1000};
    mixed.numbers = {{0,0},{2,3}};
    mixed.strings = {{"zero"},{"one"}};
    mixed.name = "mixed";
    mixed.row_names = {"a","b"};
    mixed.field_names = {"label","a","b"};
    w.db.state.push_back(mixed);
    run({{250,0,{0,1,0,0x10002},{"","mixed"}}});
    require(!w.unsupported && w.db.state.back().strings[1][0].empty());
    run({{250,0,{0,0,0,0x70002},{"text","mixed","b","label"}}});
    require(!w.unsupported && w.db.state.back().strings[1][0] == "text");
    run({{250,0,{0,1,0,0x10012},{"!","mixed"}}});
    require(!w.unsupported && w.db.state.back().strings[1][0] == "text!");
    run({{250,0,{0,1,1,0x10002},{"oops","mixed"}}});
    require(w.unsupported == 250);
    // Unallocated rows read the default empty string without growing the table.
    run({{122,0,{3000000,0},{"original"}},
         {250,0,{0,12,0,0x11010,3000000},{"","mixed"}},
         {101,0,{},{R"(x\s[0])"}}});
    require(!w.unsupported && w.message == "xoriginal");
    run({{250,0,{0,12,0,0x11000,3000000},{"","mixed"}},
         {101,0,{},{R"(x\s[0])"}}});
    require(!w.unsupported && w.message == "x" && w.db.state.back().strings.size() == 2);
    run({{250,0,{0,12,0,0x10002},{"outside","mixed"}}});
    require(w.unsupported == 250);
    w.db.state.pop_back();
    w.db.user.resize(std::max<size_t>(w.db.user.size(), 90));
    w.db.user[89] = mixed;
    w.db.system.resize(std::max<size_t>(w.db.system.size(), 90));
    w.db.system[89] = mixed;
    // Database references use logical field order, including mixed text and
    // numeric columns. The inner numeric reference selects a row.
    run({{121,0,{count,1,0,0}},
         {101,0,{}, {R"(\udb[89] \sdb[89:1] \udb[89:\v[0]:1] \sdb[89:1:0] \sys[119])"}}});
    require(!w.unsupported && w.message == "mixed b 3 one 2");
    run({{101,0,{}, {R"(\cdb[0:12:4] \udb[89:1:2] \udb[89:999:1] \udb[89::0])"}}});
    require(!w.unsupported && w.message == R"(5 2 \udb[89:999:1] \udb[89::0])");
    require(!mixed.numeric_cell(1,0) && !mixed.numeric_cell(2,1) && !mixed.numeric_cell(0,3));
    run({{122,0,{9900007,0},{"test"}}, {101,0,{}, {R"(\sysS[7] \v[\udb[89:0:1]])"}}});
    require(!w.unsupported && w.message == "test 1");
    // Multi-pass expansion: a DB cell containing another \udb[...] reference
    // resolves cleanly, and cyclic references terminate within the pass bound.
    {
        const auto saved0 = w.db.user[89].strings[0][0];
        const auto saved1 = w.db.user[89].strings[1][0];
        w.db.user[89].strings[0][0] = R"(\udb[89:1:0])";
        run({{101,0,{}, {R"(\udb[89:0:0])"}}});
        require(!w.unsupported && w.message == "one");
        w.db.user[89].strings[1][0] = R"(\udb[89:0:0])";
        run({{101,0,{}, {R"(\udb[89:0:0])"}}});
        require(!w.unsupported && (w.message == R"(\udb[89:0:0])" || w.message == R"(\udb[89:1:0])"));
        w.db.user[89].strings[0][0] = saved0;
        w.db.user[89].strings[1][0] = saved1;
    }
    run({{122,0,{3000001,0},{std::string(65536,'x')}}, {122,0,{3000002,0},{R"(\s[1]!)"}}});
    require(w.unsupported == 122);
    run({{121,0,{count,1089000101,0,4}}, {121,0,{count,71,0,16}},
         {121,0,{count+1,count,1,32}}, {250,0,{89,1,0,0x1100,3000001}},
         {101,0,{}, {R"(\v[1] \s[1])"}}});
    require(w.message == "72 one" && w.db.user[89].numbers[1][1] == 71);
    run({{122,0,{3000001,0},{"a"}}, {122,0,{3000001,256},{":"}},
         {250,0,{89,1,0,0x1110,3000001}}, {101,0,{}, {R"(\s[1])"}}});
    require(w.message == "a:one" && w.db.system[89].strings[1][0] == "one");
    run({{122,0,{3000001,0},{std::string(65536,'x')}}, {122,0,{3000001,256},{"!"}}});
    require(w.unsupported == 122);
    run({{250,0,{89,-1,33,0x1100,count}}, {250,0,{89,0,-1,0x1100,count+1}},
         {101,0,{}, {R"(\v[0] \v[1])"}}});
    require(w.message == "2 3");
    run({{121,0,{count,89,0,0}}, {250,0,{count,1,0,0x1200,3000001}},
         {101,0,{}, {R"(\s[1])"}}});
    require(!w.unsupported && w.message == "one");
    run({{121,0,{count,-1,0,0}}, {250,0,{count,1,0,0x1200,3000001}}});
    require(w.unsupported == 250);
    run({{121,0,{count,1089000100,0,0}}});
    require(w.unsupported == 121);
    run({{121,0,{count,1089000201,0,0}}});
    require(w.unsupported == 121);

    // A computed index can refer to another record family. A numeric UDB
    // lookup past the last row uses the project's logical field default.
    w.db.user[89].defaults = {0,7,11};
    run({{121,0,{count,12000,0,0}},
         {250,0,{89,count,1,0x1200,count+1}},
         {250,0,{89,count,2,0x1210,count+1}},
         {101,0,{},{R"(\v[1])"}}});
    require(!w.unsupported && w.message == "18" && w.db.user[89].numbers.size() == 2);
    run({{250,0,{89,12000,1,0x200,4}}});
    require(w.unsupported == 250);
    run({{250,0,{89,12000,3,0x1200,count}}});
    require(w.unsupported == 250);
    run({{121,0,{count,-1,0,0}}, {250,0,{89,count,1,0x1200,count+1}}});
    require(w.unsupported == 250);
    w.db.system[89].defaults = w.db.user[89].defaults;
    run({{250,0,{89,12000,1,0x1100,count}}});
    require(w.unsupported == 250);
    w.db.system[89].defaults.clear();
    w.db.user[89].defaults.clear();
    run({{250,0,{89,12000,1,0x1200,count}}});
    require(w.unsupported == 250);

    // An early return unwinds only the current call, including a nested loop.
    w.db.common = {{0, "early", 0, 0, 0, {
        {179, 0, {2}}, {121, 1, {1600000, 7, 0, 0}}, {172, 1}, {498, 0}, {999, 0}
    }}};
    run({
        {210, 0, {500000, 0x1000000, count}},
        {111, 0, {1, count, 7, 2}}, {401, 0, {1}}, {101, 1, {}, {"returned"}}, {499, 0},
        {172, 0}, {999, 0}
    });
    require(w.message == "returned" && !w.unsupported);
    w.interact();
    require(!w.talking());
    // A break in a common event without its own loop cannot escape the caller.
    w.db.common.front().program = {{171, 0}, {121,0,{2000001,1,0,256}}};
    run({{121,0,{2000001,0,0,0}}, {179,0,{2}}, {210,1,{500000,0}},
         {121,1,{2000001,10,0,256}}, {498,0}, {101,0,{}, {R"(\v[1])"}}});
    require(!w.unsupported && w.message == "22");
    w.interact();
    run({{171,0,{1}}});
    require(w.unsupported == 171);
    // A nested call must not overwrite its caller's text slots.
    w.db.common.front().program = {
        {122, 0, {1600005, 0}, {"outer"}},
        {210, 0, {500001, 0}},
        {101, 0, {}, {"\\cself[5] \\self[1] \\v[0]"}}
    };
    w.db.common.push_back({1, "inner", 0, 0, -1, {
        {122, 0, {1600005, 0}, {"inner"}}, {172, 0}
    }});
    run({{121, 0, {1100001, -3, 0, 0x800}}, {210, 0, {500000, 0}}});
    require(w.message == "outer 3 7");
    // Older call sites can omit trailing arguments. Persistent common self slots
    // retain previous values across calls to the same common event, without
    // overwriting a different caller's slots (official Game.exe semantics).
    w.db.common.push_back({2, "args", 2, 2, -1, {
        {101,0,{}, {R"(\cself[0],\cself[1]:\cself[5]/\cself[6])"}}
    }});
    run({{122,0,{3000010,0},{"ref"}},
         {300,0,{0,0x2022,8,-25,3000010,0},{"args","","literal"}},
         {210,0,{500002,2,7,-3}}});
    require(w.message == "8,-25:ref/literal");
    w.interact();
    require(w.message == "7,-3:ref/literal");
    run({{300,0,{0,1,42},{"args"}}});
    require(!w.unsupported && w.message == "42,-3:ref/literal");
    // Cross-common self address (15000000 + id*100 + slot) shares persistent storage,
    // and calling an absent common name by 300 is a no-op (matching Game.exe).
    run({{121,0,{15000201,99,0,0}},
         {300,0,{0,0},{"deleted_common_name"}},
         {300,0,{0,1,11},{"args"}}});
    require(!w.unsupported && w.message == "11,99:ref/literal");
    // A named call may still carry zero padding after a parameter was removed.
    run({{300,0,{0,3,1,2,0},{"args"}}});
    require(!w.unsupported && w.message == "1,2:ref/literal");
    run({{300,0,{0,3,1,2,3},{"args"}}});
    require(w.unsupported == 300);
    // Reusing a stock common-event ID and name must still run the game's
    // own drawing program outside the explicit sample quest preview.
    w.db.common.push_back({84,"vendor",1,0,-1,{{210,0,{500085,0}}}});
    w.db.common.push_back({85,"X[移]┣ お店　描画",0,0,-1,{{101,0,{},{"custom vendor"}}}});
    run({{210,0,{500084,1,2}}});
    require(!w.unsupported && w.message == "custom vendor");
    run({{210,0,{500002,0x1012,1,2,0},{""}}});
    require(w.unsupported == 210);
    run({{210,0,{500002,0x12,1,2,42}}});
    require(w.unsupported == 210);
    run({{210,0,{500002,0x4012,1,2,3000010}}});
    require(w.unsupported == 210);
    run({{121,0,{count,0,0,0}}, {179,0,{3}}, {111,1,{1,0,0,2}}, {401,1,{1}},
         {121,2,{count,1,0,256}}, {176,2}, {499,1}, {999,1}, {498,0},
         {101,0,{}, {R"(\v[0])"}}});
    require(!w.unsupported && w.message == "3");
    // A callee with no enclosing loop must leave the caller's iteration intact.
    w.db.common.front().program = {{111,0,{1,0,0,2}}, {401,0,{1}}, {176,1}, {499,0},
                                   {121,0,{count,1,0,256}}};
    run({{121,0,{count,0,0,0}}, {179,0,{2}}, {210,1,{500000,0}},
         {121,1,{count,10,0,256}}, {498,0}, {101,0,{}, {R"(\v[0])"}}});
    require(!w.unsupported && w.message == "22");
    w.interact();
    run({{176,0,{1}}});
    require(w.unsupported == 176);
    // Common-event recursion is legal up to the official 500 call layers.
    // The old 64-frame guard misreported the next command (such as 171) as
    // unsupported when a recursive menu nested beyond it.
    w.db.common.push_back({86,"recurse",0,0,-1,{
        {121,0,{count,1,0,256}},
        {111,0,{1,count,100,4}}, {401,0,{1}}, {210,1,{500086,0}}, {499,0}, {172,0}
    }});
    run({{121,0,{count,0,0,0}}, {210,0,{500086,0}}, {101,0,{},{"deep"}}});
    require(!w.unsupported && w.message == "deep");
    w.db.common.back().program[1] = {111,0,{1,count,600,4}};
    run({{121,0,{count,0,0,0}}, {210,0,{500086,0}}, {101,0,{},{"too deep"}}});
    require(w.unsupported == 210);
    // A non-auto-confirm key wait (menu input) must expose which keys it accepts
    // so hosts can cancel instead of repeatedly confirming and recursing.
    run({{123,0,{count,0xb1}}});
    require(w.awaiting_key() && !w.accepts_auto_confirm() &&
            w.key_wait_accepts(11) && w.key_wait_accepts(10) && !w.key_wait_accepts(1));
    run({{213, 0, {}, {"missing"}}});
    require(w.unsupported == 213);
    run({{212, 0, {}, {"forever"}}, {213, 0, {}, {"forever"}}});
    require(w.unsupported == 212 || w.unsupported == 213);
    // Row and whole-table resets use the project defaults and clear strings.
    auto& t = w.db.state.at(16);
    t.defaults[1] = 42;
    t.strings.at(0).at(0) = "test";
    t.numbers.at(1).at(0) = 7;
    run({{250, 0, {16, 0, -2, 0, 0}}});
    require(!w.talking() && t.strings[0][0].empty() && t.numbers[0][0] == 42 && t.numbers[1][0] == 7);
    run({{250, 0, {16, -2, 0, 0, 0}}});
    require(!w.talking() && t.numbers[1][0] == 42);
    run({{250, 0, {2, -2, 0, 0x200, 0}}});
    require(w.unsupported == 250);
    run({{179, 0, {1}}, {103, 1}});
    require(w.unsupported == 179);
    run({{170, 0}, {498, 0}});
    require(w.unsupported == 170); // empty infinite loop must also consume budget
    run({{121,0,{count,12,0,0}},{121,0,{count,150,100,0x3302}},
         {121,0,{count,7,2,0x102}},{121,0,{count,5,0,0x202}},
         {101,0,{}, {R"(\v[0])"}}});
    require(w.message == "22");
    run({{121, 0, {count, 1, 0, 0x3302}}});
    require(w.unsupported == 121);
    run({{122, 0, {3000000, 0}, {"x"}}, {179, 0, {30}},
         {122, 1, {3000000, 0}, {"\\s[0]\\s[0]"}}, {498, 0}});
    require(w.unsupported == 122);
    run({{180, 0, {5}}, {999, 0}});
    w.dismiss();
    w.update(90000);
    require(!w.talking() && !w.waiting() && !w.unsupported);

    run({{101,0,{},{"@0\r\n<C>one\n<C>two\n"}}});
    require(w.message == "one\ntwo" && w.message_centered && w.face_id() == 0);
    run({{101,0,{},{"@17\ntext"}}});
    require(w.message == "text" && !w.message_centered && w.face_id() == 17);
    run({{121,0,{9000001,18,0,0}}, {121,0,{9000002,24,0,0}},
         {121,0,{9000008,16,0,0}}, {101,0,{},{"placed"}}});
    require(w.message_origin == Point{18,24} && w.message_size == 16);
    const auto pending = w.sounds.size();
    // Empty file operands stop only the selected background channel.
    run({{140,0,{0x2000010,0,0,0,0,0,0},{""}},
         {140,0,{0x2000000,30,0,0,100,100},{""}}});
    require(!w.unsupported && w.sounds.size() == pending+2);
    require(w.sounds[pending].channel == SoundChannel::ambience && w.sounds[pending].file.empty() &&
            w.sounds[pending].fade == 0);
    require(w.sounds.back().channel == SoundChannel::music && w.sounds.back().file.empty() &&
            w.sounds.back().fade == 30);
    w.sounds.resize(pending);
    run({{140,0,{0x2000010,0,0,0,0,0,0}}});
    require(w.unsupported == 140 && w.sounds.size() == pending);
    run({{140,0,{0x2000020,0,0,0,0,0},{""}}});
    require(!w.unsupported && w.sounds.size() == pending);
    run({{140,0,{0x2000020,0,0,0,100,0},{"step.ogg"}}});
    require(!w.unsupported && w.sounds.size() == pending+1 && w.sounds.back().pitch == 100);
    w.sounds.pop_back();
    run({{140,0,{0x2000020,20,0,0,80,100},{"soft.ogg"}}});
    require(!w.unsupported && w.sounds.size() == pending+1 && w.sounds.back().fade == 20);
    w.sounds.pop_back();
    run({{140,0,{0x2000020,0,0,50,100,100},{"offset.ogg"}}});
    require(!w.unsupported && w.sounds.back().file == "offset.ogg" && w.sounds.back().seek_ms == 50);
    w.sounds.pop_back();
    run({{140,0,{0x2000020,0,0,-1,100,100},{"invalid.ogg"}}});
    require(w.unsupported == 140 && w.sounds.size() == pending);
    run({{140,0,{0x2000020,20,0,0,80,100,42},{"panned.ogg"}}});
    require(w.unsupported == 140 && w.sounds.size() == pending);
    run({{101,0,{},{"@name\ntext"}}});
    require(w.message == "@name\ntext" && !w.message_centered);
    run({{201,0,{-2},{},Route{{},{ {8,{}},{40,{}},{99,{}} }}}});
    require(w.unsupported == 201 && !w.above_tiles);
    run({{201,0,{-2},{},Route{{},{ {22,{}},{47,{2}},{8,{}} }}},
         {202,0}, {101,0,{},{"ready"}}});
    require(w.waiting() && w.facing == Facing::left);
    w.update(90033);
    require(w.waiting() && w.message.empty());
    w.update(90034);
    require(w.message == "ready" && w.facing == Facing::down);

    // Wait for the longest route regardless of the order in which actors start.
    run({{201,0,{-1},{},Route{{},{ {10,{}},{47,{6}},{9,{}} }}},
         {201,0,{-2},{},Route{{},{ {47,{2}} }}}, {202,0},
         {124,0,{count,4096,-1,5}}, {101,0,{}, {R"(\v[0])"}}});
    w.update(90084);
    require(w.waiting() && w.message.empty());
    w.update(90135);
    require(!w.waiting() && w.message == "4" && !w.unsupported);
    // A skippable actor-local move/turn/flag route with no target cannot affect
    // another actor or hold up a subsequent wait. Strict, wait, and malformed
    // routes still fail.
    const auto before_turn = w.facing;
    run({{201,0,{17},{},Route{{0,0,0,0,0,2},{{8,{}},{11,{}}}}},
         {202,0}, {101,0,{},{"continued"}}});
    require(!w.unsupported && w.message == "continued" && !w.routed(17) && w.facing == before_turn);
    run({{201,0,{20},{},Route{{0,0,0,0,0,2},{{37,{}},{0,{}},{36,{}}}}},
         {202,0}, {101,0,{},{"door-closed"}}});
    require(!w.unsupported && w.message == "door-closed" && !w.routed(20) && w.facing == before_turn);
    run({{201,0,{17},{},Route{{0,0,0,0,0,2},{{8,{1}}}}}});
    require(w.unsupported == 201);
    run({{201,0,{17},{},Route{{0,0,0,0,0,2},{{47,{5}}}}}});
    require(w.unsupported == 201);
    run({{201,0,{17},{},Route{{0,0,0,0,0,2},{{99,{}}}}}});
    require(w.unsupported == 201);
    run({{201,0,{17},{},Route{{},{ {9,{}} }}}});
    require(w.unsupported == 201);
    run({{201,0,{17},{},Route{{0,0,0,0,0,2},{{16,{}}}}}});
    require(w.unsupported == 201); // Random route still requires a real foreground target.
    {
        auto probe = [&](int target, uint8_t flags, std::vector<Step> steps, bool common) {
            auto program = std::vector<Command>{
                {201,0,{target},{},Route{{0,0,0,0,0,flags},std::move(steps)}},
                {202,0}, {121,0,{2000042,1,0,0}}, {0,0}};
            Event boot{1,"boot",0,0,{Page{}}};
            boot.pages.front().trigger = 1;
            boot.pages.front().commands = {{102,0,{1},{"go"}},{401,0,{2}},
                {121,1,{2000043,1,0,0}},{499,0,{}}};
            std::vector<Common> events;
            if (common) {
                Common ce{};
                ce.id = 0;
                ce.name = "off-map chase";
                ce.trigger = 34;
                ce.condition_address = 2000043;
                ce.condition_value = 1;
                ce.program = std::move(program);
                events.push_back(std::move(ce));
            }
            auto absent = World::choose_title(World::title_event(boot,system,events),0);
            absent.place.name = "test.mps";
            absent.place.map.width = 4;
            absent.place.map.height = 4;
            absent.place.map.layers = 1;
            absent.place.map.tiles.assign(16,0);
            absent.set.flags.assign(64,0);
            absent.player = {1,1};
            absent.place.map.events.clear();
            if (!common) {
                Page pg;
                pg.trigger = 2;
                pg.commands = std::move(program);
                absent.place.map.events = {{1,"map-local",2,2,{pg}}};
            }
            absent.advance_title(20);
            return absent;
        };
        auto skip = probe(17,2,{{16,{}},{16,{}},{16,{}}},true);
        require(skip.parallel_issues.empty() && !skip.unsupported &&
                skip.global_number(42) == 1 && !skip.routed(17) &&
                skip.player == Point{1,1});
        for (auto wrong : {probe(17,0,{{16,{}}},true),
                           probe(17,2,{{16,{}},{28,{1100000,1}}},true),
                           probe(17,2,{{16,{1}}},true),
                           probe(-8,2,{{16,{}}},true),
                           probe(17,2,{{16,{}}},false)}) {
            require(wrong.parallel_issues.size() == 1 &&
                    wrong.parallel_issues.front().opcode == 201 &&
                    wrong.global_number(42) == 0);
        }
    }
    run({{270,0,{0x54}}});
    require(w.party_hidden && w.player_opacity() == 0 && !w.unsupported);
    run({{201,0,{-2},{},Route{{},{ {45,{255}}, {50,{}} }}}});
    require(!w.unsupported && w.player_opacity() == 255 && w.player_pattern(1) == 0);
    run({{270,0,{0x64}}});
    require(!w.party_hidden && !w.unsupported);

    run({{201,0,{-2},{},Route{{},{ {51,{}},{31,{1}},{32,{}} }}}});
    require(!w.unsupported && w.player_pattern(1) == 1);
    w.update(90290);
    require(w.player_pattern(1) == 2);
    run({{201,0,{-2},{},Route{{},{ {33,{}} }}}});
    require(!w.unsupported && w.player_pattern(1) == 1);

    // A forced route can activate its target before the first movement.
    {
        World scene(data, transfer(data,{-1,1,1,1}));
        Event inactive{9,"target",3,2,{Page{}}};
        auto& hidden = inactive.pages.front();
        hidden.conditions[0] = 0x21;
        hidden.variables[0] = 1000000;
        hidden.thresholds[0] = 1;
        hidden.route.settings[1] = 3;
        hidden.route.settings[4] = 8;
        Event sibling = inactive;
        sibling.id = 10;
        scene.place.map.events = {event,sibling,inactive};
        const auto& target = scene.place.map.events.back();
        auto apply = [&](Command command) {
            scene.dismiss();
            scene.place.map.events.front().pages.front().commands = {std::move(command)};
            scene.interact();
        };
        apply({201,0,{9},{},Route{{},{{28,{1100000,1}},{99,{}}}}});
        require(scene.unsupported == 201 && !scene.active_page(target) && !scene.routed(9));
        apply({201,0,{9},{},Route{{},{{28,{1100000,1}},{21,{2147483647,0}}}}});
        require(scene.unsupported == 201 && !scene.active_page(target));
        apply({201,0,{9},{},Route{{},{{28,{1100000,1}},{49,{}},{21,{-1,0}}}}});
        require(!scene.unsupported && scene.active_page(target) && scene.routed(9));
        require(!scene.active_page(scene.place.map.events[1]));
        scene.update(117);
        const auto pose = scene.event_pose(target,*scene.active_page(target));
        const int tile = scene.config.tile_size;
        require(pose.direction == 4 && pose.pixels.x > 2*tile && pose.pixels.x < 3*tile &&
                pose.pixels.y < 2*tile);
        scene.update(250);
        require(target.x == 2 && target.y == 2);
        apply({290,0,{17,2,9,0,0,3,3}});
        require(!scene.unsupported && scene.effects.offset(9).y == 3 && scene.effects.offset(0).y == 0);
        apply({290,0,{17,2,-2,0,2,1,3}});
        require(!scene.unsupported && scene.effects.offset(-2) == Point{2,1} &&
                scene.effects.offset(9) == Point{});
        apply({290,0,{1,12,-2,0,10,50,100}});
        require(!scene.unsupported && scene.effects.flashing == -2);
        apply({290,0,{1,30,-1,0,300,255,50}});
        require(!scene.unsupported && scene.effects.flashing == scene.current_event() &&
                scene.effects.tint == std::array<int,3>{300,255,50});
        require(scene.effects.flash.progress(scene.effects.now + 15000) == 0.5f);
        // Character automatic flash (selector 0x31) uses normal actor targets.
        apply({290,0,{49,10,-2,0,30,0,0}});
        require(!scene.unsupported && scene.effects.flashing == -2 &&
                scene.effects.flash_repeating && scene.effects.flash_strength(-2) == 1);
        auto repeating = scene.effects;
        repeating.now = repeating.flash.start + 5000;
        require(repeating.flash_strength(-2) == 0.5f && repeating.flash_strength(9) == 0);
        repeating.now += 10000;
        require(repeating.flash_strength(-2) == 0.5f && repeating.animated());
        apply({290,0,{49,0,9,0,0,0,0}});
        require(!scene.unsupported && scene.effects.flash_repeating);
        apply({290,0,{49,10,11,0,30,0,0}});
        require(!scene.unsupported && scene.effects.flashing == -2);
        apply({290,0,{49,0,-2,0,30,0,0}});
        require(!scene.unsupported && !scene.effects.flash_repeating &&
                scene.effects.flash_strength(-2) == 0);
        apply({290,0,{49,10,9,0,30,0,0}});
        require(!scene.unsupported && scene.effects.flash_repeating &&
                scene.effects.flash_strength(9) == 1);
        apply({290,0,{49,10,9,0,0,0,0}});
        require(!scene.unsupported && !scene.effects.flash_repeating &&
                scene.effects.flash_strength(9) == 0);
        apply({290,0,{1,5,9,0,100,-100,-100}});
        require(!scene.unsupported && scene.effects.flashing == 9 &&
                scene.effects.tint == std::array<int,3>{100,-100,-100});
        require(scene.effects.flash.progress(scene.effects.now + 5000) == 1.f);
        require(scene.effects.flash_base_color(1.f) == std::array<uint8_t,3>{255,0,0});
        require(scene.effects.flash_base_color(0.5f) == std::array<uint8_t,3>{255,128,128});
        require(scene.effects.flash_base_color(0.f) == std::array<uint8_t,3>{255,255,255});
        apply({290,0,{1,30,-1,0,-101,0,0}});
        require(scene.unsupported == 290);
        apply({290,0,{1,30,-1,0,300,255,50}});
        require(!scene.unsupported);
        // An absent map event must not replace an active effect.
        apply({290,0,{17,2,11,0,0,3,3}});
        require(!scene.unsupported && scene.effects.vibrating == -2 && scene.effects.offset(11) == Point{});
        apply({290,0,{33,12,11,0,50,10,20}});
        require(!scene.unsupported && scene.effects.flashing == scene.current_event() &&
                scene.effects.tint == std::array<int,3>{300,255,50});
        // A stop can retain the displacement from the preceding vibration.
        apply({290,0,{17,0,9,0,1,0,0}});
        require(!scene.unsupported && scene.effects.offset(-2) == Point{2,1});
        apply({290,0,{17,0,-2,0,2,1,0}});
        require(!scene.unsupported && scene.effects.offset(-2) == Point{} &&
                scene.effects.interval > 0 && !scene.effects.vibration.length);
        apply({290,0,{17,1,9,0,1,0,4}});
        require(!scene.unsupported && scene.effects.offset(9) == Point{1,0});
        apply({290,0,{17,0,9,0,1,0,0}});
        require(!scene.unsupported && scene.effects.offset(9) == Point{});
        // A nonzero repeat count with zero period uses one render tick,
        // the minimum representable interval; count zero remains a stop.
        apply({290,0,{17,0,9,0,1,0,1}});
        require(!scene.unsupported && scene.effects.interval == 1 &&
                scene.effects.vibration.length == 1000);
        apply({290,0,{17,0,-1,0,0,3,3}});
        require(!scene.unsupported && scene.effects.interval == 1 &&
                scene.effects.vibration.length == 3000);
        {
            auto old_now = scene.effects.now;
            const auto start = scene.effects.vibration.start;
            const auto target = scene.effects.vibrating;
            scene.effects.now = start;
            require(scene.effects.offset(target) == Point{0,3});
            scene.effects.now = start + 1000;
            require(scene.effects.offset(target) == Point{0,-3});
            scene.effects.now = start + 2000;
            require(scene.effects.offset(target) == Point{0,3});
            scene.effects.now = start + 3000;
            require(scene.effects.offset(target) == Point{});
            scene.effects.now = old_now;
        }
        apply({290,0,{17,0,11,0,0,3,3}}); // absent actor keeps current effect
        require(!scene.unsupported && scene.effects.vibration.length == 3000 &&
                scene.effects.vibrating == scene.current_event());
        apply({290,0,{17,0,-1,0,0,0,0}}); // all-zero parameters stop target
        require(!scene.unsupported && !scene.effects.vibration.length);
        apply({290,0,{17,-1,11,0,0,3,3}});
        require(scene.unsupported == 290);
        apply({290,0,{1,12,11,0,301,10,20}});
        require(scene.unsupported == 290);
        scene.followers = {"partner.png", ""};
        apply({290,0,{17,2,-3,0,0,3,3}});
        require(!scene.unsupported && scene.effects.offset(-3) == Point{0,3} &&
                scene.effects.offset(-2) == Point{});
        apply({290,0,{17,2,-4,0,3,0,3}});
        require(!scene.unsupported && scene.effects.vibrating == -3);
        apply({290,0,{17,2,-7,0,3,0,3}});
        require(!scene.unsupported && scene.effects.vibrating == -3);
        apply({290,0,{1,12,-3,0,30,40,50}});
        require(!scene.unsupported && scene.effects.flashing == -3);
        apply({290,0,{17,0,-3,0,1,0,0}});
        require(!scene.unsupported && !scene.effects.vibration.length);
        apply({290,0,{17,2,-8,0,0,3,3}});
        require(scene.unsupported == 290);
        Event follow{12,"automatic",0,0,{Page{}}};
        auto& automatic = follow.pages.front();
        automatic.trigger = 1;
        automatic.conditions[0] = 0x21;
        automatic.variables[0] = count;
        automatic.thresholds[0] = 7;
        automatic.commands = {{151,0,{0x1000064,9}},{101,0,{},{"automatic"}}};
        scene.place.map.events.push_back(follow);
        apply({121,0,{count,7,0,0}});
        require(scene.message == "automatic" && !scene.unsupported);
        require(scene.effects.screen_flash() == std::array<int,4>{255,0,0,255});
        scene.update(333);
        require(scene.effects.screen_flash()[3] > 120 && scene.effects.screen_flash()[3] < 135);
        scene.update(450);
        require(!scene.effects.screen_flash()[3]);
        scene.interact();
        require(!scene.talking());
        apply({151,0,{0x196c896,20}});
        require(!scene.unsupported);
        const auto pulse = scene.effects.screen_flash();
        require(pulse[0] == pulse[2] && pulse[0] > 0 && pulse[0] < pulse[1] &&
                pulse[1] == 255 && pulse[3] == 255);
        scene.update(820);
        require(!scene.effects.screen_flash()[3]);
        apply({151,0,{0x196c996,20}});
        require(scene.unsupported == 151);
        apply({121,0,{count,7,0,0}});
        require(!scene.talking());
        apply({121,0,{count,0,0,0}});
        apply({121,0,{count,7,0,0}});
        require(scene.message == "automatic");
    }

    // Touch events on a wall run on the blocked attempt. A walkable trigger
    // instead waits for arrival, even if it has a through sprite.
    {
        World door(data, transfer(data,{-1,1,1,1}));
        auto& map = door.place.map;
        map.layers = 1;
        map.tiles.assign(size_t(map.width)*map.height,0);
        door.set.flags.at(door.set.tile_index(0)) = 0;
        door.set.flags.at(door.set.tile_index(1)) = 15;
        map.tiles.at(map.height+2) = 1;
        map.events = {event};
        auto& touch = map.events.front().pages.front();
        touch.trigger = 3;
        touch.route.settings[4] = 8;
        touch.commands = {{101,0,{},{"contact"}}};
        require(!door.can_move(door.player,Facing::down) && !door.talking());
        require(!door.step(Facing::down) && door.player == Point{1,1} && door.message == "contact");
        door.interact();
        touch.trigger = 0;
        require(!door.step(Facing::down) && !door.talking());
        touch.trigger = 4;
        touch.graphic = "actor";
        touch.route.settings[4] = 0;
        map.tiles.at(map.height+2) = 0;
        require(!door.step(Facing::down) && door.message == "contact");
        door.interact();
        touch.trigger = 3;
        touch.route.settings[4] = 8;
        require(door.step(Facing::down) && !door.talking());
        door.update(200);
        door.arrive({1,1});
        require(door.player == Point{1,2} && door.message == "contact");
        door.interact();
        touch.trigger = 0;
        door.interact();
        require(door.message == "contact");
    }

    // A held direction advances one configured unit. A half step can align
    // the player with a box after a precise transfer without entering a wall.
    {
        World walker(data, transfer(data,{-1,1,1,1}));
        auto& m = walker.place.map;
        m.events = {event};
        m.events.front().pages.front().commands = {{130,0,{-1,3,4,-1,33}}};
        walker.interact();
        require(walker.player_half() == Point{3,4});
        m.layers = 1;
        m.tiles.assign(size_t(m.width)*m.height,0);
        walker.set.flags.at(walker.set.tile_index(0)) = 0;
        walker.config.step_width = 1;
        walker.config.hero_speeds.fill(walker.config.tile_size/2);
        auto& box = m.events.front();
        box.x = 2;
        box.y = 1;
        auto& page = box.pages.front();
        page.graphic = "box";
        page.route.settings[4] = 0;
        page.commands = {{101,0,{},{"aligned"}}};
        walker.set_held_keys(1 << 6);
        require(walker.step(Facing::right));
        require(walker.player_half() == Point{4,4} && walker.step_frames() == 4);
        walker.update(100);
        walker.set_held_keys(1 << 8);
        require(!walker.step(Facing::up) && walker.player_half() == Point{4,4});
        walker.interact();
        require(walker.message == "aligned");
        walker.interact();
        walker.set_held_keys(1 << 4);
        require(walker.step(Facing::left) && walker.player_half() == Point{3,4});
        walker.update(200);
        require(walker.step(Facing::left) && walker.player_half() == Point{2,4});
        walker.update(300);
        walker.config.step_width = 2;
        require(walker.step(Facing::left) && walker.player_half() == Point{0,4});
        walker.update(500);
        walker.config.step_width = 1;
        require(!walker.step(Facing::left));
    }

    // A scripted half-tile offset persists across full manual strides.
    // Entering a floor trigger's tile should not require realignment.
    for (int mode : {3, 4}) {
        World door(data, transfer(data,{-1,1,1,1}));
        auto& map = door.place.map;
        map.events = {event};
        map.events.front().pages.front().commands = {{130,0,{-1,3,2,-1,33}}};
        door.interact();
        require(door.player_half() == Point{3,2});
        map.layers = 1;
        map.tiles.assign(size_t(map.width)*map.height,0);
        door.set.flags.at(door.set.tile_index(0)) = 0;
        map.events = {event};
        auto& floor = map.events.front().pages.front();
        floor.trigger = uint8_t(mode);
        floor.route.settings[4] = 8;
        floor.commands = {{101,0,{},{"entered"}}};
        map.events.front().x = 2;
        require(door.step(Facing::down));
        door.update(300);
        door.arrive({1,1});
        require(door.player_half() == Point{3,4} && !door.talking());
        require(door.step(Facing::right));
        door.update(600);
        door.arrive({1,2});
        require(door.player_half() == Point{5,4} && door.message == "entered");
        door.interact();
        door.arrive({2,2});
        require(door.talking() == (mode == 3));
    }
    {
        World door(data, transfer(data,{-1,1,1,1}));
        auto& map = door.place.map;
        map.events = {event};
        map.events.front().pages.front().commands = {{130,0,{-1,2,5,-1,33}}};
        door.interact();
        require(door.player_half() == Point{2,5});
        Event floor = event;
        auto& page = floor.pages.front();
        page.trigger = 3;
        page.route.settings[4] = 8;
        page.commands = {{101,0,{},{"floor"}}};
        auto exact = floor;
        exact.id = floor.id + 1;
        exact.pages.front().range_y = 1;
        exact.pages.front().commands = {{101,0,{},{"exact"}}};
        map.events = {floor,exact};
        door.arrive({1,3});
        require(door.message == "exact");
        door.interact();
        map.events.pop_back();
        door.arrive({1,3});
        require(door.message == "floor");
    }

    // A through floor trigger can itself be shifted by half a tile by a route.
    // Grid-stride player entry still reaches its occupied tile, not the neighbor.
    for (int mode : {3, 4}) {
        World door(data, transfer(data,{-1,1,1,1}));
        auto& map = door.place.map;
        Event shifted{12,"shifted floor",2,2,{Page{}}};
        map.events = {event, shifted};
        map.events.front().pages.front().commands = {{130,0,{12,5,4,0,33}}};
        door.interact();
        auto& floor = map.events.back();
        auto& page = floor.pages.front();
        require(door.event_pose(floor,&page).half == Point{5,4});
        page.trigger = uint8_t(mode);
        page.route.settings[4] = 8;
        page.commands = {{101,0,{}, {"shifted entry"}}};
        map.layers = 1;
        map.tiles.assign(size_t(map.width)*map.height,0);
        door.set.flags.at(door.set.tile_index(0)) = 0;
        require(door.step(Facing::down));
        door.update(300);
        door.arrive({1,1});
        require(door.player_half() == Point{2,4} && !door.talking());
        require(door.step(Facing::right));
        door.update(600);
        door.arrive({1,2});
        require(door.player_half() == Point{4,4} && door.message == "shifted entry");
        door.interact();
        door.arrive({2,2});
        require(door.talking() == (mode == 3));
    }

    static_assert(valid_texture_size(256,9408) && valid_texture_size(256,18144) && valid_texture_size(5280,480));
    static_assert(valid_texture_size(512,16384) && !valid_texture_size(513,16384));
    static_assert(!valid_texture_size(32769,1) && !valid_texture_size(0,100));

    // An unassigned base sheet contributes collision flags but no image.
    {
        struct TileScene : MapScene {
            using MapScene::MapScene;
            using MapScene::draw_map;
            int lookups = 0, draws = 0;
            Point dimensions(const std::string& file) override {
                ++lookups;
                require(file == "tiles");
                return {256,256};
            }
            void blit(const std::string& file, int, int, int, int, int, int,
                      uint8_t, float) override {
                require(file == "tiles");
                ++draws;
            }
        } scene(data,transfer(data,{-1,1,1,1}));
        auto& game = scene.world;
        game.hero.clear();
        auto& map = game.place.map;
        map.events.clear();
        map.layers = 1;
        map.tiles.assign(size_t(map.width)*map.height,1);
        game.set.flags.at(game.set.tile_index(1)) = 0x01;
        game.set.base.clear();
        scene.draw_map(320,240,0);
        require(scene.lookups == 0 && scene.draws == 0 && scene.missing_base_tiles().empty());
        require(game.set.properties(1) == 0x01);
        game.set.base = "tiles";
        scene.draw_map(320,240,1);
        require(scene.lookups == 1 && scene.draws > 0);
    }

    // A non-divisible atlas keeps a constant stride through the last frame.
    {
        struct ProbeScene : MapScene {
            using MapScene::MapScene;
            using MapScene::draw_map;
            Point sheet{134,238}, source{}, cell{};
            Point dimensions(const std::string&) override { return sheet; }
            void blit(const std::string&, int u, int v, int, int, int w, int h,
                      uint8_t, float) override {
                source = {u,v};
                cell = {w,h};
            }
        } probe(data,transfer(data,{-1,1,1,1}));
        auto& game = probe.world;
        game.config.patterns = 3;
        game.config.directions = 4;
        game.hero.clear();
        game.place.map.layers = 0;
        game.place.map.events = {event};
        auto& sprite = game.place.map.events.front().pages.front();
        sprite.graphic = "atlas";
        sprite.direction = 8;
        sprite.pattern = 2;
        sprite.opacity = 255;
        probe.draw_map(320,240,0);
        require(probe.source == Point{88,177} && probe.cell == Point{44,59});
        probe.sheet = {2,4};
        bool small_sheet_rejected = false;
        try { probe.draw_map(320,240,0); }
        catch (const std::runtime_error&) { small_sheet_rejected = true; }
        require(small_sheet_rejected);
    }

    // Erasing a different actor releases the tile immediately. The image
    // fades independently while the caller continues to its next command.
    {
        World room(data,transfer(data,{-1,1,1,1}));
        auto& map = room.place.map;
        map.layers = 1;
        map.tiles.assign(size_t(map.width)*map.height,0);
        room.set.flags.at(room.set.tile_index(0)) = 0;
        map.events = {event, Event{7,"target",2,1,{Page{}}}};
        auto& target = map.events[1];
        target.pages[0].graphic = "actor";
        target.pages[0].opacity = 200;
        target.pages[0].route.settings[4] = 0;
        map.events[0].pages[0].commands = {
            {173,0,{7,60}},{173,0,{-2,0}},
            {201,0,{7},{},Route{{},{{28,{1100000,17}}}}},
            {121,0,{count,1000070,0,0}}, {101,0,{},{R"(after \v[0])"}}};
        require(!room.can_stand({2,1}));
        room.interact();
        require(!room.unsupported && room.message == "after 17" && room.can_stand({2,1}));
        require(!room.routed(7));
        require(!room.event_at({1,2}) && !room.event_at({2,1}));
        require(room.erased(0) && room.erased(7));
        require(!room.visible_event(map.events[0]) && room.visible_event(target)->opacity == 200);
        room.interact();
        room.interact();
        require(!room.talking());
        room.update(500);
        require(!room.active_page(target));
        require(room.visible_event(target)->opacity == 100);
        room.update(1000);
        require(room.can_stand({2,1}) && !room.visible_event(target));
    }

    // A timed graphic change after erasure still has a deadline and side
    // effects, but must not recreate a visible or blocking actor.
    {
        World room(data,transfer(data,{-1,1,1,1}));
        room.place.map.events = {event, Event{7,"hidden",2,1,{Page{}}}};
        room.db.system.at(8).strings = {{"idle"},{"moving"}};
        room.place.map.events.front().pages.front().commands = {
            {173,0,{7,0}}, {121,0,{count,7,0,0}},
            {201,0,{count},{},Route{{},{{44,{1}},{32,{}},{47,{6}},{33,{}},{44,{0}},
                                        {28,{1100000,9}}}}},
            {202,0}, {121,0,{count,1000070,0,0}}, {101,0,{},{R"(done \v[0])"}}};
        room.interact();
        const auto& actor = room.place.map.events.back();
        require(!room.unsupported && room.waiting() && !room.visible_event(actor));
        room.update(100);
        require(!room.unsupported && room.message == "done 9" &&
                !room.active_page(actor) && !room.visible_event(actor));
    }

    // An event can receive a temporary sprite before any event page is active.
    {
        World flight(data,transfer(data,{-1,1,1,1}));
        Event target{12,"actor",2,2,{Page{}}};
        auto& landing = target.pages.front();
        landing.conditions[0] = 0x21;
        landing.variables[0] = 1000000;
        landing.thresholds[0] = 1;
        landing.graphic = "idle";
        flight.place.map.events = {event,target};
        flight.db.system.at(8).strings = {{"flying"}};
        flight.config.event_speeds[3] = flight.config.tile_size/2;
        const auto& actor = flight.place.map.events.back();
        flight.place.map.events.front().pages.front().commands = {
            {201,0,{12},{},Route{{},{{44,{0}}}}},
            {201,0,{12},{},Route{{},{{38,{}},{49,{}},{5,{}},{26,{}},{47,{6}},{28,{1100000,1}}}}},
            {202,0}, {101,0,{},{"landed"}}, {121,0,{1100001,7,0,0}},
            {121,0,{1100002,5,0,0}}, {130,0,{12,1100001,1100002,0,1}}};
        flight.interact();
        require(!flight.unsupported && flight.waiting() && !flight.active_page(actor));
        flight.update(67);
        auto airborne = flight.event_pose(actor,nullptr);
        require(airborne.graphic == "flying" && airborne.pixels.x == airborne.pixels.y &&
                airborne.pixels.x > 2*flight.config.tile_size && airborne.pixels.x < 3*flight.config.tile_size);
        flight.update(150);
        require(!flight.active_page(actor) && flight.event_pose(actor,nullptr).direction == 8);
        flight.update(250);
        require(flight.message == "landed" && actor.x == 3 && actor.y == 3 && flight.active_page(actor));
        require(flight.event_pose(actor,flight.active_page(actor)).graphic == "idle");
        flight.interact();
        require(!flight.unsupported && flight.event_pose(actor,flight.active_page(actor)).half == Point{7,5});
        flight.player = {3,4};
        flight.facing = Facing::up;
        auto& action = flight.place.map.events.back().pages.front();
        action.commands = {{101,0,{},{"within reach"}}};
        flight.interact();
        require(!flight.talking());
        action.route.settings[4] = 0x20;
        flight.interact();
        require(flight.message == "within reach");
        flight.interact();
        action.route.settings[4] = 0;
        action.range_y = 1;
        flight.interact();
        require(flight.message == "within reach");
        flight.interact();
        auto& pages = flight.place.map.events.back().pages;
        auto next = pages.front();
        next.thresholds[0] = 2;
        next.commands = {{101,0,{},{"still here"}}};
        pages.front().commands = {{121,0,{1100000,2,0,0}}};
        pages.push_back(next);
        flight.interact();
        require(flight.active_page(actor) == &pages.back());
        require(flight.event_pose(actor,flight.active_page(actor)).half == Point{7,5});
        flight.interact();
        require(flight.message == "still here");
    }

    // Route 58 changes the persistent visual height, not logical occupancy.
    {
        World raised(data,transfer(data,{-1,1,1,1}));
        Event trigger{4,"trigger",1,2,{Page{}}};
        Event target{12,"raised",2,2,{Page{}}};
        trigger.pages.front().commands = {
            {201,0,{12},{},Route{{},{{58,{10}},{47,{6}},{58,{-4}}}}},
            {201,0,{-2},{},Route{{},{{58,{7}}}}}
        };
        raised.place.map.events = {trigger,target};
        raised.player = {1,1}; raised.facing = Facing::down;
        raised.interact();
        const auto& actor = raised.place.map.events.back();
        require(!raised.unsupported && raised.jump_height() == 7);
        auto pose = raised.event_pose(actor,raised.active_page(actor));
        require(pose.half == Point{4,4} && pose.pixels.y == 2*raised.config.tile_size-10);
        raised.update(100);
        const auto after = raised.event_pose(actor,raised.active_page(actor));
        require(!raised.unsupported && after.half == Point{4,4} &&
                after.pixels.y == 2*raised.config.tile_size+4);
    }

    // The extra half-step below a front-facing event must not steal an
    // interaction from a later event occupying the target cell.
    {
        World overlap(data,transfer(data,{-1,1,1,1}));
        overlap.player = {4,4};
        overlap.facing = Facing::left;
        Page extended;
        extended.route.settings[4] = 0x20;
        extended.range_y = 1;
        extended.commands = {{101,0,{},{"extended"}}};
        Page direct;
        direct.commands = {{101,0,{},{"direct"}}};
        overlap.place.map.events = {{1,"upper",3,3,{extended}}, {2,"target",3,4,{direct}}};
        overlap.interact();
        require(overlap.message == "direct");
        overlap.interact();
        overlap.place.map.events.pop_back();
        overlap.interact();
        require(overlap.message == "extended");
    }

    // The action runs with the target facing the player. Character
    // queries and rendering must agree, without changing the idle pose.
    {
        World talk(data,transfer(data,{-1,1,1,1}));
        talk.player = {4,4};
        talk.facing = Facing::left;
        Page page;
        page.graphic = "npc.png";
        page.direction = 2;
        page.commands = {{124,0,{2000021,4096,-1,5}}, {101,0,{},{"talk"}}};
        talk.place.map.events = {{11,"speaker",3,4,{page}}};
        auto& npc = talk.place.map.events.front();
        auto& idle = npc.pages.front();
        talk.interact();
        require(talk.message == "talk" && talk.global_number(21) == 6);
        require(talk.event_pose(npc,idle).direction == 6);
        talk.interact();
        require(!talk.talking() && talk.event_pose(npc,idle).direction == 2);
        idle.route.settings[4] |= 4;
        talk.interact();
        require(talk.message == "talk" && talk.global_number(21) == 2);
        require(talk.event_pose(npc,idle).direction == 2);
    }

    // An action on the exact facing tile must take precedence over the
    // action at the player's feet. Floor actions remain available when
    // facing away from the foreground event; range-only expansion must
    // not steal the direct floor action.
    {
        World priority(data,transfer(data,{-1,1,1,1}));
        priority.player = {4,4};
        priority.facing = Facing::left;
        Page floor;
        floor.commands = {{101,0,{},{"floor"}}};
        Page front;
        front.graphic = "npc.png";
        front.commands = {{101,0,{},{"foreground"}}};
        priority.place.map.events = {{1,"floor",4,4,{floor}}, {2,"foreground",3,4,{front}}};
        priority.interact();
        require(priority.message == "foreground");
        priority.interact();
        priority.facing = Facing::right;
        priority.interact();
        require(priority.message == "floor");
        priority.interact();
        priority.facing = Facing::left;
        auto& foreground = priority.place.map.events.back();
        foreground.y = 3;
        foreground.pages.front().route.settings[4] = 0x20;
        foreground.pages.front().range_y = 1;
        priority.interact();
        require(priority.message == "floor");
    }

    // A fixed-position scene may place the player on blocked tiles, using
    // facing to select invisible actions on adjacent blocked tiles. Floor
    // interactions are still preferred for ordinary walkable cells.
    {
        World panel(data,transfer(data,{-1,1,1,1}));
        panel.player = {4,4};
        panel.facing = Facing::left;
        panel.place.map.layers = 1;
        panel.place.map.tiles.assign(size_t(panel.place.map.width)*panel.place.map.height, 0);
        auto& flags = panel.set.flags.at(panel.set.tile_index(0));
        flags = 15;
        Page here, adjacent;
        here.commands = {{101,0,{},{"underfoot"}}};
        adjacent.commands = {{101,0,{},{"front"}}};
        panel.place.map.events = {{1,"underfoot",4,4,{here}}, {2,"front",3,4,{adjacent}}};
        require(!panel.can_stand(panel.player,false) && !panel.can_stand({3,4},false));
        panel.interact();
        require(panel.message == "front");
        panel.interact();
        panel.facing = Facing::right;
        panel.interact();
        require(panel.message == "underfoot");
        panel.interact();
        flags = 0;
        panel.facing = Facing::left;
        panel.interact();
        require(panel.message == "underfoot");
    }
    // Recover from a wholly blocked source tile onto a real walkable
    // tile, but not onto the transparent backdrop around a fixed scene.
    {
        World panel(data,transfer(data,{-1,1,1,1}));
        panel.player = {4,4};
        panel.place.map.events.clear();
        panel.place.map.layers = 1;
        panel.place.map.tiles.assign(size_t(panel.place.map.width)*panel.place.map.height, 100000);
        panel.set.flags.at(0) = 0;
        panel.set.flags.at(panel.set.slots) = 15;
        panel.set.flags.at(panel.set.slots+1) = 0;
        auto cell = [&](int x,int y) -> uint32_t& { return panel.place.map.tiles.at(size_t(x)*panel.place.map.height+y); };
        cell(4,4) = 0;
        cell(3,4) = 1;
        require(!panel.can_move({4,4},Facing::right));
        require(panel.can_move({4,4},Facing::left));
        panel.step(Facing::right);
        require(panel.player == Point{4,4} && panel.facing == Facing::right);
    }
    // The exact-facing pass must find a solid event even when an earlier
    // same-coordinate transparent action is only eligible underfoot.
    {
        World overlap(data,transfer(data,{-1,1,1,1}));
        overlap.player = {4,4};
        overlap.facing = Facing::left;
        Page blank{};
        blank.commands = {{101,0,{},{"transparent"}}};
        Page key{};
        key.chip = 1;
        key.commands = {{101,0,{},{"key"}}};
        overlap.place.map.events = {{1,"transparent",3,4,{blank}}, {3,"key",3,4,{key}}};
        overlap.interact();
        require(overlap.message == "key");
        overlap.interact();
        auto& first = overlap.place.map.events.front().pages.front();
        first.graphic = "npc.png";
        overlap.interact();
        require(overlap.message == "transparent"); // lower ID among solid candidates
        overlap.interact();
        first.route.settings[4] = 8; // visible but through
        overlap.interact();
        require(overlap.message == "key");
        overlap.interact();
        overlap.facing = Facing::right;
        overlap.player = {3,4};
        overlap.interact();
        require(overlap.message == "transparent"); // existing underfoot order
    }
    // A wide pool-inspection zone may overlap an exact invisible action
    // on a wall tile (e.g. valve). Preserve an exact floor action and
    // broad-zone fallback when facing away.
    {
        World valve(data,transfer(data,{-1,1,1,1}));
        valve.player = {4,4};
        valve.facing = Facing::left;
        valve.place.map.layers = 1;
        valve.place.map.tiles.assign(size_t(valve.place.map.width)*valve.place.map.height,100000);
        valve.set.flags.at(0) = 0;
        valve.set.flags.at(valve.set.slots) = 15;
        valve.place.map.tiles.at(size_t(3)*valve.place.map.height+4) = 0;
        Page zone, front;
        zone.range_x = 14;
        zone.range_y = 8;
        zone.route.settings[4] = 35;
        zone.commands = {{101,0,{},{ "pool" }}};
        front.route.settings[4] = 35;
        front.commands = {{101,0,{},{ "valve" }}};
        valve.place.map.events = {{2,"valve",3,4,{front}}, {11,"pool",1,1,{zone}}};
        require(valve.can_stand(valve.player,false) && !valve.can_stand({3,4},false));
        valve.interact();
        require(valve.message == "valve");
        valve.interact();
        valve.facing = Facing::right;
        valve.interact();
        require(valve.message == "pool");
        valve.interact();
        valve.facing = Facing::left;
        auto& area = valve.place.map.events.back();
        area.x = 4;
        area.y = 4;
        area.pages.front().range_x = 0;
        area.pages.front().range_y = 0;
        valve.interact();
        require(valve.message == "pool");
    }
    // Legacy text decoder must take precedence over accidental UTF-8 validity
    // on non-ASCII bytes (e.g. GBK 0xC5 0xAE "女" also forms UTF-8 U+016E "Ů").
    {
        const std::array<uint8_t, 2> gbk_nv{0xc5, 0xae};
        set_text_decoder({});
        require(decode_text(gbk_nv) == "\xc5\xae");
        set_text_decoder([](std::span<const uint8_t> raw) -> std::string {
            if (raw.size() == 2 && raw[0] == 0xc5 && raw[1] == 0xae) return "\xe5\xa5\xb3";
            return {};
        });
        require(decode_text(gbk_nv) == "\xe5\xa5\xb3");
        const std::array<uint8_t, 3> ascii{'A', 'k', 'i'};
        require(decode_text(ascii) == "Aki");
        set_text_decoder({});
    }

    // Indirect destination writes (bits & 0x10) that resolve to a non-address
    // (such as uninitialized 0) are silent no-ops in WOLF RPG instead of halting,
    // while direct invalid destinations still report unsupported.
    {
        World ind(data,transfer(data,{-1,1,1,1}));
        ind.player = {3,7};
        Event ev{1,"indirect",3,7,{Page{}}};
        ev.pages.front().commands = {
            {124,0,{2900006,0x1010,-2,0}}, // value(2900006)==0 -> no-op
            {124,0,{2900006,0x1000,-2,1}}, // direct write hero Y -> 2900006
            {121,0,{2900007,5,0,0x14}},    // indirect dest value(2900007)==0 -> no-op
            {121,0,{2000006,2900006,0,0}}, // copy spare var 2900006 -> normal var 6
            {101,0,{},{R"(\v[6])"}}};
        ind.place.map.events = {ev};
        ind.interact();
        require(ind.unsupported == 0);
        require(ind.message == "7");
        ind.dismiss();
        Event bad{2,"bad_direct",3,7,{Page{}}};
        bad.pages.front().commands = {{124,0,{42,0x1000,-2,0}}};
        ind.place.map.events = {bad};
        ind.interact();
        require(ind.unsupported == 124);
    }

    // Transfer opcode 130 with flags=-16 (transition=-1, no transition) must succeed
    // for both map events and player transfers.
    {
        World tr(data,transfer(data,{-1,1,1,1}));
        Event ev{1,"notrans",1,1,{Page{}}};
        ev.pages.front().commands = {{130,0,{1,4,5,-1,-16}}};
        tr.place.map.events = {ev};
        tr.interact();
        require(tr.unsupported == 0);
        require(tr.place.map.events.front().x == 4 && tr.place.map.events.front().y == 5);
        Event pv{2,"player_notrans",1,1,{Page{}}};
        pv.pages.front().commands = {{130,0,{-1,2,3,-1,-16}}};
        tr.place.map.events = {pv};
        tr.interact();
        require(tr.unsupported == 0);
        require(tr.player == Point{2,3});
    }

    // Cross-map self-erasure (173 -2) must not delete an unrelated same-ID event
    // on the destination map.
    {
        World cm(data,transfer(data,{-1,1,1,1}));
        const int dest_id = 2;
        Event ev{3,"origin_intro",1,1,{Page{}}};
        ev.pages.front().commands = {
            {130,0,{-1,5,5,dest_id,0}},
            {173,0,{-2,0}}};
        cm.place.map.events = {ev};
        cm.interact();
        require(cm.unsupported == 0);
        require(cm.place.map_id == dest_id);
        require(!cm.erased(3));
    }

    // Opcode 121 sin/cos (0xA00/0xB00): angle in tenths of a degree, result * 1000.
    {
        World trig(data,transfer(data,{-1,1,1,1}));
        Event ev{1,"trig",1,1,{Page{}}};
        ev.pages.front().commands = {
            {121,0,{2000010,900,0,0x0a04}}, // sin(90.0 deg) * 1000 = 1000
            {121,0,{2000011,600,0,0x0b04}}, // cos(60.0 deg) * 1000 = 500
            {101,0,{},{R"(\v[10],\v[11])"}}};
        trig.place.map.events = {ev};
        trig.interact();
        require(trig.unsupported == 0);
        require(trig.message == "1000,500");
    }

    // Conditional auto-start common event (trigger & 15 == 1) fires when its
    // condition becomes true and stops once it clears the condition.
    {
        World ce_auto(data,transfer(data,{-1,1,1,1}));
        Common c;
        c.id = 999;
        c.name = "auto_menu";
        c.trigger = 0x21; // == (2<<4) | auto-start (1)
        c.condition_address = 2000050;
        c.condition_value = 1;
        c.program = {
            {121,0,{2000050,0,0,4}},
            {121,0,{2000051,42,0,4}}};
        ce_auto.db.common.push_back(std::move(c));
        Event trigger_ev{1,"set_flag",1,1,{Page{}}};
        trigger_ev.pages.front().commands = {{121,0,{2000050,1,0,4}}};
        ce_auto.place.map.events = {trigger_ev};
        ce_auto.interact();
        require(ce_auto.unsupported == 0);
        require(ce_auto.global_number(50) == 0);
        require(ce_auto.global_number(51) == 42);
    }

    // Route step 53 (ApproachEvent) moves one step toward the target event.
    {
        World app(data,transfer(data,{-1,1,1,1}));
        app.place.map.width = 10;
        app.place.map.height = 10;
        app.place.map.tiles.assign(size_t(app.place.map.layers) * 100, 0);
        app.set.flags.assign(64, 0);
        app.player = {2,2};
        Event target_ev{12,"goal",5,2,{Page{}}};
        Event mover{1,"mover",2,2,{Page{}}};
        Command mv{201,0,{-2}};
        mv.route = Route{{3,3,3,0,0,2},{{53,{12}},{53,{12}}}};
        mover.pages.front().commands = {mv};
        app.place.map.events = {mover, target_ev};
        app.interact();
        app.update(2000);
        require(app.unsupported == 0);
        require(app.player.x == 3 && app.player.y == 2);
    }

    // Route step 20 (step backward) moves opposite to current facing without
    // changing facing, so consecutive 20() steps retreat continuously.
    {
        World back(data,transfer(data,{-1,1,1,1}));
        back.place.map.width = 10;
        back.place.map.height = 10;
        back.place.map.tiles.assign(size_t(back.place.map.layers) * 100, 0);
        back.set.flags.assign(64, 0);
        back.player = {5,4};
        back.facing = Facing::up;
        Event mover{1,"retreat",5,4,{Page{}}};
        Command mv{201,0,{-2}};
        mv.route = Route{{3,3,3,0,0,2},{{11,{}},{20,{}},{20,{}},{20,{}},{20,{}}}};
        mover.pages.front().commands = {mv};
        back.place.map.events = {mover};
        back.interact();
        back.update(4000);
        require(back.unsupported == 0);
        require(back.player.x == 5 && back.player.y == 6);
        require(back.facing == Facing::up);
    }

    // Relative player routes must start at the facing set by manual movement,
    // not the actor direction cached by the previous scripted movement.
    {
        World walk(data,transfer(data,{-1,1,1,1}));
        walk.place.map.width = 12;
        walk.place.map.height = 12;
        walk.place.map.tiles.assign(size_t(walk.place.map.layers)*144,0);
        walk.set.flags.assign(64,0);
        walk.config.step_width = 2;
        walk.place.map.events.clear();
        walk.player = {5,5};
        require(walk.step(Facing::up));
        walk.update(200);
        Event action{1,"relative",5,4,{Page{}}};
        action.pages.front().commands = {{201,0,{-2},{},Route{{3,3,3,0,0,2},{{20,{}}}}}};
        walk.place.map.events = {action};
        walk.interact();
        walk.update(500);
        require(walk.player == Point{5,5} && walk.facing == Facing::up && !walk.unsupported);
        walk.place.map.events.clear();
        require(walk.step(Facing::left));
        walk.update(1000);
        action.x = 4; action.y = 5;
        action.pages.front().commands = {{201,0,{-2},{},Route{{3,3,3,0,0,2},{{19,{}}}}}};
        walk.place.map.events = {action};
        walk.interact();
        walk.update(1500);
        require(walk.player == Point{3,5} && walk.facing == Facing::left && !walk.unsupported);
        walk.place.map.events.front().x = 3;
        walk.place.map.events.front().pages.front().commands =
            {{201,0,{-2},{},Route{{3,3,3,0,0,2},{{8,{}},{19,{}}}}}};
        walk.interact();
        walk.update(2000);
        require(walk.player == Point{3,6} && walk.facing == Facing::down && !walk.unsupported);
        // An independent event's own direction must still determine its
        // relative route, irrespective of the player's current direction.
        Event npc{2,"npc",7,7,{Page{}}};
        npc.pages.front().direction = 6;
        npc.pages.front().route.settings = {3,3,3,0,8,2};
        walk.place.map.events.front().y = 6;
        walk.place.map.events.front().pages.front().commands =
            {{201,0,{2},{},Route{{3,3,3,0,0,2},{{19,{}}}}}};
        walk.place.map.events.push_back(npc);
        walk.interact();
        walk.update(2500);
        require(walk.place.map.events.back().x == 8 && walk.place.map.events.back().y == 7 &&
                !walk.unsupported && walk.facing == Facing::down);
        walk.db.system[8].strings = {{"guest.png"}};
        walk.hero = "leader.png";
        walk.place.map.events.front().pages.front().commands =
            {{270,0,{36}}, {201,0,{-3},{},Route{{3,3,3,0,0,2},{{38,{}},{44,{0}},{10,{}}}}}};
        walk.interact();
        walk.update(3000);
        const auto before = walk.routed_follower(0);
        require(before && before->direction == 6);
        walk.place.map.events.front().pages.front().commands =
            {{201,0,{-3},{},Route{{3,3,3,0,0,2},{{19,{}}}}}};
        walk.interact();
        walk.update(3500);
        const auto after = walk.routed_follower(0);
        require(after && after->half == Point{before->half.x+2,before->half.y} &&
                after->direction == 6 && walk.facing == Facing::down && !walk.unsupported);
    }
    // Choice block containing special branch opcode 402 (e.g. Forced-Stop=102)
    // parses all numbered branches cleanly without throwing.
    {
        World ch(data,transfer(data,{-1,1,1,1}));
        ch.player = {1,1};
        Event ev{1,"special_choice",1,1,{Page{}}};
        ev.pages.front().commands = {
            {102,0,{0x412},{"dodge","stay"}},
            {401,0,{2}},
            {121,1,{2000050,1,0,4}},
            {401,0,{3}},
            {121,1,{2000050,2,0,4}},
            {402,0,{102}},
            {121,1,{2000050,9,0,4}},
            {499,0,{}}};
        ch.place.map.events = {ev};
        ch.interact();
        require(ch.unsupported == 0);
        require(ch.options.size() == 2);
        ch.selection = 1; // select second choice ("stay")
        ch.interact(); // confirm
        require(ch.unsupported == 0);
        require(ch.global_number(50) == 2);
    }

    // A parallel event's blocked route must not stall a foreground event's op=202 wait.
    {
        Event boot{1,"boot",0,0,{Page{}}};
        boot.pages.front().trigger = 1;
        boot.pages.front().commands = {
            {102,0,{1},{"go"}}, {401,0,{2}}, {499,0,{}}};
        auto par_title = World::title_event(boot, system);
        auto par = World::choose_title(par_title, 0);
        par.place.name = "test.mps";
        par.place.map.width = 6;
        par.place.map.height = 6;
        par.place.map.layers = 1;
        par.place.map.tiles.assign(36, 0);
        par.set.flags.assign(64, 0);
        par.set.flags[1] = 15; // solid wall tile
        par.place.map.tiles[2 * 6 + 1] = 1; // wall at (1,2)
        par.player = {4,4};
        Event blocker{3,"par_mover",2,2,{Page{}}};
        blocker.pages.front().trigger = 2; // parallel
        Command pmv{201,0,{-1}};
        pmv.route = Route{{3,3,3,0,0,0},{{1,{}},{1,{}},{1,{}}}}; // move left into wall at (1,2)
        blocker.pages.front().commands = {pmv};
        Event fg{4,"fg_wait",4,4,{Page{}}};
        fg.pages.front().commands = {
            {202,0,{}},
            {121,0,{2000050,77,0,4}}};
        par.place.map.events = {blocker, fg};
        par.advance_title(2);
        par.interact();
        par.advance_title(10);
        require(par.unsupported == 0);
        require(!par.talking());
        require(par.global_number(50) == 77);
    }

    // A conditional parallel common event (trigger & 15 == 2) must stop when
    // its start condition becomes false while waiting mid-execution.
    {
        Event par_boot{1,"par_boot",0,0,{Page{}}};
        par_boot.pages.front().trigger = 1;
        par_boot.pages.front().commands = {
            {102,0,{1},{"go"}}, {401,0,{2}},
            {121,1,{2000060,1,0,4}},
            {499,0,{}}};
        Common timer_ce;
        timer_ce.id = 0;
        timer_ce.name = "countdown";
        timer_ce.trigger = 34; // (2 << 4) | 2 => equal, conditional parallel
        timer_ce.condition_address = 2000060;
        timer_ce.condition_value = 1;
        timer_ce.program = {
            {180,0,{5}},
            {121,0,{2000061,99,0,4}}};
        auto t = World::title_event(par_boot, system, {timer_ce});
        auto w = World::choose_title(t, 0);
        w.place.name = "test.mps";
        w.place.map.width = 4;
        w.place.map.height = 4;
        w.place.map.layers = 1;
        w.place.map.tiles.assign(16, 0);
        w.set.flags.assign(64, 0);
        w.player = {1,1};
        Event cancel_ev{2,"cancel",1,1,{Page{}}};
        cancel_ev.pages.front().commands = {{121,0,{2000060,2,0,4}}};
        w.place.map.events = {cancel_ev};
        w.advance_title(2); // starts timer_ce, enters op=180 wait(5)
        w.interact(); // sets g60 = 2, invalidating timer_ce condition
        w.advance_title(20); // well past wait(5)
        require(w.unsupported == 0);
        require(w.parallel_issues.empty());
        require(w.global_number(61) == 0);
    }

    // Message-only WOLF control codes (\!, \., \>, \E, \sp[N]) are stripped from displayed text.
    {
        World msg(data,transfer(data,{-1,1,1,1}));
        msg.player = {1,1};
        Event ev{1,"msg_ctrl",1,1,{Page{}}};
        ev.pages.front().commands = {
            {101,0,{},{R"(\sp[2]hello\.world\n\!why\>\E)"}}};
        msg.place.map.events = {ev};
        msg.interact();
        require(msg.unsupported == 0);
        require(msg.message == "helloworld\\nwhy");
    }

    // Picture effect op=290 kind=5 (AutoFlush / blink) pulses picture tone and resets on duration=0.
    {
        Event blink_boot{1,"blink_boot",0,0,{Page{}}};
        blink_boot.pages.front().trigger = 1;
        blink_boot.pages.front().commands = {
            {102,0,{1},{"go"}}, {401,0,{2}},
            {150,1,{32,10,0,1,1,1,255,0,0,100,0},{"hi"}},
            {290,1,{16,0,10,10,0,0,0}},
            {290,1,{80,10,10,10,100,100,100}},
            {180,1,{25}},
            {290,1,{80,0,10,10,0,0,0}},
            {499,0,{}}};
        auto bt = World::title_event(blink_boot, system);
        auto bw = World::choose_title(bt, 0);
        require(bw.unsupported == 0);
        bw.advance_title(10);
        require(!bw.layers().empty() && bw.layers().front().tone[0] == 100);
        bw.advance_title(20);
        require(bw.layers().front().tone[0] == 0);
        bw.advance_title(30);
        require(!bw.layers().front().blink.has_value());
        require(bw.layers().front().tone[0] == 0);
        // Single-picture op=290 with range-end left at 0 must apply to first picture without failing.
        Event zero_end{1,"zero_end",0,0,{Page{}}};
        zero_end.pages.front().trigger = 1;
        zero_end.pages.front().commands = {
            {102,0,{1},{"go"}}, {401,0,{2}},
            {150,1,{32,2,0,1,1,1,255,0,0,100,0},{"hi"}},
            {290,1,{16,0,2,0,50,60,70}},
            {290,1,{48,1,2,0,1,1,10}},
            {499,0,{}}};
        auto zt = World::title_event(zero_end, system);
        auto zw = World::choose_title(zt, 0);
        require(zw.unsupported == 0);
        require(!zw.layers().empty() && zw.layers().front().tone == std::array<int,3>{50,60,70});
        // Picture tone channels saturate even for wide script values.
        zero_end.pages.front().commands[3] = {290,1,{16,0,2,2,-999,70,999}};
        auto saturated = World::choose_title(World::title_event(zero_end,system),0);
        require(!saturated.unsupported && !saturated.layers().empty() &&
                saturated.layers().front().tone == std::array<int,3>{0,70,200});
        // op=121 abs assignment (assign_op=8) combined with binary rhs_op (e.g. 0x1800 = |a - b|).
        Event abs_ev{1,"abs_ev",0,0,{Page{}}};
        abs_ev.pages.front().trigger = 1;
        abs_ev.pages.front().commands = {
            {102,0,{1},{"go"}}, {401,0,{2}},
            {121,1,{2000010,10,25,0x1800}},
            {121,1,{2000011,10,25,0x1801}},
            {101,1,{},{R"(\v[10],\v[11])"}},
            {499,0,{}}};
        auto at = World::title_event(abs_ev, system);
        auto aw = World::choose_title(at, 0);
        require(aw.unsupported == 0);
        require(aw.message == "15,15");
        // op=174 (return to title / Game Over) inside a parallel event must succeed.
        Event par_boot{1, "par_boot", 0, 0, {Page{}}};
        par_boot.pages.front().trigger = 1;
        par_boot.pages.front().commands = {{102, 0, {1}, {"go"}}, {401, 0, {2}}, {180, 1, {10}}, {499, 0, {}}};
        Event par_go{2, "par_go", 0, 0, {Page{}}};
        par_go.pages.front().trigger = 2;
        par_go.pages.front().commands = {{174, 0}};
        auto pt = World::title_event(par_boot, system, {}, {par_go});
        auto pw = World::choose_title(pt, 0);
        pw.advance_title(1);
        require(pw.unsupported == 0 && pw.parallel_issues.empty() && pw.title_requested);
        // op=124 position_query 5..7 returns Layer 1..3 tileset index matching op=242.
        World tile_q(data, transfer(data, {-1, 1, 1, 1}));
        tile_q.place.map.width = 4;
        tile_q.place.map.height = 4;
        tile_q.place.map.layers = 3;
        tile_q.place.map.tiles.assign(3 * 4 * 4, 100000u);
        tile_q.set.slots = 8;
        tile_q.set.flags.assign(32, 0);
        tile_q.set.tags.assign(32, 0);
        tile_q.place.map.tiles[(2 * 4 + 2) * 4 + 1] = 5; // layer 3 (idx 2), (2,1) -> tileset index 5 + 8 = 13
        tile_q.place.map.tiles[(2 * 4 + 0) * 4 + 1] = 0; // blank base tile 0 -> reports 0
        tile_q.player = {0, 0};
        Event tile_ev{1, "tile_q", 0, 0, {Page{}}};
        tile_ev.pages.front().commands = {
            {124, 0, {2000010, 0x72000, 2, 1}}, // layer 3 at (2,1) -> 13
            {124, 0, {2000011, 0x52000, 2, 1}}, // layer 1 at (2,1) -> 0 (autotile 0)
            {124, 0, {2000013, 0x72000, 0, 1}}, // layer 3 at (0,1) -> 0 (blank base tile 0)
            {242, 0, {3, 1, 1, 1, 1, 2000010}}, // copy layer 3 tile to (1,1)
            {124, 0, {2000012, 0x72000, 1, 1}}, // layer 3 at (1,1) -> 13
        };
        tile_q.place.map.events = {tile_ev};
        tile_q.interact();
        require(tile_q.unsupported == 0);
        require(tile_q.global_number(10) == 13);
        require(tile_q.global_number(11) == 0);
        require(tile_q.global_number(12) == 13);
        require(tile_q.global_number(13) == 0);
        // op=124 bit 0x20 accepts precise (half-tile) coordinates for position queries.
        tile_q.set.flags[13] = 15; // tile at (2,1) is blocked
        tile_ev.pages.front().commands = {
            {124, 0, {2000014, 0x22020, 4, 2}},  // half-tile (4,2) -> cell (2,1) blocked -> 1
            {124, 0, {2000015, 0x22020, 5, 3}},  // half-tile (5,3) -> cell (2,1) blocked -> 1
            {124, 0, {2000016, 0x22020, 0, 2}},  // half-tile (0,2) -> cell (0,1) passable -> 0
            {124, 0, {2000017, 0x22020, -1, 0}}, // negative half-tile -> cell (-1,0) out of bounds -> 1
        };
        tile_q.place.map.events = {tile_ev};
        tile_q.interact();
        require(tile_q.unsupported == 0);
        require(tile_q.global_number(14) == 1);
        require(tile_q.global_number(15) == 1);
        require(tile_q.global_number(16) == 0);
        require(tile_q.global_number(17) == 1);
    }

    // Party graphic special operations: 0x34/0x44 (sync ON/OFF) and 0x74/0x84 (memorize/load).
    {
        World party(data,transfer(data,{-1,1,1,1}));
        party.place.map.width = 10;
        party.place.map.height = 10;
        party.place.map.tiles.assign(size_t(party.place.map.layers) * 100, 0);
        party.set.flags.assign(64, 0);
        party.player = {3,3};
        party.hero = "CharaChip/hero.png";
        Event ev{1,"party_ops",3,3,{Page{}}};
        ev.pages.front().commands = {
            {270,0,{1,2},{"CharaChip/ghost.png"}},
            {270,0,{0x74}},
            {270,0,{0x34}},
            {270,0,{2,1},{"CharaChip/other.png"}},
            {270,0,{0x84}}};
        party.place.map.events = {ev};
        party.interact();
        require(party.unsupported == 0);
        require(party.hero == "CharaChip/hero.png");
        require(party.followers.size() == 1 && party.followers[0] == "CharaChip/ghost.png");
        require(party.step(Facing::right));
        const auto pos = party.routed_follower(0);
        require(pos.has_value() && pos->half.x == 8 && pos->half.y == 6);
        Event off{2,"sync_off",4,3,{Page{}}};
        off.pages.front().commands = {{270,0,{0,2}}, {270,0,{0x44}}};
        party.place.map.events = {off};
        party.interact();
        require(party.unsupported == 0);
        require(party.followers.empty());
    }

#ifdef _WIN32
    // Cross-encoding asset fallback: a Shift-JIS kanji file extracted under CP932
    // (凜.png, SJIS 0xE9 0xDF) must still resolve when a CP936 heuristic decoded
    // the same bytes as 辏.png.
    {
        const auto tmp = fs::temp_directory_path() / "wolf-asset-transcode-test";
        std::error_code ec;
        fs::remove_all(tmp, ec);
        fs::create_directories(tmp / "CharaChip");
        const auto real_path = tmp / "CharaChip" / fs::path(std::u8string(u8"凜.png"));
        { std::ofstream out(real_path, std::ios::binary); out << "png"; }
        const auto resolved = asset(tmp, "CharaChip/\xe8\xbe\x8f.png", ".png");
        require(fs::equivalent(resolved, real_path));
        fs::remove_all(tmp, ec);
    }
#endif

    // Position event query (124 0x12000) prefers active events (including range_x/range_y)
    // and falls back to inactive non-erased events; map events using cself outside a common
    // call fall back to common 0 slots instead of halting.
    {
        World q(data,transfer(data,{-1,1,1,1}));
        Page inactive_page;
        inactive_page.conditions[0] = 0x21;
        inactive_page.variables[0] = 1100009;
        inactive_page.thresholds[0] = 1;
        Page ranged_page;
        ranged_page.range_y = 1;
        Event inactive_ev{20,"inactive",4,5,{inactive_page}};
        Event ranged_ev{21,"ranged",4,6,{ranged_page}};
        Event solo_inactive{22,"solo",6,5,{inactive_page}};
        Event driver{1,"driver",1,1,{Page{}}};
        driver.pages.front().commands = {
            {124,0,{count,0x12000,4,5}},
            {124,0,{count+1,0x12000,6,5}},
            {123,0,{1600004,0xf0}},
            {101,0,{},{R"(\v[0] \v[1])"}}};
        q.place.map.events = {driver, inactive_ev, ranged_ev, solo_inactive};
        q.player = {1,1};
        q.interact();
        require(!q.unsupported && q.awaiting_key());
        q.press(10);
        require(!q.unsupported && q.message == "21 22");
    }

    // Standard input control distinguishes map actions from scripted input.
    {
        World keys(data,transfer(data,{-1,1,1,1}));
        keys.place.map.events = {event};
        auto& script = keys.place.map.events.front().pages.front().commands;
        script = {{126,0,{0x1f7}}, {123,0,{count,0xb1}}, {126,0,{0x2f7}},
                  {123,0,{count,0x10}}, {101,0,{}, {R"(\v[0])"}},
                  {126,0,{0xf7}}, {123,0,{count,0xb1}}, {101,0,{}, {R"(\v[0])"}}};
        keys.interact();
        require(keys.awaiting_key() && !keys.unsupported);
        keys.press(10);
        require(keys.message == "0");
        keys.interact();
        keys.press(8);
        require(keys.message == "8");
        keys.dismiss();
        script = {{126,0,{0x308}}};
        keys.interact();
        require(keys.unsupported == 126);
    }

    // Scrolls share the VM clock, including delayed continuation and retargeting.
    {
        World camera(data,transfer(data,{-1,1,1,1}));
        camera.place.map.events = {event};
        camera.config.width = camera.config.height = camera.config.tile_size * 3;
        auto scroll = [&](Args args) {
            camera.dismiss();
            camera.place.map.events.front().pages.front().commands = {
                {281,0,std::move(args)}, {101,0,{},{"done"}}};
            camera.interact();
        };
        const int tile = camera.config.tile_size;
        scroll({0x110,0,4});
        require(camera.waiting() && camera.message.empty() && camera.camera_origin() == Point{});
        camera.update(1000);
        require(camera.waiting() && camera.camera_origin().y > 0 && camera.camera_origin().y < 4*tile);
        camera.update(2400);
        require(camera.message == "done" && camera.camera_origin() == Point{0,4*tile});
        // A return-to-player command may retain the last displacement.
        scroll({0x21,-3,4});
        require(camera.message == "done" && camera.camera_origin() == Point{0,4*tile});
        camera.update(2700);
        const auto middle = camera.camera_origin();
        require(middle.y > 0 && middle.y < 4*tile);
        scroll({0x280,3,-2});
        require(camera.camera_origin() == Point{3,middle.y-2});
        // Lock/unlock can retain the previous pan's offset, units and wait flag.
        scroll({0x182,2,0});
        camera.player = {3,2};
        require(camera.message == "done" && camera.camera_origin() == Point{3,middle.y-2});
        camera.player = {1,1};
        scroll({0x283,3,-2});
        require(camera.message == "done" && camera.camera_origin() == Point{});
        scroll({0x80,-500,-500});
        require(camera.camera_origin() == Point{});
        scroll({0x81,0,0});
        camera.player = {3,2};
        require(camera.camera_origin() == Point{2*tile,tile});
        camera.player = {1,1};
        scroll({0xb0,0,2});
        require(camera.unsupported == 281 && !camera.waiting());
    }

    // Rectangular writes are column-major, one-based by layer and clipped.
    // The passability lookup reads the same map buffer as the renderer.
    {
        World tiles(data, transfer(data,{-1,1,1,1}));
        tiles.place.map.events = {event};
        const auto top_layer = tiles.place.map.layers;
        auto write = [&](Args args) {
            tiles.place.map.events[0].pages[0].commands = {{242,0,std::move(args)}};
            tiles.interact();
            require(!tiles.unsupported);
        };
        auto& map = tiles.place.map;
        const auto lower = map.tile(3,3,0);
        write({int(top_layer),2,2,3,3,1});
        write({int(top_layer),3,3,1,1,0});
        require(map.tile(3,3,top_layer-1) == 104444 && map.tile(3,3,0) == lower);
        require(map.tile(3,2,top_layer-1)%100 == 22);
        write({int(top_layer),int(map.width)-1,int(map.height)-1,99,99,8});
        require(map.tile(map.width-1,map.height-1,top_layer-1) == 0);
        const auto clipped = map.tiles;
        write({0,0,0,1,1,0});
        require(map.tiles == clipped);
        // A parallel page can edit the map and erase itself. Repositioning
        // the player must not undo the edit while the page remains erased.
        auto travel = tiles;
        travel.place.map.events[0].pages[0].commands = {
            {130,0,{-1,2,2,-1,0}}, {101,0,{},{"same"}},
            {130,0,{-1,1,1,2,0}}, {130,0,{-1,1,1,1,0}},
            {101,0,{},{"back"}}};
        travel.interact();
        require(travel.message == "same" && travel.place.map.tiles == clipped);
        travel.interact();
        require(travel.message == "back" && travel.place.map.tiles ==
                transfer(data,{-1,1,1,1}).map.tiles);
        // A property override applies to every occurrence, without changing
        // the tile indices or the original flags used by reset.
        map.layers = 2;
        const size_t area = size_t(map.width)*map.height;
        map.tiles.assign(area*2,1);
        std::fill_n(map.tiles.begin(),area,0);
        tiles.set.flags.at(tiles.set.tile_index(0)) = 15;
        tiles.set.flags.at(tiles.set.tile_index(1)) = 0;
        auto change = [&](Args args) {
            map.events[0].pages[0].commands = {{240,0,std::move(args)}};
            tiles.interact();
        };
        change({9,15});
        require(!tiles.unsupported && !tiles.can_stand({3,3}) && !tiles.can_stand({4,4}));
        change({9,8});
        require(!tiles.can_move({3,3},Facing::up) && tiles.can_move({3,3},Facing::right));
        change({9,512});
        require(!tiles.can_stand({3,3}) && map.tile(3,3,1) == 1);
        change({-11,128});
        require(tiles.set.properties(904444) == 128);
        change({-1000000,0});
        require(!tiles.unsupported && tiles.can_stand({3,3}) &&
                tiles.set.properties(904444) == tiles.set.flags.at(8));
        change({9,0x400});
        require(tiles.unsupported == 240 && tiles.set.properties(1) == 0);
        tiles.dismiss();
        change({999999,15});
        require(tiles.unsupported == 240 && tiles.set.properties(1) == 0);
        tiles.dismiss();
        map.events[0].pages[0].commands = {
            {121,0,{count,int(tiles.set.slots)+1,0,0}},{240,0,{count,128}}};
        tiles.interact();
        require(!tiles.unsupported && tiles.set.properties(1) == 128);
        map.events[0].y = 3;
        map.events[0].pages[0].commands = {{101,0,{},{"across counter"}}};
        tiles.interact();
        require(tiles.message == "across counter");
        tiles.dismiss();
        map.events[0].y = 2;
        map.events[0].pages[0].commands = {
            {130,0,{-1,1,1,-1,0}}, {101,0,{},{"here"}},
            {130,0,{-1,1,1,2,0}}, {101,0,{},{"there"}}};
        tiles.interact();
        require(tiles.message == "here" && tiles.set.properties(1) == 128);
        tiles.interact();
        require(tiles.message == "there" && tiles.place.map_id == 2 &&
                tiles.set.properties(1) == tiles.set.flags.at(tiles.set.tile_index(1)));
    }
    {
        struct BushScene : MapScene {
            using MapScene::MapScene;
            using MapScene::draw_map;
            std::vector<std::array<int,4>> rows;
            Point dimensions(const std::string&) override { return {48,96}; }
            void blit(const std::string& file, int, int v, int, int y, int, int h,
                      uint8_t opacity, float) override {
                if (file == "sprite") rows.push_back({v,y,h,opacity});
            }
        } bush(data,transfer(data,{-1,1,1,1}));
        auto& game = bush.world;
        auto& map = game.place.map;
        map.layers = 1;
        map.tiles.assign(size_t(map.width)*map.height,0);
        game.hero.clear();
        game.config.tile_size = 16;
        game.config.patterns = 3;
        game.config.directions = 4;
        map.events = {event};
        auto& sprite = map.events[0].pages[0];
        sprite.graphic = "sprite";
        sprite.opacity = 200;
        sprite.commands = {{240,0,{8,0x40}}};
        game.interact();
        bush.draw_map(320,240,0);
        require(!game.unsupported && bush.rows.size() == 2);
        require(bush.rows[0] == std::array<int,4>{0,24,16,200});
        require(bush.rows[1] == std::array<int,4>{16,40,8,100});
        bush.rows.clear();
        sprite.commands = {{201,0,{-1},{},Route{{},{{21,{0,0}}}}}};
        game.interact();
        game.update(50);
        bush.draw_map(320,240,50);
        require(!game.unsupported && bush.rows.size() == 1 && bush.rows[0][1] < 24 &&
                bush.rows[0][2] == 24 && bush.rows[0][3] == 200);
        game.update(400);
        bush.rows.clear();
        sprite.commands = {{240,0,{8,0}}};
        game.interact();
        bush.draw_map(320,240,0);
        require(bush.rows.size() == 1 && bush.rows[0] == std::array<int,4>{0,24,24,200});
        // An old map may reference cells left over from a larger sheet.
        // Missing upper attributes inherit the floor, including blocked cells.
        const auto area = map.tiles.size();
        map.layers = 2;
        map.tiles.resize(area*2,100000);
        map.tiles[area] = 9999;
        game.set.overrides.clear();
        game.set.flags.at(game.set.tile_index(0)) = 15;
        require(!game.can_stand({0,0}));
        game.set.flags.at(game.set.tile_index(0)) = 0;
        require(game.can_stand({0,0}));
        bush.draw_map(320,240,0);
        require(bush.missing_base_tiles() == std::set<uint32_t>{9999});
        map.tiles[area] = 100000;
        bush.draw_map(320,240,0);
        require(bush.missing_base_tiles().empty());
        // A blank autotile still supplies its own collision attributes.
        map.tiles[area] = 200000;
        game.set.automatic[1].clear();
        game.set.flags.at(1) = 15;
        bush.draw_map(320,240,0);
        require(!game.can_stand({0,0}));
        game.set.flags.at(1) = 0;
        require(game.can_stand({0,0}));
    }
    run({{270,0,{2,1},{"actor.png"}}});
    require(w.hero == "actor.png" && !w.unsupported);
    {
        World group(data,transfer(data,{-1,1,1,1}));
        std::fill(group.place.map.tiles.begin(),group.place.map.tiles.end(),100000);
        group.place.map.events = {event};
        group.followers = {"partner.png"};
        auto& action = group.place.map.events.front();
        action.pages.front().commands = {{270,0,{0xa4}}};
        group.interact();
        require(!group.unsupported && group.step(Facing::right));
        require(group.follower_trail().empty());
        group.update(200);
        action.x = 3;
        action.y = 1;
        action.pages.front().commands = {{270,0,{0x94}}};
        group.interact();
        require(!group.unsupported && group.step(Facing::right));
        require(group.follower_trail() == std::vector<Point>{{4,2}});
        require(group.followers.size() == 1);
        group.update(400);
        action.x = 4;
        action.pages.front().commands = {
            {124,0,{count,0x1000,-3,0}}, {124,0,{count+1,0x1000,-3,5}},
            {124,0,{count+2,0x1000,-4,6}}};
        group.interact();
        require(!group.unsupported && group.global_number(0) == 2 &&
                group.global_number(1) == 6 && group.global_number(2) == -1);
    }
    {
        struct FollowerScene : MapScene {
            using MapScene::MapScene;
            using MapScene::draw_map;
            struct Row { int x, y; float flash; };
            std::vector<Row> rows;
            Point dimensions(const std::string&) override { return {48,96}; }
            void blit(const std::string& file, int, int, int x, int y, int, int,
                      uint8_t, float flash) override {
                if (file == "partner.png") rows.push_back({x,y,flash});
            }
        } render(data,transfer(data,{-1,1,1,1}));
        auto& game = render.world;
        std::fill(game.place.map.tiles.begin(),game.place.map.tiles.end(),100000);
        game.hero.clear();
        game.followers = {"partner.png"};
        game.place.map.events = {event};
        auto& action = game.place.map.events.front();
        require(game.step(Facing::right));
        game.update(200);
        require(!game.follower_trail().empty());
        render.draw_map(320,240,200);
        require(render.rows.size() == 1);
        const auto before = render.rows[0];
        render.rows.clear();
        action.x = 3;
        action.y = 1;
        action.pages.front().commands = {{290,0,{17,2,-3,0,2,3,3}},
                                         {290,0,{1,12,-3,0,100,100,100}}};
        game.interact();
        render.draw_map(320,240,200);
        require(!game.unsupported && render.rows.size() == 1 &&
                render.rows[0].x == before.x + 2 && render.rows[0].y == before.y + 3 &&
                render.rows[0].flash > 0);
        // Forced-route rendering must use the same follower selector.
        render.rows.clear();
        action.pages.front().commands = {{201,0,{-3},{},Route{{},{{47,{40}}}}}};
        game.interact();
        require(!game.unsupported && game.routed_follower(0));
        game.effects.vibration = {};
        render.draw_map(320,240,200);
        require(render.rows.size() == 1);
        const auto routed = render.rows[0];
        render.rows.clear();
        game.effects.vibration = {game.effects.now,6000};
        render.draw_map(320,240,200);
        require(render.rows.size() == 1 && render.rows[0].x == routed.x + 2 &&
                render.rows[0].y == routed.y + 3 && render.rows[0].flash > 0);
    }
    {
        World party(data,transfer(data,{-1,1,1,1}));
        party.place.map.events = {event};
        party.config.step_width = 2;
        party.db.system[8].strings = {{"guest.png"}};
        party.hero = "leader.png";
        party.place.map.events[0].pages[0].commands = {
            {270,0,{36}},
            {201,0,{-3},{},Route{{},{{38,{}},{44,{0}},{2,{}},{47,{40}}}}},
            {202,0,{}}, {124,0,{count,0x1000,-3,6}}, {124,0,{count+1,0x1000,-3,7}},
            {124,0,{count+2,0x1000,-3,2}}, {270,0,{0,2}}, {101,0,{},{"done"}}};
        party.interact();
        require(!party.unsupported && party.waiting() && party.followers.size() == 1 &&
                party.followers.front() == "guest.png" && party.hero == "leader.png");
        party.update(400);
        const auto follower = party.routed_follower(0);
        require(follower && follower->half == Point{4,2} && follower->direction == 6);
        require(party.waiting() && party.player == Point{1,1} && party.facing == Facing::down);
        party.update(2000);
        require(!party.unsupported && party.message == "done" && party.followers.empty());
        const auto camera = party.camera_origin();
        require(party.global_number(0) == follower->pixels.x + party.config.tile_size/2 - camera.x);
        require(party.global_number(1) == follower->pixels.y + party.config.tile_size - camera.y);
        require(party.global_number(2) == 4);
        require(!party.routed_follower(0));
    }
    run({{140,0,{33554432,30,0,0,80,100},{"music.ogg"}}});
    require(!w.unsupported && w.sounds.back().fade == 30 && w.sounds.back().volume == 80);

    w.db.system[1].numbers = {{50,0,0},{0,80,0}};
    w.db.system[1].strings = {{"a.ogg"},{"b.ogg"}};
    run({{140,0,{0,50,0,0}}});
    require(!w.unsupported && w.sounds.back().volume == 50 && w.sounds.back().pitch == 100);
    run({{140,0,{256,0,0,0}}});
    require(!w.unsupported && w.sounds.back().volume == 100 && w.sounds.back().pitch == 80);
    run({{140,0,{33554432,0,0,0,0,100},{"silent.ogg"}}});
    require(!w.unsupported && w.sounds.back().volume == 0);

    // Direct effect playback with an empty filename is the editor's
    // stop-all-SE command; an empty silent terrain entry still emits no cue.
    const auto before_stop = w.sounds.size();
    run({{140,0,{0x2000020,0,0,0,100,100},{""}}});
    require(!w.unsupported && w.sounds.size() == before_stop + 1 &&
            w.sounds.back().channel == SoundChannel::effect && w.sounds.back().file.empty());
    run({{140,0,{0x2000020,0,0,0,0,0},{""}}});
    require(!w.unsupported && w.sounds.size() == before_stop + 1);
    run({{160,0,{-1,0x1000a}}, {101,0,{},{"instant"}}});
    require(!w.waiting() && w.message == "instant");
    run({{160,0,{0,0x1000a}}, {101,0,{},{"fade"}}});
    require(!w.unsupported && w.message == "fade");
    run({{160,0,{-2,0x1000a}}});
    require(w.unsupported == 160);

    run({{121,0,{count+3,99,0,0}}, {121,0,{count,11,2,0x10000,2}},
         {101,0,{}, {R"(\v[0] \v[1] \v[2] \v[3])"}}});
    require(w.message == "13 13 13 99");
    run({{121,0,{count,11,2,0x10000,10000}}});
    require(w.unsupported == 121);

    // Range addition with multiplicative RHS: adjust both dimensions.
    run({{121,0,{count,320,0,0}}, {121,0,{count+1,240,0,0}},
         {121,0,{count+2,77,0,0}}, {121,0,{count+3,12,0,0}},
         {121,0,{count,count+3,2,0x12100,1}},
         {101,0,{}, {R"(\v[0] \v[1] \v[2])"}}});
    require(!w.unsupported && w.message == "344 264 77");
    run({{121,0,{count,2,0,0}}, {121,0,{count+1,2147483647,0,4}},
         {121,0,{count,2,1,0x12100,1}}});
    require(w.unsupported == 121 && w.global_number(0) == 2 && w.global_number(1) == 2147483647);

    // Range + real-intermediate scale applies to both coordinates, including
    // negative fractional results and leaving the following slot unchanged.
    run({{121,0,{count,9,0,0}}, {121,0,{count+1,-7,0,0}},
         {121,0,{count+2,77,0,0}}, {121,0,{count,250,1000,0x13302,1}},
         {101,0,{}, {R"(\v[0] \v[1] \v[2])"}}});
    require(!w.unsupported && w.message == "2 -1 77");
    run({{121,0,{count,2,0,0}}, {121,0,{count+1,2000000000,0,4}},
         {121,0,{count,2,1,0x13302,1}}});
    require(w.unsupported == 121 && w.global_number(0) == 2 && w.global_number(1) == 2000000000);
    run({{121,0,{count,2000000,0,4}}, {121,0,{count+1,-2000000,0,4}},
         {121,0,{count,3,2,0x13303,1}}});
    require(!w.unsupported && w.global_number(0) == 999999 && w.global_number(1) == -999999);
    run({{121,0,{count,7,0,0}}, {121,0,{count+1,-9,0,0}},
         {121,0,{count,1,0,0x13302,1}}});
    require(w.unsupported == 121 && w.global_number(0) == 7 && w.global_number(1) == -9);
    // Independent worlds sharing only an isolated directory must recover the
    // same slot. A load must not return into the event which initiated it.
    const auto directory = fs::temp_directory_path() / ("wolf-vm-" + std::to_string(std::random_device{}()));
    require(fs::create_directory(directory));
    struct Cleanup { fs::path dir; ~Cleanup() { std::error_code ec; fs::remove_all(dir,ec); } } cleanup{directory};
    // Transfer must support real large maps, not just the old preview area.
    {
        const auto maps = directory / "large-map";
        Cleanup maps_cleanup{maps};
        fs::create_directories(maps / "BasicData");
        const auto source_db = asset(data, "BasicData/SysDatabase.dat", ".dat");
        fs::copy_file(source_db, maps / "BasicData" / "SysDatabase.dat");
        const auto names = map_paths(source_db);
        const auto source_map = asset(data, names.at(1), ".mps");
        const auto target_map = maps / fs::relative(source_map, data);
        fs::create_directories(target_map.parent_path());
        std::vector<uint8_t> bytes{0,0,0,0,0,0,0,0,0,0,'W','O','L','F','M',0,0x55,0,0,0,0x64,0,0,0,0x69};
        auto word = [&](uint32_t n) { for (int i = 0; i < 4; ++i) bytes.push_back(uint8_t(n >> (i * 8))); };
        word(1); bytes.push_back(0); // empty map name
        word(0); word(140); word(140); word(0);
        bytes.resize(bytes.size() + 140 * 140 * 3 * 4, 0);
        bytes.push_back(0x66);
        { std::ofstream out(target_map,std::ios::binary); out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size()); }
        const auto dest = transfer(maps, {-1, 139, 139, 1});
        require(dest.x == 139 && dest.y == 139 && dest.map.width == 140 && dest.map.height == 140);
        bool invalid_destination = false;
        try { transfer(maps, {-1, 140, 139, 1}); } catch (const std::runtime_error&) { invalid_destination = true; }
        require(invalid_destination);
        // Omitted tile maps must also honor the parser's decoded memory cap.
        bytes.resize(46); // header and four legacy map fields
        for (size_t i = 34; i < 42; ++i) bytes[i] = 0xff; // huge dimensions
        word(0xffffffffu);
        bytes.push_back(0x66);
        { std::ofstream out(target_map,std::ios::binary); out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size()); }
        bool invalid_dimensions = false;
        try { read_map(target_map); } catch (const std::runtime_error&) { invalid_dimensions = true; }
        require(invalid_dimensions);
    }
    {
        // Exercise the real transfer path with a synthetic legacy map. The
        // omitted tile marker must still obey the allocation budget.
        const auto root_map = directory / "transfer";
        require(fs::create_directory(root_map));
        Cleanup cleanup_map{root_map};
        const auto maps = root_map / "MapData";
        fs::create_directory(maps);
        fs::create_directory(root_map / "BasicData");
        fs::copy_file(data / "BasicData/SysDatabase.dat", root_map / "BasicData/SysDatabase.dat");
        const auto fixture = maps / fs::u8path(w.place.name).filename();
        auto write_map = [&](uint32_t width, uint32_t height) {
            std::ofstream out(fixture, std::ios::binary);
            const char header[25] = {0,0,0,0,0,0,0,0,0,0,'W','O','L','F','M',0,0,0,0,0,0x64,0,0,0,0x69};
            out.write(header, sizeof header);
            auto word = [&](uint32_t n) {
                for (int i = 0; i < 4; ++i) out.put(char(n >> (8*i)));
            };
            word(1); out.put(0); // empty map name
            word(0); word(width); word(height); word(0);
            word(0xffffffffu); out.put(0x66);
            require(out.good());
        };
        auto rejected = [&](int x, int y) {
            try { transfer(root_map, {-1,x,y,1}); }
            catch (const std::runtime_error&) { return true; }
            return false;
        };
        write_map(128, 96);
        const auto large = transfer(root_map, {-1,127,95,1});
        require(large.map.tiles.size() == 128 * 96 * 3 && large.map.tile(127,95,2) == 0);
        require(rejected(128,95) && rejected(127,96));
        write_map(1025, 1024);
        require(rejected(0,0));
    }
    {
        const auto assets = directory / "Assets";
        fs::create_directories(assets / "Sounds");
        const auto sample = assets / "Sounds" / "Bell.ogg";
        std::ofstream(sample).put('a');
        require(fs::equivalent(audio_asset(assets,"sounds\\BELL.ogg"),sample));
        auto asset_rejected = [&](const std::string& name) {
            try { audio_asset(assets,name); }
            catch (const std::runtime_error&) { return true; }
            return false;
        };
        require(asset_rejected("../Assets/Sounds/Bell.ogg") && asset_rejected("sounds/missing.ogg"));
        if (!fs::exists(assets / "Sounds" / "bell.ogg")) {
            std::ofstream(assets / "Sounds" / "bell.ogg").put('b');
            require(asset_rejected("sounds/BELL.ogg"));
            require(fs::equivalent(audio_asset(assets,"sounds/Bell.ogg"),sample));
        }
        fs::remove_all(assets);
    }
    auto session = [&] {
        World fresh(data, transfer(data,{-1,1,1,1}));
        fresh.save_dir = directory;
        fresh.place.map.events = {event};
        return fresh;
    };
    auto script = [](World& instance, std::vector<Command> commands) {
        instance.place.map.events.front().pages.front().commands = std::move(commands);
        instance.interact();
    };
    {
        auto invalid = session();
        script(invalid,{{174,0,{1}}});
        require(invalid.unsupported == 174);
        auto quit = session();
        script(quit,{{175,0},{999,0}});
        require(quit.quit_requested && !quit.unsupported && !quit.talking());
        auto ended = session();
        script(ended,{{174,0},{999,0}});
        require(!ended.unsupported && !ended.quit_requested && !ended.talking() &&
                ended.title_requested && !ended.can_walk());
        auto restarted = std::move(ended).restart_title();
        const auto& initial = restarted.continuation->place;
        require(initial.name == transfer(data,{-1,int(initial.x),int(initial.y),initial.map_id}).name);
        require(restarted.continuation->save_dir == directory &&
                !restarted.continuation->stopped() && !restarted.choices.empty());
        // In-memory slots used by replay must survive the reset, unlike live
        // variables and the command stack that requested the reset.
        auto replay = session();
        replay.save_dir.clear();
        script(replay,{{121,0,{count,42,0,0}},{220,0,{0,5}},
                       {121,0,{count,99,0,0}},{180,0,{2}},{174,0},{999,0}});
        require(!replay.stopped() && replay.waiting());
        replay.update(500);
        require(replay.title_requested && !replay.unsupported && replay.games_saved == 1);
        auto fresh = std::move(replay).restart_title();
        auto next = *fresh.continuation;
        require(!next.stopped() && next.games_saved == 1 && !next.games_loaded);
        next.dismiss();
        next.place.map.events = {event};
        next.player = {1,1};
        next.facing = Facing::down;
        script(next,{{101,0,{}, {R"(\v[0])"}},{220,0,{1,5}},{999,0}});
        require(next.message == "0");
        next.interact();
        require(next.games_loaded == 1 && next.place.map_id == 1 && !next.unsupported);
        next.place.map.events = {event};
        script(next,{{101,0,{}, {R"(\v[0])"}}});
        require(next.message == "42");
    }
    {
        auto save = session();
        script(save,{{151,0,{0xc88032,0}},{121,0,{count,42,0,0}},{122,0,{3000000,0},{"stored"}},
                     {220,0,{0,5}},{121,0,{count,7,0,0}},{222,0,{count,5,count+1,0}}});
        require(!save.unsupported && save.games_saved == 1);
    }
    {
        auto erased = session();
        script(erased,{{173,0,{-2,15}},{220,0,{0,6}}});
        require(!erased.unsupported && erased.games_saved == 1);
        auto restored = session();
        script(restored,{{220,0,{1,6}}});
        require(!restored.unsupported && restored.games_loaded == 1);
        require(restored.place.map.events.front().id == 0 &&
                !restored.active_page(restored.place.map.events.front()));
        auto revisit = session();
        script(revisit,{{173,0,{-2,0}},{130,0,{-1,1,1,2}},{130,0,{-1,1,1,1}},
                        {101,0,{},{"back"}}});
        require(!revisit.unsupported && revisit.message == "back" &&
                !revisit.erased(0) && revisit.active_page(revisit.place.map.events.front()));
    }
    {
        // Common-event self variables can be read and rewritten in another save slot.
        auto saved = session();
        script(saved,{{121,0,{15001210,42,0,0}},{122,0,{15001205,0},{"original"}},
                      {220,0,{0,9}}});
        require(!saved.unsupported && saved.games_saved == 1);
        auto edited = session();
        script(edited,{{221,0,{count,9,15001210,0}}, {221,0,{3000000,9,15001205,0}},
                       {101,0,{}, {R"(\v[0] \s[0])"}}});
        require(!edited.unsupported && edited.message == "42 original");
        auto patched = session();
        script(patched,{{121,0,{count,15001210,0,4}},{222,0,{0,9,count,1}},
                        {122,0,{3000001,0},{"patched"}},{222,0,{3000001,9,15001205,0}}});
        require(!patched.unsupported);
        auto reread = session();
        script(reread,{{221,0,{count,9,15001210,0}},{221,0,{3000000,9,15001205,0}},
                       {101,0,{}, {R"(\v[0] \s[0])"}}});
        require(!reread.unsupported && reread.message == "0 patched");
        auto cold = session();
        script(cold,{{220,0,{1,9}}});
        require(!cold.unsupported && cold.games_loaded == 1);
        cold.place.map.events = {event};
        script(cold,{{121,0,{count,15001210,0,0}},{122,0,{3000000,1,15001205}},
                     {101,0,{}, {R"(\v[0] \s[0])"}}});
        require(!cold.unsupported && cold.message == "0 patched");
    }
    auto loaded = session();
    script(loaded,{{122,0,{3000002,0},{"Save/SaveData05.sav"}},{220,0,{1,3000002}},{999,0}});
    require(!loaded.unsupported && loaded.games_loaded == 1 && !loaded.talking());
    require(loaded.effects.screen_tone() == std::array<int,3>{50,128,200});
    loaded.place.map.events = {event};
    script(loaded,{{101,0,{}, {R"(\v[0] \v[1] \s[0])"}}});
    require(loaded.message == "42 7 stored");
    auto invalid = session();
    script(invalid,{{122,0,{3000001,0},{"../outside"}},{220,0,{0,3000001}}});
    require(invalid.unsupported == 220 && !invalid.games_saved);
    auto missing = session();
    script(missing,{{220,0,{1,2}},{101,0,{},{"missing"}}});
    require(missing.message == "missing" && !missing.games_loaded);
    for (const auto& file : fs::directory_iterator(directory)) {
        require(file.path().extension() == ".wcs");
        std::ofstream(file.path(),std::ios::binary) << "bad";
    }
    auto corrupt = session();
    script(corrupt,{{220,0,{1,5}}});
    require(corrupt.unsupported == 220 && !corrupt.games_loaded);

    // A map transfer must resume both the common event and its caller.
    run({{130,0,{-1,15,21,1,16,9}}});
    require(w.unsupported == 130 && w.player == Point{1,1});
    w.db.common = {{0,"carry",0,0,0,{
        {121,0,{1600000,17,0,0}}, {130,0,{-1,15,21,1,16,0}},
        {121,0,{1600000,5,0,256}}
    }}};
    run({{210,0,{500000,0x1000000,count}}, {101,0,{}, {R"(\v[0])"}}});
    require(w.message == "22" && w.player == Point{15,21} && !w.unsupported);

    // CDB allocation on a genuine write, including variable row selectors,
    // is supported across engine versions. Ver3.19 removed automatic growth
    // from out-of-range reads, not writes.
    for (int version : {369, 0}) {
        World dbtest(data, transfer(data,{-1,1,1,1}));
        dbtest.config.version = version;
        dbtest.place.map.events = {event};
        require(dbtest.db.state.size() > 5);
        const size_t initial_rows = dbtest.db.state[5].numbers.size();
        const int oob_row = int(initial_rows) + 2;
        dbtest.place.map.events.front().pages.front().commands = {
            {121,0,{count,99,0,0}},
            {250,0,{5,oob_row,0,0x1000,count}},
            {101,0,{},{R"(\v[0])"}}
        };
        dbtest.interact();
        require(!dbtest.unsupported && dbtest.message == "0" &&
                dbtest.db.state[5].numbers.size() == initial_rows);
        dbtest.dismiss();
        dbtest.place.map.events.front().pages.front().commands = {
            {121,0,{count+1,oob_row,0,0}},
            {121,0,{count+2,7,0,0}},
            {250,0,{5,count+1,0,0,count+2}},
            {250,0,{5,oob_row,0,0x1000,count}},
            {101,0,{},{R"(\v[0])"}}
        };
        dbtest.interact();
        require(!dbtest.unsupported && dbtest.message == "7" &&
                dbtest.db.state[5].numbers.size() == size_t(oob_row)+1);
        require(dbtest.db.state[5].numbers[oob_row-1][0] == dbtest.db.state[5].defaults[0]);
        dbtest.dismiss();
        dbtest.place.map.events.front().pages.front().commands = {
            {250,0,{5,100000,0,0,7}}
        };
        dbtest.interact();
        require(dbtest.unsupported == 250 &&
                dbtest.db.state[5].numbers.size() == size_t(oob_row)+1);
        dbtest.dismiss();
        // Out-of-range CDB field writes are safe no-ops in official WOLF without growing the table.
        dbtest.place.map.events.front().pages.front().commands = {
            {250,0,{5,oob_row,999,0,7}}
        };
        dbtest.interact();
        require(!dbtest.unsupported &&
                dbtest.db.state[5].numbers.size() == size_t(oob_row)+1);
        dbtest.dismiss();
        dbtest.place.map.events.front().pages.front().commands = {
            {250,0,{5,oob_row,0,0x200,7}}
        };
        dbtest.interact();
        require(dbtest.unsupported == 250);
    }

    // String ops (122), string conditions (112), bitwise AND & string-to-int (121),
    // and sound preload (140).
    {
        World strw(data, transfer(data,{-1,1,1,1}));
        strw.place.map.events = {event};
        strw.place.map.events.front().pages.front().commands = {
            {122,0,{3000000,0},{"picturex=120\nname=hero\n"}},
            {122,0,{3000001,0x301,3000000}}, // CutFirstLine
            {112,0,{1,0x30000000 | 3000001},{"picturex="}},
            {401,0,{1}},
            {122,1,{3000001,0x900},{"picturex=",""}},
            {121,1,{count,3000001,0,0}}, // string-to-int
            {121,1,{count+1,count,0x58,0x5000}}, // BitAnd: 120 & 0x58 = 0x58 (88)
            {499,0,{}},
            {122,0,{3000002,0x301,3000000}},
            {112,0,{1,0x20000000 | 3000002},{"her"}}, // contains
            {401,0,{1}},
            {122,1,{3000002,0xb00},{"="}}, // CutAfter
            {499,0,{}},
            {122,0,{3000003,0x500},{"Data/NonExistent_File_999.ini"}}, // <NoFile>
            {140,0,{0x02000001,0,0,0,100,100,0},{"BGM/dummy.ogg"}}, // Preload
            {101,0,{},{R"(\v[0] \v[1] \s[2] \s[3])"}}
        };
        strw.interact();
        require(!strw.unsupported && strw.message == "120 88 hero <NoFile>");
        // Variable right operands follow all left operands and retain
        // their case index, including a placeholder for an earlier literal.
        strw.dismiss();
        strw.place.map.events.front().pages.front().commands = {
            {122,0,{3000000,0},{"north"}}, {122,0,{3000001,0},{"orth"}},
            {112,0,{18,3000000,0x21000000 | 3000000,3000000,3000001},{"south"}},
            {401,0,{1}}, {101,1,{},{"literal"}},
            {401,0,{2}}, {101,1,{},{"variable"}},
            {420,0}, {101,1,{},{"else"}}, {499,0}};
        strw.interact();
        require(!strw.unsupported && strw.message == "variable");
        strw.dismiss();
        strw.place.map.events.front().pages.front().commands = {
            {112,0,{1,0x01000000 | 3000000},{""}}, {499,0}};
        strw.interact();
        require(strw.unsupported == 112);
        strw.dismiss();
        strw.place.map.events.front().pages.front().commands = {{122,0,{3000003,0x500},{"../outside.ini"}}};
        strw.interact();
        require(strw.unsupported == 122);
    }

    // A mouse edge belongs to one logical frame. Reading it twice or
    // sampling a held button again must not consume or retrigger it.
    {
        Event button{7,"button",0,0,{Page{}}};
        auto& start = button.pages.front();
        start.trigger = 1;
        start.commands = {{102,0,{1},{"start"}}, {401,0,{2}},
            {150,1,{0x1030,40,0,100,60,1,255,100,80,50,0},{"<SQUARE>"}}};
        for (int i = 0; i < 5; ++i) {
            start.commands.insert(start.commands.end(), {
                {180,1,{1}}, {124,1,{count,0x4000,40,8}}, {124,1,{count+1,0x3000,7}},
                {124,1,{count+2,0x3000,7}}, {124,1,{count+3,0x4000,41,8}},
                {121,1,{count+4,9000071,0,0}}, {121,1,{count+5,9000072,0,0}}});
        }
        start.commands.push_back({180,1,{10}});
        start.commands.push_back({499,0});
        auto cursor = World::choose_title(World::title_event(button,system),0);
        cursor.config.width = 320;
        cursor.config.height = 240;
        int tick = 0;
        auto poll = [&](int x, int y, int buttons, int hit, int click) {
            cursor.set_pointer(x,y,buttons);
            cursor.advance_title(++tick);
            require(!cursor.unsupported && cursor.uses_pointer());
            require(cursor.global_number(0) == hit && cursor.global_number(3) == 0);
            require(cursor.global_number(1) == click && cursor.global_number(2) == click);
            require(cursor.global_number(4) == x && cursor.global_number(5) == y);
        };
        require(!cursor.uses_pointer());
        poll(75,65,1,1,2);
        poll(124,94,1,1,1);
        poll(125,94,0,0,0);
        poll(124,95,1,0,2);
        poll(-1,-1,0,0,0);
        cursor.advance_title(tick+2);
        require(!cursor.uses_pointer());
    }

    // A mouse device wait must not consume unrelated keyboard or right-button input.
    // Poll returns the held button and the general pointer coordinates.
    {
        Event mouse_input{7,"mouse",0,0,{Page{}}};
        auto& start = mouse_input.pages.front();
        start.trigger = 1;
        start.commands = {
            {102,0,{1},{"start"}}, {401,0,{2}},
            {180,1,{1}},
            {124,1,{count,0x3000,20}}, {124,1,{count+1,0x3000,21}},
            {123,1,{count+2,0x320}}, {123,1,{count+3,0x390}},
            {121,1,{count+4,42,0,0}}, {180,1,{10}}, {499,0}};
        auto cursor = World::choose_title(World::title_event(mouse_input,system),0);
        cursor.config.width = 320;
        cursor.config.height = 240;
        cursor.set_pointer(87,63,2);
        cursor.advance_title(1);
        require(!cursor.unsupported && cursor.awaiting_key());
        require(cursor.global_number(0) == 87 && cursor.global_number(1) == 63);
        require(cursor.global_number(2) == 21);
        cursor.press(10);
        cursor.advance_title(2);
        require(!cursor.unsupported && cursor.awaiting_key() && cursor.global_number(4) == 0);
        cursor.set_pointer(87,63,0);
        cursor.advance_title(3);
        require(cursor.awaiting_key());
        cursor.set_pointer(87,63,1);
        cursor.advance_title(4);
        require(!cursor.unsupported && !cursor.awaiting_key());
        require(cursor.global_number(3) == 20 && cursor.global_number(4) == 42);
    }
    // The map-coordinate bit may survive a Move Picture command; the picture's
    // existing coordinate mode is retained, but its relative translation still applies.
    {
        auto legacy_move = World::title_event(show,system,{{50,"move",0,0,-1,{
            {150,0,{0x02001000,20,0,1,1,1,255,30,60,100,0},{"sheet.png"}},
            {150,0,{0x02011001,20,0,0,0,-1000000,255,8,9,100,-1000000,0,33554432,0,0,100,100,100}}
        }}});
        auto move = World::choose_title(legacy_move,1);
        require(!move.unsupported && move.layers().back().x == 38 && move.layers().back().y == 69);
    }
    // Separate X/Y zoom, SamePrintType (blend 15), SameValue (-1000000), and 124 PictureInfo.
    {
        auto zoom_title = read_title(data);
        auto zoom_vm = World::choose_title(zoom_title, 0);
        zoom_vm.dismiss();
        zoom_vm.player = {1, 1};
        zoom_vm.facing = Facing::down;
        zoom_vm.place.map.events = {event};
        zoom_vm.place.map.events.front().pages.front().commands = {
            {122,0,{3000000,0},{"SystemFile/WindowBase.png"}},
            {150,0,{0x00304f10,77,0,1,1,-1000000,255,10,20,0,-1000000,3000000,0x1000000,0,0,0,0,0,0}},
            {124,0,{count,0x4000,77,2}},     // width
            {124,0,{count+1,0x4000,77,3}},   // height
            {124,0,{count+2,0x4000,77,9}},   // in_use
            {150,0,{0x00300f01,77,0,0,0,-1000000,255,30,40,150,-1000000,0,0x1000000,0,0,0,0,0,200}},
            {124,0,{count+3,0x4000,77,11}},  // zoom_x
            {124,0,{count+4,0x4000,77,12}},  // zoom_y
            {101,0,{},{R"(\v[0] \v[1] \v[2] \v[3] \v[4])"}}
        };
        zoom_vm.interact();
        require(!zoom_vm.unsupported && zoom_vm.message.ends_with(" 1 150 200"));
        const auto iw = std::stoi(zoom_vm.message.substr(0, zoom_vm.message.find(' ')));
        require(iw > 0);
    }

    // 130 precise half-tile transfer, same-map transfer, dynamic Sys13, and 211 reservation.
    {
        World tr(data, transfer(data,{-1,1,1,1}));
        tr.place.map.events = {event};
        tr.place.map.events.front().pages.front().commands = {
            {130,0,{-1,5,7,-1,33}} // same map, precise half-tile (5, 7) -> tile (2,3) rem (1,1)
        };
        tr.interact();
        require(!tr.unsupported && tr.player == Point{2,3} && tr.player_half() == Point{5,7});

        // The lower edge of an event is its anchor. A tall trigger can
        // overlap the player half a tile above it, even facing away.
        Event platform{8,"platform",2,4,{Page{}}};
        auto& trigger = platform.pages.front();
        trigger.commands = {{101,0,{},{"platform"}}};
        tr.place.map.events = {platform};
        tr.facing = Facing::up;
        tr.interact();
        require(tr.message.empty());
        tr.place.map.events[0].pages[0].route.settings[4] = 32;
        tr.interact();
        require(tr.message.empty()); // half a tile off the horizontal axis
        tr.place.map.events[0].pages[0].range_x = 1;
        tr.interact();
        require(tr.message == "platform");

        World res(data, transfer(data,{-1,1,1,1}));
        res.db.common = {
            {0,"caller",0,0,-1,{
                {121,0,{count,9000013,0,0}},    // Sys13 = 0 while parallel runs on idle map
                {123,0,{count+1,0x20}},         // poll Cancel (11)
                {111,0,{1,count+1,11,2}},
                {401,0,{1}},
                {211,1,{600101,0}},             // relative: 0 + 1 = common 1
                {499,0,{}}
            }, 3, 2000000, 0},
            {1,"menu",0,0,-1,{
                {121,0,{count+2,9000013,0,0}},  // Sys13 = 1 while foreground runs
                {101,0,{},{R"(\v[0] \v[1] \v[2])"}}
            }, 0, 2000000, 0}
        };
        res.attach_clock(0);
        // Simulate continuous mode via choose_title on a fresh instance with same common events.
        auto res_title = read_title(data);
        // A parallel page owns its local operands until it yields. Player
        // transfers must resume only after the borrowed stack is restored.
        for (const int target : {-1, 1100000}) {
            auto jump = World::choose_title(res_title, 0);
            jump.dismiss();
            jump.db.common.clear();
            jump.place = transfer(data, {-1, 1, 1, 1});
            Event sender{777, "sender", 2, 2, {Page{}}};
            sender.pages.front().trigger = 2;
            sender.pages.front().commands = {
                {121,0,{1100000,-1,0,0}}, {121,0,{1100001,3,0,0}},
                {130,0,{target,1100001,2,1,0}}, {121,0,{2000042,1,0,0}}};
            jump.place.map.events = {sender};
            jump.advance_title(1);
            require(!jump.unsupported && jump.parallel_issues.empty());
            require(jump.player == Point{3,2} && jump.global_number(42) == 0);
        }
        // A parallel map page can be promoted to foreground for dialogue. On
        // transfer away, its map-owned continuation must still be discarded.
        {
            auto promoted = World::choose_title(res_title,0);
            promoted.dismiss();
            promoted.db.common.clear();
            promoted.place = transfer(data,{-1,1,1,1});
            Event sender{779,"promoted",2,2,{Page{}}};
            sender.pages.front().trigger = 2;
            sender.pages.front().commands = {{101,0,{},{"parallel dialogue"}},
                {130,0,{-1,3,2,2,0}}, {121,0,{2000042,1,0,0}}};
            promoted.place.map.events = {sender};
            promoted.advance_title(1);
            require(promoted.message == "parallel dialogue");
            promoted.interact();
            require(!promoted.unsupported && promoted.parallel_issues.empty());
            require(promoted.place.map_id == 2 && promoted.player == Point{3,2});
            require(promoted.global_number(42) == 0);

            auto same_map = World::choose_title(res_title,0);
            same_map.dismiss();
            same_map.db.common.clear();
            same_map.place = transfer(data,{-1,1,1,1});
            sender.pages.front().commands[1].args = {-1,3,2,-1,0};
            same_map.place.map.events = {sender};
            same_map.advance_title(1);
            require(same_map.message == "parallel dialogue");
            same_map.interact();
            require(!same_map.unsupported && same_map.parallel_issues.empty());
            require(same_map.place.map_id == 1 && same_map.player == Point{3,2});
            require(same_map.global_number(42) == 1);
        }
        // Repositioning within the same map must keep a parallel page's
        // continuation so its post-transfer self-switch is not lost.
        {
            auto reposition = World::choose_title(res_title, 0);
            reposition.dismiss();
            reposition.db.common.clear();
            reposition.place = transfer(data, {-1, 1, 1, 1});
            Event sender{778, "reposition", 2, 2, {Page{}}};
            sender.pages.front().trigger = 2;
            sender.pages.front().commands = {
                {130,0,{-1,3,2,-1,0}}, {180,0,{2}},
                {121,0,{2000042,1,0,0}}, {121,0,{1100000,1,0,0}}};
            reposition.place.map.events = {sender};
            reposition.advance_title(1);
            require(!reposition.unsupported && reposition.player == Point{3,2});
            // The fixture substitutes its in-memory event after map reload.
            reposition.place.map.events = {sender};
            reposition.advance_title(5);
            require(!reposition.unsupported && reposition.global_number(42) == 1);
        }
        auto vm2 = World::choose_title(res_title, 0);
        vm2.dismiss();
        vm2.db.common = res.db.common;
        vm2.feed_key(11);
        vm2.advance_title(2);
        require(!vm2.unsupported && vm2.message == "0 11 1");
        // A directional input moves the player and is also visible to a
        // parallel four-way poll once, just like a queued cancel.
        auto walking = World::choose_title(res_title,0);
        int walk_frame = 0;
        while (walk_frame < 1800 && walking.talking()) {
            walking.advance_title(walk_frame += 30);
            if (!walking.message.empty()) walking.interact();
        }
        walking.db.common = {
            {0,"direction",0,0,-1,{
                {123,0,{count+1,1}},
                {111,0,{1,count+1,4,2}}, {401,0,{1}},
                {211,1,{600101,0}}, {499,0,{}}
            },3,count,0},
            {1,"report",0,0,-1,{{101,0,{},{R"(\v[1])"}}},0,count,0}
        };
        require(walking.step(Facing::left));
        walking.advance_title(walk_frame+1);
        require(!walking.unsupported && walking.message == "4");
        walking.interact();
        walking.advance_title(walk_frame+12);
        require(walking.message.empty());
        // If a parallel event responds to the current directional key by
        // ordering a forced player stride, that stride owns movement for
        // the tick rather than applying a second, opposing voluntary stride.
        auto reverse = walking;
        reverse.db.common.clear();
        reverse.place.map.width = 10;
        reverse.place.map.height = 10;
        reverse.place.map.layers = 1;
        reverse.place.map.tiles.assign(100,0);
        std::fill(reverse.set.flags.begin(), reverse.set.flags.end(), 0);
        reverse.player = {5,5};
        Event reverse_control{77,"reverse direction",0,0,{Page{}}};
        reverse_control.pages.front().trigger = 2;
        reverse_control.pages.front().commands = {
            {123,0,{1100000,1}},
            {111,0,{1,1100000,8,2}},{401,0,{1}},
            {201,1,{-2},{},Route{{3,3,3,0,3,2},{{0,{}}}}},
            {499,0,{}}
        };
        reverse.place.map.events = {reverse_control};
        const auto reverse_start = reverse.player_half();
        const auto reversed_move = reverse.step(Facing::up);
        reverse.advance_title(walk_frame+32);
        require(!reverse.unsupported && reverse.parallel_issues.empty() &&
                reversed_move && reverse.player_half().x == reverse_start.x && reverse.player_half().y == reverse_start.y+1);
        // Without a forced stride, a direction poll must not intercept
        // normal input. This includes direction-driven menus and animation.
        auto ordinary = reverse;
        ordinary.place.map.events.clear();
        ordinary.db.common.clear();
        ordinary.player = {5,5};
        const auto ordinary_start = ordinary.player_half();
        require(ordinary.step(Facing::up));
        ordinary.advance_title(walk_frame+64);
        require(ordinary.player_half().x == ordinary_start.x && ordinary.player_half().y < ordinary_start.y);
        auto buttons = walking;
        buttons.place.map.events.clear();
        buttons.db.common = {
            {66,"buttons",0,0,-1,{{123,0,{count,0x50}}, {111,0,{1,count,0,5}},
                {401,0,{1}}, {211,1,{500067,0}}, {499,0,{}}},3,count,0},
            {67,"show",0,0,-1,{{101,0,{},{R"(\v[0])"}}},0,count,0}};
        buttons.interact();
        buttons.advance_title(walk_frame+13);
        require(buttons.message == "10");
        buttons.interact();
        buttons.advance_title(walk_frame+14);
        require(buttons.message.empty()); // closing dialogue must not re-trigger
        buttons.feed_key(12);
        buttons.advance_title(walk_frame+15);
        require(buttons.message == "12");
        // A timed foreground wait does not consume the parallel confirm pulse.
        auto timed = walking;
        Event delay{75,"delay",uint32_t(timed.player.x),uint32_t(timed.player.y),{Page{}}};
        delay.pages.front().commands = {{180,0,{30}}, {101,0,{},{"finished"}}};
        timed.place.map.events = {delay};
        timed.db.common = {{68,"listener",0,0,-1,{
            {123,0,{1600000,0x90}}, {121,0,{2000042,1,0,256}}},3,count,0}};
        timed.interact();
        timed.advance_title(walk_frame+15);
        require(timed.waiting() && timed.global_number(42) == 0);
        timed.interact();
        timed.advance_title(walk_frame+18);
        require(timed.waiting() && timed.global_number(42) == 1);
        timed.advance_title(walk_frame+45);
        require(timed.message == "finished" && timed.global_number(42) == 1);
        auto waiter = walking;
        waiter.db.common = {{68,"wait",0,0,-1,{
            {123,0,{1600000,0x90}}, {121,0,{count,1600000,0,0}}, {180,0,{60}}},3,count,0}};
        Event report{72,"report",2,2,{Page{}}};
        auto& activated = report.pages.front();
        activated.trigger = 1;
        activated.conditions[0] = 0x21;
        activated.variables[0] = count;
        activated.thresholds[0] = 10;
        activated.commands = {{101,0,{},{R"(\v[0])"}}};
        waiter.place.map.events = {report};
        waiter.advance_title(walk_frame+14);
        waiter.feed_key(12);
        waiter.advance_title(walk_frame+15);
        require(waiter.message.empty());
        waiter.feed_key(10);
        waiter.advance_title(walk_frame+16);
        require(waiter.message == "10" && waiter.parallel_issues.empty());
        // A map parallel page may wait on an explicit keyboard code while
        // movement remains available, and receives the raw code (not 11).
        auto raw_waiter = walking;
        raw_waiter.db.common.clear();
        Event raw{73,"raw wait",2,2,{Page{}}};
        raw.pages.front().trigger = 2;
        raw.pages.front().commands = {
            {123,0,{1100004,0x1181,145}},
            {121,0,{2000042,1100004,0,0}},
            {180,0,{60}}};
        raw_waiter.place.map.events = {raw};
        raw_waiter.advance_title(walk_frame+14);
        require(raw_waiter.parallel_issues.empty() && raw_waiter.global_number(42) == 0);
        raw_waiter.feed_key(10);
        raw_waiter.advance_title(walk_frame+15);
        require(raw_waiter.global_number(42) == 0);
        raw_waiter.feed_key(11);
        raw_waiter.advance_title(walk_frame+16);
        require(raw_waiter.parallel_issues.empty() && raw_waiter.global_number(42) == 145);
        // A key-wait parallel task may promote a choice at the exact
        // current frame. Automatic-page checks must not discard it.
        auto key_choice = walking;
        key_choice.place.map.events.clear();
        key_choice.db.common = {{68,"key choice",0,0,-1,{
            {123,0,{1600000,192}}, {102,0,{2},{"return","take"}},
            {401,0,{2}}, {121,1,{2000071,1,0,0}},
            {401,0,{3}}, {121,1,{2000071,2,0,0}},
            {499,0,{}}, {180,0,{60}}},3,count,0}};
        key_choice.advance_title(walk_frame+14);
        key_choice.feed_key(12);
        key_choice.advance_title(walk_frame+14);
        require(!key_choice.unsupported && key_choice.parallel_issues.empty() &&
                key_choice.options.size() == 2 && key_choice.global_number(71) == 0);
        key_choice.selection = 1;
        key_choice.interact();
        require(key_choice.global_number(71) == 2);
        auto changed = walking;
        activated.variables[0] = 1100000;
        activated.thresholds[0] = 1;
        activated.commands = {{101,0,{},{"activated"}}};
        changed.place.map.events = {report};
        changed.db.common = {{69,"switch",0,0,-1,{
            {180,0,{2}}, {201,0,{72},{},Route{{},{{28,{1100000,1}}}}},
            {180,0,{60}}},3,count,0}};
        changed.advance_title(walk_frame+16);
        require(changed.message == "activated" && changed.parallel_issues.empty());
        // A parallel common event calls a map page that suspends. The
        // foreground keeps its owner. The child must retain its own self.
        auto suspended = walking;
        const auto foreground = suspended.current_event();
        suspended.place.map.events = {Event{718,"callee",1,1,{Page{}}}};
        suspended.place.map.events[0].pages[0].commands = {
            {121,0,{1100001,3,0,0}}, {180,0,{2}},
            {130,0,{-2,1100001,2,0}}, {999,0,{}}};
        suspended.db.common = {{65,"caller",0,0,-1,{{210,0,{718,0}}},3,count,0}};
        suspended.advance_title(walk_frame+13);
        require(suspended.current_event() == foreground && suspended.parallel_issues.empty());
        suspended.advance_title(walk_frame+16);
        require(suspended.current_event() == foreground && suspended.place.map.events[0].x == 3 &&
                suspended.parallel_issues.size() == 1 && suspended.parallel_issues.front().common_id == 718 &&
                suspended.parallel_issues.front().opcode == 999);
        // Saving from a parallel event must leave the foreground dialogue
        // intact. A parallel load would replace the running task itself.
        auto background = vm2;
        background.db.common = {{77,"autosave",0,0,-1,{
            {220,0,{0,7}},{180,0,{2}},{220,0,{1,7}}
        },3,2000000,0}};
        background.advance_title(4);
        require(background.games_saved == 1 && background.parallel_issues.empty() &&
                background.message == "0 11 1");
        background.advance_title(6);
        require(background.parallel_issues.size() == 1 && !background.games_loaded &&
                background.parallel_issues.front().opcode == 220 &&
                background.parallel_issues.front().args == Args{1,7} &&
                background.message == "0 11 1");
    }

    // 0x6000 RNG between [a, b] inclusive and procedural window syntax.
    {
        World rngw(data, transfer(data,{-1,1,1,1}));
        rngw.place.map.events = {event};
        rngw.place.map.events.front().pages.front().commands = {
            {121,0,{count,-10,10,0x6000}},
            {101,0,{},{R"(\v[0])"}}
        };
        rngw.interact();
        require(!rngw.unsupported);
        const int rolled = std::stoi(rngw.message);
        require(rolled >= -10 && rolled <= 10);
        require(parse_procedural_window("<SQUARE>FRAME").kind == ProceduralWindow::Kind::frame);
        require(parse_procedural_window("<GRADY-779-000>").kind == ProceduralWindow::Kind::grad_y);
        require(parse_procedural_window("<UNKNOWN>").kind == ProceduralWindow::Kind::none);
        // Picture 150 RGB color 0..200 (e.g. bright gauge 110, 7, 45) and MIDI 140 cue.
        auto gauge_title = read_title(data);
        auto gauge = World::choose_title(gauge_title, 0);
        gauge.dismiss();
        gauge.place.map.events = {event};
        gauge.place.map.events.front().pages.front().commands = {
            {150,0,{0x300030,5,0,40,8,1,255,10,10,80,0,0,0x2000000,0,0,110,7,45,100},{"<SQUARE>"}},
            {140,0,{0x2000000,10,0,0,100,100,0},{"BGM/Battle01_Juno.mid"}}
        };
        gauge.player = {1,1};
        gauge.facing = Facing::down;
        gauge.interact();
        require(!gauge.unsupported && !gauge.layers().empty() &&
                gauge.layers().back().tone == std::array<int,3>{110,7,45} &&
                !gauge.sounds.empty() && gauge.sounds.back().file == "BGM/Battle01_Juno.mid");
        script(gauge,{{140,0,{0x2000000,0,0,0,80,100,0},{"BGM/Theme.MID"}},
                      {140,0,{0x2000000,0,0,0,100,100,-2},{"BGM/OneShot.MID"}}});
        require(!gauge.unsupported && gauge.sounds.size() >= 2 &&
                gauge.sounds[gauge.sounds.size() - 2].file == "BGM/Theme.MID" &&
                gauge.sounds[gauge.sounds.size() - 2].loop &&
                gauge.sounds.back().file == "BGM/OneShot.MID" &&
                !gauge.sounds.back().loop);
        require(audio_extension("BGM/test.Mp3") == ".mp3" &&
                audio_extension("SE/test.OGG") == ".ogg" &&
                audio_extension("bad.mid.bak").empty());
        auto custom_loop = session();
        script(custom_loop,{{140,0,{0x2000000,30,0,0,100,100,100},{"BGM/Custom.ogg"}},
                            {140,0,{0x2000010,0,0,0,80,120,1250},{"BGS/Custom.wav"}}});
        require(!custom_loop.unsupported && custom_loop.sounds.size() >= 2);
        const auto& bgm_loop = custom_loop.sounds[custom_loop.sounds.size() - 2];
        const auto& bgs_loop = custom_loop.sounds.back();
        require(bgm_loop.channel == SoundChannel::music && bgm_loop.loop &&
                bgm_loop.loop_start_ms == 100 && bgm_loop.fade == 30);
        require(bgs_loop.channel == SoundChannel::ambience && bgs_loop.loop &&
                bgs_loop.loop_start_ms == 1250 && bgs_loop.pitch == 120);
        auto midi_key = session();
        script(midi_key,{{140,0,{0x2000000,0,0,0,80,100,500},{"BGM/Custom.mid"}}});
        require(midi_key.unsupported == 140);
        auto invalid_loop = session();
        script(invalid_loop,{{140,0,{0x2000000,0,0,0,80,100,36000001},{"BGM/Custom.mp3"}}});
        require(invalid_loop.unsupported == 140);
        script(gauge,{{150,0,{48,5,0,0,8,1,255,10,10,100,0},{"<GRADX-399-119>"}}});
        require(!gauge.unsupported && gauge.layers().back().empty_shape() &&
                gauge.layers().back().window_height == 8);
        script(gauge,{{150,0,{48,5,0,24,8,1,255,10,10,100,0},{"<GRADX-399-119>"}}});
        require(!gauge.unsupported && !gauge.layers().back().empty_shape() &&
                gauge.layers().back().window_width == 24);
        // <LINE> (0 height), action=3 with leftover relative flag, RoundMillion chained
        // multiply, and cross-branch nested-indent 213 -> 212 label jump.
        require(parse_procedural_window("<LINE>").kind == ProceduralWindow::Kind::line);
        require(parse_procedural_window("<CIRCLE>FRAME").kind == ProceduralWindow::Kind::circle_frame);
        gauge.place.map.events.front().pages.front().commands = {
            {150,0,{0x10f03,5}},
            {150,0,{0x130,6,0,80,0,1,255,10,20,100,0},{"<LINE>"}},
            {121,0,{count,999999,0,0}},
            {121,0,{count,20001,-1,0x1301}}, // 999999 * 20002 -> clamps to 999999 without overflow
            {111,0,{1,count,999999,2}},
            {401,0,{1}},
            {213,1,{},{"inside_branch"}},
            {499,0,{}},
            {111,0,{1,count,0,2}},
            {401,0,{1}},
            {212,1,{},{"inside_branch"}},
            {101,1,{},{R"(\v[0])"}},
            {499,0,{}}
        };
        gauge.interact();
        require(!gauge.unsupported && gauge.message == "999999");
        gauge.dismiss();
        // String common return (result in 5..9), relative picture move (dx, dy),
        // and Show with relative/unchanged (-1000000) updating text in place, plus zero divisor -> 1.
        gauge.db.common.push_back({999,"str_ret",0,0,5,{
            {122,0,{1600005,0},{"hello_ret"}}
        }});
        gauge.place.map.events.front().pages.front().commands = {
            {121,0,{count,42,0,0}},
            {121,0,{count,0,0,0x400}}, // 42 / 0 -> 42 / 1 = 42 in Game.exe
            {300,0,{0,0x1000000,3000001},{"str_ret"}},
            {150,0,{0x20,7,0,1,1,1,200,50,60,100,0},{"before"}},
            {150,0,{0x410f01,7,0,0,0,-1000000,-1000000,-20,10,-1000000,-1000000,0,16777216}},
            {150,0,{0x411f20,7,0,1,1,1,-1000000,0,0,-1000000,-1000000,0,16777216},{"after"}},
            {101,0,{},{R"(\s[1] \v[0])"}}
        };
        gauge.interact();
        require(!gauge.unsupported && gauge.message == "hello_ret 42");
        const auto& pic7 = gauge.layers().back();
        require(pic7.id == 7 && pic7.x == 30 && pic7.y == 70 && pic7.opacity == 200 && pic7.text == "after");
        gauge.dismiss();
        // Choice 102 Cancel modes: 0x02 explicit 421, 0x32 Choice-2, 0x12 cannot cancel.
        gauge.place.map.events.front().pages.front().commands = {
            {102,0,{0x02},{"a","b"}},
            {401,0,{2}}, {101,1,{},{"A"}},
            {401,0,{3}}, {101,1,{},{"B"}},
            {421,0,{}},  {101,1,{},{"CANCELED"}},
            {499,0,{}}
        };
        gauge.interact();
        require(gauge.options.size() == 2);
        gauge.cancel_choice();
        require(!gauge.unsupported && gauge.message == "CANCELED");
        gauge.dismiss();
        gauge.place.map.events.front().pages.front().commands = {
            {102,0,{0x32},{"a","b"}},
            {401,0,{2}}, {101,1,{},{"A"}},
            {401,0,{3}}, {101,1,{},{"B"}},
            {499,0,{}}
        };
        gauge.interact();
        gauge.cancel_choice();
        require(!gauge.unsupported && gauge.message == "B");
        gauge.dismiss();
        // Indirect 210 target from variable, keyboard device 123 poll (0x1100), and <TRI-RIGHT>.
        require(parse_procedural_window("<TRI-RIGHT>").kind == ProceduralWindow::Kind::tri_right);
        gauge.place.map.events.front().pages.front().commands = {
            {121,0,{count,500999,0,0}},
            {210,0,{count,0x1000000,3000002}},
            {123,0,{count+1,0x1100,129}},
            {101,0,{},{R"(\s[2] \v[1])"}}
        };
        gauge.interact();
        require(!gauge.unsupported && gauge.message == "hello_ret 0");
        // Specific keyboard polling and waiting: basic Confirm and
        // a different physical key cannot satisfy the requested key.
        gauge.dismiss();
        gauge.place.map.events.front().pages.front().commands = {
            {123,0,{count,0x1101,135}},
            {123,0,{count+1,0x1181,136}},
            {101,0,{}, {R"(\v[0] \v[1])"}}
        };
        gauge.set_keyboard_key(135, true);
        gauge.interact();
        require(!gauge.unsupported && gauge.awaiting_key());
        require(!gauge.key_wait_accepts(10) && !gauge.key_wait_accepts(135));
        gauge.press(10);
        require(gauge.awaiting_key());
        gauge.set_keyboard_key(135, false);
        gauge.set_keyboard_key(136, true);
        require(!gauge.awaiting_key() && gauge.message == "135 136");
        gauge.set_keyboard_key(136, false);
        // Device permission is independent of the basic key mask. A single
        // keyboard code can be blocked, then restored by allowing all devices.
        gauge.dismiss();
        gauge.set_keyboard_key(135,true);
        gauge.set_keyboard_key(136,true);
        gauge.place.map.events.front().pages.front().commands = {
            {126,0,{0x10000100,135}},
            {123,0,{count,0x1101,135}},
            {123,0,{count+1,0x1101,136}},
            {126,0,{0x10000103}},
            {123,0,{count+2,0x1101,136}},
            {126,0,{0x10000003}},
            {123,0,{count+3,0x1101,135}},
            {101,0,{}, {R"(\v[0] \v[1] \v[2] \v[3])"}}
        };
        gauge.interact();
        require(!gauge.unsupported && gauge.message == "0 136 0 135");
        // Keyboard selector -1 covers every physical key. It does not alter
        // the basic action mask, and a single key may be re-enabled first.
        gauge.dismiss();
        gauge.place.map.events.front().pages.front().commands = {
            {126,0,{0x10000100,-1}},
            {123,0,{count,0x1101,135}},
            {126,0,{0x10000000,136}},
            {123,0,{count+1,0x1101,136}},
            {123,0,{count+2,0x1101,135}},
            {126,0,{0x10000000,-1}},
            {123,0,{count+3,0x1101,135}},
            {101,0,{}, {R"(\v[0] \v[1] \v[2] \v[3])"}}
        };
        gauge.interact();
        require(!gauge.unsupported && gauge.message == "0 136 0 135");
        gauge.set_keyboard_key(135,false);
        gauge.set_keyboard_key(136,false);
        // Returning call to a callee with result == -1 ignores writeback (Game.exe semantics).
        // Also verify ranged 121 skips string slots (1600005..1600009) and 250 col=-3 row name query.
        gauge.dismiss();
        gauge.db.common.push_back({998,"no_ret",0,0,-1,{
            {122,0,{1600005,0},{"keep_me"}},
            {121,0,{1600001,0,0,0x10000,10}},
            {122,0,{3000003,1,1600005}}
        }});
        gauge.place.map.events.front().pages.front().commands = {
            {121,0,{count,123,0,0}},
            {300,0,{0,0x1000000,count},{"no_ret"}},
            {250,0,{0,0,-3,0x1200,3000004}},
            {101,0,{},{R"(\v[0] \s[3])"}}
        };
        gauge.interact();
        require(!gauge.unsupported && gauge.message == "123 keep_me");

        // End-to-end WolfSample real Menu Save -> cold restart -> Title Continue Load
        // in an isolated temp save directory (no quest-debug shortcut).
        {
            const auto tmp_saves = fs::temp_directory_path() / "wolf-vm-test-cold-save";
            std::error_code ec;
            fs::remove_all(tmp_saves, ec);
            auto t1 = read_title(data, tmp_saves);
            auto s1 = World::choose_title(t1, 0);
            int f1 = 0;
            for (int i = 0; i < 60 && s1.talking(); ++i) {
                f1 += 30;
                s1.advance_title(f1);
                if (!s1.message.empty()) s1.interact();
            }
            require(!s1.unsupported && s1.on_map() && !s1.talking());
            require(s1.step(Facing::left));
            f1 += 30;
            s1.advance_title(f1);
            const Point saved_pos = s1.player;
            require(saved_pos == Point{14, 21});
            // Open real in-game menu (X=11), move down 5 times to Save (Common 131), confirm & save slot 1.
            s1.feed_key(11);
            f1 += 30;
            s1.advance_title(f1);
            require(!s1.unsupported && s1.awaiting_key());
            for (int k = 0; k < 5; ++k) { s1.press(2); f1 += 15; s1.advance_title(f1); }
            for (int k = 0; k < 4; ++k) { s1.press(10); f1 += 30; s1.advance_title(f1); }
            require(!s1.unsupported && s1.games_saved >= 1);
            // Cold restart from disk with fresh Title + World, choose Title Continue (index 1).
            auto t2 = read_title(data, tmp_saves);
            auto s2 = World::choose_title(t2, 1);
            int f2 = 60;
            s2.advance_title(f2);
            for (int k = 0; k < 8 && s2.games_loaded == 0; ++k) {
                if (s2.awaiting_key()) s2.press(10);
                f2 += 60;
                s2.advance_title(f2);
            }
            require(!s2.unsupported && s2.games_loaded == 1 &&
                    s2.place.map_id == 1 && s2.player == saved_pos);
            fs::remove_all(tmp_saves, ec);
        }
        // Opcode 111 literal RHS flag (0x10), opcode 123 mouse/pad polls,
        // opcode 290 WOLF 3.x picture effects, and opcode 251 CSV import.
        {
            const fs::path tmp_csv_dir = fs::temp_directory_path() / "wolf_csv_test_251";
            std::error_code ec;
            fs::remove_all(tmp_csv_dir, ec);
            fs::create_directories(tmp_csv_dir / "BasicData");
            {
                std::ofstream f(tmp_csv_dir / "test_dialog.csv", std::ios::binary);
                f << "\xef\xbb\xbfText,Speaker\r\n"
                  << "\"Line1\nLine2\",4\r\n"
                  << "Hello,7\r\n";
            }
            gauge.dismiss();
            const fs::path orig_data = gauge.data;
            gauge.data = tmp_csv_dir;
            Table ut;
            ut.fields = {2000, 1000};
            gauge.db.user.push_back(ut);
            const int uid = int(gauge.db.user.size() - 1);
            gauge.place.map.events.front().pages.front().commands = {
                {121, 0, {2000000, 999, 0, 0}, {}},
                {121, 0, {2000010, 2000000, 0, 4}, {}},
                {111, 0, {1, 2000010, 2000000, 0x12}, {}},
                {401, 0, {1}, {}},
                {121, 1, {2000011, 42, 0, 0}, {}},
                {499, 0, {}, {}},
                {123, 0, {2000012, 0x200}, {}},
                {123, 0, {2000013, 0x300}, {}},
                {290, 0, {0xc0, 0, 1, 1}, {}},
                {251, 0, {uid, 0, 0, 0x200, 2000014}, {"Data/test_dialog.csv"}},
                {101, 0, {}, {R"(\v[11] \v[12] \v[13] \v[14])"}}
            };
            gauge.interact();
            require(!gauge.unsupported && gauge.message == "42 0 0 1");
            require(gauge.db.user[uid].strings.size() == 2);
            require(gauge.db.user[uid].strings[0][0] == "Line1\nLine2");
            // Real-intermediate opcode 121 (bit 1), empty-filename 270, and map 160/161/162.
            gauge.dismiss();
            gauge.hero = "Chara/Hero.png";
            gauge.place.map.events.front().pages.front().commands = {
                {121, 0, {2000015, 10, 0, 0}, {}},
                {121, 0, {2000015, 3, 0, 0x402}, {}}, // 10 / 3 = 3 in real-intermediate mode
                {160, 0, {0, 60}, {}},
                {161, 0, {}, {}},
                {162, 0, {}, {}},
                {270, 0, {2, 1}, {""}}, // clear slot 1 graphic
                {101, 0, {}, {R"(\v[15])"}}
            };
            gauge.interact();
            require(!gauge.unsupported && gauge.message == "3" && gauge.hero.empty());
            require(gauge.db.user[uid].numbers[0][0] == 4);
            require(gauge.db.user[uid].strings[1][0] == "Hello");
            require(gauge.db.user[uid].numbers[1][0] == 7);
            gauge.data = orig_data;
            fs::remove_all(tmp_csv_dir, ec);
        }
        // Official WOLF Format 3 .sav cipher round-trip (encode -> decode) & corruption checks.
        {
            NativeSaveEnvelope env;
            env.header = {0x12, 0x34, 0x00, 0x00, 0x00, 0x56, 85, 0x00, 3, 0x00,
                          0x00, 7, 0x00, 0x00, 13, 0x00, 0x00, 0x00, 0x00, 0x00};
            env.identity = "WolfSample3739";
            env.version = 159;
            env.snapshot.resize(256);
            for (size_t i = 0; i < env.snapshot.size(); ++i) env.snapshot[i] = uint8_t((i * 37 + 11) & 0xff);
            const auto encoded = encode_native_save(env);
            require(encoded.size() >= 139);
            const auto decoded = decode_native_save(encoded);
            require(decoded.identity == env.identity && decoded.version == 159 &&
                    decoded.snapshot == env.snapshot && decoded.header == env.header);
            bool sav_rejected = false;
            try { (void)decode_native_save(std::span(encoded).first(100)); }
            catch (const std::exception&) { sav_rejected = true; }
            require(sav_rejected);
        }
        // Format 3 .sav structured snapshot encode/decode, World bidirectional interop & bounds defense.
        {
            auto expect_throw = [](auto&& fn) {
                bool threw = false;
                try { fn(); }
                catch (const std::exception&) { threw = true; }
                require(threw);
            };
            // 1. Full structured snapshot codec round-trip (direct + inside Format 3 v158/v159 envelopes).
            NativeSaveSnapshot snap;
            snap.map_id = 1;
            snap.hero_half_x = 9;
            snap.hero_half_y = 7;
            snap.facing = 6;
            snap.playtime_seconds = 1234;
            snap.playtime_millis = 500;
            snap.hero_graphic = "CharaChip/Hero.png";
            snap.followers = {"CharaChip/Ally1.png", "CharaChip/Ally2.png"};
            snap.party_hidden = true;
            snap.screen_tone = {80, 110, 145};
            snap.motion_opacity = 180;
            snap.motion_speed = 5;
            snap.motion_through = true;
            snap.motion_fixed = true;
            snap.motion_above = true;
            snap.globals = {{2000000, 42}, {2000099, -987654}, {2999999, 77}};
            snap.strings = {{3000000, "Hero"}, {3000012, "日本語テスト"}, {3099999, ""}};
            snap.system_vars = {{14, 1}, {29, 1234}, {30, 500}, {61, -1}};
            snap.system_strings = {{0, "SysZero"}, {33, "BGM_01"}};

            const auto raw_snap = encode_native_save_snapshot(snap);
            require(decode_native_save_snapshot(raw_snap) == snap);

            for (uint16_t ver : {uint16_t(158), uint16_t(159)}) {
                NativeSaveEnvelope env;
                env.header = {0x21, 0x43, 0x00, 0x00, 0x00, 0x65, 85, 0x00, 3, 0x00,
                              0x00, 11, 0x00, 0x00, 19, 0x00, 0x00, 0x00, 0x00, 0x00};
                env.identity = "WolfSample3739";
                env.version = ver;
                env.snapshot = raw_snap;
                const auto sav = encode_native_save(env);
                const auto env_out = decode_native_save(sav);
                require(env_out.version == ver && env_out.identity == env.identity);
                require(decode_native_save_snapshot(env_out.snapshot) == snap);
            }

            // 2. Minimal empty snapshot still satisfies Format 3 >= 139-byte envelope minimum.
            NativeSaveSnapshot minimal;
            minimal.map_id = 0;
            NativeSaveEnvelope min_env;
            min_env.header = {0x01, 0x02, 0x00, 0x00, 0x00, 0x03, 85, 0x00, 3, 0x00,
                              0x00, 5, 0x00, 0x00, 9, 0x00, 0x00, 0x00, 0x00, 0x00};
            min_env.identity = "min";
            min_env.version = 159;
            min_env.snapshot = encode_native_save_snapshot(minimal);
            const auto min_sav = encode_native_save(min_env);
            require(min_sav.size() >= 139);
            require(decode_native_save_snapshot(decode_native_save(min_sav).snapshot) == minimal);

            // 3. World bidirectional round-trip (export_native_save -> import_native_save).
            World src(data, transfer(data, {-1, 2, 3, 1}));
            src.attach_clock(0);
            src.facing = Facing::right;
            src.hero = "Chara/TestHero.png";
            src.followers = {"Chara/FollowerA.png"};
            src.party_hidden = true;
            src.effects.tone_from = src.effects.tone_to = {90, 105, 130};
            src.place.map.events = {Event{0, "sav_setup", 3, 3, {Page{}}}};
            src.place.map.events.front().pages.front().commands = {
                {121, 0, {2000001, 314, 0, 0}, {}},
                {121, 0, {2000042, -2027, 0, 0}, {}},
                {122, 0, {3000001, 0}, {"WolfInterop"}},
                {122, 0, {3000005, 0}, {"SavedText"}},
                {121, 0, {9000029, 75, 0, 0}, {}}, // rebase Sys29 to 75s
                {121, 0, {2000003, 9000029, 0, 0}, {}}, // commit Sys29 rebase at t=0
                {122, 0, {9900002, 0}, {"SysLabel"}}
            };
            src.interact();
            require(!src.unsupported);
            src.update(500); // +30 logical frames -> Sys29=75, Sys30=500
            const auto src_snap = src.export_native_save_snapshot();
            require(src_snap.map_id == 1 && src_snap.hero_half_x == 4 && src_snap.hero_half_y == 6);
            require(src_snap.facing == int(Facing::right));
            require(src_snap.playtime_seconds == 75 && src_snap.playtime_millis == 500);
            require(src_snap.globals.at(2000001) == 314 && src_snap.globals.at(2000042) == -2027);
            require(src_snap.strings.at(3000001) == "WolfInterop" && src_snap.strings.at(3000005) == "SavedText");
            require(src_snap.system_strings.at(2) == "SysLabel");

            const auto exported_sav = src.export_native_save("WolfSample3739", 159);
            World dst(data, transfer(data, {-1, 1, 1, 0}));
            dst.attach_clock(0);
            dst.update(2000); // distinct clock on receiver
            NativeSaveEnvelope imported_env;
            require(dst.import_native_save(exported_sav, &imported_env));
            require(imported_env.identity == "WolfSample3739" && imported_env.version == 159);
            require(dst.games_loaded == 1);
            require(dst.place.map_id == 1 && dst.player == Point{2, 3} && dst.facing == Facing::right);
            require(dst.hero == "Chara/TestHero.png" && dst.followers == std::vector<std::string>{"Chara/FollowerA.png"});
            require(dst.party_hidden && dst.effects.screen_tone() == std::array<int, 3>{90, 105, 130});
            require(dst.global_number(1) == 314 && dst.global_number(42) == -2027);
            require(dst.export_native_save_snapshot() == src_snap);

            // Verify restored variables & Sys29/Sys30 via VM script expansion on dst.
            dst.place.map.events = {Event{0, "sav_check", 3, 3, {Page{}}}};
            dst.place.map.events.front().pages.front().commands = {
                {101, 0, {}, {R"(\v[1] \v[42] \s[1] \s[5] \sys[29] \sys[30] \sysS[2])"}}
            };
            dst.interact();
            require(!dst.unsupported && dst.message == "314 -2027 WolfInterop SavedText 75 500 SysLabel");

            // 4. Truncation, bit-flip, trailing-byte & unrecognized-payload defense.
            for (size_t cut = 0; cut < raw_snap.size(); ++cut) {
                expect_throw([&] { (void)decode_native_save_snapshot(std::span(raw_snap).first(cut)); });
            }
            {
                auto corrupted = raw_snap;
                corrupted[corrupted.size() / 2] ^= 0x01;
                expect_throw([&] { (void)decode_native_save_snapshot(corrupted); });
            }
            {
                auto trailing = raw_snap;
                trailing.push_back(0x00);
                expect_throw([&] { (void)decode_native_save_snapshot(trailing); });
            }
            {
                // Unrecognized raw Game.exe-like snapshot inside a valid Format 3 envelope.
                NativeSaveEnvelope unknown_env;
                unknown_env.header = min_env.header;
                unknown_env.identity = "UnknownGameExe";
                unknown_env.version = 159;
                unknown_env.snapshot.resize(256);
                for (size_t i = 0; i < unknown_env.snapshot.size(); ++i)
                    unknown_env.snapshot[i] = uint8_t((i * 53 + 7) & 0xff);
                const auto unknown_sav = encode_native_save(unknown_env);
                expect_throw([&] { (void)decode_native_save_snapshot(unknown_env.snapshot); });
                const auto before_fail = dst.export_native_save_snapshot();
                require(!dst.import_native_save(unknown_sav));
                require(dst.export_native_save_snapshot() == before_fail); // state preserved on failure
            }

            // 5. Out-of-bounds field rejection on encode and World import.
            {
                auto bad = snap; bad.map_id = -1;
                expect_throw([&] { (void)encode_native_save_snapshot(bad); });
            }
            {
                auto bad = snap; bad.hero_half_x = 20001;
                expect_throw([&] { (void)encode_native_save_snapshot(bad); });
            }
            {
                auto bad = snap; bad.facing = 3;
                expect_throw([&] { (void)encode_native_save_snapshot(bad); });
            }
            {
                auto bad = snap; bad.playtime_seconds = -1;
                expect_throw([&] { (void)encode_native_save_snapshot(bad); });
            }
            {
                auto bad = snap; bad.playtime_millis = 1000;
                expect_throw([&] { (void)encode_native_save_snapshot(bad); });
            }
            {
                auto bad = snap; bad.screen_tone[0] = 201;
                expect_throw([&] { (void)encode_native_save_snapshot(bad); });
            }
            {
                auto bad = snap; bad.motion_opacity = 256;
                expect_throw([&] { (void)encode_native_save_snapshot(bad); });
            }
            {
                auto bad = snap; bad.motion_speed = 7;
                expect_throw([&] { (void)encode_native_save_snapshot(bad); });
            }
            {
                auto bad = snap; bad.globals[1999999] = 1;
                expect_throw([&] { (void)encode_native_save_snapshot(bad); });
            }
            {
                auto bad = snap; bad.strings[3100000] = "x";
                expect_throw([&] { (void)encode_native_save_snapshot(bad); });
            }
            {
                auto bad = snap; bad.system_vars[1000] = 1;
                expect_throw([&] { (void)encode_native_save_snapshot(bad); });
            }
            {
                auto bad = snap; bad.system_strings[-1] = "x";
                expect_throw([&] { (void)encode_native_save_snapshot(bad); });
            }
            {
                auto bad = snap; bad.followers.assign(17, "Chara/A.png");
                expect_throw([&] { (void)encode_native_save_snapshot(bad); });
            }
            {
                // Valid snapshot schema, but map_id / coordinates invalid for this game's Data.
                const auto before_fail = dst.export_native_save_snapshot();
                auto bad_map = snap; bad_map.map_id = 9999;
                require(!dst.import_native_save_snapshot(bad_map));
                auto bad_pos = snap; bad_pos.hero_half_x = 19998; bad_pos.hero_half_y = 19998;
                require(!dst.import_native_save_snapshot(bad_pos));
                require(dst.export_native_save_snapshot() == before_fail);
            }
            {
                // Crafted wire payload with valid FNV-1a checksum but unsupported schema version / unknown flags.
                auto re_checksum = [](std::vector<uint8_t>& buf) {
                    uint64_t hash = 14695981039346656037ull;
                    for (size_t i = 12; i < buf.size(); ++i) hash = (hash ^ buf[i]) * 1099511628211ull;
                    const uint32_t sum = uint32_t(hash);
                    for (int i = 0; i < 4; ++i) buf[8 + size_t(i)] = uint8_t((sum >> (8 * i)) & 0xffu);
                };
                auto bad_ver = raw_snap;
                bad_ver[4] = 2; // schema_version = 2
                re_checksum(bad_ver);
                expect_throw([&] { (void)decode_native_save_snapshot(bad_ver); });
            }
        }
    }
    // Virtual string file overlay: write, read back and list without touching Data.
    {
        World v(data, transfer(data, {-1, 1, 1, 1}));
        Event vev{0, "test", 1, 2, {Page{}}};
        v.place.map.events = {vev};
        auto vrun = [&](std::vector<Command> program) {
            v.dismiss();
            v.place.map.events.front().pages.front().commands = std::move(program);
            v.interact();
        };
        vrun({
            {122,0,{3000002,0},{"name"}},
            {122,0,{3000002,0x600},{"./Save/hero.txt"}},
            {122,0,{3000001,0x500},{"./Save/hero.txt"}},
            {101,0,{}, {R"(\s[1])"}}
        });
        require(!v.unsupported && v.message == "name");
        vrun({{122,0,{3000002,0x700},{"./Save"}}, {101,0,{}, {R"(\s[2])"}}});
        require(!v.unsupported && v.message.find("hero.txt") != std::string::npos);
        // Keyboard string input blocks until the host submits text and honours max length.
        vrun({{122,0,{3000001,0x2003,4}}, {101,0,{}, {R"(\s[1])"}}});
        require(v.awaiting_text() && v.text_input_max() == 4);
        require(v.submit_text("heroes"));
        require(!v.awaiting_text() && v.message == "hero");
        // User database string addresses share the 10AABBBBCC family with numbers.
        v.db.user.resize(std::max<size_t>(v.db.user.size(), 90));
        v.db.user[89].fields = {2000, 1001};
        v.db.user[89].numbers = {{5}};
        v.db.user[89].strings = {{"old"}};
        vrun({{122,0,{1089000000,0},{"dbtext"}}, {122,0,{3000001,0x500},{}}, {101,0,{}, {R"(\s[1])"}}});
        require(v.db.user[89].strings[0][0] == "dbtext");
        // Legacy indirect RHS can carry a direct typed DB string address.
        // A nonnumeric path must be read as text, while numeric pointer
        // variables still resolve their target string normally.
        vrun({{122,0,{1089000000,0},{"SystemGraphic/Window.png"}},
              {122,0,{3000001,2,1089000000}},
              {122,0,{3000002,0},{"pointer"}},
              {121,0,{count,3000002,0,4}},
              {122,0,{3000003,2,count}},
              {101,0,{}, {R"(\s[1] \s[3])"}}});
        require(!v.unsupported && v.message == "SystemGraphic/Window.png pointer");
        // Resume when never frozen is a defined idempotent operation;
        // subsequent event instructions execute, malformed commands fail.
        vrun({{178,0,{}}, {101,0,{}, {"resumed"}}});
        require(!v.unsupported && v.message == "resumed");
        vrun({{178,0,{1}}});
        require(v.unsupported == 178);
        // Two-argument key control form and faded SE stop are accepted.
        vrun({{126,0,{0x10000000,130}}, {140,0,{-224,60,0,0}}, {101,0,{}, {"ok"}}});
        require(!v.unsupported && v.message == "ok");
        // Forward/backward route commands compile while preserving a valid move.
        auto scene = v;
        auto& actor = scene.place.map.events.front();
        actor.x = 2; actor.y = 2;
        actor.pages.front().direction = 2;
        actor.pages.front().commands = {
            {201,0,{0},{},Route{{},{{29,{3}},{19,{}}}}}, {202,0}, {101,0,{}, {"moved"}}};
        scene.dismiss();
        scene.interact();
        scene.update(500);
        require(!scene.unsupported);

        // Nonzero op=121 range writes skip out-of-range tail addresses (e.g. self[0]..+200).
        vrun({{121, 0, {1100000, 1, 0, 0x10100, 200}},
              {101, 0, {}, {R"(\self[0] \self[9])"}}});
        require(!v.unsupported && v.message == "1 1");
        vrun({{121, 0, {1100010, 1, 0, 0x10100, 0}}});
        require(v.unsupported == 121);

        // Quarter-tile (0x20) subcell passability honours a persistent half-tile offset.
        auto qt = v;
        qt.dismiss();
        auto& qev = qt.place.map.events.front();
        qev.x = 0; qev.y = 0;
        qev.pages.front().trigger = 0;
        qev.pages.front().commands = {{130, 0, {-1, 2, 3, -1, 33}}};
        qt.player = {0, 0};
        qt.interact();
        require(!qt.unsupported && qt.player == Point{1, 1} && qt.player_half() == Point{2, 3});
        qt.place.map.events.clear();
        qt.place.map.layers = 1;
        qt.place.map.width = 5;
        qt.place.map.height = 5;
        qt.place.map.tiles.assign(25, 0);
        qt.set.slots = 1;
        qt.set.flags = {0x200, 0x0, 0x2c, 0x23}; // base tiles: 0=floor, 1=bottom-half(BL|BR), 2=top-half(TL|TR)
        auto set_tile = [&](int x, int y, uint32_t tile) {
            qt.place.map.tiles[size_t(x) * qt.place.map.height + size_t(y)] = tile;
        };
        for (int x = 1; x <= 3; ++x) {
            set_tile(x, 1, 1); // 0x2c: bottom half passable
            set_tile(x, 2, 2); // 0x23: top half passable
        }
        require(qt.can_move({1, 1}, Facing::right));
        require(!qt.can_move({1, 1}, Facing::up));
        require(!qt.can_move({1, 1}, Facing::down));
        require(qt.step(Facing::right));
        require(qt.player == Point{2, 1} && qt.player_half() == Point{4, 3});

        // Quarter-tile 0x20 blocked-bit polarity (TL=8, TR=4, BL=2, BR=1):
        // 0x28 (TL blocked) left of 0x24 (TR blocked) leaves center columns passable,
        // while 0x20 is fully passable and 0x2f is fully blocked.
        auto qt2 = v;
        qt2.dismiss();
        qt2.place.map.events.clear();
        qt2.place.map.layers = 1;
        qt2.place.map.width = 5;
        qt2.place.map.height = 5;
        qt2.place.map.tiles.assign(25, 0);
        qt2.set.slots = 1;
        qt2.set.flags = {0x200, 0x0, 0x28, 0x24, 0x20, 0x2f};
        qt2.place.map.tiles[1 * 5 + 2] = 1; // (1,2): 0x28 TL blocked
        qt2.place.map.tiles[2 * 5 + 2] = 2; // (2,2): 0x24 TR blocked
        qt2.place.map.tiles[3 * 5 + 1] = 3; // (3,1): 0x20 all passable
        qt2.place.map.tiles[3 * 5 + 2] = 4; // (3,2): 0x2f all blocked
        require(qt2.can_move({2, 1}, Facing::right));  // into 0x20
        require(!qt2.can_move({3, 1}, Facing::down));  // into 0x2f
        qt2.config.step_width = 1; // half-tile stepping
        qt2.set_held_keys((1u << int(Facing::right)) | (1u << int(Facing::down)));
        qt2.player = {1, 1};
        require(qt2.step(Facing::right)); // half (3,2) straddling x=1..2
        require(qt2.player_half() == Point{3, 2});
        require(qt2.step(Facing::down));  // half (3,3)
        require(qt2.step(Facing::down));  // half (3,4) through 0x28|0x24 center
        require(qt2.player_half() == Point{3, 4});

        // Empty void tiles (auto-tile slot 0 on all layers) honor flags[0] (e.g. 0x0f blocked),
        // while slot 0 on upper layers remains transparent over a passable Layer 0 tile.
        auto void_test = v;
        void_test.dismiss();
        void_test.place.map.events.clear();
        void_test.place.map.layers = 2;
        void_test.place.map.width = 4;
        void_test.place.map.height = 4;
        void_test.place.map.tiles.assign(4 * 4 * 2, 100000); // all void (slot 0)
        void_test.set.slots = 1;
        void_test.set.flags = {0x0f, 0x0}; // slot 0 = blocked (0x0f), base tile 0 = passable (0x0)
        void_test.place.map.tiles[1 * 4 + 1] = 0; // (1,1) L0 = base tile 0 (passable), L1 = 100000 (transparent)
        void_test.place.map.tiles[2 * 4 + 1] = 0; // (2,1) L0 = base tile 0 (passable), L1 = 100000 (transparent)
        require(void_test.can_move({1, 1}, Facing::right));  // (1,1) -> (2,1) passable
        require(!void_test.can_move({1, 1}, Facing::left));  // (1,1) -> (0,1) void blocked by flags[0]=0x0f
        require(!void_test.can_move({1, 1}, Facing::up));    // (1,1) -> (1,0) void blocked by flags[0]=0x0f

        // 8-direction route opcode 54 falls back to orthogonal axes when the diagonal corner is blocked.
        auto diag_fb = void_test;
        diag_fb.config.directions = 8;
        diag_fb.config.step_width = 2; // two full steps around the corner
        diag_fb.place.map.layers = 1;
        diag_fb.place.map.width = 5;
        diag_fb.place.map.height = 5;
        diag_fb.place.map.tiles.assign(25, 0);
        diag_fb.set.slots = 1;
        diag_fb.set.flags = {0x200, 0x0, 0x0f}; // base 0=floor, base 1=wall
        diag_fb.place.map.tiles[1 * 5 + 2] = 1; // wall at (1,2) blocks diagonal from (2,2) to (1,1)
        diag_fb.player = {0, 0};
        Event mover{};
        mover.id = 5;
        mover.x = 2;
        mover.y = 2;
        Page mp{};
        mp.trigger = 0;
        mp.graphic = "actor.png";
        mp.route.settings = {0, 3, 0, 1, 0, 2};
        mp.route.steps = {{54, {1, 1}}, {54, {1, 1}}};
        mp.commands = {};
        mover.pages.push_back(std::move(mp));
        diag_fb.place.map.events = {std::move(mover)};
        // Half steps reserve a full tile. Two steps only clear the wall
        // vertically; the next two can cross to the left.
        auto half_route = [&](std::vector<Step> steps, bool obstacle, bool hero) {
            auto scene = diag_fb;
            scene.config.step_width = 1;
            scene.place.map.events.front().pages.front().route.steps = std::move(steps);
            if (obstacle) {
                Page chair;
                chair.graphic = "chair.png";
                scene.place.map.events.push_back({6,"chair",3,2,{chair}});
            }
            if (hero) scene.player = {3,2};
            for (uint64_t ms = 100; ms <= 3000; ms += 100) scene.update(ms);
            require(!scene.unsupported);
            auto& actor = scene.place.map.events.front();
            return scene.event_pose(actor,scene.active_page(actor)).half;
        };
        require(half_route({{54,{1,1}},{54,{1,1}}},false,false) == Point{4,2});
        require(half_route({{54,{1,1}},{54,{1,1}},{54,{1,1}},{54,{1,1}}},false,false) == Point{2,2});
        require(half_route({{2,{}}},false,false) == Point{5,4});
        require(half_route({{2,{}}},true,false) == Point{4,4});
        require(half_route({{2,{}}},false,true) == Point{4,4});
        for (uint64_t ms = 100; ms <= 3000; ms += 100) diag_fb.update(ms);
        require(!diag_fb.unsupported && diag_fb.place.map.events.front().x == 1 &&
                diag_fb.place.map.events.front().y == 1);

        // 8-direction player movement (move_directions == 8) steps diagonally when both
        // corner-adjacent tiles are clear, slides along a clear cardinal axis when a corner
        // is blocked, and stays cardinal-only when move_directions == 4.
        auto p8 = diag_fb;
        p8.place.map.events.clear();
        p8.config.move_directions = 8;
        p8.player = {2, 2};
        require(p8.step_diagonal(Facing::right, Facing::down)); // (2,2) -> (3,3), clear corners
        require(p8.player == Point{3, 3});
        p8.player = {2, 2};
        // Wall at (1,2) blocks diagonal (2,2)->(1,1); slides up to (2,1).
        require(p8.step_diagonal(Facing::left, Facing::up));
        require(p8.player == Point{2, 1});
        p8.config.move_directions = 4;
        p8.player = {2, 2};
        require(p8.step_diagonal(Facing::right, Facing::down)); // 4-dir falls back to vertical (2,3)
        require(p8.player == Point{2, 3});

        // Autonomous move type 3 (Approach Player) pursues the player and triggers touch events.
        auto chase = qt;
        chase.place.map.tiles.assign(25, 0);
        chase.player = {2, 3};
        Event chaser{};
        chaser.id = 7;
        chaser.x = 2;
        chaser.y = 1;
        Page cpage{};
        cpage.trigger = 4;
        cpage.graphic = "actor.png";
        cpage.route.settings = {3, 3, 0, 3, 0, 2}; // move_type=3 (approach), speed=3, freq=0
        cpage.commands = {{101, 0, {}, {"caught"}}};
        chaser.pages.push_back(std::move(cpage));
        chase.place.map.events = {std::move(chaser)};
        for (uint64_t ms = 100; ms <= 4000 && chase.message.empty(); ms += 50)
            chase.update(ms);
        require(!chase.unsupported && chase.message == "caught" &&
                chase.place.map.events.front().y >= 2);

        // An autonomous through event may cross walls, but contact still fires
        // on the frame it enters the player's position, not before arrival.
        auto through_chase = qt;
        through_chase.place.map.tiles.assign(25, 0);
        through_chase.player = {2, 3};
        Event ghost{};
        ghost.id = 7;
        ghost.x = 2;
        ghost.y = 1;
        Page ghost_page{};
        ghost_page.trigger = 4;
        ghost_page.graphic = "actor.png";
        ghost_page.route.settings = {3, 2, 0, 1, 43, 3};
        ghost_page.route.steps = {{17,{}}};
        ghost_page.commands = {{101, 0, {}, {"through caught"}}};
        ghost.pages.push_back(std::move(ghost_page));
        through_chase.place.map.events = {ghost};
        for (uint64_t ms = 100; ms <= 4000 && through_chase.message.empty(); ms += 50)
            through_chase.update(ms);
        require(!through_chase.unsupported && through_chase.message == "through caught" &&
                through_chase.place.map.events.front().y == 3);
        // A teleported chaser can start its approach already overlapping.
        auto overlap_chase = qt;
        overlap_chase.place.map.tiles.assign(25, 0);
        overlap_chase.player = {2, 3};
        Event overlap_ghost = ghost;
        overlap_ghost.y = 3;
        overlap_chase.place.map.events = {std::move(overlap_ghost)};
        for (uint64_t ms = 100; ms <= 1000 && overlap_chase.message.empty(); ms += 50)
            overlap_chase.update(ms);
        require(!overlap_chase.unsupported && overlap_chase.message == "through caught");
        auto floor_chase = qt;
        floor_chase.place.map.tiles.assign(25, 0);
        floor_chase.player = {2, 3};
        ghost.pages.front().trigger = 3;
        floor_chase.place.map.events = {std::move(ghost)};
        for (uint64_t ms = 100; ms <= 4000; ms += 50) floor_chase.update(ms);
        require(!floor_chase.unsupported && floor_chase.message.empty() &&
                floor_chase.place.map.events.front().y == 3);

        // op=124 character property 4 returns character altitude (0 on ground).
        vrun({{124, 0, {2000018, 0x1200, -2, 4}},
              {101, 0, {}, {R"(\v[18])"}}});
        require(!v.unsupported && v.message == "0");

        // op=250 DB read with destination -1 discards the result instead of failing.
        vrun({{250, 0, {0, 0, 0, 0x1000, -1}},
              {101, 0, {}, {"discarded"}}});
        require(!v.unsupported && v.message == "discarded");

        // Simultaneous held keys: non-waiting op=123 polls can read multiple held keys
        // (e.g. Cancel=11 and Right=6) within the same frame without overlapping interact().
        v.set_held_keys((1u << 11) | (1u << 6));
        vrun({{123, 0, {2000019, 0x20}},
              {123, 0, {2000020, 0x01}},
              {101, 0, {}, {R"(\v[19],\v[20])"}}});
        require(!v.unsupported && v.message == "11,6");
        v.set_held_keys(0);
        vrun({{123, 0, {2000019, 0x20}},
              {123, 0, {2000020, 0x01}},
              {101, 0, {}, {R"(\v[19],\v[20])"}}});
        require(!v.unsupported && v.message == "0,0");

        // World::resume() executes >10,000 commands in a single resume without hitting
        // the old 10,000-command cap (needed by heavy UI redraw common events).
        vrun({{121, 0, {2000021, 0, 0, 0}},
              {170, 0, {}},
              {121, 1, {2000021, 1, 0, 0x0100}},
              {111, 1, {1, 2000021, 4000, 2}},
              {401, 1, {1}},
              {171, 2, {}},
              {499, 1, {}},
              {498, 0, {}},
              {101, 0, {}, {R"(\v[21])"}}});
        require(!v.unsupported && v.message == "4000");

        // Reading an empty string variable as an integer yields 0; numeric strings parse;
        // non-empty non-numeric strings remain rejected.
        vrun({{122, 0, {3000003, 0}, {""}},
              {121, 0, {2000022, 3000003, 0, 0}},
              {122, 0, {3000003, 0}, {"42"}},
              {121, 0, {2000024, 3000003, 0, 0}},
              {101, 0, {}, {R"(\v[22],\v[24])"}}});
        require(!v.unsupported && v.message == "0,42");

        // Exact-anchor touch event (lower ID) overrides a wide range_x/range_y touch zone
        // (higher ID), while equal-range overlaps still prefer the higher event ID.
        auto touch_prio = v;
        touch_prio.dismiss();
        touch_prio.place.map.layers = 1;
        touch_prio.place.map.width = 5;
        touch_prio.place.map.height = 5;
        touch_prio.place.map.tiles.assign(25, 0);
        touch_prio.set.slots = 1;
        touch_prio.set.flags = {0x200, 0x0};
        touch_prio.player = {1, 2};
        Event exact_warp{};
        exact_warp.id = 0;
        exact_warp.x = 0;
        exact_warp.y = 2;
        Page ep{};
        ep.trigger = 3;
        ep.commands = {{101, 0, {}, {"exact_warp"}}};
        exact_warp.pages.push_back(std::move(ep));
        Event wide_zone{};
        wide_zone.id = 4;
        wide_zone.x = 3;
        wide_zone.y = 2;
        Page zp{};
        zp.trigger = 3;
        zp.range_x = 10;
        zp.range_y = 2;
        zp.commands = {{101, 0, {}, {"wide_zone"}}};
        wide_zone.pages.push_back(std::move(zp));
        touch_prio.place.map.events = {std::move(exact_warp), std::move(wide_zone)};
        require(touch_prio.step(Facing::left));
        touch_prio.arrive_half({2, 4});
        require(!touch_prio.unsupported && touch_prio.message == "exact_warp");
        touch_prio.dismiss();
        require(touch_prio.step(Facing::right));
        touch_prio.arrive_half({0, 4});
        require(!touch_prio.unsupported && touch_prio.message == "wide_zone");

        // A precise point and a wide trigger may share the same anchor.
        // When the point is newly enabled by the surrounding zone, touching
        // that exact point should execute the point, not re-run the zone.
        touch_prio.dismiss();
        touch_prio.place.map.events[1].x = 0;
        require(touch_prio.step(Facing::left));
        touch_prio.arrive_half({2, 4});
        require(!touch_prio.unsupported && touch_prio.message == "exact_warp");
        touch_prio.dismiss();
        require(touch_prio.step(Facing::right));
        touch_prio.arrive_half({0, 4});
        require(!touch_prio.unsupported && touch_prio.message == "wide_zone");
        touch_prio.dismiss();
        touch_prio.place.map.tiles.at(2) = 1;
        touch_prio.set.flags.resize(3);
        touch_prio.set.flags.at(touch_prio.set.tile_index(1)) = 15;
        require(!touch_prio.step(Facing::left));
        require(!touch_prio.unsupported && touch_prio.message == "exact_warp");
        touch_prio.dismiss();
        touch_prio.place.map.events[1].pages[0].range_x = 0;
        touch_prio.place.map.events[1].pages[0].range_y = 0;
        require(!touch_prio.step(Facing::left));
        require(!touch_prio.unsupported && touch_prio.message == "wide_zone");
        // op=250 row-name resolution follows linked_table into db.user row_names.
        {
            World lw = v;
            lw.dismiss();
            if (lw.db.user.size() <= 2) lw.db.user.resize(3);
            lw.db.user[2].row_mode = 0;
            lw.db.user[2].row_names = {"a", "b", "jewel"};
            if (lw.db.state.size() <= 7) lw.db.state.resize(8);
            lw.db.state[7].name = "inv";
            lw.db.state[7].linked_table = 2;
            lw.db.state[7].row_names = {"", "", ""};
            lw.db.state[7].field_names = {"count"};
            lw.db.state[7].fields = {1000};
            lw.db.state[7].numbers = {{0}, {0}, {5}};
            lw.place.map.events.front().pages.front().commands = {
                {250, 0, {7, 0, 0, 0x71000, 2000020}, {"", "inv", "jewel", "count"}},
                {101, 0, {}, {R"(\v[20])"}},
            };
            lw.interact();
            require(!lw.unsupported && lw.message == "5");
        }

        // A deleted map event leaves a gap in the IDs. Moving it cannot
        // move another event or stop the rest of the calling page.
        vrun({{130, 0, {5, 1, 1, 0, 0}}, {101, 0, {}, {"continued"}}});
        require(!v.unsupported && v.message == "continued");
        require(v.place.map.events.size() == 1 && v.place.map.events.front().y == 2);
        vrun({{130, 0, {5, 1, 1, 0, 2}}});
        require(v.unsupported == 130);
        vrun({{130, 0, {5, -1, 1, 0, 0}}});
        require(v.unsupported == 130);

        // op=130 evaluates a variable target event ID (a[0] >= 1000000).
        {
            World tw = v;
            tw.dismiss();
            tw.place.map.width = 10;
            tw.place.map.height = 10;
            Event box{};
            box.id = 7;
            box.x = 1;
            box.y = 1;
            Page bp{};
            bp.trigger = 0;
            box.pages.push_back(std::move(bp));
            tw.place.map.events.push_back(std::move(box));
            tw.place.map.events.front().pages.front().commands = {
                {121, 0, {2000021, 7, 0, 0}},
                {130, 0, {2000021, 4, 5, 0, 0}},
                {101, 0, {}, {"moved"}},
            };
            tw.interact();
            require(!tw.unsupported && tw.message == "moved");
            require(tw.place.map.events.back().x == 4 && tw.place.map.events.back().y == 5);
        }

        // Official WOLF converts non-numeric string variables via atoi (returning 0).
        vrun({{122, 0, {3000003, 0}, {"abc"}},
              {121, 0, {2000023, 3000003, 0, 0}}});
        require(!v.unsupported && v.global_number(23) == 0);
    }

    // Continuous manual walking carries over step-boundary overshoot so tile transitions stay smooth.
    {
        struct ProbeScene : MapScene {
            using MapScene::MapScene;
            Point dimensions(const std::string&) override { return {32, 32}; }
            void blit(const std::string&, int, int, int, int, int, int, uint8_t, float) override {}
        };
        const auto sdir = root / "Data";
        Map sm{};
        sm.width = 10; sm.height = 10; sm.layers = 1;
        sm.tiles.assign(100, 1);
        ProbeScene sc(sdir, Destination{"smooth", 5, 5, sm, 0});
        sc.world.set.flags.assign(4, 0);
        sc.world.attach_clock(1000);
        const uint64_t step_ms = uint64_t(sc.world.step_frames()) * 1000 / 60;
        require(step_ms > 16);
        sc.step(Facing::left, 1000);
        require(sc.walking());
        // Overshoot the first tile by 6 ms, then immediately step again on the same frame.
        sc.update(1000 + step_ms + 6);
        require(!sc.walking());
        sc.step(Facing::left, 1000 + step_ms + 6);
        require(sc.walking());
        // With 6 ms carried over, the second step finishes at 1000 + 2 * step_ms (not +6 ms later).
        sc.update(1000 + 2 * step_ms - 1);
        require(sc.walking());
        sc.update(1000 + 2 * step_ms);
        require(!sc.walking());
        // A non-contiguous later step does not carry over stale overshoot.
        sc.step(Facing::left, 1000 + 2 * step_ms + 50);
        require(sc.walking());
        sc.update(1000 + 3 * step_ms + 49);
        require(sc.walking());
        sc.update(1000 + 3 * step_ms + 50);
        require(!sc.walking());
    }

    // Split multi-.wolf sub-archives (Data/<Folder>.wolf) mount into an isolated cache
    // without modifying the source game directory, while preserving sibling loose files
    // and giving loose files precedence over matching archive entries.
    {
        require(!has_wolf_subpacks(root / "Data"));
        auto make_dx3_key = []() {
            constexpr std::array<uint8_t, 12> src = {
                0x0f, 0x53, 0xe1, 0x3e, 0x04, 0x37, 0x12, 0x17, 0x60, 0x0f, 0x53, 0xe1};
            auto ror = [](uint8_t v, unsigned bits) -> uint8_t {
                return uint8_t((v >> bits) | (v << (8 - bits)));
            };
            auto k = src;
            k[0] = uint8_t(~k[0]);
            k[1] = uint8_t((k[1] >> 4) | (k[1] << 4));
            k[2] ^= 0x8a;
            k[3] = uint8_t(~ror(k[3], 4));
            k[4] = uint8_t(~k[4]);
            k[5] ^= 0xac;
            k[6] = uint8_t(~k[6]);
            k[7] = uint8_t(~ror(k[7], 3));
            k[8] = ror(k[8], 5);
            k[9] ^= 0x7f;
            k[10] = uint8_t(ror(k[10], 4) ^ 0xd6);
            k[11] ^= 0xcc;
            return k;
        };
        auto put_u16 = [](std::vector<uint8_t>& buf, uint16_t val) {
            buf.push_back(uint8_t(val & 0xffu));
            buf.push_back(uint8_t((val >> 8) & 0xffu));
        };
        auto put_u32 = [](std::vector<uint8_t>& buf, uint32_t val) {
            for (int shift = 0; shift < 32; shift += 8)
                buf.push_back(uint8_t((val >> shift) & 0xffu));
        };
        auto write_dx3_wolf = [&](const fs::path& dst,
                                  const std::vector<std::pair<std::string, std::string>>& items) {
            std::vector<uint8_t> data_blob;
            std::vector<uint8_t> name_table;
            std::vector<uint8_t> file_table;
            // Ensure file_table_start >= 4 even when items is empty.
            if (items.empty()) name_table.assign(4, 0);
            for (const auto& [name, content] : items) {
                const uint32_t name_off = uint32_t(name_table.size());
                const uint16_t packs = uint16_t((name.size() + 1 + 3) / 4);
                const size_t padded = size_t(packs) * 4;
                put_u16(name_table, packs);
                put_u16(name_table, 0);
                // Uppercase copy followed by original name.
                for (size_t i = 0; i < padded; ++i) {
                    char ch = i < name.size() ? name[i] : '\0';
                    if (ch >= 'a' && ch <= 'z') ch = char(ch - 'a' + 'A');
                    name_table.push_back(uint8_t(ch));
                }
                for (size_t i = 0; i < padded; ++i)
                    name_table.push_back(uint8_t(i < name.size() ? name[i] : '\0'));

                const uint32_t data_off = uint32_t(data_blob.size());
                data_blob.insert(data_blob.end(), content.begin(), content.end());

                put_u32(file_table, name_off);
                put_u32(file_table, 0u); // regular file
                for (int z = 0; z < 6; ++z) put_u32(file_table, 0u); // timestamps
                put_u32(file_table, data_off);
                put_u32(file_table, uint32_t(content.size()));
                put_u32(file_table, 0xffffffffu); // uncompressed
            }
            std::vector<uint8_t> dir_table;
            put_u32(dir_table, 0xffffffffu);
            put_u32(dir_table, 0xffffffffu);
            put_u32(dir_table, uint32_t(items.size()));
            put_u32(dir_table, 0u);

            const uint32_t data_start = 24u;
            const uint32_t name_start = data_start + uint32_t(data_blob.size());
            const uint32_t file_start = uint32_t(name_table.size());
            const uint32_t dir_start = file_start + uint32_t(file_table.size());
            const uint32_t table_size = dir_start + uint32_t(dir_table.size());

            std::vector<uint8_t> raw;
            raw.push_back('D');
            raw.push_back('X');
            put_u16(raw, 3u);
            put_u32(raw, table_size);
            put_u32(raw, data_start);
            put_u32(raw, name_start);
            put_u32(raw, file_start);
            put_u32(raw, dir_start);
            raw.insert(raw.end(), data_blob.begin(), data_blob.end());
            raw.insert(raw.end(), name_table.begin(), name_table.end());
            raw.insert(raw.end(), file_table.begin(), file_table.end());
            raw.insert(raw.end(), dir_table.begin(), dir_table.end());

            const auto dx_key = make_dx3_key();
            for (size_t i = 0; i < raw.size(); ++i) raw[i] ^= dx_key[i % dx_key.size()];
            fs::create_directories(dst.parent_path());
            std::ofstream out(dst, std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char*>(raw.data()), std::streamsize(raw.size()));
            require(bool(out));
        };
        auto read_str = [](const fs::path& p) {
            std::ifstream in(p, std::ios::binary);
            require(bool(in));
            return std::string(std::istreambuf_iterator<char>(in), {});
        };

        auto mp_root = fs::temp_directory_path() /
            ("wolf-multipack-test-" + std::to_string(std::random_device{}()));
        require(fs::create_directories(mp_root / "Data"));
        try {
            const std::string game_dat_bytes("\0W\0\0\0\0\0\0\0\x01", 10);
            write_dx3_wolf(mp_root / "Data" / "BasicData.wolf", {
                {"Game.dat", game_dat_bytes},
                {"override.txt", "from_pack"},
            });
            write_dx3_wolf(mp_root / "Data" / "MapData.wolf", {
                {"Map000.mps", "MAP_BYTES"},
            });
            write_dx3_wolf(mp_root / "Data" / "EmptyPack.wolf", {});
            {
                std::ofstream out(mp_root / "Data" / "custom_font.ttf", std::ios::binary);
                out << "FONT_BYTES";
                require(bool(out));
            }
            fs::create_directories(mp_root / "Data" / "BasicData");
            {
                std::ofstream out(mp_root / "Data" / "BasicData" / "override.txt", std::ios::binary);
                out << "from_loose";
                require(bool(out));
            }
            require(has_wolf_subpacks(mp_root / "Data"));

            fs::path cached_data;
            {
                DesktopData mp_assets(mp_root);
                cached_data = mp_assets.path();
                require(cached_data != mp_root / "Data");
                require(read_str(cached_data / "BasicData" / "Game.dat") == game_dat_bytes);
                require(read_str(cached_data / "BasicData" / "override.txt") == "from_loose");
                require(read_str(cached_data / "MapData" / "Map000.mps") == "MAP_BYTES");
                require(fs::is_directory(cached_data / "EmptyPack"));
                require(read_str(cached_data / "custom_font.ttf") == "FONT_BYTES");
                // Source game directory must remain untouched.
                require(!fs::exists(mp_root / "Data" / "MapData"));
                require(!fs::exists(mp_root / "Data" / "EmptyPack"));
            }
            require(!fs::exists(cached_data));
            fs::remove_all(archive_io_path(mp_root));
        } catch (...) {
            std::error_code ec;
            fs::remove_all(archive_io_path(mp_root), ec);
            throw;
        }
    }

    // Automatic common events (trigger low nibble == 1) drive title startup when the
    // initial map has no automatic map event, including op=300 calls, op=172 abort,
    // op=123 live menus, op=102 choices, and follow-up auto-start common transitions.
    {
        Event dummy{};
        dummy.id = 0;
        dummy.pages.push_back(Page{});
        dummy.pages[0].trigger = 0; // non-automatic map event only

        // Case 1: Live key-driven title via auto-start common event + op=300 + op=172 + follow-up transition.
        Common skipped{};
        skipped.id = 1;
        skipped.name = "MainLoop";
        skipped.trigger = 0x21; // auto-start when V[0] == 1
        skipped.condition_address = 2000000;
        skipped.condition_value = 1;
        skipped.program = {
            {121, 0, {2000002, 77, 0, 0}},
            {123, 0, {2000003, 0x90}}, // wait for confirm
        };

        Common helper{};
        helper.id = 2;
        helper.name = "InitHelper";
        helper.trigger = 0; // call-only
        helper.program = {
            {121, 0, {2000001, 42, 0, 0}},
            {172, 0, {}}, // abort helper early
            {121, 0, {2000001, 999, 0, 0}}, // must not run
        };

        Common common_boot{};
        common_boot.id = 3;
        common_boot.name = "TitleCommon";
        common_boot.trigger = 0x21; // auto-start when V[0] == 0
        common_boot.condition_address = 2000000;
        common_boot.condition_value = 0;
        common_boot.program = {
            {106, 0, {}, {"debug checkpoint"}},
            {300, 0, {0, 0}, {"InitHelper"}},
            {123, 0, {2000004, 0x90}}, // wait for confirm
            {121, 0, {2000000, 1, 0, 0}}, // flip V[0] = 1 so MainLoop triggers next
            {172, 0, {}},
            {121, 0, {2000001, 888, 0, 0}}, // must not run
        };

        const auto ct = World::title_common({}, {skipped, helper, common_boot}, {dummy});
        require(ct.continuation != nullptr);
        require(ct.live_menu);
        require(ct.choices.empty());
        require(ct.continuation->global_number(1) == 42);
        require(ct.continuation->global_number(2) == 0);

        World cw = *ct.continuation;
        cw.advance_title(1);
        require(!cw.unsupported && cw.awaiting_key());
        cw.advance_title(2, 10); // press confirm -> V[0]=1 -> TitleCommon aborts -> MainLoop queued
        cw.advance_title(3);     // next frame runs MainLoop
        require(!cw.unsupported);
        require(cw.global_number(0) == 1);
        require(cw.global_number(1) == 42);
        require(cw.global_number(2) == 77);
        require(cw.awaiting_key());

        // Case 2: Standard op=102 choice menu driven by an auto-start common event.
        Common choice_boot{};
        choice_boot.id = 10;
        choice_boot.name = "ChoiceTitle";
        choice_boot.trigger = 0x21; // auto-start when V[0] == 0
        choice_boot.condition_address = 2000000;
        choice_boot.condition_value = 0;
        choice_boot.program = {
            {102, 0, {2}, {"Start", "Quit"}},
            {401, 0, {2}},
            {121, 1, {2000005, 1, 0, 0}},
            {401, 0, {3}},
            {175, 1, {}},
            {499, 0, {}},
        };
        const auto mt = World::title_common({}, {choice_boot}, {dummy});
        require(mt.continuation != nullptr);
        require(mt.choices.size() == 2);
        require(mt.choices[0].label == "Start" && mt.choices[1].label == "Quit");
    }

    // Command 260 (Download): offline-safe handling and Sys48 initial state.
    {
        Event dl{90, "dl", 0, 0, {Page{}}};
        dl.pages.front().trigger = 1;
        dl.pages.front().commands = {
            // Before any download, Sys48 starts at 1 (idle), not 0 (busy).
            {121, 0, {2000010, 9000048, 0, 0}},
            // Pre-populate \s[2] and \s[3] to confirm command 260 clears them.
            {122, 0, {3000002, 0}, {"stale-v2"}},
            {122, 0, {3000003, 0}, {"stale-v3"}},
            // Startup-phase command 260 (v2 string target) must succeed offline.
            {260, 0, {1, 3000002}, {"https://example.invalid/Campaign.txt", "Data/"}},
            {121, 0, {2000011, 9000048, 0, 0}},
            {121, 0, {2000012, 9000043, 0, 0}},
            {121, 0, {2000013, 9000044, 0, 0}},
            {102, 0, {2}, {"ok", "bad"}},
            {401, 0, {2}},
            // v2 file-target forms (dest = -1 and dest = 0)
            {260, 1, {1, -1}, {"https://example.invalid/a.dat", "Save/tmp.dat"}},
            {260, 1, {0, 0}, {"https://example.invalid/b.dat", "Data/_Net/"}},
            // v3 3-arg / 3-text form targeting \s[3]
            {260, 1, {3, 3000003, 290}, {"https://example.invalid/post", "k=v", ""}},
            {101, 1, {}, {R"([\s[2]][\s[3]][\sys[48]][\sysS[22]])"}},
            {401, 0, {3}},
            // Malformed command 260 (missing args) must still pause as unsupported.
            {260, 1, {1}, {"https://example.invalid/bad"}},
            {499, 0}
        };
        const auto dt = World::title_event(dl, system);
        require(dt.continuation != nullptr);
        require(dt.continuation->global_number(10) == 1);
        require(dt.continuation->global_number(11) == -1);
        require(dt.continuation->global_number(12) == 0);
        require(dt.continuation->global_number(13) == -1);

        auto ok_world = World::choose_title(dt, 0);
        require(!ok_world.unsupported);
        require(ok_world.message == "[][][-1][<<NoData>>]");

        auto bad_world = World::choose_title(dt, 1);
        require(bad_world.unsupported == 260);
    }

    // Command 250 (CDB out-of-range field read/write, unallocated row reset,
    // >10000 row growth, indirect unwritable dest) & Command 150 (18-arg text
    // picture with Multiply blend, simple window pattern=unchanged, Move clamp)
    // & adjacent op=124/121/300/123 semantics.
    {
        auto tw = w;
        tw.dismiss();
        Table scratch;
        scratch.name = "scratch_cdb";
        scratch.fields = {1000, 1001, 2000};
        scratch.defaults = {5, 7, 0};
        scratch.numbers = {{10, 20}};
        scratch.strings = {{"hi"}};
        tw.db.state.push_back(scratch);
        const int cdb_idx = int(tw.db.state.size() - 1);
        tw.player = {0, 1};
        tw.facing = Facing::up;
        tw.place.map.events = {Event{1, "tester", 0, 0, {Page{}}}};
        tw.place.map.events.front().pages.front().trigger = 0;

        // CDB out-of-range field read returns 0 (numeric) / "" (string); OOB write is a no-op.
        tw.place.map.events.front().pages.front().commands = {
            {121, 0, {count, 99, 0, 0}},
            {122, 0, {3000005, 0}, {"nonempty"}},
            {250, 0, {cdb_idx, 0, 100, 0x1000, count}},
            {250, 0, {cdb_idx, 0, 100, 0x1000, 3000005}},
            {250, 0, {cdb_idx, 0, 100, 0x0000, 123}},
            // Unallocated row reset (col == -2) is a no-op.
            {250, 0, {cdb_idx, 50, -2, 0x0000, 0}},
            // CDB write past 10,000 rows (up to 99,999) grows the table.
            {250, 0, {cdb_idx, 10050, 1, 0x0000, 77}},
            {250, 0, {cdb_idx, 10050, 1, 0x1000, count + 1}},
            // Indirect read into read-only character property address (9180016) is a no-op.
            {121, 0, {count + 2, 9180016, 0, 4}},
            {250, 0, {cdb_idx, 0, 0, 0x1001, count + 2}},
            {101, 0, {}, {R"([\v[0]][\s[5]][\v[1]])"}}
        };
        tw.interact();
        require(!tw.unsupported && tw.message == "[0][][77]");
        require(tw.db.state[cdb_idx].numbers.size() == 10051);

        // 18-arg op=150 text picture with Multiply blend (0x1320), simple window
        // with pattern=-1000000, and Move Picture with pattern=0 clamp.
        Event pic_ev{91, "pic_ext", 0, 0, {Page{}}};
        pic_ev.pages.front().trigger = 1;
        pic_ev.pages.front().commands = {
            {121, 0, {2000020, 70, 0, 0}},
            {121, 0, {2000021, 80, 0, 0}},
            {121, 0, {2000022, 90, 0, 0}},
            {150, 0, {0x1320, 50, 0, 1, 1, 1, 200, 320, 260, 100, 0, 0, 0x2000000, 0, 0, 2000020, 2000021, 2000022}, {"shadow"}},
            {150, 0, {0x330, 51, 0, 40, 20, -1000000, 255, 10, 10, 100, -1000000, 0, 0x2000000, 0, 0, 50, 50, 60}, {"<SQUARE>"}},
            {150, 0, {0x410f01, 50, 0, 0, 0, 0, -1000000, 0, 0, -1000000, -1000000, 0, 0x2000000, 0, 0, 80, 80, 100}},
            {102, 0, {1}, {"go"}},
            {401, 0, {2}},
            {499, 0}
        };
        const auto pt = World::title_event(pic_ev, system);
        require(pt.continuation != nullptr && pt.parallel_issues.empty());
        require(pt.initial_pictures.size() == 2);
        require(pt.initial_pictures[0].blend == 3 && pt.initial_pictures[0].pattern == 1);
        require(pt.initial_pictures[1].simple_window && pt.initial_pictures[1].pattern == 1);

        // op=124 layer 1..3 tile tag queries (0x82000, 0x92000, 0xa2000),
        // op=121 32-bit wrapping multiplication, non-numeric string variable atoi -> 0,
        // op=300 extra string args beyond target->strings, op=123 specific key 0x1107.
        tw.dismiss();
        const size_t t1 = tw.set.slots + 1;
        const size_t t2 = tw.set.slots + 2;
        if (tw.set.tags.size() <= t2) tw.set.tags.resize(t2 + 1, 0);
        tw.set.tags[t1] = 17;
        tw.set.tags[t2] = 42;
        tw.place.map.tiles[(size_t(0) * tw.place.map.width + 1) * tw.place.map.height + 1] = 1;
        tw.place.map.tiles[(size_t(1) * tw.place.map.width + 1) * tw.place.map.height + 1] = 2;
        tw.place.map.tiles[(size_t(2) * tw.place.map.width + 1) * tw.place.map.height + 1] = 100000;
        tw.db.common = {{0, "one_str", 1, 1, -1, {
            {122, 0, {3000006, 0}, {R"(\cself[5])"}}
        }}};
        tw.place.map.events.front().pages.front().commands = {
            {124, 0, {count, 0x82000, 1, 1}},
            {124, 0, {count + 1, 0x92000, 1, 1}},
            {124, 0, {count + 2, 0xa2000, 1, 1}},
            // 32-bit wrapping multiplication: 100000 * 100000 wraps cleanly
            {121, 0, {count + 3, 100000, 0, 0}},
            {121, 0, {count + 3, 100000, 0, 0x300}},
            // Non-numeric string variable read as number -> 0
            {122, 0, {3000007, 0}, {"abc"}},
            {121, 0, {count + 4, 3000007, 0, 0}},
            // Extra string argument on named op=300 call (target has strings=1, call passes 2)
            {300, 0, {0, 0x3021, 0, 0, 0}, {"one_str", "first", "extra"}},
            // op=123 specific key with legacy low basic-key bits (0x1107)
            {123, 0, {count + 5, 0x1107, 130}},
            {101, 0, {}, {R"(\v[0] \v[1] \v[2] \v[4] \s[6] \v[5])"}}
        };
        tw.interact();
        require(!tw.unsupported && tw.message == "17 42 0 0 first 0");
        require(tw.global_number(3) == int(uint32_t(100000) * uint32_t(100000)));
    }

    // Writable character coordinate/facing addresses (9100000..9190009),
    // op=124 picture info property 10 (text picture completion), text picture
    // timing control stripping (\sp[N]/\> etc.), and op=122 empty/"Data/" file read.
    {
        auto tw = w;
        tw.dismiss();
        tw.place.map.events.resize(1);
        tw.place.map.events.front().id = 3;
        tw.place.map.events.front().x = 1;
        tw.place.map.events.front().y = 2;
        tw.place.map.events.front().pages.front().commands = {
            // Indirect write to Hero X (9180000), Y (9180001), Facing (9180006)
            {121, 0, {count + 10, 9180000, 0, 4}},
            {121, 0, {count + 10, 7, 0, 20}},       // *9180000 = 7 (flags=16|4)
            {121, 0, {count + 10, 1, 0, 0x104}},    // += 1 -> 9180001
            {121, 0, {count + 10, 9, 0, 20}},       // *9180001 = 9
            {121, 0, {count + 10, 5, 0, 0x104}},    // += 5 -> 9180006
            {121, 0, {count + 10, 6, 0, 20}},       // *9180006 = 6 (right)
            // Direct write to half-tile X (9180002 = 15 -> tile 7, rem 1)
            {121, 0, {9180002, 15, 0, 4}},
            // Indirect write to Map Event 3 X (9100030), Y (9100031), Facing (9100036)
            {121, 0, {count + 11, 9100030, 0, 4}},
            {121, 0, {count + 11, 4, 0, 20}},       // event 3 X = 4
            {121, 0, {count + 11, 1, 0, 0x104}},    // 9100031
            {121, 0, {count + 11, 5, 0, 20}},       // event 3 Y = 5
            {121, 0, {count + 11, 5, 0, 0x104}},    // 9100036
            {121, 0, {count + 11, 8, 0, 20}},       // event 3 facing = 8 (up)
            // Missing event ID write (9100990) is a safe no-op
            {121, 0, {count + 12, 9100990, 0, 4}},
            {121, 0, {count + 12, 3, 0, 20}},
            // Read back via op=124 character info
            {124, 0, {count + 0, 0x1000, -2, 0}},   // hero tile X = 7
            {124, 0, {count + 1, 0x1000, -2, 1}},   // hero tile Y = 9
            {124, 0, {count + 2, 0x1000, -2, 2}},   // hero half X = 15
            {124, 0, {count + 3, 0x1000, -2, 5}},   // hero facing = 6
            {124, 0, {count + 4, 0x1000, 3, 0}},    // event 3 X = 4
            {124, 0, {count + 5, 0x1000, 3, 1}},    // event 3 Y = 5
            {124, 0, {count + 6, 0x1000, 3, 5}},    // event 3 facing = 8
            // op=122 case 5 on empty path and "Data/" returns "<NoFile>" without halting
            {122, 0, {3000010, 0x500}, {""}},
            {122, 0, {3000011, 0x500}, {"Data/"}},
            {101, 0, {}, {R"(\v[0] \v[1] \v[2] \v[3] \v[4] \v[5] \v[6] \s[10] \s[11])"}}
        };
        tw.player = {1, 1};
        tw.facing = Facing::down;
        tw.interact();
        require(!tw.unsupported);
        require(tw.message == "7 9 15 6 4 5 8 <NoFile> <NoFile>");
        require(tw.player == Point{7, 9} && tw.player_half() == Point{15, 18});
        require(tw.facing == Facing::right);

        // Picture property 10 (text picture completion) + text picture \sp/\> stripping
        Event pic_ev{91, "pic10", 0, 0, {Page{}}};
        pic_ev.pages.front().trigger = 1;
        pic_ev.pages.front().commands = {
            // Show text picture #20 with timing controls \sp[18] and \>
            {150, 0, {32, 20, 0, 1, 1, 1, 255, 10, 20, 100, 0}, {R"(\sp[18]\>Hello\w[5]!)"}},
            // Show simple window picture #21 (<SQUARE>)
            {150, 0, {48, 21, 0, 64, 32, 1, 255, 0, 0, 100, 0}, {"<SQUARE>"}},
            // Query property 10 on text picture (1), simple window (-1), missing pic (-1)
            {124, 0, {count + 20, 0x4000, 20, 10}},
            {124, 0, {count + 21, 0x4000, 21, 10}},
            {124, 0, {count + 22, 0x4000, 99, 10}},
            {102, 0, {1}, {"done"}},
            {401, 0, {2}},
            {499, 0}
        };
        const auto pt = World::title_event(pic_ev, system);
        require(pt.continuation != nullptr);
        require(!pt.continuation->unsupported);
        require(pt.continuation->global_number(20) == 1);
        require(pt.continuation->global_number(21) == -1);
        require(pt.continuation->global_number(22) == -1);
        bool found_pic20 = false;
        for (const auto& layer : pt.continuation->layers()) {
            if (layer.id == 20) {
                found_pic20 = true;
                require(layer.text == "Hello!");
            }
        }
        require(found_pic20);
    }

}
int run_save_cli(const std::string& mode, const fs::path& game, const fs::path& save_dir) {
    const fs::path data = game / "Data";
    if (mode == "--save-slot1") {
        fs::create_directories(save_dir);
        auto t = read_title(data, save_dir);
        auto w = World::choose_title(t, 0);
        int f = 0;
        for (int i = 0; i < 60 && w.talking(); ++i) {
            f += 30; w.advance_title(f);
            if (!w.message.empty()) w.interact();
        }
        require(!w.unsupported && w.on_map() && !w.talking());
        require(w.step(Facing::left));
        f += 30; w.advance_title(f);
        w.feed_key(11);
        f += 30; w.advance_title(f);
        for (int k = 0; k < 5; ++k) { w.press(2); f += 15; w.advance_title(f); }
        for (int k = 0; k < 4; ++k) { w.press(10); f += 30; w.advance_title(f); }
        require(!w.unsupported && w.games_saved >= 1);
        std::cout << "SAVED map=" << w.place.map_id << " x=" << w.player.x
                  << " y=" << w.player.y << " gold=" << w.money() << '\n';
        return 0;
    }
    if (mode == "--load-slot1") {
        auto t = read_title(data, save_dir);
        auto w = World::choose_title(t, 1);
        int f = 0;
        for (int k = 0; k < 10 && w.games_loaded == 0; ++k) {
            if (w.awaiting_key()) w.press(10);
            f += 60; w.advance_title(f);
        }
        require(!w.unsupported && w.games_loaded == 1);
        std::cout << "LOADED map=" << w.place.map_id << " x=" << w.player.x
                  << " y=" << w.player.y << " gold=" << w.money() << '\n';
        return 0;
    }
    if (mode == "--lieat-save") {
        DesktopData assets(game);
        fs::create_directories(save_dir);
        auto t = read_title(assets.path(), save_dir);
        auto w = World::choose_title(t, 0);
        int f = 0;
        for (int i = 0; i < 400 && (!w.on_map() || w.place.map_id != 5 || w.talking()); ++i) {
            f += 30; w.advance_title(f);
            if (!w.message.empty()) w.interact();
            else if (w.awaiting_key()) w.press(10);
        }
        require(!w.unsupported && w.on_map() && w.place.map_id == 5 && !w.talking());
        require(w.step(Facing::left));
        f += 30; w.advance_title(f);
        w.feed_key(11);
        f += 60; w.advance_title(f);
        require(!w.unsupported && w.awaiting_key());
        for (int k = 0; k < 2; ++k) { w.press(2); f += 24; w.advance_title(f); }
        for (int k = 0; k < 3; ++k) { w.press(10); f += 24; w.advance_title(f); }
        f += 60; w.advance_title(f);
        require(!w.unsupported && w.games_saved >= 1);
        std::cout << "SAVED map=" << w.place.map_id << " x=" << w.player.x
                  << " y=" << w.player.y << " gold=" << w.money() << '\n';
        return 0;
    }
    if (mode == "--lieat-load") {
        DesktopData assets(game);
        auto t = read_title(assets.path(), save_dir);
        auto w = World::choose_title(t, 1);
        int f = 0;
        for (int k = 0; k < 12 && w.games_loaded == 0; ++k) {
            if (w.awaiting_key()) w.press(10);
            f += 60; w.advance_title(f);
        }
        require(!w.unsupported && w.games_loaded == 1);
        std::cout << "LOADED map=" << w.place.map_id << " x=" << w.player.x
                  << " y=" << w.player.y << " gold=" << w.money() << '\n';
        return 0;
    }
    if (mode == "--trace-custom") {
        DesktopData assets(game);
        auto t = read_title(assets.path(), save_dir);
        require(t.continuation != nullptr);
        World w = *t.continuation;
        int f = 0;
        auto dump = [&](const char* tag) {
            std::cout << tag << " frame=" << w.title_frame()
                      << " on_map=" << w.on_map() << " map=" << w.place.map_id
                      << " talking=" << w.talking() << " wait_key=" << w.awaiting_key()
                      << " unsup=" << w.unsupported << " p_issues=" << w.parallel_issues.size()
                      << " tone=(" << w.title_tone()[0] << "," << w.title_tone()[1] << "," << w.title_tone()[2] << ")"
                      << " layers=" << w.layers().size() << " msg=" << w.message << '\n';
            for (const auto& p : w.layers())
                if (!p.file.empty() || !p.text.empty())
                    std::cout << "  pic id=" << p.id << " op=" << p.alpha(w.title_frame())
                              << " file=" << p.file << '\n';
            if (auto iss = w.issue())
                std::cout << "  issue common=" << iss->common_id << " pc=" << iss->pc << " op=" << iss->opcode << '\n';
        };
        w.advance_title(0, 0);
        dump("init");
        for (int step = 0; step < 6; ++step) {
            f += 60; w.advance_title(f, 10);
            f += 60; w.advance_title(f, 0);
            dump(("step" + std::to_string(step)).c_str());
        }
        return 0;
    }
    return 2;
}
} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    if (argc == 4) {
        try {
            return run_save_cli(utf8(argv[1]), argv[2], argv[3]);
        } catch (const std::exception& ex) {
            std::cerr << ex.what() << '\n';
            return 1;
        }
    }
    if (argc != 2) return 2;
    try {
        test(argv[1]);
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << '\n';
        return 1;
    }
    return 0;
}
