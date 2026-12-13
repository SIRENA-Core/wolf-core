#include "wolf.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <iostream>

using nlohmann::json;
namespace fs = std::filesystem;

namespace wolf {
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Step, code, args)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Route, settings, steps)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Command, opcode, indent, args, texts, route)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Page, graphic, trigger, route, commands)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Event, id, name, x, y, pages)

json inspect_map(const fs::path& path, bool full) {
    auto map = read_map(path, full);
    json result = {{"width", map.width}, {"height", map.height},
                   {"events", map.event_count}, {"layers", map.layers}};
    if (full) {
        size_t pages = 0, commands = 0;
        for (const auto& e : map.events) {
            pages += e.pages.size();
            for (const auto& p : e.pages) commands += p.commands.size();
        }
        result["page_count"] = pages;
        result["command_count"] = commands;
        result["event_data"] = map.events;
    }
    return result;
}

json inspect_runtime(const fs::path& data) {
    GameData db(data);
    json opcodes = json::object();
    size_t count = 0;
    for (const auto& event : db.common) {
        for (const auto& cmd : event.program) {
            auto code = std::to_string(cmd.opcode);
            opcodes[code] = opcodes.value(code, 0) + 1;
            ++count;
        }
    }
    return {{"user_tables", db.user.size()}, {"state_tables", db.state.size()},
            {"system_tables", db.system.size()},
            {"common_events", db.common.size()}, {"common_commands", count},
            {"opcodes", opcodes}};
}

json inspect_title(const fs::path& data) {
    const auto title = read_title(data);
    json result = {{"image", utf8(title.image.filename())}, {"choices", json::array()}};
    for (const auto& choice : title.choices) {
        auto b = preview_branch(data, choice);
        json item = {{"label", choice.label}, {"messages", b.messages},
                     {"common_call", b.common_call}, {"quit", b.quit}};
        if (b.target) {
            const auto& t = *b.target;
            item["target"] = {{"name", t.name}, {"x", t.x}, {"y", t.y},
                              {"tiles", t.map.tiles}, {"events", t.map.events}};
        }
        result["choices"].push_back(std::move(item));
    }
    return result;
}

json inspect_archive(const fs::path& path) {
    const auto archive = wolf::WolfArchive::open(path);
    json sample = json::array();
    std::size_t files = 0, directories = 0;
    for (const auto& entry : archive.entries()) {
        if (entry.directory) {
            ++directories;
            continue;
        }
        ++files;
        if (sample.size() < 24)
            sample.push_back({{"path", entry.path}, {"bytes", entry.size},
                              {"stored_bytes", entry.stored_size}});
    }
    json result = {{"bytes", fs::file_size(path)}, {"status", "ok"},
                   {"mode", archive.mode()}, {"archive_version", archive.archive_version()},
                   {"files", files}, {"directories", directories}, {"sample", sample}};
    const auto game_file = std::find_if(archive.entries().begin(), archive.entries().end(),
                                       [](const auto& entry) { return entry.path == "BasicData/Game.dat"; });
    if (game_file != archive.entries().end()) {
        const auto decoded = archive.read(game_file->path);
        result["read_probe"] = {{"path", game_file->path},
                                {"decoded_bytes", decoded.size()},
                                {"matches_header", decoded.size() == game_file->size}};
    }
    const auto compressed_file = std::find_if(
        archive.entries().begin(), archive.entries().end(),
        [](const auto& entry) { return !entry.directory && entry.stored_size < entry.size; });
    if (compressed_file != archive.entries().end()) {
        const auto decoded = archive.read(compressed_file->path);
        result["compressed_probe"] = {{"path", compressed_file->path},
                                      {"decoded_bytes", decoded.size()},
                                      {"matches_header", decoded.size() == compressed_file->size}};
    }
    return result;
}
} // namespace wolf

#ifdef _WIN32
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
try {
    auto option = argc == 3 ? wolf::utf8(argv[2]) : "";
    if (argc < 2 || argc > 3 || (argc == 3 && option != "--events" && option != "--title" &&
                                 option != "--runtime" && option != "--archive"))
        throw std::runtime_error("Usage: wolf-probe GAME [--events|--title|--runtime|--archive]");
    const fs::path game(argv[1]);
    const auto archive_path = fs::is_regular_file(game) ? game : game / "Data.wolf";
    if (option == "--archive") {
        std::cout << wolf::inspect_archive(archive_path).dump() << '\n';
        return 0;
    }
    const auto data = game / "Data";
    if (option == "--title" || option == "--runtime") {
        auto report = option == "--title" ? wolf::inspect_title(data) : wolf::inspect_runtime(data);
        std::cout << report.dump() << '\n';
        return 0;
    }
    json result = json::object();
    if (fs::is_regular_file(archive_path)) {
        try {
            result["archive"] = wolf::inspect_archive(archive_path);
        } catch (const std::exception&) {
            // Keep the lightweight directory probe useful for unknown archive variants.
            result["archive"] = {{"bytes", fs::file_size(archive_path)}, {"status", "unparsed"}};
        }
    }
    int status = 0;
    if (fs::is_regular_file(data / "BasicData/Game.dat") && fs::is_directory(data / "MapData")) {
        auto& maps = result["maps"] = json::object();
        for (const auto& entry : fs::directory_iterator(data / "MapData")) {
            const auto& path = entry.path();
            auto ext = wolf::utf8(path.extension());
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            if (!entry.is_regular_file() || ext != ".mps") continue;
            auto name = wolf::utf8(path.filename());
            try {
                maps[name] = wolf::inspect_map(path, option == "--events");
            } catch (const std::exception& ex) {
                maps[name] = {{"error", ex.what()}};
                status = 1;
            }
        }
    }
    if (result.empty()) throw std::runtime_error("No Data.wolf or supported Data directory");
    std::cout << result.dump() << '\n';
    return status;
} catch (const std::exception& ex) {
    std::cerr << ex.what() << '\n';
    return 2;
}
