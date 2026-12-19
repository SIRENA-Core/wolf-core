#pragma once

#include "wolf.hpp"
#include <fstream>
#include <random>
#include <stdexcept>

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
            (header[1] != 'W' || header[9] == 0))
            set_text_decoder(decode_cp932);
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
