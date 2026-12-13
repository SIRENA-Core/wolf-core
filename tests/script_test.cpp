#include "world.hpp"
#include <iostream>
#include <source_location>
#include <stdexcept>
#include <utility>

namespace {
using namespace wolf;
void require(bool ok, std::source_location location = std::source_location::current()) {
    if (!ok) throw std::runtime_error("VM test failed at line " + std::to_string(location.line()));
}

void test(const fs::path& root) {
    // Use the sample only to initialize the map and database. All programs below
    // are synthetic, installed into one adjacent event in memory.
    auto data = root / "Data";
    World w(data, transfer(data, {-1, 1, 1, 1}));
    Event event{0, "test", 1, 2, {Page{}}};
    w.place.map.events = {event};
    auto run = [&](std::vector<Command> program) {
        w.dismiss();
        w.place.map.events.front().pages.front().commands = std::move(program);
        w.interact();
    };
    constexpr int count = 2000000;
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
    w.db.common.front().program = {{171, 0}};
    run({{179, 0, {1}}, {210, 1, {500000, 0}}, {498, 0}});
    require(w.unsupported == 171); // cannot break the caller's loop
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
    run({{121, 0, {count, 1, 0, 0x3302}}});
    require(w.unsupported == 121);
    run({{122, 0, {3000000, 0}, {"x"}}, {179, 0, {30}},
         {122, 1, {3000000, 0}, {"\\s[0]\\s[0]"}}, {498, 0}});
    require(w.unsupported == 122);
    run({{180, 0, {5}}, {999, 0}});
    w.dismiss();
    w.update(90000);
    require(!w.talking() && !w.waiting() && !w.unsupported);
}
} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    if (argc != 2) return 2;
    try {
        test(argv[1]);
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << '\n';
        return 1;
    }
    return 0;
}
