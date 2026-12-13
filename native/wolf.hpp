#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace wolf {
namespace fs = std::filesystem;
using std::uint32_t;
using std::uint8_t;
using Args = std::vector<std::int32_t>;
using ByteDecoder = std::function<std::string(std::span<const std::uint8_t>)>;

void set_text_decoder(ByteDecoder decoder);
std::string decode_text(std::span<const std::uint8_t> bytes);
void set_archive_name_decoder(ByteDecoder decoder);

struct WolfArchiveEntry {
    std::string path;
    std::uint32_t size = 0;
    std::uint32_t stored_size = 0;
    bool directory = false;
};

class WolfArchive {
public:
    struct FilePayload {
        std::uint32_t data_address = 0;
        std::uint32_t data_size = 0;
        std::uint32_t stored_size = 0;
        bool compressed = false;
    };

    static WolfArchive open(const fs::path& path);

    int archive_version() const { return version; }
    const std::string& mode() const { return archive_mode; }
    const std::vector<WolfArchiveEntry>& entries() const { return archive_entries; }

    // Read a decoded file by its slash-separated archive path.
    std::vector<std::uint8_t> read(std::string_view path) const;

    // Materialize a private copy without changing the original archive.
    void extract_to(const fs::path& output) const;

private:
    std::vector<std::uint8_t> bytes;
    std::array<std::uint8_t, 12> key{};
    std::vector<WolfArchiveEntry> archive_entries;
    std::vector<std::size_t> file_entries;
    std::vector<std::optional<FilePayload>> payloads;
    std::string archive_mode;
    std::uint32_t data_start = 0;
    std::uint32_t name_table_start = 0;
    int version = 0;
};

struct Step {
    uint8_t code;
    Args args;
};
struct Route {
    std::array<uint8_t, 6> settings;
    std::vector<Step> steps;
};
struct Command {
    uint32_t opcode;
    uint8_t indent;
    Args args;
    std::vector<std::string> texts;
    std::optional<Route> route;
};
struct Page {
    std::array<uint8_t, 4> conditions{};
    std::array<std::int32_t, 4> variables{}, thresholds{};
    std::int32_t chip = -1;
    uint8_t direction = 2, pattern = 1, opacity = 255;
    uint8_t range_x = 0, range_y = 0;
    std::string graphic;
    uint8_t trigger;
    Route route;
    std::vector<Command> commands;
};
struct Event {
    uint32_t id;
    std::string name;
    uint32_t x, y;
    std::vector<Page> pages;
};
struct Map {
    uint32_t tileset = 0;
    uint32_t width, height, event_count, layers;
    std::vector<uint32_t> tiles; // WOLF stores each layer one column at a time.
    std::vector<Event> events;
    uint32_t tile(uint32_t x, uint32_t y, uint32_t layer) const {
        return tiles.at((size_t(layer) * width + x) * height + y);
    }
};

struct TileSet {
    std::string base;
    std::array<std::string, 32> automatic;
    std::vector<uint32_t> flags;
    uint32_t properties(uint32_t tile) const;
};

fs::path asset(const fs::path& data, std::string name, const char* suffix);
TileSet read_tileset(const fs::path& data, uint32_t index);
struct Table {
    std::string name;
    std::vector<std::string> field_names, row_names;
    Args fields, defaults;
    std::vector<Args> numbers;
    std::vector<std::vector<std::string>> strings;
    int linked_table = -1;
};
struct Common {
    uint32_t id;
    std::string name;
    uint8_t numeric, strings;
    int result;
    std::vector<Command> program;
};
struct GameData {
    std::vector<Table> user, state, system;
    std::vector<Common> common;
    explicit GameData(const fs::path& data);
};

std::string utf8(const fs::path& path);
Map read_map(const fs::path& path, bool full = true);
std::vector<std::string> map_paths(const fs::path& path);

struct Choice {
    std::string label;
    std::vector<Command> commands;
};
std::vector<Choice> read_choices(const std::vector<Command>& commands, size_t& index);
struct TitlePicture {
    int id = 0;
    std::string file;
    int position = 0;
    int x = 0;
    int y = 0;
    int columns = 1;
    int rows = 1;
    int pattern = 1;
    int opacity = 255;
    int scale = 100;
    int angle = 0;
};
struct Title {
    fs::path image;
    std::vector<Choice> choices;
    std::vector<Command> commands;
    std::vector<TitlePicture> initial_pictures;
};
struct Destination {
    std::string name;
    uint32_t x, y;
    Map map;
};
struct Branch {
    std::optional<Destination> target;
    std::vector<std::string> messages;
    std::optional<Args> common_call;
    bool quit = false;
};

Title read_title(const fs::path& data);
Destination transfer(const fs::path& data, const Args& args);
std::string plain_text(const std::string& text);
Branch preview_branch(const fs::path& data, const Choice& choice);
} // namespace wolf
