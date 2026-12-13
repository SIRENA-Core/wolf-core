#include "world.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace wolf {
namespace {
bool compare(int a, int b, int mode) {
    switch (mode) {
    case 0: return a > b;
    case 1: return a >= b;
    case 2: return a == b;
    case 3: return a <= b;
    case 4: return a < b;
    case 5: return a != b;
    case 6: return (a & b) != 0;
    default: return false;
    }
}

bool assign(int& dest, int operand, int op) {
    using Wide = std::int64_t;
    Wide a = dest, b = operand;
    switch (op) {
    case 0: a = b; break;
    case 1: a += b; break;
    case 2: a -= b; break;
    case 3: a *= b; break;
    case 4: if (!b) return false; a /= b; break;
    case 5: if (!b) return false; a %= b; break;
    case 6: a = std::max(a, b); break;
    case 7: a = std::min(a, b); break;
    default: return false;
    }
    if (a < std::numeric_limits<int>::min() || a > std::numeric_limits<int>::max()) return false;
    dest = int(a);
    return true;
}
} // namespace

const Page* World::active_page(const Event& e) const {
    for (auto it = e.pages.rbegin(); it != e.pages.rend(); ++it) {
        bool match = true;
        for (size_t i = 0; i < it->conditions.size() && match; ++i) {
            const auto mode = it->conditions[i];
            if (!(mode & 1)) continue;
            const auto ref = it->variables[i];
            int number = 0;
            if (ref >= 2000000 && ref < 3000000) {
                if (globals.contains(ref)) number = globals.at(ref);
            } else if ((ref >= 1000000 && ref < 1100000) || (ref >= 1100000 && ref < 1100010)) {
                auto owner = ref >= 1100000 ? e.id : uint32_t(ref - 1000000) / 10;
                // Some 3.739 sample pages test 1000000 after writing local 1100000.
                // The sample uses this on a disappearing page and on a subsequent page.
                if (ref == 1000000) {
                    auto writes_self = [](const Page& page) {
                        return std::any_of(page.commands.begin(), page.commands.end(), [](const Command& cmd) {
                            return cmd.opcode == 121 && !cmd.args.empty() && cmd.args[0] == 1100000;
                        });
                    };
                    if (writes_self(*it) || (&*it != &e.pages.front() && writes_self(*std::prev(it.base(), 2))))
                        owner = e.id;
                }
                auto found = locals.find({place.name, owner});
                if (found != locals.end()) number = found->second[ref % 10];
            } else {
                match = false;
                continue;
            }
            match = compare(number, it->thresholds[i], mode >> 4);
        }
        if (match) return &*it;
    }
    return nullptr;
}

int* World::variable(int address) {
    if (address >= 1100000 && address < 1100010)
        return &locals[{place.name, event_id}][address - 1100000];
    if (address >= 1000000 && address < 1100000)
        return &locals[{place.name, uint32_t(address - 1000000) / 10}][address % 10];
    if (address >= 2000000 && address < 3000000) return &globals[address];
    if (address >= 1600000 && address < 1600100) {
        if (address >= 1600005 && address <= 1600009) return nullptr;
        for (auto it = frames.rbegin(); it != frames.rend(); ++it) {
            if (it->call) return &it->call->values[address - 1600000];
        }
    }
    return nullptr;
}

std::string* World::string_variable(int address) {
    if (address >= 3000000 && address < 3100000) return &strings[address - 3000000];
    if (address >= 1600005 && address <= 1600009) {
        for (auto it = frames.rbegin(); it != frames.rend(); ++it)
            if (it->call) return &it->call->texts[address - 1600005];
    }
    return nullptr;
}

int World::value(int raw) {
    if (raw < 1000000) return raw;
    if (auto* v = variable(raw)) return *v;
    throw std::invalid_argument("Unsupported variable address");
}

bool World::execute(const Command& cmd) {
    try {
        switch (cmd.opcode) {
        case 103: return true;
        case 111: case 112: return condition(cmd);
        case 121: return calculate(cmd);
        case 122: {
            if (cmd.args.size() < 2 || cmd.args[1] != 0 || cmd.texts.empty()) return false;
            auto* dest = string_variable(cmd.args[0]);
            if (!dest) return false;
            *dest = expand(cmd.texts.front());
            return true;
        }
        case 140: return sound(cmd);
        case 150: return picture(cmd);
        case 170: case 179: return loop(cmd);
        case 171:
            if (!cmd.args.empty()) return false;
            for (size_t i = frames.size(); i > 0; --i) {
                if (frames[i-1].call) break;
                if (frames[i-1].repeats) {
                    frames.resize(i-1);
                    return true;
                }
            }
            return false;
        case 172:
            if (!cmd.args.empty()) return false;
            while (!frames.empty() && !frames.back().call) frames.pop_back();
            if (!frames.empty()) finish_frame();
            return true;
        case 180: {
            if (cmd.args.size() != 1) return false;
            int duration = value(cmd.args[0]);
            if (duration > 0) wake = clock + uint64_t(duration) * 1000;
            return true;
        }
        case 210: case 300: return call_common(cmd);
        case 212: return true;
        case 213: return jump(cmd);
        case 250: return database(cmd);
        case 270: return formation(cmd);
        case 280: case 290: return effect(cmd);
        default: return false;
        }
    } catch (const std::invalid_argument&) {
        return false; // an unknown address must pause this event, not close the preview
    }
}

std::string World::inventory() const {
    // In the sample system, user table 2 holds item names, the linked state table holds counts.
    const auto& names = db.user.at(2).strings;
    for (const auto& table : db.state) {
        if (table.linked_table != 2) continue;
        for (size_t i = 0; i < std::min(table.numbers.size(), names.size()); ++i) {
            if (!table.numbers[i].empty() && table.numbers[i][0] > 0 && !names[i].empty())
                return names[i][0] + "  × " + std::to_string(table.numbers[i][0]);
        }
    }
    return {};
}

bool World::calculate(const Command& cmd) {
    const auto& a = cmd.args;
    if (a.size() != 4) return false;
    int* dest = variable(a[0]);
    if (!dest) return false;
    int operand = value(a[1]);
    int rhs = value(a[2]);
    if (a[3] == 0x800 && !rhs) {
        if (operand == std::numeric_limits<int>::min()) return false;
        *dest = operand < 0 ? -operand : operand;
        return true;
    }
    if (a[3] == 0x3302) { // scale the destination by a fraction before rounding
        if (!rhs) return false;
        auto result = std::int64_t(*dest) * operand / rhs;
        if (result < std::numeric_limits<int>::min() || result > std::numeric_limits<int>::max())
            return false;
        *dest = int(result);
        return true;
    }
    if (a[3] == 0x4000) return assign(operand, rhs, 5) && assign(*dest, operand, 0);
    if (a[3] & ~0x3700) return false;
    return assign(operand, rhs, 1 + (a[3] >> 12)) && assign(*dest, operand, (a[3] >> 8) & 7);
}

bool World::loop(const Command& cmd) {
    const bool counted = cmd.opcode == 179;
    if (cmd.args.size() != size_t(counted)) return false;
    auto& parent = frames.back();
    Frame body{{}, 0, parent.indent + 1};
    body.repeats = counted ? value(cmd.args[0]) : -1;
    while (parent.pc < parent.program.size()) {
        const auto& c = parent.program[parent.pc++];
        if (c.indent > parent.indent) body.program.push_back(c);
        else if (c.indent == parent.indent && c.opcode == 498 && c.args.empty()) {
            if (!counted || body.repeats > 0) frames.push_back(std::move(body));
            return true;
        } else return false;
    }
    return false;
}

bool World::sound(const Command& cmd) {
    const auto& a = cmd.args;
    if (a.size() < 6 || a.size() > 8 || a[1] || a[2] || a[3] || sounds.size() >= 32)
        return false;
    Sound effect{};
    if (a[0] == 0x2000020 && cmd.texts.size() == 1) {
        auto name = expand(cmd.texts.front());
        name = name.substr(0, name.find_first_of("\r\n"));
        effect = {name, value(a[4]), value(a[5]), a.size() >= 7 ? value(a[6]) : 0};
    } else if (a[0] == 32 && a.size() == 8 && !a[4] && !a[5] && !a[6] && db.system.size() > 3) {
        const auto& table = db.system[3];
        if (table.fields != Args{2000,1000,1001,1002} || table.numbers.empty()) return false;
        const auto& row = table.numbers.front();
        effect = {table.strings.front().front(), row[0], row[1], value(a[7])};
    } else return false;
    if (!effect.file.ends_with(".ogg") || effect.pitch < 10 || effect.pitch > 400) return false;
    effect.volume = std::clamp(effect.volume, 0, 100);
    effect.pan = std::clamp(effect.pan, -255, 255);
    sounds.push_back(std::move(effect));
    return true;
}

bool World::picture(const Command& cmd) {
    const auto& a = cmd.args;
    if (a.size() < 3 || a[2] != 0) return false;
    const int id = value(a[1]);
    if (a[0] == 0x1022 && a.size() == 3) {
        pictures.erase(id);
        return true;
    }
    if (a[0] != 0x1020 || a.size() != 11 || a[3] != 1 || a[4] != 1 || a[5] != 1 ||
        a[6] != 255 || a[9] != 100 || a[10] || cmd.texts.size() != 1 ||
        (!pictures.contains(id) && pictures.size() >= 32)) return false;
    auto text = expand(cmd.texts.front());
    if (text.size() > 1024) return false;
    if (text.starts_with("<C>")) text.erase(0, 3);
    pictures[id] = {std::move(text), {value(a[7]), value(a[8])}};
    return true;
}

bool World::condition(const Command& cmd) {
    const auto& a = cmd.args;
    if (a.empty() || (a[0] & ~31) || !(a[0] & 15)) return false;
    const int count = a[0] & 15; // bit 4 indicates an else block
    const bool text = cmd.opcode == 112;
    if (a.size() != 1 + size_t(count) * (text ? 1 : 3)) return false;
    int selected = 0;
    for (int i = 0; i < count; ++i) {
        if (text) {
            int ref = a[1+i];
            auto* s = string_variable(ref & 0xfffffff);
            if (!s || (ref >> 28) < 0 || (ref >> 28) > 1 || size_t(i) >= cmd.texts.size()) return false;
            if ((*s == expand(cmd.texts[i])) != bool(ref >> 28)) {
                selected = i + 1;
                break;
            }
            continue;
        }
        const int j = 1 + i * 3;
        if (a[j+2] < 0 || a[j+2] > 6) return false;
        if (compare(value(a[j]), value(a[j+1]), a[j+2])) {
            selected = i + 1;
            break;
        }
    }
    auto& parent = frames.back();
    Frame child{{}, 0, parent.indent + 1};
    bool take = false;
    while (parent.pc < parent.program.size()) {
        const auto& c = parent.program[parent.pc++];
        if (c.indent > parent.indent) {
            if (take) child.program.push_back(c);
        } else if (c.indent != parent.indent) return false;
        else if (c.opcode == 401 && c.args.size() == 1) take = c.args[0] == selected;
        else if (c.opcode == 420) take = !selected;
        else if (c.opcode == 499) {
            if (!child.program.empty()) frames.push_back(std::move(child));
            return true;
        } else return false;
    }
    return false;
}

bool World::jump(const Command& cmd) {
    if (cmd.texts.empty()) return false;
    const auto name = expand(cmd.texts.front());
    for (size_t depth = frames.size(); depth; --depth) {
        const auto& frame = frames[depth-1];
        const auto& program = frame.program;
        bool zero_loop = false;
        for (size_t j = 0; j < program.size(); ++j) {
            const auto& c = program[j];
            if (c.indent == frame.indent)
                zero_loop = c.opcode == 179 && c.args.size() == 1 && c.args.front() == 0;
            if (c.opcode != 212 || c.texts.empty() || c.texts.front() != name) continue;
            if (c.indent == frame.indent) {
                frames.resize(depth);
                frames.back().pc = j + 1;
                return true;
            }
            // The basic system places shared helper labels inside zero-count
            // loops. Keep the caller block reachable for its return label.
            if (zero_loop && c.indent == frame.indent + 1) {
                auto end = j + 1;
                while (end < program.size() && program[end].indent > frame.indent) ++end;
                if (end == program.size() || program[end].opcode != 498) return false;
                Frame helper{{program.begin()+j+1, program.begin()+end}, 0, c.indent};
                frames.push_back(std::move(helper));
                return true;
            }
        }
        if (frame.call) break;
    }
    return false;
}

bool World::shop_menu(int result) {
    if (db.state.size() <= 19 || db.state[19].name != "万能ｳｨﾝﾄﾞｳ一時DB" ||
        db.state[19].fields != Args{2000,1000,1001,1002,2001,2002,2003,1003,1004,2004,2005} ||
        db.state[18].numbers.size() <= 61 || db.state[18].numbers[17].empty()) return false;
    const auto& window = db.state[19];
    const auto count = size_t(db.state[18].numbers[17][0]);
    if (count > window.numbers.size() || count > 200) return false;
    for (size_t i = 0; i < count; ++i) {
        const auto& row = window.numbers[i];
        auto label = window.strings[i][0] + "   " + std::to_string(row[2]) + window.strings[i][2];
        label += "   ×" + std::to_string(row[3]);
        if (!row[1]) label += "  (余额不足)";
        options.push_back({std::move(label), {}});
    }
    options.push_back({"离开商店", {}});
    shop_result = result;
    return true;
}

bool World::call_common(const Command& cmd) {
    const auto& a = cmd.args;
    if (a.size() < 2 || (a[1] & ~0x10000ff)) return false;
    auto match = [&](const Common& c) {
        if (cmd.opcode == 300) return !cmd.texts.empty() && c.name == cmd.texts.front();
        return a[0] >= 500000 && c.id == uint32_t(a[0] - 500000);
    };
    auto target = std::find_if(db.common.begin(), db.common.end(), match);
    if (target == db.common.end() || target->strings || target->numeric > 5) return false;
    const size_t count = a[1] & 255;
    const bool returning = (a[1] & 0x1000000) != 0;
    if (a.size() != 2 + count + returning) return false;
    // Use the host menu for the sample's purchase window. The common events
    // still populate prices, gate purchases, adjust stock and charge money.
    for (auto it = frames.rbegin(); it != frames.rend(); ++it) {
        if (!it->call) continue;
        if (it->call->id == 84 && it->call->values[0] == 2) {
            if (target->name == "X[移]┣ お店　描画" && !returning) return true;
            if (target->name == "X[共]万能ｳｨﾝﾄﾞｳ選択実行" && returning && count == 2)
                return variable(a.back()) && shop_menu(a.back());
        }
        break;
    }
    if (count != target->numeric) return false;
    Call call;
    call.id = target->id;
    for (size_t i = 0; i < count; ++i) call.values[i] = value(a[2 + i]);
    if (returning) {
        if (target->result < 0 || target->result >= 100 || !variable(a.back())) return false;
        call.result = target->result;
        call.destination = a.back();
    }
    frames.push_back({target->program, 0, 0, call});
    return true;
}

void World::finish_frame() {
    auto call = std::move(frames.back().call);
    frames.pop_back();
    if (call && call->result >= 0) {
        // Resolve the result in the caller, after removing the callee's local variables.
        if (auto* dest = variable(call->destination)) *dest = call->values[call->result];
    }
}

bool World::formation(const Command& cmd) {
    const auto& a = cmd.args;
    if (a == Args{20}) {
        followers.clear();
        return true;
    }
    if (a.size() != 3 || a[0] != 257) return false;
    int slot = value(a[1]);
    const auto* file = string_variable(a[2]);
    if (!file || file->empty() || slot < 1 || slot > 6) return false;
    if (slot == 1) hero = *file;
    else {
        followers.resize(std::max(followers.size(), size_t(slot-1)));
        followers[slot-2] = *file;
    }
    return true;
}

bool World::database(const Command& cmd) {
    const auto& a = cmd.args;
    const bool literal = a.size() == 4 && a[3] == 0x50002 && !cmd.texts.empty();
    if (!literal && (a.size() != 5 || (a[3] & ~0x71270))) return false;
    bool fixed = (a[3] & 0x200) != 0, read = (a[3] & 0x1000) != 0;
    auto& tables = fixed ? db.user : db.state;
    Table* t = nullptr;
    if ((a[3] & 0x10000) && cmd.texts.size() > 1 && !cmd.texts[1].empty()) {
        for (auto& candidate : tables)
            if (candidate.name == cmd.texts[1]) { t = &candidate; break; }
    } else if (a[0] >= 0 && size_t(a[0]) < tables.size()) t = &tables[a[0]];
    if (!t || (fixed && !read)) return false;
    auto resolve = [&](size_t i, const auto& names) {
        if (!(a[3] & (0x10000 << i)) || cmd.texts.size() <= i+1 || cmd.texts[i+1].empty())
            return value(a[i]);
        auto found = std::find(names.begin(), names.end(), cmd.texts[i+1]);
        return found == names.end() ? -3 : int(found - names.begin());
    };
    const auto op = (a[3] >> 4) & 7;
    const int row = resolve(1, t->row_names), col = resolve(2, t->field_names);
    // -2 resets a whole table or a single row, using project defaults by field,
    // not whatever values happened to be in the game when it was loaded.
    if (!read && !op && (row == -2 || col == -2)) {
        if ((row != -2 && size_t(row) >= t->numbers.size()) || t->fields.size() != t->defaults.size())
            return false;
        const size_t first = row == -2 ? 0 : size_t(row);
        const size_t end = row == -2 ? t->numbers.size() : first + 1;
        for (size_t r = first; r < end; ++r) {
            for (size_t i = 0; i < t->fields.size(); ++i) {
                const auto key = t->fields[i];
                if (key >= 2000) t->strings[r].at(key - 2000).clear();
                else t->numbers[r].at(key - 1000) = t->defaults[i];
            }
        }
        return true;
    }
    if (size_t(row) >= t->numbers.size() || size_t(col) >= t->fields.size()) return false;
    const auto key = t->fields[col];
    if (literal) {
        if (key < 2000 || size_t(key-2000) >= t->strings[row].size()) return false;
        t->strings[row][key-2000] = expand(cmd.texts.front());
        return true;
    }
    if (key >= 2000) {
        auto* str = string_variable(a[4]);
        if (op || !str || size_t(key-2000) >= t->strings[row].size()) return false;
        auto& field = t->strings[row][key-2000];
        if (read) *str = field;
        else field = *str;
        return true;
    }
    auto index = size_t(key - 1000);
    if (index >= t->numbers[row].size()) return false;
    auto& cell = t->numbers[row][index];
    if (read) {
        auto* dest = variable(a[4]);
        return dest && assign(*dest, cell, op);
    }
    return assign(cell, value(a[4]), op);
}

std::string World::expand(std::string text) {
    if (text.starts_with("@1\n")) text.erase(0, 3);
    size_t pos = 0;
    while ((pos = text.find('\\', pos)) != std::string::npos) {
        std::string_view rest(text.data() + pos, text.size() - pos);
        size_t prefix;
        int base, limit;
        if (rest.starts_with("\\s[")) { prefix = 3; base = 3000000; limit = 100000; }
        else if (rest.starts_with("\\v[")) { prefix = 3; base = 2000000; limit = 100000; }
        else if (rest.starts_with("\\self[")) { prefix = 6; base = 1100000; limit = 10; }
        else if (rest.starts_with("\\cself[")) { prefix = 7; base = 1600000; limit = 100; }
        else { ++pos; continue; }
        const auto end = text.find(']', pos + prefix);
        if (end == std::string::npos || end - pos - prefix > 5) { ++pos; continue; }
        auto digits = text.substr(pos + prefix, end - pos - prefix);
        if (digits.empty() || digits.find_first_not_of("0123456789") != std::string::npos ||
            std::stoi(digits) >= limit) { ++pos; continue; }
        const int address = base + std::stoi(digits);
        std::string replacement;
        if (auto* s = string_variable(address)) replacement = *s;
        else if (auto* n = variable(address)) replacement = std::to_string(*n);
        else { ++pos; continue; }
        if (text.size() - (end - pos + 1) + replacement.size() > 65536)
            throw std::invalid_argument("String expansion limit exceeded");
        text.replace(pos, end - pos + 1, replacement);
        pos += replacement.size();
    }
    return plain_text(text);
}
} // namespace wolf
