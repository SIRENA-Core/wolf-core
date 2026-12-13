#include "wolf.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <iomanip>
#include <limits>
#include <span>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#ifdef max
#undef max
#endif
#endif

namespace wolf {
namespace {
constexpr std::uint32_t invalid_u32 = 0xffffffffu;
constexpr std::size_t header_size = 28;
constexpr std::size_t file_header_size = 44;
constexpr std::size_t directory_size = 16;

using Bytes = std::vector<std::uint8_t>;
ByteDecoder archive_name_decoder;

std::uint16_t little16(const std::uint8_t* bytes) {
    return std::uint16_t(bytes[0]) | (std::uint16_t(bytes[1]) << 8);
}

std::uint32_t little32(const std::uint8_t* bytes) {
    return std::uint32_t(bytes[0]) | (std::uint32_t(bytes[1]) << 8) |
           (std::uint32_t(bytes[2]) << 16) | (std::uint32_t(bytes[3]) << 24);
}

void require_range(std::size_t offset, std::size_t size, std::size_t total,
                   std::string_view what) {
    if (offset > total || size > total - offset)
        throw std::runtime_error(std::string("WOLF archive ") + std::string(what) + " is outside the file");
}

std::uint8_t rotate_right(std::uint8_t value, unsigned bits) {
    return std::uint8_t((value >> bits) | (value << (8 - bits)));
}

std::array<std::uint8_t, 12> create_key(const std::array<std::uint8_t, 12>& source) {
    auto key = source;
    key[0] = std::uint8_t(~key[0]);
    key[1] = std::uint8_t((key[1] >> 4) | (key[1] << 4));
    key[2] ^= 0x8a;
    key[3] = std::uint8_t(~rotate_right(key[3], 4));
    key[4] = std::uint8_t(~key[4]);
    key[5] ^= 0xac;
    key[6] = std::uint8_t(~key[6]);
    key[7] = std::uint8_t(~rotate_right(key[7], 3));
    key[8] = rotate_right(key[8], 5);
    key[9] ^= 0x7f;
    key[10] = std::uint8_t(rotate_right(key[10], 4) ^ 0xd6);
    key[11] ^= 0xcc;
    return key;
}

Bytes xor_bytes(std::span<const std::uint8_t> source,
                const std::array<std::uint8_t, 12>& key, std::size_t position) {
    Bytes result(source.begin(), source.end());
    for (std::size_t i = 0; i < result.size(); ++i)
        result[i] ^= key[(position + i) % key.size()];
    return result;
}

struct Header {
    int version = 0;
    std::uint32_t table_size = 0;
    std::uint32_t data_start = 0;
    std::uint32_t name_table_start = 0;
    std::uint32_t file_table_start = 0;
    std::uint32_t directory_table_start = 0;
    std::uint32_t code_page = 932;
};

Header parse_header(std::span<const std::uint8_t> bytes) {
    if (bytes.size() < 24 || bytes[0] != 'D' || bytes[1] != 'X')
        throw std::runtime_error("not a DX archive");
    const auto version = little16(bytes.data() + 2);
    if (version < 3 || version > 5)
        throw std::runtime_error("unsupported DX archive version");
    const auto required = version == 3 ? 24u : 28u;
    if (bytes.size() < required)
        throw std::runtime_error("truncated DX archive header");
    Header header{version, little32(bytes.data() + 4), little32(bytes.data() + 8),
                  little32(bytes.data() + 12), little32(bytes.data() + 16),
                  little32(bytes.data() + 20), version >= 4 ? little32(bytes.data() + 24) : 932};
    if (header.data_start != required || header.name_table_start < required ||
        header.file_table_start < 4 ||
        header.file_table_start > header.directory_table_start ||
        header.directory_table_start > header.table_size)
        throw std::runtime_error("invalid DX archive table addresses");
    return header;
}

struct DetectedHeader {
    Header header;
    std::array<std::uint8_t, 12> key{};
    const char* mode = nullptr;
};

DetectedHeader detect_header(std::span<const std::uint8_t> encrypted,
                             std::size_t archive_size) {
    constexpr std::array<std::uint8_t, 12> wolf_201 = {
        0x0f, 0x53, 0xe1, 0x3e, 0x04, 0x37, 0x12, 0x17, 0x60, 0x0f, 0x53, 0xe1};
    constexpr std::array<std::uint8_t, 12> wolf_210 = {
        0x4c, 0xd9, 0x2a, 0xb7, 0x28, 0x9b, 0xac, 0x07, 0x3e, 0x77, 0xec, 0x4c};
    for (const auto& candidate : std::array{
             std::pair{wolf_201, "WOLF RPG 2.00-2.09"},
             std::pair{wolf_210, "WOLF RPG 2.10"}}) {
        const auto key = create_key(candidate.first);
        const auto decoded = xor_bytes(encrypted, key, 0);
        try {
            auto header = parse_header(decoded);
            if (header.name_table_start + header.table_size > archive_size)
                throw std::runtime_error("archive tables exceed file size");
            return {header, key, candidate.second};
        } catch (const std::exception&) {
        }
    }
    throw std::runtime_error("unsupported or incorrectly keyed WOLF archive");
}

std::string hex_name(std::span<const std::uint8_t> bytes) {
    std::ostringstream out;
    out << "[cp932-" << std::hex << std::setfill('0');
    for (const auto byte : bytes) out << std::setw(2) << unsigned(byte);
    out << "]";
    return out.str();
}

std::string decode_name(std::span<const std::uint8_t> bytes, std::uint32_t code_page) {
    if (code_page != 932) return hex_name(bytes);
    if (archive_name_decoder) return archive_name_decoder(bytes);
    if (std::all_of(bytes.begin(), bytes.end(), [](std::uint8_t byte) { return byte < 0x80; }))
        return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
#ifdef _WIN32
    const auto length = static_cast<int>(bytes.size());
    const auto wide_size = MultiByteToWideChar(932, 0, reinterpret_cast<const char*>(bytes.data()),
                                               length, nullptr, 0);
    if (wide_size > 0) {
        std::wstring wide(wide_size, L'\0');
        MultiByteToWideChar(932, 0, reinterpret_cast<const char*>(bytes.data()), length,
                            wide.data(), wide_size);
        const auto utf8_size = WideCharToMultiByte(CP_UTF8, 0, wide.data(), wide_size,
                                                   nullptr, 0, nullptr, nullptr);
        if (utf8_size > 0) {
            std::string result(utf8_size, '\0');
            WideCharToMultiByte(CP_UTF8, 0, wide.data(), wide_size, result.data(), utf8_size,
                                nullptr, nullptr);
            return result;
        }
    }
#else
    (void)code_page;
#endif
    return hex_name(bytes);
}

std::string read_name(const Bytes& tables, std::uint32_t address, std::uint32_t code_page) {
    require_range(address, 4, tables.size(), "name record");
    const auto packs = little16(tables.data() + address);
    const auto payload_size = std::size_t(packs) * 4;
    require_range(address + 4, payload_size * 2, tables.size(), "name record payload");
    const auto original = tables.data() + address + 4 + payload_size;
    const auto end = std::find(original, original + payload_size, std::uint8_t(0));
    return decode_name(std::span<const std::uint8_t>(original, end), code_page);
}

Bytes decode_lz(std::span<const std::uint8_t> source, std::uint32_t expected_size) {
    if (source.size() < 9) throw std::runtime_error("compressed DX data is too short");
    const auto destination_size = little32(source.data());
    const auto encoded_size = little32(source.data() + 4);
    if (destination_size != expected_size || encoded_size < 9 || encoded_size > source.size())
        throw std::runtime_error("invalid compressed DX data length");
    const auto key_code = source[8];
    Bytes output(destination_size);
    std::size_t source_offset = 9;
    std::size_t output_offset = 0;
    while (source_offset < encoded_size) {
        const auto first = source[source_offset];
        if (first != key_code) {
            if (output_offset >= output.size()) throw std::runtime_error("DX data expands beyond size");
            output[output_offset++] = first;
            ++source_offset;
            continue;
        }
        if (source_offset + 1 >= encoded_size)
            throw std::runtime_error("DX data ends inside a copy code");
        if (source[source_offset + 1] == key_code) {
            if (output_offset >= output.size()) throw std::runtime_error("DX data expands beyond size");
            output[output_offset++] = key_code;
            source_offset += 2;
            continue;
        }
        auto code = source[source_offset + 1];
        if (code > key_code) --code;
        source_offset += 2;
        std::size_t copy_length = code >> 3;
        if ((code & 4) != 0) {
            if (source_offset >= encoded_size) throw std::runtime_error("DX data ends inside length");
            copy_length |= std::size_t(source[source_offset++]) << 5;
        }
        copy_length += 4;
        const auto index_size = code & 3;
        if (index_size == 3 || source_offset + index_size >= encoded_size)
            throw std::runtime_error("DX data contains an invalid distance");
        std::uint32_t distance = source[source_offset++];
        if (index_size >= 1) distance |= std::uint32_t(source[source_offset++]) << 8;
        if (index_size == 2) distance |= std::uint32_t(source[source_offset++]) << 16;
        ++distance;
        if (distance > output_offset || copy_length > output.size() - output_offset)
            throw std::runtime_error("DX data contains an out of range copy");
        for (std::size_t i = 0; i < copy_length; ++i) {
            output[output_offset] = output[output_offset - distance];
            ++output_offset;
        }
    }
    if (output_offset != output.size()) throw std::runtime_error("DX data ended before declared size");
    return output;
}

struct FileRecord {
    std::uint32_t name_address = 0;
    std::uint32_t attributes = 0;
    std::uint32_t data_address = 0;
    std::uint32_t data_size = 0;
    std::uint32_t stored_size = 0;
};

FileRecord read_file_record(const Bytes& table, std::size_t offset) {
    require_range(offset, file_header_size, table.size(), "file record");
    const auto* data = table.data() + offset;
    return {little32(data), little32(data + 4), little32(data + 32), little32(data + 36),
            little32(data + 40)};
}

void walk_directory(const Bytes& tables, const Header& header, std::uint32_t offset,
                    std::string prefix, std::unordered_set<std::uint32_t>& visited,
                    std::vector<WolfArchiveEntry>& entries, std::vector<std::size_t>& file_entries,
                    std::vector<std::optional<WolfArchive::FilePayload>>& payloads) {
    if (!visited.insert(offset).second) throw std::runtime_error("DX directory tree contains a cycle");
    require_range(header.directory_table_start + offset, directory_size, tables.size(), "directory record");
    const auto* directory = tables.data() + header.directory_table_start + offset;
    const auto file_count = little32(directory + 8);
    const auto file_head = little32(directory + 12);
    const auto file_table_size = header.directory_table_start - header.file_table_start;
    if (file_count > file_table_size / file_header_size)
        throw std::runtime_error("DX directory file count is invalid");
    for (std::uint32_t index = 0; index < file_count; ++index) {
        const auto record_offset = file_head + index * file_header_size;
        if (record_offset > file_table_size - file_header_size)
            throw std::runtime_error("DX file record address is invalid");
        const auto record = read_file_record(tables,
                                             std::size_t(header.file_table_start) + record_offset);
        auto name = read_name(tables, record.name_address, header.code_page);
        auto path = prefix.empty() ? name : prefix + "/" + name;
        const bool directory_entry = (record.attributes & 0x10) != 0;
        entries.push_back({path, record.data_size,
                           record.stored_size == invalid_u32 ? record.data_size : record.stored_size,
                           directory_entry});
        payloads.push_back(directory_entry
                               ? std::nullopt
                               : std::optional<WolfArchive::FilePayload>({
                                     record.data_address, record.data_size,
                                     record.stored_size == invalid_u32 ? record.data_size : record.stored_size,
                                     record.stored_size != invalid_u32}));
        if (directory_entry) {
            walk_directory(tables, header, record.data_address, std::move(path), visited,
                           entries, file_entries, payloads);
        } else {
            file_entries.push_back(entries.size() - 1);
        }
    }
}

std::string normalize_path(std::string_view source) {
    std::string path(source);
    std::replace(path.begin(), path.end(), '\\', '/');
    while (!path.empty() && path.front() == '/') path.erase(path.begin());
    if (path.empty() || path.find('\0') != std::string::npos)
        throw std::runtime_error("invalid WOLF archive path");
    std::size_t start = 0;
    while (start <= path.size()) {
        const auto end = path.find('/', start);
        const auto component = path.substr(start, end == std::string::npos ? end : end - start);
        if (component.empty() || component == "." || component == "..")
            throw std::runtime_error("invalid WOLF archive path");
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return path;
}

fs::path safe_output_path(const fs::path& root, std::string_view relative_name) {
    auto relative = fs::path(std::u8string(relative_name.begin(), relative_name.end()));
    if (relative.has_root_path() || relative.empty() ||
        std::find(relative.begin(), relative.end(), fs::path("..")) != relative.end())
        throw std::runtime_error("unsafe WOLF archive output path");
    return root / relative;
}
} // namespace

void set_archive_name_decoder(ByteDecoder decoder) {
    archive_name_decoder = std::move(decoder);
}

WolfArchive WolfArchive::open(const fs::path& path) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) throw std::runtime_error("cannot open WOLF archive: " + utf8(path));
    const auto size = input.tellg();
    if (size < std::streampos(24) ||
        static_cast<std::uint64_t>(size) > (std::numeric_limits<std::size_t>::max)())
        throw std::runtime_error("WOLF archive is too small");
    WolfArchive archive;
    archive.bytes.resize(static_cast<std::size_t>(size));
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(archive.bytes.data()), size))
        throw std::runtime_error("cannot read WOLF archive");
    const auto detected = detect_header(std::span<const std::uint8_t>(archive.bytes.data(), header_size),
                                        archive.bytes.size());
    archive.version = detected.header.version;
    archive.key = detected.key;
    archive.archive_mode = detected.mode;
    archive.data_start = detected.header.data_start;
    archive.name_table_start = detected.header.name_table_start;

    const auto encrypted_tables = std::span<const std::uint8_t>(
        archive.bytes.data() + archive.name_table_start, detected.header.table_size);
    const auto tables = xor_bytes(encrypted_tables, archive.key,
                                  detected.header.version < 5 ? archive.name_table_start : 0);
    std::unordered_set<std::uint32_t> visited;
    walk_directory(tables, detected.header, 0, {}, visited, archive.archive_entries,
                   archive.file_entries, archive.payloads);
    return archive;
}

std::vector<std::uint8_t> WolfArchive::read(std::string_view source_path) const {
    const auto path = normalize_path(source_path);
    const auto found = std::find_if(file_entries.begin(), file_entries.end(), [&](std::size_t index) {
        return archive_entries[index].path == path;
    });
    if (found == file_entries.end()) throw std::runtime_error("file not found in WOLF archive: " + path);

    const auto& payload = payloads[*found];
    if (!payload) throw std::runtime_error("directory cannot be read as a file: " + path);
    const auto data_position = std::uint64_t(data_start) + payload->data_address;
    if (data_position > name_table_start || payload->stored_size > name_table_start - data_position)
        throw std::runtime_error("WOLF archive file payload is outside the archive: " + path);
    const auto encrypted = std::span<const std::uint8_t>(
        bytes.data() + data_position, payload->stored_size);
    const auto key_position = version < 5 ? data_position : payload->data_size;
    const auto decoded = xor_bytes(encrypted, key, static_cast<std::size_t>(key_position));
    if (payload->compressed) return decode_lz(decoded, payload->data_size);
    if (decoded.size() != payload->data_size)
        throw std::runtime_error("uncompressed WOLF archive size mismatch: " + path);
    return decoded;
}

void WolfArchive::extract_to(const fs::path& output) const {
    fs::create_directories(output);
    std::unordered_set<std::string> written;
    for (const auto& entry : archive_entries) {
        const auto destination = safe_output_path(output, entry.path);
        if (entry.directory) {
            fs::create_directories(destination);
            continue;
        }
        if (!written.insert(entry.path).second)
            throw std::runtime_error("duplicate decoded WOLF archive path: " + entry.path);
        fs::create_directories(destination.parent_path());
        std::ofstream file(destination, std::ios::binary | std::ios::trunc);
        if (!file) throw std::runtime_error("cannot create extracted WOLF file: " + entry.path);
        const auto data = read(entry.path);
        if (!data.empty())
            file.write(reinterpret_cast<const char*>(data.data()),
                       static_cast<std::streamsize>(data.size()));
        if (!file) throw std::runtime_error("cannot write extracted WOLF file: " + entry.path);
    }
}
} // namespace wolf
