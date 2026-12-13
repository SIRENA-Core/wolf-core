#include "wolf.hpp"
#include <lz4.h>

#include <algorithm>
#include <bit>
#include <fstream>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace wolf {
namespace {
constexpr uint32_t max_bytes = 64 * 1024 * 1024;
constexpr uint8_t map_prefix[] = {0,0,0,0,0,0,0,0,0,0,'W','O','L','F','M',0,0x55,0,0,0,0x67,0,0,0,0x69};
constexpr uint8_t db_prefix[] = {0,'W',0,0,'O','L','U','F','M',0,0xc4};

uint32_t little(const uint8_t* b) {
    return b[0] | (uint32_t(b[1]) << 8) | (uint32_t(b[2]) << 16) | (uint32_t(b[3]) << 24);
}

std::vector<uint8_t> unpack(const fs::path& path, std::span<const uint8_t> prefix) {
    std::ifstream in(path, std::ios::binary);
    std::vector<uint8_t> header(prefix.size() + 8);
    if (!in.read(reinterpret_cast<char*>(header.data()), header.size()) ||
        !std::equal(prefix.begin(), prefix.end(), header.begin()))
        throw std::runtime_error("Invalid or unsupported header: " + utf8(path.filename()));
    const auto raw = little(header.data() + prefix.size());
    const auto packed = little(header.data() + prefix.size() + 4);
    if (raw < 4 || raw > max_bytes || !packed || packed > max_bytes)
        throw std::runtime_error("Block size outside limits");
    std::vector<char> compressed(packed);
    if (!in.read(compressed.data(), packed) || in.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Compressed size mismatch");
    std::vector<uint8_t> data(raw);
    if (LZ4_decompress_safe(compressed.data(), reinterpret_cast<char*>(data.data()),
                            int(packed), int(raw)) != int(raw))
        throw std::runtime_error("Invalid LZ4 block");
    return data;
}

struct MapPayload {
    std::vector<uint8_t> data;
    uint32_t version = 0;
};

MapPayload unpack_map(const fs::path& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) throw std::runtime_error("Cannot read map: " + utf8(path.filename()));
    const auto size = in.tellg();
    if (size < std::streampos(25)) throw std::runtime_error("Map header is truncated");
    std::vector<uint8_t> file(static_cast<size_t>(size));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(file.data()), size) ||
        !std::equal(std::begin(map_prefix), std::begin(map_prefix) + 16, file.begin()) ||
        (file[16] != 0 && file[16] != 0x55) || little(file.data() + 20) < 0x64)
        throw std::runtime_error("Invalid or unsupported map header: " + utf8(path.filename()));
    const auto version = little(file.data() + 20);
    if (version == 0x64)
        return {{file.begin() + 25, file.end()}, version};
    if (version < 0x65 || file.size() < 33)
        throw std::runtime_error("Unsupported map version: " + utf8(path.filename()));
    const auto raw = little(file.data() + 25);
    const auto packed = little(file.data() + 29);
    if (raw < 4 || raw > max_bytes || !packed || packed > max_bytes ||
        file.size() != 33ull + packed)
        throw std::runtime_error("Compressed map size mismatch");
    std::vector<uint8_t> data(raw);
    if (LZ4_decompress_safe(reinterpret_cast<const char*>(file.data() + 33),
                            reinterpret_cast<char*>(data.data()), int(packed), int(raw)) != int(raw))
        throw std::runtime_error("Invalid compressed map");
    return {std::move(data), version};
}

class Reader {
    std::span<const uint8_t> bytes;
    size_t pos = 0;
    uint32_t budget = 100'000;
    bool extended = false;

public:
    explicit Reader(std::span<const uint8_t> data, bool extended_format = false)
        : bytes(data), extended(extended_format) {}
    [[noreturn]] void fail(std::string_view reason) const {
        throw std::runtime_error(std::string(reason) + " at unpacked offset " + std::to_string(pos));
    }
    size_t left() const { return bytes.size() - pos; }
    std::span<const uint8_t> take(size_t n) {
        if (n > left()) fail("Truncated data");
        auto result = bytes.subspan(pos, n);
        pos += n;
        return result;
    }
    uint8_t byte() { return take(1)[0]; }
    uint32_t word() { return little(take(4).data()); }
    void expect(uint8_t value) {
        const auto actual = byte();
        if (actual != value)
            fail("Unexpected marker, expected " + std::to_string(value) +
                 ", got " + std::to_string(actual));
    }
    uint32_t records(uint32_t count) {
        if (count > budget) fail("Record limit exceeded");
        budget -= count;
        return count;
    }
    Args args(uint32_t n) {
        Args result;
        result.reserve(n);
        for (uint32_t i = 0; i < n; ++i) result.push_back(std::bit_cast<std::int32_t>(word()));
        return result;
    }
    std::string text() {
        const auto n = word();
        if (!n || n > 1024 * 1024) fail("Bad string length");
        auto s = take(n - 1);
        expect(0);
        try {
            return decode_text(s);
        } catch (const std::exception&) {
            fail("Invalid text encoding");
        }
    }
    Route route() {
        Route result;
        auto settings = take(result.settings.size());
        std::copy(settings.begin(), settings.end(), result.settings.begin());
        for (auto n = records(word()); n; --n) {
            auto code = byte();
            result.steps.push_back({code, args(byte())});
            expect(1);
            expect(0);
        }
        return result;
    }
    Command command() {
        auto count = byte();
        if (!count) fail("Missing opcode");
        Command c;
        c.opcode = word();
        c.args = args(count - 1);
        c.indent = byte();
        for (auto n = records(byte()); n; --n) c.texts.push_back(text());
        auto flag = byte();
        if (flag == 1) c.route = route();
        else if (flag != 0) fail("Unknown route flag");
        if (extended) take(byte());
        return c;
    }
    Page page() {
        Page p;
        expect(0x79);
        p.chip = std::bit_cast<std::int32_t>(word());
        p.graphic = text();
        p.direction = byte();
        p.pattern = byte();
        p.opacity = byte();
        byte(); // blend
        p.trigger = byte();
        for (auto& c : p.conditions) c = byte();
        for (auto& v : p.variables) v = std::bit_cast<std::int32_t>(word());
        for (auto& v : p.thresholds) v = std::bit_cast<std::int32_t>(word());
        p.route = route();
        for (auto n = records(word()); n; --n) p.commands.push_back(command());
        take(5); // page metadata and shadow ID
        p.range_x = byte();
        p.range_y = byte();
        expect(0x7a);
        return p;
    }
    Event event() {
        Event e;
        expect(0x6f);
        if (word() != 12345) fail("Event signature mismatch");
        e.id = word();
        e.name = text();
        e.x = word();
        e.y = word();
        auto pages = records(word());
        take(4);
        while (pages--) e.pages.push_back(page());
        expect(0x70);
        return e;
    }
};
} // namespace

std::string utf8(const fs::path& path) {
    auto s = path.u8string();
    return {reinterpret_cast<const char*>(s.data()), s.size()};
}

Map read_map(const fs::path& path, bool full) {
    const auto payload = unpack_map(path);
    const auto& data = payload.data;
    Reader r(data, payload.version >= 0x67);
    r.text();
    Map map;
    map.tileset = r.word();
    map.width = r.word();
    map.height = r.word();
    map.event_count = r.word();
    map.layers = payload.version >= 0x67 ? r.word() : 3;
    if (payload.version >= 0x67) r.word(); // additional layer metadata
    const auto cells = std::uint64_t(map.width) * map.height;
    if (!cells || !map.layers || !r.left() || cells > (r.left() - 1) / 4 / map.layers)
        r.fail("Invalid map dimensions");
    if (!full) return map;
    map.tiles.resize(static_cast<size_t>(cells * map.layers));
    for (auto& tile : map.tiles) tile = r.word();
    for (auto n = r.records(map.event_count); n; --n) map.events.push_back(r.event());
    r.expect(0x66);
    if (r.left()) r.fail("Trailing map data");
    return map;
}

static std::vector<uint8_t> raw_database(const fs::path& path) {
    const auto bytes = fs::file_size(path);
    if (!bytes || bytes > max_bytes) throw std::runtime_error("Invalid database size");
    std::vector<uint8_t> buffer(static_cast<size_t>(bytes));
    std::ifstream stream(path, std::ios::binary);
    if (!stream.read(reinterpret_cast<char*>(buffer.data()), buffer.size()))
        throw std::runtime_error("Incomplete database");
    return buffer;
}

static void database_header(Reader& r, uint8_t version) {
    for (size_t i = 0; i < std::size(db_prefix) - 1; ++i) r.expect(db_prefix[i]);
    r.expect(version);
}

TileSet read_tileset(const fs::path& data, uint32_t index) {
    const auto bytes = raw_database(asset(data, "BasicData/TileSetData.dat", ".dat"));
    Reader r(bytes);
    database_header(r, 210);
    auto count = r.records(r.word());
    if (index >= count) r.fail("Unknown tileset");
    TileSet selected;
    for (uint32_t i = 0; i < count; ++i) {
        TileSet set;
        r.text(); // name
        set.base = r.text();
        // Automatic slot zero is the transparent chip. The other 31 have filenames.
        for (size_t slot = 1; slot < set.automatic.size(); ++slot)
            set.automatic[slot] = r.text();
        r.expect(0xff);
        r.take(r.word()); // numeric tags
        r.expect(0xff);
        auto n = r.records(r.word());
        if (i == index) {
            set.flags.resize(n);
            for (auto& value : set.flags) value = r.word();
            selected = std::move(set);
        } else {
            r.take(n * 4);
        }
    }
    r.expect(0xcf);
    if (r.left()) r.fail("Unexpected tileset trailer");
    return selected;
}

namespace {
void skip_strings(Reader& r) {
    for (auto n = r.records(r.word()); n; --n) r.text();
}
void skip_numbers(Reader& r) {
    r.take(4 * r.records(r.word()));
}

std::vector<Table> project_tables(const fs::path& path) {
    auto bytes = raw_database(path);
    Reader r(bytes);
    std::vector<Table> result;
    for (auto n = r.records(r.word()); n; --n) {
        auto& t = result.emplace_back();
        t.name = r.text();
        for (auto i = r.records(r.word()); i; --i) t.field_names.push_back(r.text());
        for (auto i = r.records(r.word()); i; --i) t.row_names.push_back(r.text());
        r.text(); // memo
        r.take(r.word());
        skip_strings(r);
        for (auto i = r.records(r.word()); i; --i) skip_strings(r);
        for (auto i = r.records(r.word()); i; --i) skip_numbers(r);
        t.defaults = r.args(r.records(r.word()));
    }
    if (r.left()) r.fail("Unexpected project trailer");
    return result;
}

std::vector<Table> tables(const fs::path& data, const std::string& base, bool compressed) {
    auto result = project_tables(asset(data, base + ".project", ".project"));
    auto path = asset(data, base + ".dat", ".dat");
    const auto bytes = compressed ? unpack(path, db_prefix) : raw_database(path);
    Reader r(bytes);
    if (!compressed) database_header(r, 194);
    if (r.word() != result.size()) r.fail("Database/project mismatch");
    for (auto& t : result) {
        if (r.word() != 0xfffffffeu) r.fail("Invalid table header");
        const auto kind = r.word();
        if (kind >= 20000 && kind < 30000) t.linked_table = int(kind - 20000);
        t.fields = r.args(r.records(r.word()));
        uint32_t numeric = 0, strings = 0;
        for (auto id : t.fields) {
            if (id >= 1000 && id < 2000) ++numeric;
            else if (id >= 2000 && id < 3000) ++strings;
            else r.fail("Unknown database column");
        }
        for (auto rows = r.records(r.word()); rows; --rows) {
            t.numbers.push_back(r.args(numeric));
            auto& row = t.strings.emplace_back();
            for (uint32_t i = 0; i < strings; ++i) row.push_back(r.text());
        }
    }
    r.expect(compressed ? 196 : 194);
    if (r.left()) r.fail("Unexpected table trailer");
    return result;
}

std::vector<Common> common_events(const fs::path& data) {
    constexpr uint8_t prefix[] = {0,'W',0,0,'O','L','U','F','C',0,0x93};
    auto bytes = unpack(asset(data, "BasicData/CommonEvent.dat", ".dat"), prefix);
    Reader r(bytes);
    std::vector<Common> result;
    for (auto n = r.records(r.word()); n; --n) {
        r.expect(0x8e);
        Common c;
        c.id = r.word();
        r.take(9); // trigger and condition
        c.numeric = r.byte();
        c.strings = r.byte();
        c.name = r.text();
        for (auto k = r.records(r.word()); k; --k) c.program.push_back(r.command());
        r.text();
        r.text(); // memo
        r.expect(0x8f);
        skip_strings(r);
        r.take(r.word());
        for (auto i = r.records(r.word()); i; --i) skip_strings(r);
        for (auto i = r.records(r.word()); i; --i) skip_numbers(r);
        skip_numbers(r);
        r.expect(0x90);
        r.word(); // color
        for (int i = 0; i < 100; ++i) r.text();
        r.expect(0x91);
        r.text();
        r.expect(0x92);
        r.text();
        c.result = std::bit_cast<std::int32_t>(r.word());
        r.expect(0x92);
        result.push_back(std::move(c));
    }
    r.expect(0x92);
    if (r.left()) r.fail("Unexpected common event trailer");
    return result;
}
} // namespace

GameData::GameData(const fs::path& data)
    : user(tables(data, "BasicData/DataBase", true)),
      state(tables(data, "BasicData/CDataBase", false)),
      system(tables(data, "BasicData/SysDatabase", true)), common(common_events(data)) {
    // Variable tables linked to a user table can have fewer physical rows.
    for (auto& t : state) {
        if (t.linked_table < 0 || t.numbers.empty()) continue;
        const auto count = user.at(t.linked_table).numbers.size();
        if (count > t.numbers.size()) {
            if (count > 1000000 / std::max<size_t>(1, t.fields.size()))
                throw std::runtime_error("Linked table too large");
            t.numbers.resize(count, Args(t.numbers.front().size()));
            t.strings.resize(count, std::vector<std::string>(t.strings.front().size()));
        }
    }
}

std::vector<std::string> map_paths(const fs::path& path) {
    const auto data = unpack(path, db_prefix);
    Reader r(data);
    if (!r.word() || r.args(3) != Args{-2, 0, 8} ||
        r.args(8) != Args{2000, 1000, 1001, 1002, 1003, 2001, 2002, 2003})
        r.fail("Unsupported map table schema");
    std::vector<std::string> paths;
    for (auto n = r.records(r.word()); n; --n) {
        r.take(16);
        paths.push_back(r.text());
        for (int i = 0; i < 3; ++i) r.text();
    }
    return paths; // later tables are outside the supported subset
}
} // namespace wolf
