// better_preview.asi: tells the Better Preview script what the wheel shows. The messages are in docs/modules.md, examples in tests/events.
//
// The script sends "better_preview:hello" {"base": "0x<the game's image base>"}. From then on this plugin sends
// "better_preview:wheel" at each change: open, who (character hash), outfit (hash of the highlighted trunk outfit, 0 = none
// yet), and from the wheel's own data page (1 = Items, -1 = unreadable), tile, title and name (text labels), and text: the
// middle shows free text instead of the name label. Then saved is that name (a text label) and number its number (0 = the
// first one of that name). same: all items whose name label is the highlighted one, from the game's own item table, so every
// colour of that hat. typed: only for a name typed in More Saved Outfits and Rename, its words ("" = not in that mod's file).
// "better_preview:ask" {"kits": "<8 hex digits each>"} is answered with "better_preview:names" {"names": "<kit>=<name label> ..."},
// 00000000 for a kit the game has no name for. While the item table cannot be read there is no answer: the script asks again.
// "better_preview:figure" {"parts": ..., "place": "<x> <y> <scale>"} is what to show until the next one, "" = nothing. The plugin puts
// the parts together from better_preview.pack, beside this file, and draws them as one picture (pictures.hpp). x and y: where the
// art's corner is, in screen heights from the screen's middle (x) and top (y); scale: one of its pixels, in screen heights.
//
// It writes one thing into the game: the wheel's name label, while it is a name typed in that mod. VISE cannot blank those words, as they
// are not in the game's own texts, so the label of "OUTFITS", which the script has blanked, takes its place. It asks the game to read the two middle texts again, as the script blanks them, and reads: the wheel's
// visibility from the game's list of HUD screens, the item table, and, while the wheel is open, the outfit lookups the game's
// own script makes (VISE's native tracer), the saved outfits' names and the data the wheel is drawn from. A script can do none
// of it cheaply: each of its memory reads costs about 5 ms.
#include <vise.hpp>
#include <vise/native_tracer.hpp>
#include "pictures.hpp"

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <intrin.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace {
constexpr uint64_t screens_rva = 0x0999ABD8; // game build 1.0.2.1: pointer to the manager of the HUD screens
constexpr uint32_t quick_select = 0x2C790E9C;
constexpr uint64_t get_handle_of_outfit = 0x0E21C2761D0FB0EB; // PERSCHAR::_GET_HANDLE_OF_PERSCHAR_OUTFIT (who, outfit)
// The wheel's data: a script object registered by name. Name table and handles as in VISE's core/src/game_ui.cpp and the
// game's own lookup at 0x01540FD0; fields found by watching the wheel in game on 2026-12-26.
constexpr uint64_t names_rva = 0x09E24948;
constexpr uint32_t wheel_name = 0xAAE9639C, wheel_class = 0x9010666B;
constexpr size_t title_at = 0x6C, name_at = 0x70, tile_at = 0xFC, page_at = 0x104;
// The middle shows whichever of the two the game wrote last: the name label, or this script string (chars at +0x28, their
// count at +8, bytes per char at +0x10).
constexpr size_t words_at = 0x78;
// The scripts' memory hangs off the game's own per-thread data. Which of the thread's slots that is in depends on the launcher: 20 with
// LMB 0.8.1, others elsewhere. The game's own number for it is at this address, but some launchers put 0 there.
constexpr uint64_t slot_rva = 0x06E08B2C;
constexpr uint32_t most_slots = 128, no_slot = ~0u;
constexpr uint32_t search_again = 30, give_up = 60; // ticks
constexpr uint64_t notify_field = 0x635B9DBEC306DF1D; // UIEVENTS::_EVENTS_UI_NOTIFY_FIELD_CHANGED (&field); takes the UI lock itself
// The saved outfits of each character: address and count (u16, at +8) of entries of 0x948 bytes: the character at +0, the outfits
// at +0x10, their count (u16) at +0x18. An outfit is 16 bytes: its hash, 4 unknown, its name label (0 = nothing saved) at +8,
// its number at +0xC. Found in the plugin of More Saved Outfits and Rename, which counts and renames outfits there. A name
// typed with that mod is a label too (5AFCxxxx); the mod answers the game's question for its text.
constexpr uint64_t saved_rva = 0x078ABA10;
constexpr uint32_t outfits_title = 0x00E1C0A1; // "OUTFITS", the title on the outfit tile
constexpr bool is_typed(uint32_t label) { return label >> 16 == 0x5AFC; }
constexpr uint32_t plain_outfit = 0xCBE62F7C; // "Outfit": has a number from the first one on
// What every item is called (VISE's core/src/native_items.cpp): the manager at this address has entries of 0x30 bytes at +0x110,
// their count (u16) at +0x118. An entry: the item +0, its labels +0x10, their count (u16) +0x18. A label is 0x18 bytes: its type
// +0, the address of its text labels +8, their count (u16) +0x10.
constexpr uint64_t items_rva = 0x0ABB75A0;
constexpr uint32_t type_name = 0x73186832, type_other_name = 0x00DCA6E6;
// Each tile of the wheel is a script object of its own: the wheel at +8, what it has highlighted at +0x10, its title label at +0x20.
// Nothing short leads from the wheel to them, but they are made with it and stand close by in the scripts' memory. What is
// highlighted has its item at a place that depends on the kind of tile. Found in the running game on 2026-12-28.
// The trunk's wheel and the one on foot have eight tiles each, and both sets stay. All tiles of a set have the same address at
// +0x28; the trunk's set is the one with this kind of outfit tile.
constexpr uint32_t trunk_outfits = 0xC8A98929;
struct TileKind { uint32_t tile, thing; size_t item_at; };
constexpr TileKind tile_kinds[] = {
    {0xD9BD8C9F, 0xBABBEBD4, 0x38}, // masks, headwear, eyewear
    {0x0CDDAA3E, 0x442AC868, 0x10}, // gear in the trunk
    {trunk_outfits, 0, 0},
};
constexpr uint64_t script_address = 0x00FFFFFFFFFFFFFF; // the high byte is the scripts' own
constexpr uint64_t look_step = 0x100000, look_far = 0x4000000; // bytes on each side of the wheel: in one tick, and at most
constexpr size_t longest_event = 4096; // VISE takes no longer text in an event
constexpr uint32_t settle = 3; // ticks within which an outfit and its name change together

// Looked up when an outfit is put on or the wheel closes; not trunk outfits (recording of 2026-12-26).
constexpr uint32_t not_trunk[] = {0x3DB5F65A, 0x41E5E6B6, 0x765D2DBE};

bool copy(uint64_t from, void* to, size_t size) noexcept
{
    if (from < 0x10000)
        return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool put(uint64_t to, uint32_t value) noexcept
{
    if (to < 0x10000)
        return false;
    __try {
        *reinterpret_cast<volatile uint32_t*>(to) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <class T> T read(uint64_t at) noexcept
{
    T value{};
    return copy(at, &value, sizeof value) ? value : T{};
}

// Asked before following addresses that may be anything: a caught fault costs far more, and some launchers log each one.
bool readable(uint64_t at, size_t size) noexcept
{
    MEMORY_BASIC_INFORMATION part{};
    return at >= 0x10000 && VirtualQuery(reinterpret_cast<const void*>(at), &part, sizeof part) && part.State == MEM_COMMIT &&
           !(part.Protect & (PAGE_NOACCESS | PAGE_GUARD)) && at + size <= reinterpret_cast<uint64_t>(part.BaseAddress) + part.RegionSize;
}

// The folder of a loaded file, "" if it is not loaded
std::wstring folder_of(HMODULE file)
{
    wchar_t path[1024]{};
    const auto n = file ? GetModuleFileNameW(file, path, 1024) : 0;
    const std::wstring out(path, n < 1024 ? n : 0);
    return out.substr(0, out.find_last_of(L"\\/") + 1);
}

std::wstring own_folder()
{
    HMODULE self{};
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&own_folder), &self);
    return folder_of(self);
}

// The words typed for this label, from the file that mod keeps beside itself: "5AFC0001=Buttoned" lines, UTF-8. Ready to stand in JSON.
std::string typed_words(uint32_t label)
{
    auto folder = folder_of(GetModuleHandleW(L"saved_outfits.asi"));
    if (folder.empty())
        folder = own_folder();
    std::ifstream file(folder + L"saved_outfits_names.txt", std::ios::binary);
    char key[12];
    std::snprintf(key, sizeof key, "%08X=", label);
    std::string line, out;
    while (std::getline(file, line)) {
        if (line.starts_with("\xEF\xBB\xBF"))
            line.erase(0, 3);
        if (!line.starts_with(key))
            continue;
        for (const char c : line.substr(9, 200)) {
            if (c == '"' || c == '\\')
                out += '\\';
            if (static_cast<unsigned char>(c) >= 0x20)
                out += c;
        }
        break;
    }
    return out;
}

struct Shown {
    int32_t page = -1, tile = 0;
    uint32_t title = 0, name = 0;
    uint64_t words = 0, object = 0; // addresses
    bool same(const Shown& o) const { return page == o.page && tile == o.tile && title == o.title && name == o.name; }
};

struct Saved {
    uint32_t name = 0, number = 0;
    bool numbered() const { return name && (number || name == plain_outfit); } // then the game shows free text, not the label
};

struct State {
    vise::Host host;
    vise_native_tracer_api_v1 tracer{};
    vise_handle_t tick{}, hello{}, ask{}, figure{}, hud{};
    pictures::Pack pack;
    pictures::Figure maker;
    std::mutex drawing; // the tick makes the figure, the overlay's own thread draws it
    std::vector<uint8_t> pixels; // empty = nothing to show
    bool fresh = false; // not in the canvas yet
    float place[3]{};
    uint32_t canvas = 0;
    std::atomic<int> trouble = 0; // what drawing said last, for the log: the overlay's thread does not write it
    int trouble_said = 0;
    bool timed = false;
    std::vector<vise_native_trace_event_v1> events{4096};
    uint64_t image = 0, component = 0, last_seq = 0;
    uint32_t who = 0, outfit = 0;
    uint32_t covered = 0; // the typed name whose place the blanked label has taken, 0 = none
    Shown shown{};
    uint32_t since_move = 0, since_label = 0, since_words = 0, ticks = 0;
    bool free_text = false, stepped = false;
    Saved saved{};
    uint32_t exact = 0; // the very one highlighted, 0 = not known
    std::vector<uint64_t> tiles; // the wheel's tile objects found so far
    uint32_t disagreed = 0; // said in the log already
    uint64_t tiles_of = 0, looked = 0; // the wheel they belong to, and how far around it was looked
    std::unordered_map<uint32_t, uint32_t> name_of; // item -> its name label
    std::unordered_map<uint32_t, std::vector<uint32_t>> named; // and back
    uint64_t names_from = 0;
    uint32_t names_count = 0;
    bool told = false; // the saved outfits, once each time the wheel opens
    std::unordered_map<uint32_t, bool> named_by_text; // outfit -> its name is free text
    bool open = false, tracing = false, busy_logged = false;
    uint32_t memory_slot = no_slot, search_in = 0, unread = 0; // where the scripts' memory was found; ticks until the next search; ticks without the wheel's data
    bool unread_said = false;

    explicit State(vise::Host api) : host(api) {}

    void say(const char* text) { host.log(VISE_LOG_INFO, std::string("better_preview plugin: ") + text); }
    void detail(const char* text) { host.log(VISE_LOG_DEBUG, std::string("better_preview plugin: ") + text); } // seen with log_level = "DEBUG" in vise.ini

    void find_wheel()
    {
        const auto manager = read<uint64_t>(image + screens_rva);
        const auto entries = read<uint64_t>(manager + 0x20);
        const auto count = read<uint16_t>(manager + 0x28);
        for (uint32_t i = 0; entries && count <= 512 && i < count; ++i)
            if (read<uint32_t>(entries + i * 16ull) == quick_select)
                component = read<uint64_t>(entries + i * 16ull + 8);
    }

    // The same test VISE makes for the pause menu.
    bool wheel_shows()
    {
        if (!component)
            find_wheel();
        unsigned char b[8]{};
        if (!component || !copy(component + 0x34, b, sizeof b)) {
            component = 0;
            return false;
        }
        uint32_t visibility;
        uint16_t hidden;
        std::memcpy(&visibility, b, 4);
        std::memcpy(&hidden, b + 4, 2);
        return b[6] == 2 && hidden == 0 && ((visibility & 2) || !(visibility & 1));
    }

    uint32_t wheel_handle() const
    {
        const auto groups = read<uint32_t>(image + names_rva);
        const auto storage = read<uint64_t>(image + names_rva + 8);
        if (!storage || !groups || groups > 4096 || (groups & (groups - 1)))
            return 0;
        uint32_t hash = wheel_name;
        hash = (hash ^ (hash >> 16)) * 0x85EBCA6Bu;
        hash = (hash ^ (hash >> 13)) * 0xC2B2AE35u;
        hash ^= hash >> 16;
        for (uint32_t probe = 0; probe < groups; ++probe) {
            const auto group = storage + (((hash >> 7) + probe) & (groups - 1)) * 0x190ull;
            unsigned char control[16];
            if (!copy(group, control, sizeof control))
                return 0;
            bool has_empty = false;
            for (uint32_t slot = 0; slot < 16; ++slot) {
                has_empty = has_empty || control[slot] == 0x80;
                const auto entry = group + 0x10 + slot * 0x18ull;
                if (control[slot] != (hash & 0x7F) || read<uint32_t>(entry) != wheel_name)
                    continue;
                const auto binding = read<uint64_t>(entry + 8);
                const auto handle = read<uint32_t>(binding + 0x4C0);
                return read<uint32_t>(binding + 0x4C8) == wheel_class && (handle & 0x8000000F) == 0x80000002 ? handle : 0;
            }
            if (has_empty)
                return 0;
        }
        return 0;
    }

    // The wheel's data by way of this thread's data, 0 = not there. Only an object of the wheel's own class counts.
    static uint64_t object_by(uint64_t thread, uint32_t handle)
    {
        const auto table = read<uint64_t>(thread + 0x1470) + (handle & 0xF) * 64ull;
        const auto places = read<uint64_t>(table + 0x1590);
        const auto step = read<uint32_t>(table + 0x159C);
        if (!places || !step || step > 256)
            return 0;
        const auto object = read<uint64_t>(places + ((handle >> 4) & 0xFFFF) * static_cast<uint64_t>(step)) & script_address;
        return object && class_of(object) == wheel_class ? object : 0;
    }

    // The slot found once is kept. While there is none, or the wheel is not behind it, all are tried again now and then.
    uint64_t find_object(uint32_t handle)
    {
        const auto all = __readgsqword(0x58);
        if (memory_slot != no_slot)
            if (const auto object = object_by(read<uint64_t>(all + memory_slot * 8ull), handle))
                return object;
        if (search_in) {
            --search_in;
            return 0;
        }
        search_in = search_again;
        const auto attempt = [&](uint32_t i) -> uint64_t {
            if (i >= most_slots || !readable(all + i * 8ull, 8))
                return 0;
            const auto thread = read<uint64_t>(all + i * 8ull);
            if (!readable(thread + 0x1470, 8) || !readable(read<uint64_t>(thread + 0x1470) + (handle & 0xF) * 64ull + 0x1590, 16))
                return 0;
            const auto object = object_by(thread, handle);
            if (object && memory_slot != i) {
                memory_slot = i;
                detail(("the scripts' memory is in slot " + std::to_string(i)).c_str());
            }
            return object;
        };
        if (const auto object = attempt(read<uint32_t>(image + slot_rva)))
            return object;
        for (uint32_t i = 0; i < most_slots; ++i)
            if (const auto object = attempt(i))
                return object;
        return 0;
    }

    // The object can move at any time the game's scripts run, so it is looked up again at every tick.
    Shown look()
    {
        const auto handle = wheel_handle();
        const auto object = handle ? find_object(handle) : 0;
        if (!object)
            return {};
        unsigned char data[0x108];
        if (!copy(object, data, sizeof data))
            return {};
        Shown now;
        std::memcpy(&now.page, data + page_at, 4);
        std::memcpy(&now.tile, data + tile_at, 4);
        std::memcpy(&now.title, data + title_at, 4);
        std::memcpy(&now.name, data + name_at, 4);
        std::memcpy(&now.words, data + words_at, 8);
        now.words &= script_address;
        now.object = object;
        return now;
    }

    // The unbroken stretch of readable memory this address is in. Windows tells of a stretch only from the page asked about on.
    static std::pair<uint64_t, uint64_t> block_around(uint64_t address)
    {
        MEMORY_BASIC_INFORMATION part{};
        if (!VirtualQuery(reinterpret_cast<const void*>(address), &part, sizeof part))
            return {address, address};
        auto at = reinterpret_cast<uint64_t>(part.AllocationBase), start = at;
        while (VirtualQuery(reinterpret_cast<const void*>(at), &part, sizeof part) && part.RegionSize) {
            const auto next = reinterpret_cast<uint64_t>(part.BaseAddress) + part.RegionSize;
            const bool readable = part.State == MEM_COMMIT && !(part.Protect & (PAGE_NOACCESS | PAGE_GUARD));
            if (address < next)
                return readable ? std::pair{start, next} : std::pair{address, address};
            if (!readable)
                start = next;
            at = next;
        }
        return {address, address};
    }

    static uint32_t class_of(uint64_t object) { return read<uint32_t>(read<uint64_t>(object) + 0x18); }

    static const TileKind* kind_of(uint64_t tile, uint64_t wheel)
    {
        if ((read<uint64_t>(tile + 8) & script_address) != wheel)
            return nullptr;
        const auto type = class_of(tile);
        for (const auto& kind : tile_kinds)
            if (kind.tile == type)
                return &kind;
        return nullptr;
    }

    // Goes through one part of the memory for tiles of this wheel, no further than the block of memory it stands in.
    void find_tiles(uint64_t from, uint64_t to)
    {
        static thread_local uint64_t words[0x2000];
        for (auto at = from; at < to; at += sizeof words) {
            const auto size = static_cast<size_t>((std::min<uint64_t>)(sizeof words, to - at));
            if (!copy(at, words, size))
                continue;
            for (size_t i = 0; i < size / 8; ++i)
                if ((words[i] & script_address) == shown.object && kind_of(at + i * 8 - 8, shown.object))
                    tiles.push_back(at + i * 8 - 8);
        }
    }

    // The item the highlighted tile holds. The name is the game's, so an item of another name is a wrong read and does not count.
    uint32_t highlighted()
    {
        if (!shown.object || shown.page != 1 || !shown.name)
            return 0;
        if (tiles_of != shown.object) {
            tiles.clear();
            tiles_of = shown.object;
            looked = 0;
        }
        const auto same = named.find(shown.name);
        if (same == named.end())
            return 0;
        if (looked < look_far && (shown.tile == 0 || shown.tile == 2 || shown.tile == 5 || shown.tile == 6)) {
            const auto [start, end] = block_around(shown.object);
            const auto wheel = shown.object & ~7ull, more = looked + look_step;
            find_tiles((std::max)(start, wheel - (std::min)(more, wheel)), (std::max)(start, wheel - (std::min)(looked, wheel)));
            find_tiles((std::min)(end, wheel + looked), (std::min)(end, wheel + more));
            looked = wheel - start <= more && end - wheel <= more ? look_far : more;
            if (looked >= look_far)
                detail((std::to_string(tiles.size()) + " tiles within " + std::to_string(more >> 10) + " KB of the wheel").c_str());
        }
        uint64_t trunk = 0;
        for (const auto tile : tiles)
            if (const auto kind = kind_of(tile, shown.object); kind && kind->tile == trunk_outfits)
                trunk = read<uint64_t>(tile + 0x28);
        uint32_t found[2]{}; // on foot, in the trunk
        for (const auto tile : tiles) {
            const auto kind = kind_of(tile, shown.object);
            const auto thing = read<uint64_t>(tile + 0x10) & script_address;
            if (!kind || !kind->item_at || read<uint32_t>(tile + 0x20) != shown.title || class_of(thing) != kind->thing)
                continue;
            const auto one = read<uint32_t>(thing + kind->item_at);
            if (std::find(same->second.begin(), same->second.end(), one) != same->second.end())
                found[kind->item_at == 0x10 || (trunk && read<uint64_t>(tile + 0x28) == trunk)] = one;
        }
        // The game looks up the outfits of the trunk only when its wheel is the one on the screen.
        const auto best = found[outfit != 0] ? found[outfit != 0] : found[outfit == 0];
        if (found[0] && found[1] && found[0] != found[1] && disagreed != best) {
            char line[96];
            std::snprintf(line, sizeof line, "highlighted: %08x on foot, %08x in the trunk, took %08x", found[0], found[1], best);
            detail(line);
            disagreed = best;
        }
        return best;
    }

    // f(outfit, its name) for everything saved for this character
    template <class F> void each_saved(F&& f) const
    {
        const auto people = read<uint64_t>(image + saved_rva);
        const auto count = read<uint16_t>(image + saved_rva + 8);
        for (uint32_t i = 0; people && count <= 16 && i < count; ++i) {
            const auto person = people + i * 0x948ull;
            if (read<uint32_t>(person) != who)
                continue;
            const auto outfits = read<uint64_t>(person + 0x10);
            const auto n = read<uint16_t>(person + 0x18);
            for (uint32_t k = 0; outfits && n <= 256 && k < n; ++k) {
                uint32_t entry[4]{};
                if (copy(outfits + k * 16ull, entry, sizeof entry) && entry[2])
                    f(entry[0], Saved{entry[2], entry[3]});
            }
        }
    }

    Saved saved_name() const
    {
        Saved out;
        each_saved([&](uint32_t hash, Saved name) {
            if (hash == outfit)
                out = name;
        });
        return out;
    }

    bool tell_saved()
    {
        std::string line = "saved:";
        each_saved([&](uint32_t hash, Saved name) {
            char text[48];
            std::snprintf(text, sizeof text, " %08X=%08X#%u", hash, name.name, name.number);
            if (line.size() < 1500)
                line += text;
        });
        if (line.size() == 6)
            return false;
        detail(line.c_str());
        return true;
    }

    // The whole table once, and again if the game has another one: some 22,000 items, a few ms. False if it cannot be read.
    bool load_names()
    {
        const auto manager = image ? read<uint64_t>(image + items_rva) : 0;
        const auto entries = read<uint64_t>(manager + 0x110);
        const auto count = read<uint16_t>(manager + 0x118);
        if (!manager || !entries || !count)
            return false;
        if (entries == names_from && count == names_count)
            return true;
        names_from = 0; // until all of it is read
        name_of.clear();
        named.clear();
        for (uint32_t i = 0; i < count; ++i) {
            unsigned char entry[0x30];
            if (!copy(entries + i * 0x30ull, entry, sizeof entry))
                return false;
            uint32_t item;
            uint64_t labels;
            uint16_t many;
            std::memcpy(&item, entry, 4);
            std::memcpy(&labels, entry + 0x10, 8);
            std::memcpy(&many, entry + 0x18, 2);
            uint32_t found[2]{};
            for (uint32_t k = 0; item && labels && k < many && k < 32; ++k) {
                const auto label = labels + k * 0x18ull;
                const auto type = read<uint32_t>(label);
                if ((type == type_name || type == type_other_name) && read<uint16_t>(label + 0x10))
                    found[type == type_other_name] = read<uint32_t>(read<uint64_t>(label + 8));
            }
            if (found[0] || found[1])
                name_of[item] = found[0] ? found[0] : found[1];
            if (found[0])
                named[found[0]].push_back(item);
            if (found[1] && found[1] != found[0])
                named[found[1]].push_back(item);
        }
        detail(("names of " + std::to_string(name_of.size()) + " of " + std::to_string(count) + " items").c_str());
        names_from = entries;
        names_count = count;
        return true;
    }

    std::string same_name() const
    {
        std::string out;
        const auto found = shown.page == 1 && shown.name ? named.find(shown.name) : named.end();
        if (found == named.end())
            return out;
        for (size_t i = 0; i < found->second.size() && i < 120; ++i) {
            char text[12];
            std::snprintf(text, sizeof text, "%s%08x", i ? " " : "", found->second[i]);
            out += text;
        }
        return out;
    }

    void show(const std::string& text, const std::string& where)
    {
        std::vector<pictures::Part> parts;
        float at[3]{};
        const bool fine = pictures::parse(text, parts) && (parts.empty() || (std::sscanf(where.c_str(), "%f %f %f", at, at + 1, at + 2) == 3 && at[2] > 0));
        if (!fine)
            say(("cannot read the figure: " + text.substr(0, 200) + " at " + where).c_str());
        if (!fine || parts.empty()) {
            std::lock_guard lock(drawing);
            pixels.clear();
            return;
        }
        const auto from = std::chrono::steady_clock::now();
        std::string missing;
        maker.make(pack, parts, missing);
        if (!missing.empty())
            say(("not in the pack:" + missing).c_str());
        const auto took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
        if (!timed || took > 8) {
            timed = true;
            char line[80];
            std::snprintf(line, sizeof line, "made a figure of %zu parts in %.1f ms", parts.size(), took);
            detail(line);
        }
        std::lock_guard lock(drawing);
        pixels.swap(maker.pixels);
        std::copy(at, at + 3, place);
        fresh = true;
    }

    // On the overlay's thread, every frame.
    void draw(const vise_draw_api_v1& api)
    {
        std::lock_guard lock(drawing);
        if (pixels.empty() || api.viewport_height <= 0)
            return;
        if (!canvas) {
            canvas = api.create_canvas(api.ctx, pictures::width, pictures::height);
            fresh = true;
        }
        if (!canvas) {
            trouble = 1; // asked again at the next frame: another mod may give one back
            return;
        }
        if (fresh && !api.update_canvas(api.ctx, canvas, pixels.data(), pixels.size(), 0)) {
            canvas = 0; // the overlay was made anew and has forgotten it
            trouble = 2;
            return;
        }
        fresh = false;
        const float h = api.viewport_height, size = place[2] * h;
        trouble = api.draw_canvas(api.ctx, canvas, api.viewport_width / 2 + place[0] * h, place[1] * h, pictures::width * size, pictures::height * size, 1, 1, 1, 1) ? -1 : 3;
        if (trouble == 3)
            canvas_failed();
    }

    // After the overlay was made anew its old canvases are gone, and drawing fails for good. Not at once, as it may only be busy.
    void canvas_failed()
    {
        if (++failures < 120)
            return;
        failures = 0;
        canvas = 0;
    }
    int failures = 0;

    void say_trouble()
    {
        static constexpr const char* words[] = {"the figure is on the screen", "", "VISE gives no canvas", "VISE takes no picture for the canvas", "VISE does not draw the canvas"};
        const int now = trouble;
        if (now == trouble_said)
            return;
        trouble_said = now;
        say(words[now + 1]);
    }

    void answer(const std::string& asked)
    {
        if (!load_names())
            return;
        std::string json = "{\"names\":\"";
        for (size_t i = 0; i + 8 <= asked.size() && json.size() + 20 <= longest_event; i += 8) { // 18 for one more, 2 for the end
            const auto item = static_cast<uint32_t>(std::strtoul(asked.substr(i, 8).c_str(), nullptr, 16));
            const auto found = name_of.find(item);
            char text[24];
            std::snprintf(text, sizeof text, "%s%08x=%08x", i ? " " : "", item, found != name_of.end() ? found->second : 0);
            json += text;
        }
        host.emit_event("better_preview:names", json + "\"}");
    }

    // Which of the two the game wrote last for what is highlighted now. Strings can also move by themselves, so a new
    // address only counts close to a step.
    bool settle_name(bool moved, bool looked_up, bool label, bool text)
    {
        since_move = moved ? 0 : since_move + 1;
        if (since_move == 0)
            stepped = looked_up;
        stepped = stepped || looked_up;
        since_label = label ? 0 : since_label + 1;
        since_words = text ? 0 : since_words + 1;
        if (since_move > settle)
            return false;
        const auto was = free_text;
        const auto before = saved;
        const auto name = shown.tile == 3 && outfit ? saved_name() : Saved{};
        // A label that changed with the step is its name: the string stays the one before then, and can still move by itself.
        if (since_label <= settle && (since_label <= since_move || since_label <= since_words))
            free_text = false;
        else if (name.name) { // known: no need to go by which text changed
            if (!looked_up && (since_move != settle || since_label <= since_move))
                return false;
            free_text = name.numbered();
        } else if (since_words < settle)
            free_text = true;
        else if (since_move == settle) {
            const auto known = named_by_text.find(outfit);
            free_text = shown.tile == 3 && known != named_by_text.end() && known->second;
        } else
            return false;
        if (shown.tile == 3 && outfit && stepped) // not for the unsaved outfit or a pack: outfit is still the one before
            named_by_text[outfit] = free_text;
        saved = free_text ? name : Saved{};
        if (free_text == was && saved.name == before.name && saved.number == before.number)
            return false;
        char line[256];
        std::snprintf(line, sizeof line, "name of %08X: label %08X, %s %08X#%u", outfit, shown.name, free_text ? "text" : "label", saved.name, saved.number);
        detail(line);
        return true;
    }

    // Shown.name stays the typed name while the blanked label stands in its place. The game writes a label at each step.
    void uncover_name()
    {
        if (covered && shown.name == outfits_title)
            shown.name = covered;
        else
            covered = 0;
    }

    void cover_name()
    {
        if (shown.tile == 3 && shown.title == outfits_title && is_typed(shown.name) && put(shown.object + name_at, outfits_title))
            covered = shown.name;
    }

    void give_name_back()
    {
        if (!covered)
            return;
        const auto now = look();
        if (now.object && now.name == outfits_title)
            put(now.object + name_at, covered);
        covered = 0;
    }

    // Without its data there is no telling which page the wheel is on, so the script shows nothing. Said once.
    void say_unread()
    {
        unread = shown.object ? 0 : unread + 1;
        if (unread < give_up || unread_said)
            return;
        unread_said = true;
        say(wheel_handle() ? "cannot read the wheel (its data is not in this thread's memory), so there is no preview"
                           : "cannot read the wheel (the game does not list its data), so there is no preview");
    }

    void redraw_texts()
    {
        for (const auto at : {title_at, name_at}) {
            vise::NativeCall call;
            call.push_u64(shown.object + at);
            host.invoke_native(notify_field, call);
        }
    }

    void start()
    {
        if (tracer.is_enabled(tracer.ctx)) { // a vise-trace recording is running
            if (!busy_logged)
                say("the tracer is in use, so the highlighted outfit is not known");
            busy_logged = true;
            return;
        }
        tracer.clear_filters(tracer.ctx);
        tracer.add_allow(tracer.ctx, get_handle_of_outfit); // recording a call costs about 1.5 ms, so only this one
        tracer.set_flags(tracer.ctx, 0, 1, 0, 0); // the game's calls only
        tracer.clear_records(tracer.ctx);
        last_seq = 0;
        tracer.set_enabled(tracer.ctx, 1);
        tracing = true;
    }

    void stop()
    {
        if (!tracing)
            return;
        tracer.set_enabled(tracer.ctx, 0);
        tracer.clear_filters(tracer.ctx);
        tracing = false;
    }

    void send()
    {
        const auto same = same_name();
        char json[420];
        std::snprintf(json, sizeof json,
                      "{\"open\":%s,\"who\":%u,\"outfit\":%u,\"page\":%d,\"tile\":%d,\"title\":%u,\"name\":%u,\"text\":%s,\"saved\":%u,\"number\":%u,\"item\":%u,",
                      open ? "true" : "false", who, outfit, shown.page, shown.tile, shown.title, shown.name,
                      free_text ? "true" : "false", saved.name, saved.number, exact);
        const auto typed = !free_text && is_typed(shown.name) ? "\"typed\":\"" + typed_words(shown.name) + "\"," : "";
        host.emit_event("better_preview:wheel", json + typed + "\"same\":\"" + same + "\"}");
    }

    // The game looks up every trunk outfit when it fills the page and the highlighted one last; at each step through
    // the outfits it looks up only the new one. So the last lookup is the highlighted outfit. True if there was one,
    // the same outfit as before included: that is a step back from a pack.
    bool drain()
    {
        vise_native_trace_stats_v1 stats{};
        tracer.stats(tracer.ctx, &stats);
        if (stats.recorded_events <= last_seq)
            return false;
        const auto want = (std::min<uint64_t>)(stats.recorded_events - last_seq + 64, events.size());
        const auto n = tracer.snapshot_recent(tracer.ctx, events.data(), static_cast<uint32_t>(want));
        bool any = false;
        for (uint32_t i = 0; i < n; ++i) {
            const auto& e = events[i];
            if (e.seq <= last_seq)
                continue;
            last_seq = e.seq;
            if (e.hash != get_handle_of_outfit)
                continue;
            const auto hash = static_cast<uint32_t>(e.args[1]); // the high half is left over from the script's stack
            bool trunk = hash != 0;
            for (const auto other : not_trunk)
                trunk = trunk && hash != other;
            if (trunk) {
                who = static_cast<uint32_t>(e.args[0]);
                outfit = hash;
                any = true;
            }
        }
        return any;
    }

    void on_tick()
    {
        say_trouble();
        if (!image)
            return;
        const bool now = wheel_shows();
        bool changed = now != open;
        if (changed) {
            open = now;
            who = outfit = 0;
            shown = {};
            covered = 0;
            saved = {};
            exact = 0;
            tiles_of = 0; // looked for again each time: the game may have moved them
            told = false;
            search_in = unread = 0;
            free_text = false;
            since_move = since_label = since_words = settle + 2;
            if (open)
                load_names();
            else
                stop();
        }
        if (open && !tracing)
            start();
        const auto last = outfit;
        const bool looked_up = tracing && drain();
        changed = changed || outfit != last;
        if (open) {
            const auto before = shown;
            shown = look();
            say_unread();
            uncover_name();
            changed = changed || !shown.same(before);
            const auto held = exact;
            exact = highlighted();
            changed = changed || exact != held; // two colours of one name have the same name label
            const bool moved = looked_up || shown.name != before.name || shown.title != before.title || shown.tile != before.tile || shown.page != before.page;
            changed = settle_name(moved, looked_up, shown.name != before.name, shown.words != before.words && shown.words) || changed;
        }
        if (changed)
            send();
        if (open && who && !told)
            told = tell_saved();
        // The script has blanked the texts by now, or will at its next turn.
        ++ticks;
        if (open && shown.page == 1 && shown.object && (since_move <= settle + 1 || ticks % 10 == 0)) {
            cover_name();
            redraw_texts();
        }
    }

    void unregister()
    {
        give_name_back();
        stop();
        if (hello.id)
            host.unsubscribe_event(hello);
        if (ask.id)
            host.unsubscribe_event(ask);
        if (figure.id)
            host.unsubscribe_event(figure);
        if (hud.id)
            host.unregister_hud(hud);
        if (tick.id)
            host.unregister_tick(tick);
    }
};

std::mutex lifecycle;
std::shared_ptr<State> active;

std::shared_ptr<State> current()
{
    std::lock_guard lock(lifecycle);
    return active;
}

void VISE_CALL on_tick(void*, double) try
{
    if (auto s = current())
        s->on_tick();
} catch (...) {}

// The text under this key of a flat JSON object, "" if there is none.
std::string text_at(vise_str_view_t payload, const char* key)
{
    const std::string json(payload.data ? payload.data : "", payload.data ? payload.len : 0);
    const auto name = "\"" + std::string(key) + "\"";
    const auto past = [&](size_t at) { return json.find_first_not_of(" \t\r\n", at); };
    for (auto at = json.find(name); at != json.npos; at = json.find(name, at + 1)) {
        const auto colon = past(at + name.size());
        if (colon == json.npos || json[colon] != ':')
            continue; // a value, not a key
        const auto from = past(colon + 1);
        const auto to = from == json.npos || json[from] != '"' ? json.npos : json.find('"', from + 1);
        return to == json.npos ? "" : json.substr(from + 1, to - from - 1);
    }
    return "";
}

void VISE_CALL on_hello(void*, vise_str_view_t, vise_str_view_t payload) try
{
    auto s = current();
    const auto base = text_at(payload, "base"); // text, as a JSON number could be rounded
    if (!s || !base.starts_with("0x"))
        return;
    s->image = std::strtoull(base.c_str(), nullptr, 16);
    s->component = 0;
    s->send(); // the script may have reloaded with the wheel open
} catch (...) {}

void VISE_CALL on_ask(void*, vise_str_view_t, vise_str_view_t payload) try
{
    auto s = current();
    const auto kits = text_at(payload, "kits");
    if (s && !kits.empty())
        s->answer(kits);
} catch (...) {}

void VISE_CALL on_figure(void*, vise_str_view_t, vise_str_view_t payload) try
{
    if (auto s = current())
        s->show(text_at(payload, "parts"), text_at(payload, "place"));
} catch (...) {}

void VISE_CALL on_hud(void*, const vise_draw_api_v1* api) try
{
    if (!api || api->size < offsetof(vise_draw_api_v1, destroy_canvas) + sizeof(void*))
        return;
    if (auto s = current())
        s->draw(*api);
} catch (...) {}

// better_preview.pack: in a package in its textures folder, as VISE allows only 32 MB outside it. As loose files beside this file.
std::wstring pack_path()
{
    const auto packaged = own_folder() + L"..\\textures\\better_preview.pack";
    return GetFileAttributesW(packaged.c_str()) != INVALID_FILE_ATTRIBUTES ? packaged : own_folder() + L"better_preview.pack";
}
} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) try
{
    if (!host || host->size < offsetof(vise_host_api_v1, register_script) || host->abi_major != 1 || host->abi_minor < 10) // 1.10: the canvas
        return VISE_ERR_ABI_MISMATCH;
    if (const auto status = vise::fill_info(info, "better_preview", "1.1.3", "clock-worked"); status != VISE_OK)
        return status;
    info->abi_minor = 10;
    const vise::Host api(host);
    auto s = std::make_shared<State>(api);
    using BridgeFn = int(VISE_CALL*)(void*, uint32_t);
    const auto core = GetModuleHandleW(L"vise_core.dll");
    const auto bridge = core ? reinterpret_cast<BridgeFn>(
        reinterpret_cast<void*>(GetProcAddress(core, "vise_core_get_native_tracer_bridge"))) : nullptr;
    if (!bridge || !bridge(&s->tracer, sizeof(s->tracer)) || s->tracer.version != VISE_NATIVE_TRACER_API_VERSION ||
        s->tracer.size < sizeof(s->tracer))
        return VISE_ERR_NOT_SUPPORTED;
    {
        std::lock_guard lock(lifecycle);
        if (active)
            return VISE_ERR_ALREADY_REGISTERED;
        active = s;
    }
    auto status = api.register_tick(on_tick, nullptr, &s->tick);
    if (status == VISE_OK)
        status = api.subscribe_event("better_preview:hello", on_hello, nullptr, &s->hello);
    if (status == VISE_OK)
        status = api.subscribe_event("better_preview:ask", on_ask, nullptr, &s->ask);
    if (status == VISE_OK)
        status = api.subscribe_event("better_preview:figure", on_figure, nullptr, &s->figure);
    if (status == VISE_OK)
        status = api.register_hud(on_hud, nullptr, &s->hud);
    if (status != VISE_OK) {
        {
            std::lock_guard lock(lifecycle);
            active.reset();
        }
        s->unregister();
        return status;
    }
    s->say(s->pack.open(pack_path()) ? ("ready, " + std::to_string(s->pack.count()) + " pictures").c_str() : "better_preview.pack is missing or broken");
    return VISE_OK;
} catch (...) {
    return VISE_ERR_INTERNAL;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    std::shared_ptr<State> s;
    {
        std::lock_guard lock(lifecycle);
        if (!active || active->host.get() != host)
            return;
        s = std::move(active);
    }
    s->unregister();
}
