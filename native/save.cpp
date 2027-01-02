#include "world.hpp"
#include <lz4.h>

#include <algorithm>
#include <bit>
#include <fstream>
#include <limits>
#include <random>
#include <stdexcept>
#include <utility>

namespace wolf {
namespace {
constexpr size_t max_bytes = 16*1024*1024;
constexpr size_t max_slots = 256;
constexpr uint32_t format = 0x01534357; // WCS, version 1. Not a native Game.exe save.
uint64_t hash_bytes(std::string_view data) {
    uint64_t hash = 14695981039346656037ull;
    for (unsigned char byte : data) hash = (hash ^ byte)*1099511628211ull;
    return hash;
}

struct Writer {
    std::vector<uint8_t> bytes;
    void word(uint32_t v) {
        if (bytes.size() > max_bytes-4) throw std::length_error("Save too large");
        for (int i=0; i<4; ++i) bytes.push_back(uint8_t(v >> (8*i)));
    }
    void size(size_t count) {
        if (count > max_bytes) throw std::length_error("Save field too large");
        word(uint32_t(count));
    }
    void text(const std::string& v) {
        size(v.size());
        if (v.size() > max_bytes-bytes.size()) throw std::length_error("Save too large");
        bytes.insert(bytes.end(),v.begin(),v.end());
    }
};

struct Reader {
    std::span<const uint8_t> bytes;
    uint32_t word() {
        if (bytes.size() < 4) throw std::runtime_error("Short save");
        uint32_t v = 0;
        for (int i=0; i<4; ++i) v |= uint32_t(bytes[i]) << (8*i);
        bytes = bytes.subspan(4);
        return v;
    }
    int number() { return std::bit_cast<int32_t>(word()); }
    uint32_t count(size_t limit) {
        auto n = word();
        if (n > limit) throw std::runtime_error("Invalid save count");
        return n;
    }
    std::string text() {
        const auto size = count(1<<20);
        if (size > bytes.size()) throw std::runtime_error("Short save string");
        std::string v(reinterpret_cast<const char*>(bytes.data()),size);
        bytes = bytes.subspan(size);
        return v;
    }
    void match(size_t n) {
        if (word() != n) throw std::runtime_error("Save layout mismatch");
    }
};

fs::path slot_file(const fs::path& directory, const std::string& key) {
    return directory / (std::to_string(hash_bytes(key)) + ".wcs");
}

uint32_t checksum(std::span<const uint8_t> data) {
    return uint32_t(hash_bytes({reinterpret_cast<const char*>(data.data()),data.size()}));
}
} // namespace

fs::path game_save_dir(const fs::path& base, const fs::path& game) {
    if (base.empty()) return {};
    auto root = fs::weakly_canonical(game);
    if (fs::is_regular_file(root)) root = root.parent_path();
    return base / std::to_string(hash_bytes(utf8(root)));
}

std::string World::save_key(int raw) {
    if (auto* name = string_variable(raw)) {
        auto key = *name;
        std::replace(key.begin(),key.end(),'\\','/');
        if (key.empty() || key.size()>1024 || key.front()=='/' ||
            key.find("..")!=std::string::npos || key.find(':')!=std::string::npos ||
            key.find('\0')!=std::string::npos) return {};
        return key;
    }
    const int slot = value(raw);
    if (slot < 0) return {};
    return "Save/SaveData" + std::string(slot<10 ? "0" : "") + std::to_string(slot) + ".sav";
}

bool World::fetch_slot(const std::string& key) try {
    if (save_dir.empty() || slots.contains(key)) return true;
    const auto file = slot_file(save_dir,key);
    if (!fs::exists(file)) return true;
    if (slots.size() >= max_slots || fs::is_symlink(file) || !fs::is_regular_file(file)) return false;
    const auto size = fs::file_size(file);
    if (size < 16 || size > max_bytes) return false;
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    std::ifstream in(file,std::ios::binary);
    if (!in.read(reinterpret_cast<char*>(bytes.data()),std::streamsize(size))) return false;
    Reader r{bytes};
    r.match(format);
    auto expected = r.word();
    if (expected != checksum(r.bytes) || r.text() != key) return false;
    SaveSlot slot;
    for (auto i=r.count(200000); i; --i) {
        const int address = r.number();
        if (!(address >= 2000000 && address < 3000000) &&
            !(address >= 9000000 && address < 9001000) &&
            !(address >= 15000000 && address < 16000000 && (address % 100 < 5 || address % 100 > 9)) &&
            !(address >= 1100000000 && address < 1200000000)) return false;
        slot.numbers.emplace(address,r.number());
    }
    for (auto i=r.count(100000); i; --i) {
        const int address = r.number();
        if (!(address >= 3000000 && address < 3100000) &&
            !(address >= 9900000 && address < 9901000) &&
            !(address >= 15000000 && address < 16000000 && address % 100 >= 5 && address % 100 <= 9) &&
            !(address >= 1100000000 && address < 1200000000)) return false;
        slot.texts.emplace(address,r.text());
    }
    slot.state.assign(r.bytes.begin(),r.bytes.end());
    slots.emplace(key,std::move(slot));
    return true;
} catch (const std::exception&) { return false; }

bool World::store_slot(const std::string& key, SaveSlot slot) try {
    if (key.empty() || (!slots.contains(key) && slots.size() >= max_slots) ||
        slot.numbers.size()>200000 || slot.texts.size()>100000) return false;
    Writer output;
    output.word(format);
    output.word(0);
    output.text(key);
    output.size(slot.numbers.size());
    for (const auto& [address,v] : slot.numbers) { output.word(address); output.word(v); }
    output.size(slot.texts.size());
    for (const auto& [address,v] : slot.texts) { output.word(address); output.text(v); }
    auto& bytes = output.bytes;
    if (slot.state.size() > max_bytes-bytes.size()) return false;
    bytes.insert(bytes.end(),slot.state.begin(),slot.state.end());
    if (!save_dir.empty()) {
        fs::create_directories(save_dir);
        if (fs::is_symlink(save_dir)) return false;
        const uint32_t sum = checksum(std::span<const uint8_t>(bytes).subspan(8));
        for (int i=0; i<4; ++i) bytes[4+i] = uint8_t(sum >> (8*i));
        const auto file = slot_file(save_dir,key);
        const auto tmp = save_dir / (std::to_string(std::random_device{}()) + ".tmp");
        if (fs::exists(tmp) || fs::is_symlink(tmp) || fs::is_symlink(file)) return false;
        std::ofstream out(tmp,std::ios::binary);
        if (!out) return false;
        out.write(reinterpret_cast<const char*>(bytes.data()),std::streamsize(bytes.size()));
        out.close();
        std::error_code error;
        if (out) fs::rename(tmp,file,error);
        if (!out || error) {
            fs::remove(tmp,error);
            return false;
        }
    }
    slots.insert_or_assign(key,std::move(slot));
    return true;
} catch (const std::exception&) { return false; }

bool World::read_save_db_cell(const SaveSlot& slot, int address,
                              int* num_out, std::string* str_out) const try {
    if (slot.state.empty()) return false;
    Reader r{slot.state};
    r.word(); // version
    r.number(); r.count(20000); r.count(20000); r.number(); // map, x, y, dir
    r.text(); // hero
    for (auto i = r.count(16); i; --i) r.text(); // followers
    for (int k = 0; k < 12; ++k) r.word(); // flags + tone[3]
    std::map<int, std::string> saved_sys_str;
    for (auto i = r.count(1000); i; --i) {
        const int id = r.count(999);
        saved_sys_str.emplace(id, r.text());
    }
    if (address >= 9900000 && address < 9901000) {
        if (!str_out) return false;
        const auto it = saved_sys_str.find(address - 9900000);
        *str_out = it != saved_sys_str.end() ? it->second : std::string{};
        return true;
    }
    const bool is_common = address >= 15000000 && address < 16000000;
    if (!is_common && (address < 1100000000 || address >= 1200000000)) return false;
    const size_t target_table = size_t(address / 1000000 % 100);
    const size_t target_row = size_t(address / 100 % 10000);
    const size_t target_field = size_t(address % 100);
    if (!is_common && (target_table >= db.state.size() || target_field >= db.state[target_table].fields.size()))
        return false;
    const int key = is_common ? 0 : db.state[target_table].fields[target_field];
    const bool is_str = key >= 2000;
    for (auto i = r.count(100000); i; --i) {
        r.text(); r.word();
        for (int k = 0; k < 10; ++k) r.number();
    }
    const size_t table_count = r.count(1000);
    for (size_t t = 0; t < table_count; ++t) {
        const size_t n_rows = r.count(100000);
        for (size_t row = 0; row < n_rows; ++row) {
            const size_t n_cols = r.count(10000);
            for (size_t col = 0; col < n_cols; ++col) {
                const int val = r.number();
                if (!is_common && !is_str && t == target_table && row == target_row && col == size_t(key - 1000)) {
                    if (num_out) *num_out = val;
                    return true;
                }
            }
        }
        const size_t s_rows = r.count(100000);
        for (size_t row = 0; row < s_rows; ++row) {
            const size_t s_cols = r.count(10000);
            for (size_t col = 0; col < s_cols; ++col) {
                auto val = r.text();
                if (!is_common && is_str && t == target_table && row == target_row && col == size_t(key - 2000)) {
                    if (str_out) *str_out = std::move(val);
                    return true;
                }
            }
        }
    }
    if (is_common && !r.bytes.empty()) {
        const uint32_t cid = uint32_t((address - 15000000) / 100);
        const int index = address % 100;
        for (auto i = r.count(10000); i; --i) {
            const uint32_t owner = r.word();
            for (int k=0; k<100; ++k) {
                const int value = r.number();
                if (owner == cid && num_out && k == index) {
                    *num_out = value;
                    return true;
                }
            }
        }
        for (auto i = r.count(10000); i; --i) {
            const uint32_t owner = r.word();
            for (int k=5; k<10; ++k) {
                auto value = r.text();
                if (owner == cid && str_out && k == index) {
                    *str_out = std::move(value);
                    return true;
                }
            }
        }
    }
    return false;
} catch (const std::exception&) { return false; }

bool World::game_save(const Command& cmd) try {
    const auto& args = cmd.args;
    if (args.size()!=2 || (args[0]!=0 && args[0]!=1)) return false;
    const auto key = save_key(args[1]);
    if (key.empty()) return false;
    if (args[0] == 0) {
        if (!on_map() || place.map_id < 0) return false;
        SaveSlot slot;
        slot.numbers = globals;
        sync_runtime_system();
        for (const auto& [id,number] : sys) slot.numbers[9000000+id] = number;
        for (int id : {28,29,30,77,78,79,80,81,82})
            slot.numbers[9000000+id] = runtime_system_value(id);
        for (const auto& [id,text] : strings) slot.texts[3000000+id] = text;
        Writer out;
        out.word(config.version);
        out.word(place.map_id);
        const auto half = player_half();
        out.word(half.x); out.word(half.y); out.word(int(facing));
        out.text(hero);
        out.size(followers.size());
        for (const auto& file : followers) out.text(file);
        out.word(party_hidden); out.word(motion.opacity); out.word(motion.speed);
        out.word(motion.width); out.word(motion.pattern); out.word(int(motion.animate) | (motion.idle ? 2 : 0) | ((motion.animation_speed+1)<<2));
        out.word(motion.through); out.word(motion.fixed); out.word(motion.above);
        for (const int channel : effects.screen_tone()) out.word(channel);
        out.size(system_strings.size());
        for (const auto& [id,text] : system_strings) { out.word(id); out.text(text); }
        out.size(locals.size());
        for (const auto& [owner,values] : locals) {
            out.text(owner.first); out.word(owner.second);
            for (int number : values) out.word(number);
        }
        out.size(db.state.size());
        for (const auto& table : db.state) {
            out.size(table.numbers.size());
            for (const auto& row : table.numbers) {
                out.size(row.size());
                for (int v : row) out.word(v);
            }
            out.size(table.strings.size());
            for (const auto& row : table.strings) {
                out.size(row.size());
                for (const auto& v : row) out.text(v);
            }
        }
        out.size(common_values.size());
        for (const auto& [cid, vals] : common_values) {
            out.word(cid);
            for (int v : vals) out.word(v);
        }
        out.size(common_strings.size());
        for (const auto& [cid, strs] : common_strings) {
            out.word(cid);
            for (const auto& s : strs) out.text(s);
        }
        // Optional WCS tail. A fade is visual only, the event is already
        // inactive. Older slots that end after the common variables still load.
        if (!erased_events.empty() || motion.height_offset) {
            out.size(erased_events.size());
            for (const auto& entry : erased_events) out.word(entry.first);
        }
        if (motion.height_offset) out.word(motion.height_offset);
        slot.state = std::move(out.bytes);
        if (!store_slot(key,std::move(slot))) return false;
        ++games_saved;
        return true;
    }
    if (!fetch_slot(key)) return false;
    auto found = slots.find(key);
    if (found == slots.end()) return true; // loading an absent slot continues the caller
    const auto& slot = found->second;
    if (slot.state.empty()) return false;

    // Parse into independent state. Event programs come only from the game,
    // and a successful load never returns to the caller's instruction stack.
    Reader r{slot.state};
    r.match(config.version);
    const int map = r.number();
    const int x = r.count(20000), y = r.count(20000);
    const int direction = r.number();
    if (direction < 2 || direction > 8 || direction%2) return false;
    World restored(data,transfer(data,{-1,x/2,y/2,map}));
    restored.facing = Facing(direction);
    restored.motion.remainder = {x%2,y%2};
    restored.hero = r.text();
    for (auto i=r.count(16); i; --i) restored.followers.push_back(r.text());
    restored.party_hidden = r.count(1)!=0;
    restored.motion.opacity = r.count(255);
    restored.motion.speed = r.count(6);
    restored.motion.width = r.count(2);
    restored.motion.pattern = r.count(4);
    const int animation = r.count(31);
    restored.motion.animate = (animation & 1)!=0;
    restored.motion.idle = (animation & 2)!=0;
    restored.motion.idle_start = clock;
    if (animation >> 2) restored.motion.animation_speed = (animation >> 2)-1;
    restored.motion.through = r.count(1)!=0;
    restored.motion.fixed = r.count(1)!=0;
    restored.above_tiles = restored.motion.above = r.count(1)!=0;
    for (auto& channel : restored.effects.tone_to) channel = r.count(200);
    restored.effects.tone_from = restored.effects.tone_to;
    for (auto i=r.count(1000); i; --i) {
        const int id = r.count(999);
        restored.system_strings.emplace(id,r.text());
    }
    for (auto i=r.count(100000); i; --i) {
        auto name = r.text();
        const auto id = r.word();
        auto& values = restored.locals[{std::move(name),id}];
        for (auto& v : values) v = r.number();
    }
    r.match(restored.db.state.size());
    for (auto& table : restored.db.state) {
        r.match(table.numbers.size());
        for (auto& row : table.numbers) {
            r.match(row.size());
            for (auto& v : row) v = r.number();
        }
        r.match(table.strings.size());
        for (auto& row : table.strings) {
            r.match(row.size());
            for (auto& v : row) v = r.text();
        }
    }
    if (!r.bytes.empty()) {
        for (auto i = r.count(10000); i; --i) {
            const uint32_t cid = r.word();
            auto& vals = restored.common_values[cid];
            for (int& v : vals) v = r.number();
        }
        for (auto i = r.count(10000); i; --i) {
            const uint32_t cid = r.word();
            auto& strs = restored.common_strings[cid];
            for (auto& s : strs) s = r.text();
        }
    }
    if (!r.bytes.empty()) {
        const auto& events = restored.place.map.events;
        const auto count = r.count(events.size());
        for (size_t i = 0; i < count; ++i) {
            if (!restored.erased_events.try_emplace(r.word()).second) return false;
        }
        size_t matches = 0;
        for (const auto& event : events) matches += restored.erased_events.contains(event.id);
        if (matches != count) return false;
        if (!r.bytes.empty()) {
            restored.motion.height_offset = r.number();
            if (restored.motion.height_offset < -32767 || restored.motion.height_offset > 32767 ||
                !r.bytes.empty()) return false;
        }
    }
    int loaded_playtime = -1, loaded_millis = 0;
    for (const auto& [address,v] : slot.numbers) {
        if (address == 9000029) { loaded_playtime = v; continue; }
        if (address == 9000030) { loaded_millis = v; continue; }
        if (address >= 15000000 && address < 16000000)
            restored.common_values[uint32_t((address - 15000000) / 100)][address % 100] = v;
        else if (address>=9000000) restored.sys[address-9000000] = v;
        else restored.globals[address] = v;
    }
    for (const auto& [address,v] : slot.texts) {
        if (address >= 15000000 && address < 16000000)
            restored.common_strings[uint32_t((address - 15000000) / 100)][address % 100 - 5] = v;
        else restored.strings[address-3000000] = v;
    }
    restored.save_dir = save_dir;
    restored.games_saved = games_saved;
    restored.games_loaded = games_loaded+1;
    restored.clock = restored.effects.now = clock;
    restored.choice_frame = choice_frame;
    if (loaded_playtime >= 0) {
        const int64_t saved_frames = int64_t(std::max(loaded_playtime, 0)) * 60 +
            int64_t(std::clamp(loaded_millis, 0, 999)) * 60 / 1000;
        restored.playtime_offset_frames = saved_frames - restored.playtime_frames();
    }
    restored.epoch_frame = epoch_frame;
    restored.host_epoch = host_epoch;
    restored.automatic_pages.clear();
    restored.check_automatic = true;
    restored.slots = std::move(slots);
    *this = std::move(restored);
    return true;
} catch (const std::exception&) { return false; }

namespace {
std::array<uint8_t, 128> native_mt_key(uint32_t seed) {
    std::array<uint32_t, 624> state{};
    state[0] = seed;
    for (size_t i = 1; i < 624; ++i)
        state[i] = 1812433253u * (state[i - 1] ^ (state[i - 1] >> 30)) + uint32_t(i);
    for (size_t i = 0; i < 624; ++i) {
        const uint32_t y = (state[i] & 0x80000000u) | (state[(i + 1) % 624] & 0x7fffffffu);
        state[i] = state[(i + 397) % 624] ^ (y >> 1) ^ ((y & 1u) ? 0x9908b0dfu : 0u);
    }
    std::array<uint8_t, 128> out{};
    for (size_t i = 0; i < 128; ++i) {
        uint32_t y = state[i];
        y ^= y >> 11;
        y ^= (y << 7) & 0x9d2c5680u;
        y ^= (y << 15) & 0xefc60000u;
        y ^= y >> 18;
        out[i] = uint8_t(y & 0xffu);
    }
    return out;
}

uint32_t native_seed(const uint8_t* h) {
    uint32_t s = (uint32_t(h[0]) << 16) | (uint32_t(h[1]) << 8) | uint32_t(h[5]);
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}
} // namespace

NativeSaveEnvelope decode_native_save(std::span<const uint8_t> input) {
    if (input.size() < 139 || input.size() > max_bytes)
        throw std::runtime_error("Native save format 3 size outside bounds");
    if (input[8] != 3 || input[6] != 85)
        throw std::runtime_error("Only native save format 3 with UTF-8 strings is supported");
    std::vector<uint8_t> bytes(input.begin(), input.end());
    const size_t a = 20 + size_t(bytes[11]) % 30;
    const size_t b = 80 + size_t(bytes[14]) % 40;
    for (size_t i = 0; i < 20; ++i) std::swap(bytes[a + i], bytes[b + i]);
    const auto key = native_mt_key(native_seed(bytes.data()));
    for (size_t i = 20; i < bytes.size(); ++i) bytes[i] ^= key[i % 128];
    const auto le32 = [&](size_t off) {
        return uint32_t(bytes[off]) | (uint32_t(bytes[off + 1]) << 8) |
               (uint32_t(bytes[off + 2]) << 16) | (uint32_t(bytes[off + 3]) << 24);
    };
    const size_t expanded = le32(20);
    const size_t compressed = le32(24);
    if (expanded > max_bytes || compressed != bytes.size() - 28)
        throw std::runtime_error("Invalid native save compressed sizes");
    std::vector<uint8_t> decoded(expanded);
    if (LZ4_decompress_safe(reinterpret_cast<const char*>(bytes.data() + 28),
                            reinterpret_cast<char*>(decoded.data()),
                            int(compressed), int(expanded)) != int(expanded))
        throw std::runtime_error("Invalid native save LZ4 payload");
    if (decoded.size() < 6 || decoded[0] != 25)
        throw std::runtime_error("Native save opening marker missing");
    const int16_t n = int16_t(uint16_t(decoded[1]) | (uint16_t(decoded[2]) << 8));
    if (n <= 0 || 5 + size_t(n) > decoded.size())
        throw std::runtime_error("Invalid native save identity length");
    const size_t end = 3 + size_t(n);
    if (decoded[end - 1] != 0 ||
        std::find(decoded.begin() + 3, decoded.begin() + ptrdiff_t(end - 1), 0) != decoded.begin() + ptrdiff_t(end - 1))
        throw std::runtime_error("Native save identity is not NUL-terminated");
    NativeSaveEnvelope env;
    env.identity.assign(reinterpret_cast<const char*>(decoded.data() + 3), size_t(n - 1));
    env.version = uint16_t(decoded[end]) | (uint16_t(decoded[end + 1]) << 8);
    if (env.version > 159)
        throw std::runtime_error("Native save version exceeds engine limit 159");
    env.snapshot.assign(decoded.begin() + ptrdiff_t(end + 2), decoded.end());
    std::copy_n(input.begin(), 20, env.header.begin());
    return env;
}

std::vector<uint8_t> encode_native_save(const NativeSaveEnvelope& env) {
    if (env.header[8] != 3 || env.header[6] != 85 || (env.version != 158 && env.version != 159))
        throw std::runtime_error("Native save encode requires UTF-8 format-3 version 158/159 header");
    if (env.identity.size() + 1 > 32767 || env.identity.find('\0') != std::string::npos)
        throw std::runtime_error("Invalid native save identity");
    std::vector<uint8_t> plain;
    plain.reserve(5 + env.identity.size() + 1 + env.snapshot.size());
    plain.push_back(25);
    const auto id_len = uint16_t(env.identity.size() + 1);
    plain.push_back(uint8_t(id_len & 0xffu));
    plain.push_back(uint8_t((id_len >> 8) & 0xffu));
    plain.insert(plain.end(), env.identity.begin(), env.identity.end());
    plain.push_back(0);
    plain.push_back(uint8_t(env.version & 0xffu));
    plain.push_back(uint8_t((env.version >> 8) & 0xffu));
    plain.insert(plain.end(), env.snapshot.begin(), env.snapshot.end());
    if (plain.size() > max_bytes - 100000)
        throw std::runtime_error("Native save encoded size bound exceeded");
    const int bound = LZ4_compressBound(int(plain.size()));
    std::vector<uint8_t> compressed(size_t(bound > 0 ? bound : 0));
    const int written = LZ4_compress_default(reinterpret_cast<const char*>(plain.data()),
                                             reinterpret_cast<char*>(compressed.data()),
                                             int(plain.size()), bound);
    if (written <= 0) throw std::runtime_error("Native save LZ4 compression failed");
    compressed.resize(size_t(written));
    std::vector<uint8_t> bytes(env.header.begin(), env.header.end());
    auto push_le32 = [&](uint32_t v) {
        for (int i = 0; i < 4; ++i) bytes.push_back(uint8_t((v >> (8 * i)) & 0xffu));
    };
    push_le32(uint32_t(plain.size()));
    push_le32(uint32_t(compressed.size()));
    bytes.insert(bytes.end(), compressed.begin(), compressed.end());
    if (bytes.size() < 139)
        throw std::runtime_error("Native save encoded payload too short for format-3 swap");
    const auto key = native_mt_key(native_seed(bytes.data()));
    for (size_t i = 20; i < bytes.size(); ++i) bytes[i] ^= key[i % 128];
    const size_t a = 20 + size_t(bytes[11]) % 30;
    const size_t b = 80 + size_t(bytes[14]) % 40;
    for (size_t i = 0; i < 20; ++i) std::swap(bytes[a + i], bytes[b + i]);
    return bytes;
}

namespace {
constexpr uint32_t native_snapshot_magic = 0x31534E57u; // "WNS1"
constexpr uint32_t native_snapshot_schema = 1u;
constexpr uint32_t native_snapshot_flag_mask = 0x0Fu;
constexpr size_t native_snapshot_max_pad = 1024;
constexpr size_t native_snapshot_max_graphic = 4096;
constexpr size_t native_snapshot_max_text = 1u << 20;

void validate_native_save_snapshot(const NativeSaveSnapshot& s) {
    if (s.map_id < 0 || s.map_id > 99999)
        throw std::runtime_error("Native save snapshot map_id out of range");
    if (s.hero_half_x < 0 || s.hero_half_x > 20000 || s.hero_half_y < 0 || s.hero_half_y > 20000)
        throw std::runtime_error("Native save snapshot hero coordinates out of range");
    if (s.facing != 2 && s.facing != 4 && s.facing != 6 && s.facing != 8)
        throw std::runtime_error("Native save snapshot facing out of range");
    if (s.playtime_seconds < 0)
        throw std::runtime_error("Native save snapshot playtime_seconds negative");
    if (s.playtime_millis < 0 || s.playtime_millis > 999)
        throw std::runtime_error("Native save snapshot playtime_millis out of range");
    if (s.hero_graphic.size() > native_snapshot_max_graphic)
        throw std::runtime_error("Native save snapshot hero_graphic too long");
    if (s.followers.size() > 16)
        throw std::runtime_error("Native save snapshot follower count exceeds limit");
    for (const auto& f : s.followers) {
        if (f.size() > native_snapshot_max_graphic)
            throw std::runtime_error("Native save snapshot follower graphic too long");
    }
    for (int channel : s.screen_tone) {
        if (channel < 0 || channel > 200)
            throw std::runtime_error("Native save snapshot screen_tone out of range");
    }
    if (s.motion_opacity < 0 || s.motion_opacity > 255)
        throw std::runtime_error("Native save snapshot motion_opacity out of range");
    if (s.motion_speed < 0 || s.motion_speed > 6)
        throw std::runtime_error("Native save snapshot motion_speed out of range");
    if (s.globals.size() > 200000)
        throw std::runtime_error("Native save snapshot globals count exceeds limit");
    for (const auto& [addr, val] : s.globals) {
        (void)val;
        if (addr < 2000000 || addr >= 3000000)
            throw std::runtime_error("Native save snapshot global address out of range");
    }
    if (s.strings.size() > 100000)
        throw std::runtime_error("Native save snapshot strings count exceeds limit");
    for (const auto& [addr, text] : s.strings) {
        if (addr < 3000000 || addr >= 3100000)
            throw std::runtime_error("Native save snapshot string address out of range");
        if (text.size() > native_snapshot_max_text)
            throw std::runtime_error("Native save snapshot string value too long");
    }
    if (s.system_vars.size() > 1000)
        throw std::runtime_error("Native save snapshot system_vars count exceeds limit");
    for (const auto& [id, val] : s.system_vars) {
        (void)val;
        if (id < 0 || id >= 1000)
            throw std::runtime_error("Native save snapshot system variable id out of range");
    }
    if (s.system_strings.size() > 1000)
        throw std::runtime_error("Native save snapshot system_strings count exceeds limit");
    for (const auto& [id, text] : s.system_strings) {
        if (id < 0 || id >= 1000)
            throw std::runtime_error("Native save snapshot system string id out of range");
        if (text.size() > native_snapshot_max_text)
            throw std::runtime_error("Native save snapshot system string value too long");
    }
}
} // namespace

std::vector<uint8_t> encode_native_save_snapshot(const NativeSaveSnapshot& snapshot) {
    validate_native_save_snapshot(snapshot);
    Writer out;
    out.word(native_snapshot_magic);
    out.word(native_snapshot_schema);
    out.word(0); // checksum placeholder at byte offset 8..11
    out.word(std::bit_cast<uint32_t>(snapshot.map_id));
    out.word(std::bit_cast<uint32_t>(snapshot.hero_half_x));
    out.word(std::bit_cast<uint32_t>(snapshot.hero_half_y));
    out.word(std::bit_cast<uint32_t>(snapshot.facing));
    out.word(std::bit_cast<uint32_t>(snapshot.playtime_seconds));
    out.word(std::bit_cast<uint32_t>(snapshot.playtime_millis));
    out.text(snapshot.hero_graphic);
    out.size(snapshot.followers.size());
    for (const auto& f : snapshot.followers) out.text(f);
    const uint32_t flags = (snapshot.party_hidden ? 1u : 0u) |
                           (snapshot.motion_through ? 2u : 0u) |
                           (snapshot.motion_fixed ? 4u : 0u) |
                           (snapshot.motion_above ? 8u : 0u);
    out.word(flags);
    out.word(uint32_t(snapshot.motion_opacity));
    out.word(uint32_t(snapshot.motion_speed));
    for (int channel : snapshot.screen_tone) out.word(uint32_t(channel));
    out.size(snapshot.globals.size());
    for (const auto& [addr, val] : snapshot.globals) {
        out.word(std::bit_cast<uint32_t>(addr));
        out.word(std::bit_cast<uint32_t>(val));
    }
    out.size(snapshot.strings.size());
    for (const auto& [addr, text] : snapshot.strings) {
        out.word(std::bit_cast<uint32_t>(addr));
        out.text(text);
    }
    out.size(snapshot.system_vars.size());
    for (const auto& [id, val] : snapshot.system_vars) {
        out.word(std::bit_cast<uint32_t>(id));
        out.word(std::bit_cast<uint32_t>(val));
    }
    out.size(snapshot.system_strings.size());
    for (const auto& [id, text] : snapshot.system_strings) {
        out.word(std::bit_cast<uint32_t>(id));
        out.text(text);
    }
    // Small snapshots compress tightly under LZ4 and may fall below the 139-byte
    // minimum required by the Format 3 envelope swap. Append a deterministic
    // incompressible pad block when the body is small.
    const size_t pad_len = out.bytes.size() < 256 ? 128 : 0;
    out.size(pad_len);
    if (pad_len > 0) {
        uint32_t state = checksum(std::span<const uint8_t>(out.bytes).subspan(12)) ^ 0x9E3779B9u;
        if (state == 0) state = 0xA5A55A5Au;
        for (size_t i = 0; i < pad_len; ++i) {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            out.bytes.push_back(uint8_t(state & 0xffu));
        }
    }
    const uint32_t sum = checksum(std::span<const uint8_t>(out.bytes).subspan(12));
    for (int i = 0; i < 4; ++i) out.bytes[8 + size_t(i)] = uint8_t((sum >> (8 * i)) & 0xffu);
    return out.bytes;
}

NativeSaveSnapshot decode_native_save_snapshot(std::span<const uint8_t> snapshot) {
    if (snapshot.size() < 12 || snapshot.size() > max_bytes)
        throw std::runtime_error("Native save snapshot size outside bounds");
    Reader r{snapshot};
    if (r.word() != native_snapshot_magic)
        throw std::runtime_error("Unrecognized native save snapshot magic");
    if (r.word() != native_snapshot_schema)
        throw std::runtime_error("Unsupported native save snapshot schema version");
    const uint32_t expected_sum = r.word();
    if (expected_sum != checksum(r.bytes))
        throw std::runtime_error("Native save snapshot checksum mismatch");
    NativeSaveSnapshot out;
    out.map_id = r.number();
    out.hero_half_x = r.number();
    out.hero_half_y = r.number();
    out.facing = r.number();
    out.playtime_seconds = r.number();
    out.playtime_millis = r.number();
    out.hero_graphic = r.text();
    const auto follower_count = r.count(16);
    out.followers.reserve(follower_count);
    for (uint32_t i = 0; i < follower_count; ++i) out.followers.push_back(r.text());
    const uint32_t flags = r.word();
    if ((flags & ~native_snapshot_flag_mask) != 0)
        throw std::runtime_error("Native save snapshot has unknown flag bits");
    out.party_hidden = (flags & 1u) != 0;
    out.motion_through = (flags & 2u) != 0;
    out.motion_fixed = (flags & 4u) != 0;
    out.motion_above = (flags & 8u) != 0;
    out.motion_opacity = int(r.count(255));
    out.motion_speed = int(r.count(6));
    for (auto& channel : out.screen_tone) channel = int(r.count(200));
    const auto globals_count = r.count(200000);
    for (uint32_t i = 0; i < globals_count; ++i) {
        const int addr = r.number();
        const int val = r.number();
        if (addr < 2000000 || addr >= 3000000 || !out.globals.try_emplace(addr, val).second)
            throw std::runtime_error("Invalid or duplicate native save snapshot global variable");
    }
    const auto strings_count = r.count(100000);
    for (uint32_t i = 0; i < strings_count; ++i) {
        const int addr = r.number();
        auto text = r.text();
        if (addr < 3000000 || addr >= 3100000 || !out.strings.try_emplace(addr, std::move(text)).second)
            throw std::runtime_error("Invalid or duplicate native save snapshot string variable");
    }
    const auto sys_count = r.count(1000);
    for (uint32_t i = 0; i < sys_count; ++i) {
        const int id = r.number();
        const int val = r.number();
        if (id < 0 || id >= 1000 || !out.system_vars.try_emplace(id, val).second)
            throw std::runtime_error("Invalid or duplicate native save snapshot system variable");
    }
    const auto sys_str_count = r.count(1000);
    for (uint32_t i = 0; i < sys_str_count; ++i) {
        const int id = r.number();
        auto text = r.text();
        if (id < 0 || id >= 1000 || !out.system_strings.try_emplace(id, std::move(text)).second)
            throw std::runtime_error("Invalid or duplicate native save snapshot system string");
    }
    const auto pad_len = r.count(native_snapshot_max_pad);
    if (pad_len > r.bytes.size())
        throw std::runtime_error("Short native save snapshot padding");
    r.bytes = r.bytes.subspan(pad_len);
    if (!r.bytes.empty())
        throw std::runtime_error("Unexpected trailing bytes in native save snapshot");
    validate_native_save_snapshot(out);
    return out;
}

NativeSaveSnapshot World::export_native_save_snapshot() const {
    if (!on_map() || place.map_id < 0)
        throw std::runtime_error("Cannot export native save snapshot when not on a map");
    NativeSaveSnapshot out;
    out.map_id = place.map_id;
    const auto half = player_half();
    out.hero_half_x = half.x;
    out.hero_half_y = half.y;
    out.facing = int(facing);
    int effective_sec = playtime_seconds();
    int effective_ms = playtime_millis();
    if (runtime_sys29_seen) {
        if (const auto it = sys.find(29); it != sys.end() && it->second != runtime_sys29_last) {
            const int64_t rebased = std::max<int64_t>(0, int64_t(it->second) * 60);
            effective_sec = int(std::min<int64_t>(rebased / 60, std::numeric_limits<int>::max()));
            effective_ms = 0;
        }
    }
    out.playtime_seconds = effective_sec;
    out.playtime_millis = effective_ms;
    out.hero_graphic = hero;
    out.followers = followers;
    out.party_hidden = party_hidden;
    out.screen_tone = effects.screen_tone();
    out.motion_opacity = motion.opacity;
    out.motion_speed = motion.speed;
    out.motion_through = motion.through;
    out.motion_fixed = motion.fixed;
    out.motion_above = motion.above;
    for (const auto& [addr, val] : globals) {
        if (addr >= 2000000 && addr < 3000000) out.globals.emplace(addr, val);
    }
    for (const auto& [id, text] : strings) {
        if (id >= 0 && id < 100000) out.strings.emplace(3000000 + id, text);
    }
    for (const auto& [id, val] : sys) {
        if (id >= 0 && id < 1000) out.system_vars.emplace(id, val);
    }
    out.system_vars[29] = effective_sec;
    out.system_vars[30] = effective_ms;
    for (const auto& [id, text] : system_strings) {
        if (id >= 0 && id < 1000) out.system_strings.emplace(id, text);
    }
    validate_native_save_snapshot(out);
    return out;
}

bool World::import_native_save_snapshot(const NativeSaveSnapshot& snapshot) try {
    validate_native_save_snapshot(snapshot);
    World restored(data, transfer(data, {-1, snapshot.hero_half_x / 2, snapshot.hero_half_y / 2, snapshot.map_id}));
    restored.facing = Facing(snapshot.facing);
    restored.motion.remainder = {snapshot.hero_half_x % 2, snapshot.hero_half_y % 2};
    restored.hero = snapshot.hero_graphic;
    restored.followers = snapshot.followers;
    restored.party_hidden = snapshot.party_hidden;
    restored.motion.opacity = snapshot.motion_opacity;
    restored.motion.speed = snapshot.motion_speed;
    restored.motion.through = snapshot.motion_through;
    restored.motion.fixed = snapshot.motion_fixed;
    restored.above_tiles = restored.motion.above = snapshot.motion_above;
    restored.effects.tone_to = snapshot.screen_tone;
    restored.effects.tone_from = snapshot.screen_tone;
    restored.globals = snapshot.globals;
    for (const auto& [addr, text] : snapshot.strings)
        restored.strings[addr - 3000000] = text;
    for (const auto& [id, val] : snapshot.system_vars) {
        if (id == 29 || id == 30) continue;
        restored.sys[id] = val;
    }
    for (const auto& [id, text] : snapshot.system_strings)
        restored.system_strings[id] = text;
    restored.save_dir = save_dir;
    restored.games_saved = games_saved;
    restored.games_loaded = games_loaded + 1;
    restored.clock = restored.effects.now = clock;
    restored.choice_frame = choice_frame;
    const int64_t sub_frames = std::min<int64_t>(59, (int64_t(snapshot.playtime_millis) * 60 + 999) / 1000);
    const int64_t saved_frames = int64_t(snapshot.playtime_seconds) * 60 + sub_frames;
    restored.playtime_offset_frames = saved_frames - restored.playtime_frames();
    restored.sync_runtime_system();
    restored.epoch_frame = epoch_frame;
    restored.host_epoch = host_epoch;
    restored.automatic_pages.clear();
    restored.check_automatic = true;
    restored.slots = std::move(slots);
    *this = std::move(restored);
    return true;
} catch (const std::exception&) {
    return false;
}

std::vector<uint8_t> World::export_native_save(
    std::string_view identity, uint16_t version,
    std::optional<std::array<uint8_t, 20>> header) const {
    NativeSaveEnvelope env;
    env.identity = identity.empty() ? std::string("wolf-core") : std::string(identity);
    env.version = version;
    if (header) {
        env.header = *header;
    } else {
        env.header = {0x12, 0x34, 0x00, 0x00, 0x00, 0x56, 85, 0x00, 3, 0x00,
                      0x00, 7, 0x00, 0x00, 13, 0x00, 0x00, 0x00, 0x00, 0x00};
    }
    env.snapshot = encode_native_save_snapshot(export_native_save_snapshot());
    return encode_native_save(env);
}

bool World::import_native_save(std::span<const uint8_t> input,
                               NativeSaveEnvelope* envelope_out) try {
    auto env = decode_native_save(input);
    const auto snapshot = decode_native_save_snapshot(env.snapshot);
    if (!import_native_save_snapshot(snapshot)) return false;
    if (envelope_out) *envelope_out = std::move(env);
    return true;
} catch (const std::exception&) {
    return false;
}
} // namespace wolf
