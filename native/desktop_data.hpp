#pragma once

#include "wolf.hpp"
#include <fstream>
#include <random>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace wolf {
// Desktop command line tools run one game per process. Keep extracted assets
// alive until SDL and all resource readers have released them.
class DesktopData {
    fs::path scratch;
    fs::path directory;
    void cleanup() noexcept {
        if (scratch.empty()) return;
        std::error_code ec;
        fs::remove_all(scratch, ec);
    }
    void open(const fs::path& game) {
        directory = game / "Data";
        if (!fs::is_directory(directory / "BasicData")) {
            const auto input = fs::is_regular_file(game) ? game : game / "Data.wolf";
            const auto archive = WolfArchive::open(input);
            const auto root = fs::canonical(fs::temp_directory_path());
            std::random_device random;
            auto candidate = root / ("wolf-session-" + std::to_string(random()) + "-" +
                                     std::to_string(random()));
            if (candidate.parent_path() != root || !fs::create_directory(candidate))
                throw std::runtime_error("Cannot reserve private WOLF cache");
            scratch = std::move(candidate);
            directory = scratch / "Data";
            archive.extract_to(directory);
        }
#ifdef _WIN32
        std::ifstream game_file(directory / "BasicData/Game.dat", std::ios::binary);
        std::array<char,10> header{};
        if (game_file.read(header.data(), header.size()) &&
            (header[1] != 'W' || header[9] == 0)) {
            set_text_decoder([](std::span<const std::uint8_t> bytes) -> std::string {
                if (bytes.empty()) return {};
                bool gb2312_range = true;
                for (uint8_t byte : bytes) {
                    if (byte >= 0x80 && !(byte >= 0xa1 && byte <= 0xdf)) {
                        gb2312_range = false;
                        break;
                    }
                }
                auto decode = [&](UINT code_page) -> std::string {
                    const int length = int(bytes.size());
                    const int wide_size = MultiByteToWideChar(code_page, 0,
                        reinterpret_cast<const char*>(bytes.data()), length, nullptr, 0);
                    if (wide_size <= 0) return {};
                    std::wstring wide(wide_size, L'\0');
                    MultiByteToWideChar(code_page, 0, reinterpret_cast<const char*>(bytes.data()),
                                        length, wide.data(), wide_size);
                    const int utf8_size = WideCharToMultiByte(CP_UTF8, 0, wide.data(), wide_size,
                                                              nullptr, 0, nullptr, nullptr);
                    if (utf8_size <= 0) return {};
                    std::string result(utf8_size, '\0');
                    WideCharToMultiByte(CP_UTF8, 0, wide.data(), wide_size, result.data(),
                                        utf8_size, nullptr, nullptr);
                    return result;
                };
                auto result = decode(gb2312_range ? 936u : 932u);
                return result.empty() ? decode_cp932(bytes) : result;
            });
        }
#endif
    }
public:
    explicit DesktopData(const fs::path& game) {
        try { open(game); }
        catch (...) { cleanup(); throw; }
    }
    ~DesktopData() { cleanup(); }
    DesktopData(const DesktopData&) = delete;
    DesktopData& operator=(const DesktopData&) = delete;
    const fs::path& path() const { return directory; }
};
} // namespace wolf
