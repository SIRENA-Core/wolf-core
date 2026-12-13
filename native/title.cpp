#include "wolf.hpp"
#include <algorithm>
#include <regex>
#include <stdexcept>
#include <vector>

namespace wolf {
fs::path asset(const fs::path& data, std::string name, const char* suffix) {
    std::replace(name.begin(), name.end(), '\\', '/');
    if (name.find(':') != std::string::npos || name.find('\0') != std::string::npos)
        throw std::runtime_error("Invalid resource name");
    const fs::path relative(std::u8string(name.begin(), name.end()));
    if (relative.has_root_path() || relative.extension() != suffix ||
        std::find(relative.begin(), relative.end(), "..") != relative.end())
        throw std::runtime_error("Invalid relative asset path");
    const auto root = fs::canonical(data);
    const auto path = fs::canonical(root / relative);
    const auto inside = path.lexically_relative(root);
    if (inside.empty() || *inside.begin() == ".." || !fs::is_regular_file(path))
        throw std::runtime_error("Resource outside Data or not a file");
    return path;
}

namespace {
std::string trim(std::string s) {
    std::string_view view(s);
    while (view.starts_with(" ") || view.starts_with("　") || view.starts_with("\t"))
        view.remove_prefix(view.starts_with("　") ? 3 : 1);
    while (view.ends_with(" ") || view.ends_with("　") || view.ends_with("\t"))
        view.remove_suffix(view.ends_with("　") ? 3 : 1);
    return std::string(view);
}

} // namespace

std::string plain_text(const std::string& text);

namespace {
void add_title_picture(std::vector<TitlePicture>& pictures, const Command& command) {
    if (command.args.size() < 3) return;
    const auto action = command.args[0] & 15;
    const auto id = command.args[1];
    if (action == 2) {
        std::erase_if(pictures, [id](const auto& picture) { return picture.id == id; });
        return;
    }
    if (action != 0 || command.texts.empty() || command.args.size() < 11) return;
    TitlePicture picture;
    picture.id = id;
    picture.file = command.texts.front();
    picture.position = command.args[2];
    picture.columns = std::max(1, command.args[3]);
    picture.rows = std::max(1, command.args[4]);
    picture.pattern = std::max(1, command.args[5]);
    picture.opacity = command.args[6];
    picture.x = command.args[7];
    picture.y = command.args[8];
    picture.scale = command.args[9];
    picture.angle = command.args[10];
    auto found = std::find_if(pictures.begin(), pictures.end(), [id](const auto& item) {
        return item.id == id;
    });
    if (found == pictures.end()) pictures.push_back(std::move(picture));
    else *found = std::move(picture);
}

// Resolve the first branch of title conditions. WOLF title pages commonly use
// a variable condition to choose an initial picture (for example a dark,
// monochrome, or colour layer). This is deliberately structural: it does not
// assume any game's asset names or variable addresses.
std::vector<TitlePicture> initial_title_pictures(const std::vector<Command>& commands,
                                                 size_t begin, size_t end, uint8_t indent) {
    std::vector<TitlePicture> pictures;
    size_t i = begin;
    while (i < end) {
        const auto& command = commands[i];
        if (command.indent < indent) break;
        if (command.indent > indent) { ++i; continue; }
        if (command.opcode == 111 || command.opcode == 112) {
            size_t branch_start = end, branch_end = end, after = end;
            bool selected = false;
            for (size_t j = i + 1; j < end; ++j) {
                const auto& branch = commands[j];
                if (branch.indent != indent) continue;
                if (branch.opcode == 401 && !selected && !branch.args.empty() &&
                    branch.args.front() == 1) {
                    branch_start = j + 1;
                    selected = true;
                }
                if (selected && branch.opcode == 401 && j >= branch_start) {
                    branch_end = j;
                    break;
                }
                if (selected && branch.opcode == 499) {
                    branch_end = j;
                    after = j + 1;
                    break;
                }
            }
            if (selected) {
                for (size_t j = branch_end; j < end; ++j) {
                    if (commands[j].indent == indent && commands[j].opcode == 499) {
                        after = j + 1;
                        break;
                    }
                }
            }
            if (selected) {
                auto branch_pictures = initial_title_pictures(commands, branch_start, branch_end,
                                                              indent + 1);
                for (auto& picture : branch_pictures) {
                    auto found = std::find_if(pictures.begin(), pictures.end(), [&](const auto& item) {
                        return item.id == picture.id;
                    });
                    if (found == pictures.end()) pictures.push_back(std::move(picture));
                    else *found = std::move(picture);
                }
            }
            i = after == end ? end : after;
            continue;
        }
        if (command.opcode == 150) add_title_picture(pictures, command);
        ++i;
    }
    return pictures;
}
} // namespace

std::vector<Choice> read_choices(const std::vector<Command>& commands, size_t& index) {
    const auto& menu = commands[index];
    auto count = menu.texts.size();
    if (!count || menu.args.empty() || size_t(menu.args[0] & 15) != count)
        throw std::runtime_error("Invalid choice count");
    std::vector<Choice> result(count);
    std::vector<bool> seen(count);
    Choice* branch = nullptr;
    Choice cancel;
    for (size_t i = index + 1; i < commands.size(); ++i) {
        const auto& c = commands[i];
        if (c.indent > menu.indent && branch) {
            branch->commands.push_back(c);
            continue;
        }
        if (c.indent != menu.indent) break;
        if (c.opcode == 421) {
            branch = &cancel; // explicit cancel block is not a numbered choice
            continue;
        }
        if (c.opcode == 499 && std::all_of(seen.begin(), seen.end(), [](bool x){ return x; })) {
            index = i + 1;
            return result;
        }
        // Sample menu branches are numbered from 2. Nested conditions use their own IDs.
        if (c.opcode != 401 || c.args.size() != 1 || c.args[0] < 2) break;
        auto id = static_cast<size_t>(c.args[0] - 2);
        if (id >= count || seen[id]) break;
        seen[id] = true;
        branch = &result[id];
        branch->label = plain_text(trim(menu.texts[id]));
    }
    throw std::runtime_error("Invalid or incomplete choice branches");
}

Destination transfer(const fs::path& data, const Args& args) {
    if (args.size() < 4 || args[0] != -1 || args[1] < 0 || args[2] < 0 || args[3] < 0)
        throw std::runtime_error("Unsupported transfer");
    auto paths = map_paths(asset(data, "BasicData/SysDatabase.dat", ".dat"));
    const auto path = asset(data, paths.at(args[3]), ".mps");
    auto map = read_map(path);
    const auto x = uint32_t(args[1]), y = uint32_t(args[2]);
    if (x >= map.width || y >= map.height || map.width * map.height > 10'000 || map.layers > 16)
        throw std::runtime_error("Destination outside preview limits");
    return {utf8(path.filename()), x, y, std::move(map)};
}

std::string plain_text(const std::string& text) {
    static const std::regex ruby(R"(\\r\[([^,\]]+),[^\]]*\])");
    static const std::regex style(R"(\\[cf]\[(?:\\self\[\d+\]|\d+)\])");
    static const std::regex self(R"(\\self\[\d+\])");
    auto result = std::regex_replace(std::regex_replace(text, ruby, "$1"), style, "");
    return std::regex_replace(result, self, "");
}

Title read_title(const fs::path& data) {
    std::vector<fs::path> candidates;
    const auto conventional = data / "MapData" / "TitleMap.mps";
    if (fs::is_regular_file(conventional)) candidates.push_back(conventional);
    if (fs::is_directory(data / "MapData")) {
        for (const auto& entry : fs::directory_iterator(data / "MapData")) {
            if (!entry.is_regular_file() || entry.path().extension() != ".mps" ||
                entry.path() == conventional)
                continue;
            candidates.push_back(entry.path());
        }
    }
    std::sort(candidates.begin(), candidates.end(), [](const auto& left, const auto& right) {
        const auto priority = [](const fs::path& path) {
            const auto name = utf8(path.filename());
            return name.find("title") != std::string::npos || name.find("タイトル") != std::string::npos ? 0 : 1;
        };
        if (priority(left) != priority(right)) return priority(left) < priority(right);
        return utf8(left.filename()) < utf8(right.filename());
    });
    std::string last_error;
    std::string preferred_error;
    for (const auto& path : candidates) {
        const auto name = utf8(path.filename());
        const auto preferred = name.find("title") != std::string::npos ||
                               name.find("タイトル") != std::string::npos;
        try {
            auto map = read_map(path);
            for (const auto& event : map.events) {
                for (const auto& page : event.pages) {
                    std::string image;
                    for (size_t i = 0; i < page.commands.size(); ++i) {
                        const auto& c = page.commands[i];
                        if (c.opcode == 150 && !c.args.empty() && c.args.front() == 0 && !c.texts.empty())
                            image = c.texts.front();
                        if (c.indent) continue;
                        if (c.opcode == 102 && !image.empty()) {
                            auto pictures = initial_title_pictures(page.commands, 0, i, 0);
                            auto title_image = pictures.empty() ? asset(data, image, ".png")
                                : asset(data, pictures.front().file, ".png");
                            return {title_image, read_choices(page.commands, i), page.commands,
                                    std::move(pictures)};
                        }
                    }
                }
            }
        } catch (const std::exception& error) {
            // Title discovery is best-effort across game-specific map encodings.
            const auto detail = name + ": " + error.what();
            if (last_error.empty()) last_error = detail;
            if (preferred) preferred_error = detail;
        }
    }
    const auto& detail = preferred_error.empty() ? last_error : preferred_error;
    if (!preferred_error.empty())
        throw std::runtime_error("No supported title menu: " + detail);
    throw std::runtime_error(detail.empty() ? "No supported title menu"
                                            : "No supported title menu: " + detail);
}

Branch preview_branch(const fs::path& data, const Choice& choice) {
    Branch output;
    // Static inspection only: conditional expressions are not executed.
    for (const auto& c : choice.commands) {
        switch (c.opcode) {
        case 130: output.target = transfer(data, c.args); break;
        case 101:
            if (!c.texts.empty()) output.messages.push_back(plain_text(c.texts.front()));
            break;
        case 210: output.common_call = c.args; return output;
        case 175: output.quit = true; return output;
        }
    }
    return output;
}
} // namespace wolf
