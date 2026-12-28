#include "sqn/preset_library.h"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <system_error>

#include "sqn/json.h"
#include "sqn/ui_logic.h"

namespace sqn {

namespace fs = std::filesystem;

namespace {

// ---------------------------------------------------------------- text

// Next code point of valid-or-not UTF-8; an invalid byte counts as itself.
uint32_t nextCodepoint(std::string_view s, size_t& i) {
    const auto c = static_cast<unsigned char>(s[i++]);
    const int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (n == 0) return c;
    uint32_t cp = c & (0x3Fu >> n);
    for (int k = 0; k < n && i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80; ++k)
        cp = (cp << 6) | (static_cast<unsigned char>(s[i++]) & 0x3Fu);
    return cp;
}

void appendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) out += static_cast<char>(cp);
    else if (cp < 0x800) { out += static_cast<char>(0xC0 | (cp >> 6)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { out += static_cast<char>(0xE0 | (cp >> 12)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
    else { out += static_cast<char>(0xF0 | (cp >> 18)); out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
}

// The precomposed Latin letters U+00C0..U+017F: base letter and mark (' ' = no decomposition). The marks: ` grave, ' acute,
// ^ circumflex, ~ tilde, - macron, u breve, . dot above, : diaeresis, o ring, " double acute, v caron, , cedilla, ; ogonek.
constexpr char kBase[] =
    "AAAAAA CEEEEIIII NOOOOO  UUUUY  aaaaaa ceeeeiiii nooooo  uuuuy y"
    "AaAaAaCcCcCcCcDd  EeEeEeEeEeGgGgGgGgHh  IiIiIiIiI   JjKk LlLlLl "
    "   NnNnNn   OoOoOo  RrRrRrSsSsSsSsTtTt  UuUuUuUuUuUuWwYyYZzZzZz ";
constexpr char kMark[] =
    "`'^~:o ,`'^:`'^: ~`'^~:  `'^:'  `'^~:o ,`'^:`'^: ~`'^~:  `'^:' :"
    "--uu;;''^^..vvvv  --uu..;;vv^^uu..,,^^  ~~--uu;;.   ^^,, '',,vv "
    "   '',,vv   --uu\"\"  '',,vv''^^,,vv,,vv  ~~--uuoo\"\";;^^^^:''..vv ";
static_assert(sizeof(kBase) == 193 && sizeof(kMark) == 193);

uint32_t combiningMark(char m) {
    switch (m) {
        case '`': return 0x300; case '\'': return 0x301; case '^': return 0x302; case '~': return 0x303; case '-': return 0x304;
        case 'u': return 0x306; case '.': return 0x307; case ':': return 0x308; case 'o': return 0x30A; case '"': return 0x30B;
        case 'v': return 0x30C; case ',': return 0x327; case ';': return 0x328; default: return 0;
    }
}

bool isControl(uint32_t cp) { return cp < 0x20 || (cp >= 0x7F && cp <= 0x9F); }

std::string withoutControls(const std::string& s, bool keepLines = false) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        const size_t start = i;
        const uint32_t cp = nextCodepoint(s, i);
        if (!isControl(cp) || (keepLines && (cp == '\n' || cp == '\t'))) out.append(s, start, i - start);
    }
    return out;
}

void clean(Document& d) {
    d.name = withoutControls(d.name);
    d.meta.author = withoutControls(d.meta.author);
    d.meta.licence = withoutControls(d.meta.licence);
    d.meta.description = withoutControls(d.meta.description, true);
    for (std::string& t : d.meta.tags) t = withoutControls(t);
}

void finish(PresetEntry& e) {
    e.category = categoryOf(e.doc.meta.tags);
    std::string s = e.name + "\n" + e.doc.meta.author + "\n" + e.doc.meta.description;
    for (const std::string& t : e.doc.meta.tags) {
        s += "\n" + t;
        const int i = tagIndex(t);
        if (i >= 0) s += std::string("\n") + kTags[static_cast<size_t>(i)].de + "\n" + kTags[static_cast<size_t>(i)].en;
    }
    e.searchText = foldName(s, true);
}

const std::vector<PresetEntry>& factoryEntries() {
    static const std::vector<PresetEntry> list = [] {
        std::vector<PresetEntry> out;
        for (const BuiltinPreset& p : builtinPresets()) {
            if (std::string_view(p.id) == "init") continue;  // V5: reachable by "initialise", not a list entry
            PresetEntry e;
            e.key = kFactoryKeyPrefix + std::string(p.id);
            e.factory = true;
            e.doc = p.doc;
            e.name = p.doc.name;
            finish(e);
            out.push_back(std::move(e));
        }
        return out;
    }();
    return list;
}

// ---------------------------------------------------------------- files

bool isPresetFileName(const std::string& name) {
    const std::string_view ext = kPatchFileExtension;
    return name.size() > ext.size() && name.front() != '_' && name.front() != '.' && foldName(name.substr(name.size() - ext.size())) == ext;
}

// The names of the preset files directly in the folder, sorted. Links to folders are not followed, only regular files count.
std::vector<std::string> presetFileNames(const fs::path& folder, std::error_code& ec) {
    std::vector<std::string> names;
    fs::directory_iterator it(folder, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        std::error_code type;
        if (!it->is_regular_file(type)) continue;
        std::string name = utf8FromPath(it->path().filename());
        if (isPresetFileName(name)) names.push_back(std::move(name));
    }
    std::sort(names.begin(), names.end());
    return names;
}

}  // namespace

std::string foldName(std::string_view s, bool dropMarks) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        uint32_t cp = nextCodepoint(s, i);
        uint32_t mark = 0;
        if (cp >= 0xC0 && cp <= 0x17F && kBase[cp - 0xC0] != ' ') {
            mark = combiningMark(kMark[cp - 0xC0]);
            cp = static_cast<unsigned char>(kBase[cp - 0xC0]);
        }
        if (cp >= 'A' && cp <= 'Z') cp += 32;
        else if ((cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) || (cp >= 0x391 && cp <= 0x3AB) || (cp >= 0x410 && cp <= 0x42F)) cp += 32;
        else if (cp == 0x110 || cp == 0x126 || cp == 0x141 || cp == 0x152) cp += 1;
        const bool combining = cp >= 0x300 && cp <= 0x36F;
        if (!(combining && dropMarks)) appendUtf8(out, cp);
        if (mark != 0 && !dropMarks) appendUtf8(out, mark);
    }
    return out;
}

uint64_t presetHash(std::string_view bytes) {  // FNV-1a
    uint64_t h = 14695981039346656037ull;
    for (const char c : bytes) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    return h;
}

fs::path pathFromUtf8(std::string_view s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string utf8FromPath(const fs::path& p) {
    const std::u8string u = p.u8string();
    return std::string(u.begin(), u.end());
}

std::optional<std::string> readFileLimited(const fs::path& p, size_t limit) {
    std::error_code ec;
    if (!fs::is_regular_file(p, ec)) return std::nullopt;  // never a pipe or a device behind a link
#if defined(_WIN32)
    FILE* f = _wfopen(p.c_str(), L"rb");
#else
    FILE* f = std::fopen(p.c_str(), "rb");
#endif
    if (f == nullptr) return std::nullopt;
    std::string out;
    char buffer[65536];
    while (out.size() <= limit) {
        const size_t n = std::fread(buffer, 1, std::min(sizeof(buffer), limit + 1 - out.size()), f);
        out.append(buffer, n);
        if (n == 0) break;
    }
    const bool failed = std::ferror(f) != 0;
    std::fclose(f);
    if (failed) return std::nullopt;
    return out;
}

std::optional<std::vector<std::string>> parseFavourites(std::string_view bytes) {
    json::Value root;
    Diagnostic err;
    if (bytes.size() > kMaxPatchFileBytes || !json::parse(bytes, root, err) || root.type != json::Value::Type::Object) return std::nullopt;
    const json::Value* version = root.find("version");
    const json::Value* list = root.find("favourites");
    if (!version || version->type != json::Value::Type::Number || version->asDouble() != 1.0 || !list || list->type != json::Value::Type::Array)
        return std::nullopt;
    std::vector<std::string> keys;
    for (const json::Value& v : list->items) {
        if (v.type != json::Value::Type::String) return std::nullopt;
        keys.push_back(v.text);
    }
    return keys;
}

std::string serializeFavourites(const std::vector<std::string>& keys) {
    std::string out = "{\n  \"version\": 1,\n  \"favourites\": [";
    for (size_t i = 0; i < keys.size(); ++i) {
        out += i == 0 ? "\n    " : ",\n    ";
        json::writeString(out, keys[i]);
    }
    out += keys.empty() ? "]\n}\n" : "\n  ]\n}\n";
    return out;
}

const PresetEntry* PresetList::find(std::string_view key) const {
    for (const PresetEntry& e : entries)
        if (e.key == key) return &e;
    return nullptr;
}

std::shared_ptr<const PresetList> scanPresets(const fs::path& userDir, const std::function<bool(const std::string&)>& wanted) {
    auto list = std::make_shared<PresetList>();
    list->entries = factoryEntries();
    if (!userDir.empty()) {
        const fs::path folder = userDir / kPresetsFolderName;
        std::error_code ec;
        if (fs::exists(folder, ec) || ec) {
            std::vector<std::string> names;
            if (!ec) names = presetFileNames(folder, ec);
            if (ec) list->folderProblem = makeDiagnostic(ErrorId::RFolderUnavailable, 0, 0, {kPresetsFolderName});
            list->userFiles = names.size();
            if (names.size() > kMaxUserPresets) {
                list->limitNote = makeDiagnostic(ErrorId::RTooManyFiles, 0, 0, {std::to_string(names.size())});
                names.resize(kMaxUserPresets);
            }
            for (const std::string& name : names) {
                if (wanted && !wanted(name)) continue;
                const std::optional<std::string> bytes = readFileLimited(folder / pathFromUtf8(name));
                if (!bytes) {
                    list->unreadable.push_back({withoutControls(name), makeDiagnostic(ErrorId::RFolderUnavailable, 0, 0, {withoutControls(name)})});
                    continue;
                }
                ParseResult pr = parsePatch(*bytes);
                if (!pr.ok) {
                    list->unreadable.push_back({withoutControls(name), pr.errors.empty() ? Diagnostic{} : pr.errors.front()});
                    continue;
                }
                PresetEntry e;
                e.key = kUserKeyPrefix + name;
                e.fileName = name;
                e.fileHash = presetHash(*bytes);
                e.doc = std::move(pr.doc);
                clean(e.doc);
                if (e.doc.name.empty()) e.doc.name = withoutControls(name.substr(0, name.size() - std::string_view(kPatchFileExtension).size()));
                e.name = e.doc.name;
                finish(e);
                list->entries.push_back(std::move(e));
            }
        }
        const fs::path fav = userDir / kFavouritesFileName;
        if (fs::exists(fav, ec)) {
            const auto bytes = readFileLimited(fav);
            const auto keys = bytes ? parseFavourites(*bytes) : std::nullopt;
            if (keys) list->favourites.insert(keys->begin(), keys->end());
            else list->favouritesProblem = makeDiagnostic(ErrorId::RFavouritesUnreadable, 0, 0, {kFavouritesFileName});
        }
    }
    struct SortKey { int category; std::string name; };
    std::vector<std::pair<SortKey, size_t>> order;
    for (size_t i = 0; i < list->entries.size(); ++i) {
        const PresetEntry& e = list->entries[i];
        order.push_back({{e.category < 0 ? kCategoryCount : e.category, foldName(e.name, true)}, i});
    }
    std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& b) {
        return a.first.category != b.first.category ? a.first.category < b.first.category : a.first.name < b.first.name;
    });
    std::vector<PresetEntry> sorted;
    sorted.reserve(order.size());
    for (const auto& o : order) sorted.push_back(std::move(list->entries[o.second]));
    list->entries = std::move(sorted);
    return list;
}

std::string presetFolderSignature(const fs::path& userDir) {
    std::string out;
    auto add = [&out](const fs::path& p, const std::string& name) {
        std::error_code ec;
        const auto size = fs::file_size(p, ec);
        const auto time = fs::last_write_time(p, ec);
        out += name + "|" + (ec ? std::string("?") : std::to_string(size) + "|" + std::to_string(static_cast<long long>(time.time_since_epoch().count()))) + "\n";
    };
    std::error_code ec;
    const fs::path folder = userDir / kPresetsFolderName;
    for (const std::string& name : presetFileNames(folder, ec)) add(folder / pathFromUtf8(name), name);
    if (fs::exists(userDir / kFavouritesFileName, ec)) add(userDir / kFavouritesFileName, kFavouritesFileName);
    return out;
}

bool hasAiPreset(const PresetList& list) {
    return std::any_of(list.entries.begin(), list.entries.end(), [](const PresetEntry& e) { return hasAiTag(e.doc.meta.tags); });
}

namespace {
std::vector<std::string> searchWords(std::string_view text) {
    std::vector<std::string> words;
    const std::string search = foldName(text, true);
    for (size_t i = 0; i < search.size();) {
        const size_t start = search.find_first_not_of(" \t\n", i);
        if (start == std::string::npos) break;
        i = std::min(search.find_first_of(" \t\n", start), search.size());
        words.push_back(search.substr(start, i - start));
    }
    return words;
}

// About `room` bytes on each side of the hit, cut between words, in one line.
std::string piece(const std::string& s, size_t from, size_t to, size_t room) {
    size_t a = from > room ? s.find_first_of(" \n\t", from - room) : 0;
    a = a == std::string::npos || a > from ? from : a > 0 ? a + 1 : 0;
    if (a > from) a = from;
    size_t b = to + room < s.size() ? s.find_last_of(" \n\t", to + room) : s.size();
    b = b == std::string::npos || b < to ? to : b;
    std::string out = s.substr(a, b - a);
    std::replace_if(out.begin(), out.end(), [](char c) { return c == '\n' || c == '\t'; }, ' ');
    return (a > 0 ? "\xE2\x80\xA6" : "") + out + (b < s.size() ? "\xE2\x80\xA6" : "");
}
}  // namespace

std::vector<std::pair<size_t, size_t>> findSearchWords(std::string_view text, std::string_view search) {
    std::string folded;
    std::vector<std::pair<size_t, size_t>> from;  // per folded byte: the letter it came from
    for (size_t i = 0; i < text.size();) {
        const size_t start = i;
        nextCodepoint(text, i);
        const std::string letter = foldName(text.substr(start, i - start), true);
        if (letter.empty() && !from.empty()) {  // a combining mark belongs to the letter before it
            const size_t base = from.back().first;
            for (auto it = from.rbegin(); it != from.rend() && it->first == base; ++it) it->second = i;
        }
        folded += letter;
        from.resize(folded.size(), {start, i});
    }
    std::vector<std::pair<size_t, size_t>> hits;
    for (const std::string& w : searchWords(search))
        for (size_t at = folded.find(w); at != std::string::npos; at = folded.find(w, at + w.size()))
            hits.emplace_back(from[at].first, from[at + w.size() - 1].second);
    std::sort(hits.begin(), hits.end());
    std::vector<std::pair<size_t, size_t>> out;
    for (const auto& h : hits)
        if (!out.empty() && h.first <= out.back().second)
            out.back().second = std::max(out.back().second, h.second);
        else
            out.push_back(h);
    return out;
}

std::vector<SearchPlace> searchPlaces(const PresetEntry& e, std::string_view search) {
    using Field = SearchPlace::Field;
    std::vector<SearchPlace> out;
    const auto put = [&out](SearchPlace p) {
        if (std::none_of(out.begin(), out.end(), [&p](const SearchPlace& q) { return q.field == p.field && (q.text == p.text || p.field == Field::Description); }))
            out.push_back(std::move(p));
    };
    const auto tagWith = [&e](const std::string& w) -> std::optional<SearchPlace> {
        for (const std::string& t : e.doc.meta.tags) {
            const int i = tagIndex(t);
            std::vector<std::string> spellings = {t};
            if (i >= 0) spellings = {kTags[static_cast<size_t>(i)].de, kTags[static_cast<size_t>(i)].en, t};
            for (const std::string& s : spellings)
                if (foldName(s, true).find(w) != std::string::npos) return SearchPlace{Field::Tag, t, s};
        }
        return std::nullopt;
    };
    for (const std::string& w : searchWords(search)) {
        if (foldName(e.name, true).find(w) != std::string::npos) continue;
        if (auto tag = tagWith(w)) put(std::move(*tag));
        else if (foldName(e.doc.meta.author, true).find(w) != std::string::npos) put({Field::Author, e.doc.meta.author, {}});
        else if (const auto at = findSearchWords(e.doc.meta.description, w); !at.empty())
            put({Field::Description, piece(e.doc.meta.description, at.front().first, at.front().second, 24), {}});
    }
    return out;
}

std::vector<const PresetEntry*> filterPresets(const PresetList& list, const PresetFilter& f) {
    const bool aiOnly = f.aiOnly && hasAiPreset(list);  // the browser shows its button only then
    const std::vector<std::string> words = searchWords(f.search);
    std::vector<const PresetEntry*> out;
    for (const PresetEntry& e : list.entries) {
        if (f.origin != PresetOrigin::All && e.factory != (f.origin == PresetOrigin::Factory)) continue;
        if (f.category >= 0 && e.category != f.category) continue;
        if (f.favouritesOnly && list.favourites.count(e.key) == 0) continue;
        if (aiOnly && !hasAiTag(e.doc.meta.tags)) continue;
        const auto has = [&e](const std::string& t) { return std::find(e.doc.meta.tags.begin(), e.doc.meta.tags.end(), t) != e.doc.meta.tags.end(); };
        if (!std::all_of(f.tags.begin(), f.tags.end(), has)) continue;
        if (!std::all_of(words.begin(), words.end(), [&e](const std::string& w) { return e.searchText.find(w) != std::string::npos; })) continue;
        out.push_back(&e);
    }
    return out;
}

const PresetEntry* presetNeighbour(const std::vector<const PresetEntry*>& filtered, std::string_view currentKey, int step) {
    if (filtered.empty()) return nullptr;
    const int n = static_cast<int>(filtered.size());
    for (int i = 0; i < n; ++i)
        if (filtered[static_cast<size_t>(i)]->key == currentKey) return filtered[static_cast<size_t>(((i + step) % n + n) % n)];
    return filtered.front();
}

const std::vector<const char*>& programPresetIds() {
    // Append only, the numbers are for ever: hosts store them. From the first beta on this order is frozen. 1-4 are the first
    // factory presets; 5-34 the bank, by category as in the browser and inside a category as in presets/factory/bank.json.
    // A later preset goes to the end, whatever its category (the browser sorts on its own).
    static const std::vector<const char*> ids = {
        "kick", "bass", "arp", "pad",
        // kick
        "fold-kick",
        // percussion
        "burst-clap", "wire-snare", "tin-lid", "clay-circle",
        // bass
        "deep-current", "attractor-reese", "tunnel-roll", "jaw-motor", "floor-weight", "heavy-tally",
        // lead
        "vowel-line", "accent-acid", "wide-dawn", "stiff-wire", "amber-tine", "dew-thread",
        // arp
        "binary-stairs", "triple-lift", "night-gears",
        // stab
        "dub-chord", "corner-organ", "grim-swirl",
        // pad
        "golden-mist", "cellar-weather", "bit-fence", "slow-quilt",
        // fx
        "countdown-riser", "last-bounce", "wrist-wax",
        // second round (28.12.2026): programs 35 and up, by category again, by name inside a category
        // bass
        "bridge-pair", "chrome-gills", "creased-iron", "dark-terrain", "dovetail-joint", "four-stroke",
        "hydraulic-press", "lockstep-reese", "moving-bridge", "night-bittern", "phantom-keel", "pillow-pump",
        "rolling-bwah", "taut-hide", "trefoil-turn",
        // lead
        "anthracite-needle", "bent-blade", "billow-line", "black-halberd", "cane-pipe", "cedar-horn", "conch-shore",
        "crosswind-reed", "higher-wins", "lopsided-grin", "plum-mallet", "second-swimmer", "solar-bow",
        "widening-breath",
        // arp
        "break-talker", "diving-light", "endless-stair", "hollow-syllables", "inverted-chimes", "long-stride",
        "plunger-parade", "rotating-hands", "sequin-tresillo", "sorting-yard", "steam-ratchet", "switchback-wire",
        "tower-moves", "wave-carousel",
        // stab
        "bell-rope", "carousel-chord", "grotto-chord", "hushed-harmonics", "one-axle",
        // pad
        "bent-horizon", "caesura", "clap-silk", "coal-window", "counterweight", "deep-kiln", "last-light",
        "season-wheel", "serrated-silk", "side-door", "slatted-sunlight", "still-point", "swaying-reeds",
        "tidal-press", "tide-organ", "tiered-dawn", "warm-chimney"
    };
    return ids;
}

int programOfPreset(std::string_view key) {
    const auto& ids = programPresetIds();
    for (size_t i = 0; i < ids.size(); ++i)
        if (key == kFactoryKeyPrefix + std::string(ids[i])) return static_cast<int>(i) + 1;
    return 0;
}

const PresetEntry* programPreset(int program) {
    if (program < 1 || program > static_cast<int>(programPresetIds().size())) return nullptr;
    const std::string key = kFactoryKeyPrefix + std::string(programPresetIds()[static_cast<size_t>(program - 1)]);
    for (const PresetEntry& e : factoryEntries())
        if (e.key == key) return &e;
    return nullptr;
}

}  // namespace sqn
