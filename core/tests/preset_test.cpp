// Preset management (docs/SPEC-presetverwaltung-v0.1.md section 13): categories, search, the user folder with its limits, the
// file actions ("no data loss" after each of them), favourites, the program list and the state of one instance. Works only in a
// temporary folder, and the trash is a folder of its own.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>

#include "sqn/blocks.h"
#include "sqn/dice.h"
#include "sqn/json.h"
#include "sqn/preset_files.h"
#include "sqn/preset_session.h"
#include "sqn/ui_logic.h"
#define SQN_ROWCOVER_NAME "sqn_preset_tests"
#define SQN_ROWCOVER_COUNTERS gChecks, gFailures
#include "row_cover.h"

#if !defined(_WIN32)
#include <csignal>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace sqn;
namespace fs = std::filesystem;

static int gChecks = 0, gFailures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        ++gChecks;                                                      \
        if (!(cond)) {                                                  \
            ++gFailures;                                                \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
        }                                                               \
    } while (0)

namespace {

void write(const fs::path& p, const std::string& bytes) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << bytes;
}
std::string read(const fs::path& p) { return readFileLimited(p, 4u << 20).value_or("<unreadable>"); }

struct TestTrash : Trash {
    fs::path dir;
    bool fails = false;
    int count = 0;
    bool moveToTrash(const fs::path& file) override {
        if (fails) return false;
        fs::create_directories(dir);
        std::error_code ec;
        fs::rename(file, dir / (std::to_string(count++) + "-" + utf8FromPath(file.filename())), ec);
        return !ec;
    }
};

// A fresh SQN user folder with spaces and umlauts in its path.
struct Sandbox {
    fs::path root, user;
    TestTrash trash;
    Sandbox() {
        static int n = 0;
        root = fs::temp_directory_path() / pathFromUtf8("sqn presets Ü " + std::to_string(std::random_device{}()) + "-" + std::to_string(n++));
        user = root / "SQN";
        trash.dir = root / "trash";
        fs::create_directories(user);
    }
    ~Sandbox() {
        std::error_code ec;
        for (auto it = fs::recursive_directory_iterator(root, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
            fs::permissions(it->path(), fs::perms::owner_all, fs::perm_options::add, ec);
        fs::remove_all(root, ec);
    }
    PresetFolder folder() { return PresetFolder(user, trash); }
    fs::path presets() const { return user / kPresetsFolderName; }
    std::shared_ptr<const PresetList> scan() const { return scanPresets(user); }
    // Every content of every file below the root (trash included).
    std::multiset<std::string> contents() const {
        std::multiset<std::string> out;
        for (const auto& e : fs::recursive_directory_iterator(root))
            if (e.is_regular_file()) out.insert(read(e.path()));
        return out;
    }
};
// "No data loss": whatever was there before is still a file or in the trash.
bool nothingLost(const std::multiset<std::string>& before, const Sandbox& s) {
    const auto after = s.contents();
    return std::includes(after.begin(), after.end(), before.begin(), before.end());
}

Document sound(const std::string& name, const std::string& formula = "sin1(ph)") {
    Document d = initDocument();
    d.name = name;
    d.slots[1].formula = formula;
    d.meta = PatchMeta{};
    return d;
}
size_t userCount(const PresetList& l) {
    size_t n = 0;
    for (const auto& e : l.entries) n += e.factory ? 0 : 1;
    return n;
}
std::string code(const std::optional<Diagnostic>& d) { return d ? d->code : std::string(); }

void tagTests() {
    CHECK(kTags[static_cast<size_t>(categoryOf({"percussion", "kick"}))].id == std::string("kick"));
    CHECK(categoryOf({"init"}) == -1 && categoryOf({"dark", "techno"}) == -1);
    CHECK((withCategory({"percussion", "mine", "dark", "kick"}, "bass") == std::vector<std::string>{"bass", "mine", "dark"}));
    for (const BuiltinPreset& p : builtinPresets()) {
        if (std::string(p.id) == "init") continue;
        CHECK(categoryOf(p.doc.meta.tags) >= 0);
        for (const std::string& t : p.doc.meta.tags) CHECK(tagIndex(t) >= 0);
    }
    for (const BuiltinTemplate& t : builtinTemplates()) CHECK(t.doc.meta.tags == std::vector<std::string>{"template"});
    std::set<std::string> ids;
    for (size_t i = 0; i < kTags.size(); ++i) {
        CHECK(ids.insert(kTags[i].id).second);
        CHECK((kTags[i].group == TagGroup::Category) == (i < static_cast<size_t>(kCategoryCount)));
        CHECK((kTags[i].group == TagGroup::Mark) == (std::string(kTags[i].id) == kAiTag));
    }
    std::vector<std::string> marked{"bass", "ai", "mine", "ai"};
    markAi(marked, true);
    CHECK((marked == std::vector<std::string>{"bass", "mine", "ai"}));
    markAi(marked, false);
    CHECK((marked == std::vector<std::string>{"bass", "mine"}) && !hasAiTag(marked));
    // What comes with the product carries no mark.
    for (const BuiltinPreset& p : builtinPresets()) CHECK(!hasAiTag(p.doc.meta.tags));
}

// The filter "by AI" (spec section 3b).
void aiFilterTests() {
    Sandbox s;
    Document d = sound("From the machine");
    d.meta.tags = {"bass", kAiTag};
    Document mine = sound("Mine");
    mine.meta.tags = {"bass"};
    CHECK(s.folder().saveAs(mine).ok);
    PresetFilter f;
    f.aiOnly = true;
    // Without such a preset there is no button, so the filter must not hide anything.
    CHECK(!hasAiPreset(*s.scan()) && filterPresets(*s.scan(), f).size() == filterPresets(*s.scan(), {}).size());
    CHECK(s.folder().saveAs(d).ok);
    const auto list = s.scan();
    CHECK(hasAiPreset(*list));
    const auto found = filterPresets(*list, f);
    CHECK(found.size() == 1 && found.front()->name == "From the machine");
    f.origin = PresetOrigin::Factory;
    CHECK(filterPresets(*list, f).empty());
}

void searchTests() {
    CHECK(foldName("Fläche") == foldName("FLA\xCC\x88" "CHE"));  // precomposed and decomposed
    CHECK(foldName("Fläche") != foldName("Flache"));
    CHECK(foldName("Fläche", true) == "flache");
    CHECK(foldName("Łódź", true) == "łodz");

    Sandbox s;
    Document d = sound("Über Größe");
    d.meta.tags = {"pad", "dark", "my own"};
    d.meta.author = "Zoë";
    d.meta.description = "A slow cloud";
    CHECK(s.folder().saveAs(d).ok);
    const auto list = s.scan();
    CHECK(list->entries.size() == 100 && userCount(*list) == 1);  // 99 factory presets and mine
    auto find = [&](const std::string& text, PresetOrigin origin = PresetOrigin::All) {
        PresetFilter f;
        f.search = text;
        f.origin = origin;
        std::vector<std::string> names;
        for (const auto* e : filterPresets(*list, f)) names.push_back(e->name);
        return names;
    };
    const std::vector<std::string> mine{"Über Größe"};
    for (const char* q : {"uber", "ÜBER", "grosse", "zoe", "cloud", "dunkel", "DARK", "my own", "cloud  dark"}) CHECK(find(q, PresetOrigin::User) == (std::string(q) == "grosse" ? std::vector<std::string>{} : mine));
    CHECK(find("große") == mine);
    // The German category word, and the order by name.
    CHECK((find("flache") == std::vector<std::string>{"Bent Horizon", "Bit Fence", "Caesura", "Cellar Weather", "Clap Silk", "Coal Window", "Counterweight", "Deep Kiln",
                                                   "Golden Mist", "Last Light", "Pad", "Season Wheel", "Serrated Silk", "Side Door", "Slatted Sunlight", "Slow Quilt", "Still Point", "Swaying Reeds",
                                                   "Tidal Press", "Tide Organ", "Tiered Dawn", "Über Größe", "Warm Chimney"}));
    for (const char* word : {"sequenz", "sequence"}) {
        const auto found = find(word);
        CHECK(found.size() >= 4 && std::find(found.begin(), found.end(), "Arp") != found.end() && std::find(found.begin(), found.end(), "Pad") == found.end());
    }
    CHECK(find("sin1").empty());  // formulas are not searched
    CHECK(find("").size() == 100);

    // Where the words were found, in the original spelling: composed, decomposed, several, overlapping, broken UTF-8.
    const auto hits = [](const std::string& text, const char* search) {
        std::string out;
        for (const auto& [from, to] : findSearchWords(text, search)) out += "[" + text.substr(from, to - from) + "]";
        return out;
    };
    CHECK(hits("Über Größe", "uber") == "[Über]" && hits("Über Größe", "GRÖ er") == "[er][Grö]" && hits("Fla\xCC\x88" "che", "fla") == "[Fla\xCC\x88]");
    CHECK(hits("Bass bass", "bas ass") == "[Bass][bass]" && hits("Bass", "").empty() && hits("Bass", "x").empty() && hits("", "a").empty());
    CHECK(hits("\xFF" "a\xC3", "a") == "[a]");
    // Why it is in the list although the word is not in the name.
    const auto places = [&](const char* search) {
        std::string out;
        for (const auto& e : list->entries)
            if (!e.factory)
                for (const auto& p : searchPlaces(e, search)) out += std::to_string(static_cast<int>(p.field)) + ":" + p.text + (p.word.empty() ? "" : "=" + p.word) + ";";
        return out;
    };
    CHECK(places("uber").empty() && places("").empty() && places("zoe") == "1:Zoë;" && places("cloud slow") == "2:A slow cloud;");
    CHECK(places("dunkel") == "0:dark=dunkel;" && places("DARK uber") == "0:dark=dark;" && places("my own") == "0:my own=my own;");
    // Every result can say where: the name or a place, for every word.
    for (const char* q : {"bass", "dunkel", "k2", "klirrwerk", "e", "sequenz"}) {
        PresetFilter g;
        g.search = q;
        for (const auto* e : filterPresets(*list, g)) {
            const auto where = searchPlaces(*e, q);
            CHECK(!findSearchWords(e->name, q).empty() != !where.empty());
            for (const auto& p : where) CHECK(!findSearchWords(p.word.empty() ? p.text : p.word, q).empty());
        }
    }
    // A long description: a piece around the word, in one line.
    PresetEntry far;
    far.name = "Far";
    far.doc.meta.description = "One two three four five six seven eight nine\nten needle eleven twelve thirteen fourteen fifteen sixteen.";
    const auto cut = searchPlaces(far, "needle");
    CHECK(cut.size() == 1 && cut[0].text.size() < 70 && cut[0].text.find("nine ten needle eleven") != std::string::npos && cut[0].text.starts_with("…") && cut[0].text.ends_with("…"));

    PresetFilter f;
    f.category = tagIndex("pad");
    CHECK(filterPresets(*list, f).size() == 23);
    f.tags = {"dark"};
    CHECK(filterPresets(*list, f).size() == 7);  // six factory pads and mine
    f = {};
    f.origin = PresetOrigin::Factory;
    CHECK(filterPresets(*list, f).size() == 99);
    f.origin = PresetOrigin::User;
    CHECK(filterPresets(*list, f).size() == 1);

    // Sorted by category, inside it by name; previous and next wrap, an unknown one gives the first.
    const auto all = filterPresets(*list, {});
    CHECK(all.size() == 100 && all[0]->key == "factory:fold-kick" && all[1]->key == "factory:kick");
    for (size_t i = 1; i < all.size(); ++i)
        CHECK(all[i - 1]->category < all[i]->category ||
              (all[i - 1]->category == all[i]->category && foldName(all[i - 1]->name, true) <= foldName(all[i]->name, true)));
    CHECK(presetNeighbour(all, all.front()->key, -1) == all.back());
    CHECK(presetNeighbour(all, all.back()->key, 1) == all.front());
    CHECK(presetNeighbour(all, "factory:bass", 1) != nullptr && presetNeighbour(all, "factory:bass", -1) != presetNeighbour(all, "factory:bass", 1));
    CHECK(presetNeighbour(all, "gone", 1) == all.front());
    CHECK(presetNeighbour({}, "x", 1) == nullptr);
}

// The name offered after "taken" must work, also when what holds the name is not in the list (a folder of that name, or a
// file past the reading limit).
void suggestionTests() {
    Sandbox s;
    fs::create_directories(s.presets() / "Deep.sqnpatch");
    fs::create_directories(s.presets() / "Deep 2.sqnpatch");
    Document d = initDocument();
    d.name = "Deep";
    const PresetWrite first = s.folder().saveAs(d);
    CHECK(!first.ok && first.error && first.error->id == ErrorId::RNameTaken);
    CHECK(first.suggestion == "Deep 3");
    d.name = first.suggestion;
    CHECK(s.folder().saveAs(d).ok);
}

#if !defined(_WIN32)
// Several processes (two DAWs, the app and a DAW) set favourites at the same time: none is lost, and a process that holds the
// lock for ever does not hang the others.
void favouriteProcessTests() {
    Sandbox s;
    constexpr int kProcesses = 4, kEach = 60;
    std::vector<pid_t> children;
    for (int p = 0; p < kProcesses; ++p) {
        const pid_t pid = fork();
        if (pid == 0) {
            bool ok = true;
            // A change that finds the lock taken for 1 s gives up and says so; on a busy machine four processes in a tight loop
            // can starve one that long, so it asks again (nothing may be lost all the same).
            for (int i = 0; i < kEach; ++i) {
                bool done = false;
                for (int attempt = 0; attempt < 30 && !done; ++attempt)
                    done = s.folder().setFavourite("user:" + std::to_string(p) + "-" + std::to_string(i), true).ok;
                ok = done && ok;
            }
            _exit(ok ? 0 : 1);
        }
        children.push_back(pid);
    }
    for (const pid_t pid : children) {
        int status = 1;
        CHECK(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    }
    CHECK(s.scan()->favourites.size() == static_cast<size_t>(kProcesses * kEach));

    const int fd = ::open((s.user / "favourites.lock").c_str(), O_RDWR | O_CREAT, 0600);
    CHECK(fd >= 0 && flock(fd, LOCK_EX) == 0);
    const auto r = s.folder().setFavourite("user:late", true);  // gives up instead of waiting for ever, and writes nothing
    CHECK(!r.ok && r.problem && r.problem->id == ErrorId::RWriteFailed);
    CHECK(s.scan()->favourites.count("user:late") == 0);
    ::close(fd);
    CHECK(s.folder().setFavourite("user:late", true).ok && s.scan()->favourites.count("user:late") == 1);
}
#endif

// "Save" over a file with fields this version does not know: the old file goes to the trash first, as with "Rename".
void unknownFieldsSaveTests() {
    Sandbox s;
    auto d = initDocument();
    d.name = "Newer";
    CHECK(s.folder().saveAs(d).ok);
    const fs::path file = s.presets() / "Newer.sqnpatch";
    std::string newer = read(file);
    newer.insert(newer.find('{') + 1, "\"sparkle\": 7,");
    write(file, newer);
    auto changed = d;
    changed.slots.back().formula = "gate * 0.25";
    const std::string key = "user:Newer.sqnpatch";

    s.trash.fails = true;
    const auto before = s.contents();
    const auto refused = s.folder().save(changed, key, presetHash(newer), false);
    CHECK(!refused.ok && refused.error && refused.error->id == ErrorId::RTrashFailed);
    CHECK(read(file) == newer && s.contents() == before);  // nothing overwritten, no temporary file left

    s.trash.fails = false;
    const auto saved = s.folder().save(changed, key, presetHash(newer), false);
    CHECK(saved.ok && saved.fileHash == presetHash(read(file)));
    CHECK(s.trash.count == 1 && s.contents().count(newer) == 1);

    // A file without unknown fields is replaced as before, nothing goes to the trash.
    changed.slots.back().formula = "gate * 0.5";
    CHECK(s.folder().save(changed, key, saved.fileHash, false).ok && s.trash.count == 1);
}

void folderTests() {
    Sandbox s;
    CHECK(s.scan()->entries.size() == 99 && !s.scan()->folderProblem && !fs::exists(s.presets()));  // reading creates nothing
    CHECK(scanPresets({})->entries.size() == 99);
    const std::string good = serializePatch(sound("Good"));
    write(s.presets() / "Good.sqnpatch", good);
    write(s.presets() / "Twin.sqnpatch", good);  // the same name twice, from outside: both are shown
    write(s.presets() / "broken.sqnpatch", "{ nonsense");
    write(s.presets() / "empty.sqnpatch", "");
    write(s.presets() / "cut.sqnpatch", good.substr(0, good.size() / 2));
    write(s.presets() / "huge.sqnpatch", std::string(3u << 20, ' '));
    write(s.presets() / "_hidden.sqnpatch", good);
    write(s.presets() / ".hidden.sqnpatch", good);
    write(s.presets() / "notes.txt", good);
    write(s.presets() / "sub" / "Deep.sqnpatch", good);
    Document bad = sound("Formula error", "sin1(");
    bad.meta.author = "a\xc2\x85" "b";  // a control character the format itself lets through
    write(s.presets() / "wrong.sqnpatch", serializePatch(bad));
#if !defined(_WIN32)
    fs::create_directory_symlink(s.presets() / "sub", s.presets() / "link.sqnpatch");
    write(s.root / "elsewhere.sqnpatch", serializePatch(sound("Linked file")));
    fs::create_symlink(s.root / "elsewhere.sqnpatch", s.presets() / "file link.sqnpatch");
    fs::create_symlink("/dev/zero", s.presets() / "zero.sqnpatch");
#endif
    const auto before = s.contents();
    const auto list = s.scan();
    CHECK(list->unreadable.size() == 4);
    for (const auto& u : list->unreadable) CHECK(u.error.code.rfind("SQN-", 0) == 0);
#if !defined(_WIN32)
    CHECK(userCount(*list) == 4 && list->userFiles == 8);
#endif
    const PresetEntry* wrong = list->find("user:wrong.sqnpatch");
    CHECK(wrong && wrong->doc.meta.author == "ab");  // a formula error is readable, control characters are gone
    CHECK(s.contents() == before);

    const std::string signature = presetFolderSignature(s.user);
    CHECK(presetFolderSignature(s.user) == signature);
    write(s.presets() / "Good.sqnpatch", serializePatch(sound("Good", "0")));
    CHECK(presetFolderSignature(s.user) != signature);

    Sandbox many;
    for (int i = 0; i < 2001; ++i) {
        char name[32];
        std::snprintf(name, sizeof(name), "p%05d.sqnpatch", i);
        write(many.presets() / name, "x");
    }
    const auto full = many.scan();
    CHECK(full->userFiles == 2001 && full->unreadable.size() == kMaxUserPresets && code(full->limitNote) == "SQN-R008");

    Sandbox blocked;
    write(blocked.presets(), "a file, not a folder");
    CHECK(code(blocked.scan()->folderProblem) == "SQN-R001" && blocked.scan()->entries.size() == 99);
    CHECK(code(blocked.folder().saveAs(sound("x")).error) == "SQN-R001");
}

void nameTests() {
    CHECK(validPresetName("Mein Bass 2 (Ü)"));
    CHECK(validPresetName(std::string(64, 'a')) && !validPresetName(std::string(65, 'a')));
    for (const char* bad : {"", "a/b", "a\\b", "a:b", "_x", ".x", "a\nb", "a\x7f", "a\xc2\x85", "a\xff"}) CHECK(!validPresetName(bad));
    for (const char* device : {"CON", "con", "Prn", "AUX.old", "nul ", "COM1", "lpt9", "COM\xc2\xb9"}) CHECK(!validPresetName(device));
    for (const char* fine : {"Contra", "CON 2", "COM10", "Common", "lpt", "A CON"}) CHECK(validPresetName(fine));
    Sandbox s;
    const auto list = s.scan();
    CHECK(freePresetName(*list, "Solo") == "Solo");
    CHECK(freePresetName(*list, "bass") == "bass 2");
    CHECK(s.folder().saveAs(sound("Bass 2")).ok);
    CHECK(freePresetName(*s.scan(), "Bass 2") == "Bass 3");
    CHECK(s.folder().saveAs(sound("Kick 808")).ok);
    CHECK(freePresetName(*s.scan(), "Kick 808") == "Kick 808 2");  // "808" is not a counter of "Kick"

    // Random names: what is called valid can be saved and read back; nothing else ever leaves the folder.
    std::mt19937 rng(7);
    const std::string alphabet[] = {"a", "B", " ", ".", "_", "/", "\\", ":", "ä", "a\xCC\x88", "\x01", "?", "*", "\"", "..", "€", "😀", "\xff"};
    for (int i = 0; i < 400; ++i) {
        std::string name;
        const int length = static_cast<int>(rng() % (i % 7 == 0 ? 90u : 8u));
        for (int k = 0; k < length; ++k) name += alphabet[rng() % std::size(alphabet)];
        const auto before = s.contents();
        const PresetWrite r = s.folder().saveAs(sound(name));
        CHECK(nothingLost(before, s));
        if (!validPresetName(name)) CHECK(!r.ok);
        else if (r.ok) {
            const auto now = s.scan();
            const PresetEntry* e = now->find(r.key);
            CHECK(e && e->name == e->doc.name && e->name == r.document.name);
        }
    }
    CHECK(std::distance(fs::directory_iterator(s.root), fs::directory_iterator()) == 1);  // only SQN/
    CHECK(s.scan()->unreadable.empty());
}

void fileActionTests() {
    Sandbox s;
    PresetFolder f = s.folder();
    Document d = sound("Mine");
    d.meta.licence = "bank licence";
    d.meta.tags = {"mine-only", "bass"};
    const PresetWrite first = f.saveAs(d);
    CHECK(first.ok && first.key == "user:Mine.sqnpatch" && fs::exists(s.presets() / "README.txt"));
    CHECK(read(s.presets() / "Mine.sqnpatch") == serializePatch(d) && first.fileHash == presetHash(serializePatch(d)));
    CHECK(s.scan()->find(first.key)->doc.meta.tags == d.meta.tags);  // unknown tags and the licence stay

    // Names: a factory preset can never be replaced, a user preset only after confirmation and through the trash.
    auto before = s.contents();
    PresetWrite r = f.saveAs(sound("BASS"));
    CHECK(!r.ok && code(r.error) == "SQN-R004" && r.suggestion == "BASS 2" && r.takenKey.empty());
    CHECK(!f.saveAs(sound("BASS"), "factory:bass").ok);
    r = f.saveAs(sound("mine", "0"));
    CHECK(!r.ok && r.takenKey == first.key && s.trash.count == 0 && s.contents() == before);
    s.trash.fails = true;
    CHECK(code(f.saveAs(sound("mine", "0"), first.key).error) == "SQN-R005" && s.contents() == before);
    s.trash.fails = false;
    r = f.saveAs(sound("mine", "0"), first.key);
    CHECK(r.ok && s.trash.count == 1 && nothingLost(before, s) && userCount(*s.scan()) == 1);
    const PresetWrite mine = r;

    // Save: over the own origin without the trash (V11); changed from outside: ask, then the other version goes to the trash.
    r = f.save(sound("mine", "0.5 * sin1(ph)"), mine.key, mine.fileHash);
    CHECK(r.ok && s.trash.count == 1 && userCount(*s.scan()) == 1);
    const PresetWrite saved = r;
    const fs::path file = s.presets() / pathFromUtf8(saved.key.substr(5));
    write(file, serializePatch(sound("mine", "0.1")));
    before = s.contents();
    r = f.save(sound("mine", "0.2"), saved.key, saved.fileHash);
    CHECK(!r.ok && code(r.error) == "SQN-R006" && s.contents() == before);
    r = f.save(sound("mine", "0.2"), saved.key, saved.fileHash, true);
    CHECK(r.ok && s.trash.count == 2 && nothingLost(before, s));
    fs::remove(file);
    CHECK(code(f.save(sound("mine"), saved.key, r.fileHash).error) == "SQN-R006" && !fs::exists(file));
    CHECK(f.save(sound("mine"), saved.key, r.fileHash, true).ok && fs::exists(file));
    CHECK(code(f.save(sound("x"), "factory:bass", 0).error) == "SQN-R003");
    CHECK(code(f.save(sound("x"), "user:../x.sqnpatch", 0).error) == "SQN-R003");
    CHECK(code(f.save(sound("Pad"), saved.key, presetHash(read(file))).error) == "SQN-R004");  // renamed into a taken name

    // Rename: new name and file, the favourite follows; a change of case only; never onto another preset.
    CHECK(f.setFavourite(saved.key, true).ok);
    CHECK(f.saveAs(sound("Other")).ok);
    before = s.contents();
    CHECK(code(f.rename(saved.key, "other").error) == "SQN-R004" && s.contents() == before);
    CHECK(code(f.rename(saved.key, "a/b").error) == "SQN-R003" && code(f.rename("factory:bass", "x").error) == "SQN-R003");
    r = f.rename(saved.key, "Renamed");
    CHECK(r.ok && r.key == "user:Renamed.sqnpatch" && !fs::exists(file) && s.scan()->find(r.key)->name == "Renamed");
    CHECK(s.scan()->favourites == std::set<std::string>{r.key});
    r = f.rename(r.key, "RENAMED");
    CHECK(r.ok && s.scan()->find(r.key) && s.scan()->find(r.key)->name == "RENAMED" && userCount(*s.scan()) == 2);
    // A field of a newer version would be dropped by rewriting: the old file is kept in the trash.
    std::string extra = serializePatch(sound("Extra"));
    extra.insert(extra.find('{') + 1, "\n  \"fromTheFuture\": 1,");
    write(s.presets() / "Extra.sqnpatch", extra);
    before = s.contents();
    CHECK(f.rename("user:Extra.sqnpatch", "Extra two").ok && nothingLost(before, s));
    write(s.presets() / "junk.sqnpatch", "junk");
    before = s.contents();
    CHECK(!f.rename("user:junk.sqnpatch", "Fine").ok && !f.saveAs(sound("junk"), "user:junk.sqnpatch").ok && s.contents() == before);

    // Delete: trash or nothing.
    s.trash.fails = true;
    CHECK(code(f.remove("user:Other.sqnpatch")) == "SQN-R005" && s.contents() == before);
    s.trash.fails = false;
    CHECK(!f.remove("user:Other.sqnpatch") && nothingLost(before, s) && !fs::exists(s.presets() / "Other.sqnpatch"));
    CHECK(code(f.remove("user:Other.sqnpatch")) == "SQN-R006" && f.remove("factory:bass").has_value());

    // Disk full and a folder without write rights: the old file stays whole, nothing is left behind.
#if !defined(_WIN32)
    const auto files = [&] { return std::distance(fs::directory_iterator(s.presets()), fs::directory_iterator()); };
    const PresetWrite keep = f.saveAs(sound("Keep"));
    CHECK(keep.ok);
    before = s.contents();
    const auto count = files();
    {
        std::signal(SIGXFSZ, SIG_IGN);
        rlimit old{};
        getrlimit(RLIMIT_FSIZE, &old);
        rlimit small = old;
        small.rlim_cur = 200;
        std::fflush(nullptr);
        setrlimit(RLIMIT_FSIZE, &small);
        const PresetWrite a = f.save(sound("Keep", "0"), keep.key, keep.fileHash);
        const PresetWrite b = f.saveAs(sound("New one"));
        const PresetWrite c = f.saveAs(sound("keep", "0"), keep.key);
        setrlimit(RLIMIT_FSIZE, &old);
        CHECK(code(a.error) == "SQN-R002" && code(b.error) == "SQN-R002" && code(c.error) == "SQN-R002");
    }
    CHECK(s.contents() == before && files() == count);
    if (geteuid() != 0) {
        fs::permissions(s.presets(), fs::perms::owner_read | fs::perms::owner_exec);
        CHECK(code(f.save(sound("Keep", "0"), keep.key, keep.fileHash).error) == "SQN-R002");
        CHECK(code(f.saveAs(sound("New one")).error) == "SQN-R002");
        CHECK(!f.rename(keep.key, "Elsewhere").ok);
        fs::permissions(s.presets(), fs::perms::owner_all);
        CHECK(s.contents() == before && files() == count);
    }
#endif
}

void importTests() {
    Sandbox s;
    PresetFolder f = s.folder();
    const fs::path in = s.root / "downloads";
    write(in / "Good.sqnpatch", serializePatch(sound("Good")));
    write(in / "other" / "Good.sqnpatch", serializePatch(sound("Good", "0")));
    write(in / "copy.sqnpatch", serializePatch(sound("Good")));
    write(in / "_secret.sqnpatch", serializePatch(sound("Secret")));
    write(in / "bad.sqnpatch", "{");
    write(in / "note.txt", "x");
    fs::create_directories(in / "folder.sqnpatch");
    auto before = s.contents();
    const PresetImport r = f.importFiles({in / "Good.sqnpatch", in / "other" / "Good.sqnpatch", in / "copy.sqnpatch", in / "_secret.sqnpatch",
                                          in / "bad.sqnpatch", in / "note.txt", in / "folder.sqnpatch", in / "missing.sqnpatch"});
    CHECK(!r.error && r.imported == 3 && r.keys.size() == 4 && r.rejected.size() == 4);
    for (const auto& x : r.rejected) CHECK(x.reason.code == "SQN-R007" && x.reason.args[1].rfind("SQN-", 0) == 0);
    CHECK(nothingLost(before, s));  // the originals stay
    CHECK(read(s.presets() / "Good.sqnpatch") == read(in / "Good.sqnpatch"));
    CHECK(read(s.presets() / "Good 2.sqnpatch") == read(in / "other" / "Good.sqnpatch"));  // never over an existing file
    CHECK(fs::exists(s.presets() / "Secret.sqnpatch"));  // a name the folder reads
    CHECK(f.importFiles({in / "Good.sqnpatch"}).imported == 0 && userCount(*s.scan()) == 3);

    std::vector<fs::path> many;
    for (int i = 0; i < 101; ++i) {
        many.push_back(in / "many" / ("m" + std::to_string(i) + ".sqnpatch"));
        write(many.back(), serializePatch(sound("m" + std::to_string(i))));
    }
    const PresetImport big = f.importFiles(many);
    CHECK(big.imported == 100 && big.rejected.size() == 1);
}

// A real throw of the dice core, as the message thread gets it (no judge: every checked candidate is accepted).
Document thrown(DiceType type, uint64_t seed, const Document& start, DiceMode mode = DiceMode::New) {
    DiceRequest q;
    q.type = type;
    q.mode = mode;
    q.seed = seed;
    q.lang = Lang::De;
    const std::atomic<uint64_t> newest{0};
    const DiceResult r = roll(start, q, newest);
    CHECK(r.ok);
    return r.doc;
}

void throwTests() {
    Sandbox s;
    PresetFolder f = s.folder();
    CHECK(!f.saveThrow(initDocument(), true).ok && userCount(*s.scan()) == 0);  // never diced

    const Document d = thrown(DiceType::Bass, 4711, initDocument());
    const std::string seed = formatDiceSeed(4711);
    const PresetWrite a = f.saveThrow(d, true);
    CHECK(a.ok && !a.error && a.document.name == "Würfel Bass " + seed);
    CHECK((a.document.meta.tags == std::vector<std::string>{"bass"}));
    CHECK(a.document.dice == d.dice && s.scan()->find(a.key)->doc.dice == d.dice);
    CHECK(s.scan()->favourites == std::set<std::string>{a.key});
    Document again = d;
    again.settings[static_cast<size_t>(Setting::MasterGainDb)] = -20.0;  // only the listening volume moved
    again.locks.knobs = {0};
    again.dice.strengthMutate = 80;
    CHECK(f.saveThrow(again, true).key == a.key && userCount(*s.scan()) == 1);
    Document changed = d;
    changed.slots.back().formula = "0";  // the same seed, another sound
    const PresetWrite b = f.saveThrow(changed, true);
    CHECK(b.ok && b.document.name == "Würfel Bass " + seed + " 2" && userCount(*s.scan()) == 2);
    CHECK(f.saveThrow(changed, true).key == b.key && userCount(*s.scan()) == 2);
    CHECK(f.saveThrow(thrown(DiceType::Kick, 1, initDocument()), false).document.name == "Dice Kick " + formatDiceSeed(1));
    CHECK(f.saveThrow(thrown(DiceType::Arp, 1, initDocument()), true).document.name == "Würfel Arpeggio " + formatDiceSeed(1));
    CHECK(f.saveThrow(thrown(DiceType::Pad, 1, initDocument()), true).document.meta.tags == std::vector<std::string>{"pad"});

    // In the session: the heart makes the written preset the origin; a second heart on the unchanged throw creates nothing.
    Session session;
    PresetSession presets(session);
    CHECK(session.execute(makeSetPatch(thrown(DiceType::Bass, 99, session.document()))).ok);
    const auto ticket = presets.ticket();
    const PresetWrite heart = f.saveThrow(session.document(), true);
    presets.saved(heart, ticket);
    CHECK(presets.key() == heart.key && !presets.modified(s.scan().get()));
    const auto count = userCount(*s.scan());
    CHECK(f.saveThrow(session.document(), true).key == heart.key && userCount(*s.scan()) == count);
}

void favouriteTests() {
    Sandbox s;
    PresetFolder f = s.folder(), other = s.folder();  // two instances
    CHECK(f.setFavourite("factory:bass", true).ok);
    CHECK(other.setFavourite("user:gone.sqnpatch", true).ok);
    CHECK(f.setFavourite("factory:pad", true).ok);
    CHECK((s.scan()->favourites == std::set<std::string>{"factory:bass", "factory:pad", "user:gone.sqnpatch"}));
    CHECK(f.setFavourite("factory:pad", false).ok && s.scan()->favourites.size() == 2);
    PresetFilter only;
    only.favouritesOnly = true;
    CHECK(filterPresets(*s.scan(), only).size() == 1);

    const fs::path file = s.user / kFavouritesFileName;
    for (int i = 0; i < 2; ++i) {
        const std::string junk = i == 0 ? "not json" : "{\"version\": 2, \"favourites\": []}";
        write(file, junk);
        const auto scan = s.scan();
        CHECK(code(scan->favouritesProblem) == "SQN-R009" && scan->favourites.empty() && read(file) == junk);  // reading changes nothing
        const auto before = s.contents();
        const auto r = f.setFavourite("factory:kick", true);
        CHECK(r.ok && code(r.problem) == "SQN-R009" && nothingLost(before, s));
    }
    CHECK(read(s.user / "favourites.bad.json") == "not json" && fs::exists(s.user / "favourites.bad.2.json"));

    // Fuzzing: random damage never crashes, and whatever was there is kept when it is not readable.
    std::mt19937 rng(11);
    const std::string good = serializeFavourites({"factory:bass", "user:a\"\\ü.sqnpatch"});
    CHECK(parseFavourites(good) && parseFavourites(good)->size() == 2);
    for (int i = 0; i < 3000; ++i) {
        std::string x = good;
        for (int k = 0, n = 1 + static_cast<int>(rng() % 4); k < n; ++k) {
            const size_t at = rng() % (x.size() + 1);
            switch (rng() % 3) {
                case 0: x.insert(at, 1, static_cast<char>(rng())); break;
                case 1: x.erase(at, 1 + rng() % 8); break;
                default: x = x.substr(0, at) + "[[[{\"" + x.substr(at); break;
            }
        }
        const auto keys = parseFavourites(x);
        if (keys) CHECK(parseFavourites(serializeFavourites(*keys)) == keys);
        if (i % 100 == 0) {
            write(file, x);
            const auto before = s.contents();
            CHECK(f.setFavourite("factory:kick", true).ok);
            if (!keys) CHECK(nothingLost(before, s));
        }
    }
}

void programTests() {
    std::ifstream in(SQN_REPO_ROOT "/core/tests/program_list.txt");
    CHECK(in.good());
    std::vector<std::string> frozen;
    for (std::string line; std::getline(in, line);)
        if (!line.empty() && line[0] != '#') frozen.push_back(line);
    const auto& ids = programPresetIds();
    CHECK(ids.size() == frozen.size() && ids.size() < static_cast<size_t>(kProgramCount));
    for (size_t i = 0; i < std::min(ids.size(), frozen.size()); ++i) CHECK(frozen[i] == ids[i]);
    for (const BuiltinPreset& p : builtinPresets()) {  // every factory preset has its number (a new one is appended)
        if (std::string(p.id) == "init") continue;
        const int n = programOfPreset("factory:" + std::string(p.id));
        CHECK(n > 0 && programPreset(n) && programPreset(n)->doc == p.doc);
    }
    // The browser lists every factory preset but Init, with category, author and description; next and previous walk
    // through all of them and come round.
    const auto list = scanPresets({});
    const auto shown = filterPresets(*list, {});
    CHECK(shown.size() == ids.size());
    for (const PresetEntry* e : shown) {
        CHECK(e->factory && e->category >= 0 && !e->doc.meta.description.empty() && !e->doc.meta.tags.empty());
        if (programOfPreset(e->key) > 4) CHECK(e->doc.meta.author == "Klirrwerk");
    }
    for (const int step : {1, -1}) {
        std::set<std::string> seen;
        const PresetEntry* e = shown.empty() ? nullptr : shown.front();
        for (size_t i = 0; e != nullptr && i < shown.size(); ++i) {
            seen.insert(e->key);
            e = presetNeighbour(shown, e->key, step);
        }
        CHECK(seen.size() == ids.size() && !shown.empty() && e == shown.front());
    }
    CHECK(!programPreset(0) && !programPreset(static_cast<int>(ids.size()) + 1) && !programPreset(127) && !programPreset(-1));
    CHECK(programOfPreset("user:kick") == 0 && programOfPreset("") == 0);
}

double master(const Session& s) { return s.document().setting(Setting::MasterGainDb); }
void setMaster(Session& s, double v) { CHECK(s.execute(SetSetting{Setting::MasterGainDb, v}).ok); }
void knob(Session& s, float v) { CHECK(s.execute(SetParam{ParamKind::Knob, 0, v}).ok); }

void sessionTests() {
    const auto list = scanPresets({});
    const PresetEntry& bass = *list->find("factory:bass");
    const PresetEntry& pad = *list->find("factory:pad");
    Session s;
    PresetSession p(s);
    CHECK(s.load(initDocument()).ok);
    CHECK(p.key().empty() && p.program() == 0 && !p.modified() && !p.canSave());

    setMaster(s, -18.0);
    CHECK(!p.modified());  // the listening volume is not part of the sound
    CHECK(p.load(bass).changed && p.key() == "factory:bass" && p.program() == 2 && !p.modified() && master(s) == -18.0);
    CHECK(s.document().name == "Bass");
    CHECK(!p.load(bass).changed);
    knob(s, 0.1f);
    CHECK(p.modified());
    CHECK(s.undo().ok && !p.modified());
    CHECK(s.redo().ok && p.modified());
    CHECK(s.execute(SetParam{ParamKind::Knob, 0, bass.doc.knobs[0].value}).ok && !p.modified());

    // Values the host moves do not mark; a change by hand still does, and going back clears it.
    CHECK(s.executeFromHost(SetParam{ParamKind::Knob, 1, 0.9f}).changed && !p.modified());
    CHECK(s.executeFromHost(SetSlotOption{s.document().slots[0].id, SlotOption::Bypass, 1}).changed && !p.modified());
    knob(s, 0.2f);
    CHECK(p.modified());
    knob(s, bass.doc.knobs[0].value);
    CHECK(!p.modified());

    // Back to original: one step, the master stays.
    knob(s, 0.3f);
    setMaster(s, -9.0);
    const size_t depth = s.undoDepth();
    CHECK(p.backToOriginal().changed && s.undoDepth() == depth + 1 && !p.modified() && master(s) == -9.0);
    CHECK(s.document().knobs[1].value == bass.doc.knobs[1].value);
    CHECK(!p.backToOriginal().changed);
    CHECK(s.undo().ok && p.modified());

    // Undo of a switch brings the origin back with the sound.
    CHECK(p.load(pad).changed && p.key() == "factory:pad");
    CHECK(s.undo().ok && p.key() == "factory:bass" && p.program() == 2);
    CHECK(s.redo().ok && p.key() == "factory:pad");

    // Initialise, templates and a diced sound have no origin; a patch file brings its own master.
    CHECK(p.initialise().changed && p.key().empty() && p.program() == 0 && !p.modified() && master(s) == -9.0);
    CHECK(p.loadSound(builtinTemplates().front().doc).changed && p.key().empty() && !p.modified() && master(s) == -9.0);
    Document file = pad.doc;
    file.settings[static_cast<size_t>(Setting::MasterGainDb)] = -3.0;
    CHECK(p.loadFile(file).changed && master(s) == -3.0 && p.key().empty() && !p.modified());
    knob(s, 0.4f);
    CHECK(p.modified());
    CHECK(p.backToOriginal().changed && s.document().knobs[0].value == pad.doc.knobs[0].value);

    // A/B: two places, the same at the start; switching keeps what is left.
    CHECK(s.load(bass.doc).ok);
    CHECK(p.ab() == 0);
    knob(s, 0.11f);
    CHECK(p.selectAb(1).changed && p.ab() == 1 && s.document().knobs[0].value == bass.doc.knobs[0].value);  // B still is the start
    CHECK(p.load(pad).changed && p.ab() == 1);
    setMaster(s, -30.0);
    CHECK(p.selectAb(0).changed && p.ab() == 0 && s.document().knobs[0].value == 0.11f && master(s) == -30.0 && p.modified());
    CHECK(p.selectAb(1).changed && p.key() == "factory:pad" && !p.modified());
    CHECK(s.undo().ok && p.ab() == 0 && s.document().knobs[0].value == 0.11f);  // undo also goes back to the letter
    CHECK(p.selectAb(1).changed && p.key() == "factory:pad");
    p.copyAbToOther();
    const size_t steps = s.undoDepth();
    CHECK(!p.selectAb(0).changed && p.ab() == 0 && p.key() == "factory:pad" && s.undoDepth() == steps);

    // A repeat of the program the sound already has (PluginProcessor) sets the number only: it is no load, so whoever follows loads
    // (the dice panel) is not told, and there is no undo step.
    int loads = 0;
    p.onPresetLoaded = [&loads](const Document&) { ++loads; };
    CHECK(p.load(bass).changed && loads == 1);
    knob(s, 0.2f);
    const size_t before = s.undoDepth();
    p.adoptProgram(2);
    CHECK(loads == 1 && p.program() == 2 && s.undoDepth() == before && s.document().knobs[0].value == 0.2f);
}

void reloadTests() {
    Sandbox box;
    PresetFolder f = box.folder();
    Document d = sound("My Sound");
    const PresetWrite w = f.saveAs(d);
    CHECK(w.ok);
    const auto list = box.scan();
    Session s;
    PresetSession p(s);
    // A project that holds the preset as it is: the origin is found by name, nothing is marked.
    CHECK(s.loadFromBytes(serializePatch(d)).ok);
    CHECK(p.key().empty() && !p.modified() && p.program() == 0);
    p.resolve(*list);
    CHECK(p.key() == w.key && p.canSave() && !p.modified() && !p.modified(list.get()) && p.program() == 0 && !s.canUndo());
    p.resolve(*list);
    CHECK(p.key() == w.key);
    CHECK(!p.selectAb(1).changed && p.key() == w.key);  // A and B both know it

    // A project with an edited copy: the mark comes from the comparison, back to original gives the file.
    Document edited = d;
    edited.knobs[0].value = 0.25f;
    CHECK(s.loadFromBytes(serializePatch(edited)).ok);
    p.resolve(*list);
    CHECK(p.key() == w.key && p.modified());
    CHECK(p.backToOriginal().changed && s.document().knobs[0].value == d.knobs[0].value);

    // A factory preset by its name; an unknown or double name has no origin.
    CHECK(s.loadFromBytes(serializePatch(list->find("factory:kick")->doc)).ok);
    p.resolve(*list);
    CHECK(p.key() == "factory:kick" && !p.modified() && p.program() == 0 && !p.canSave());
    write(box.presets() / "Twin.sqnpatch", serializePatch(d));
    CHECK(s.loadFromBytes(serializePatch(d)).ok);
    p.resolve(*box.scan());
    CHECK(p.key().empty() && !p.modified());

    // The file changes or goes away from outside: the sound stays, the preset is marked.
    CHECK(p.load(*list->find(w.key)).ok && !p.modified(list.get()));
    write(box.presets() / "My Sound.sqnpatch", serializePatch(sound("My Sound", "0")));
    CHECK(!p.modified() && p.modified(box.scan().get()));
    fs::remove(box.presets() / "My Sound.sqnpatch");
    CHECK(p.modified(box.scan().get()) && s.document().name == "My Sound");
}

// After a file job: the written preset becomes the origin, a rename of the current one is followed.
void savedTests() {
    Sandbox box;
    PresetFolder f = box.folder();
    Session s;
    PresetSession p(s);
    CHECK(p.load(*box.scan()->find("factory:bass")).ok);
    CHECK(s.execute(SetParam{ParamKind::Knob, 0, 0.2f}).ok && p.modified());
    Document d = s.document();
    d.name = "My Bass";
    d.meta.author = "me";
    const auto ticket = p.ticket();
    const PresetWrite w = f.saveAs(d);
    const size_t depth = s.undoDepth();
    p.saved(w, ticket);
    CHECK(p.key() == w.key && p.canSave() && !p.modified() && p.program() == 0 && s.document().name == "My Bass" &&
          s.document().meta.author == "me" && s.undoDepth() == depth);
    CHECK(s.undo().ok && p.key() == w.key && p.modified());  // the knob goes back, the preset stays
    CHECK(s.redo().ok && !p.modified());

    const PresetWrite renamed = f.rename(w.key, "Deep");
    p.renamed(w.key, renamed);
    CHECK(p.key() == renamed.key && s.document().name == "Deep" && !p.modified() && !p.modified(box.scan().get()));
    CHECK(f.save(s.document(), p.key(), s.document().source->fileHash).ok);

    // Another sound came in while the file was written: it is left alone.
    const auto old = p.ticket();
    const PresetWrite late = f.saveAs(sound("Late"));
    CHECK(p.initialise().ok);
    p.saved(late, old);
    CHECK(p.key().empty() && s.document().name == "Init");

    // Replacing with something else in the way of the file: nothing goes to the trash.
    write(box.presets() / "Solo.sqnpatch", "junk");
    write(box.presets() / "other file.sqnpatch", serializePatch(sound("Solo")));
    const auto before = box.contents();
    const int trashed = box.trash.count;
    CHECK(code(f.saveAs(sound("Solo", "0"), "user:other file.sqnpatch").error) == "SQN-R004" && box.trash.count == trashed && box.contents() == before);
}

// A scan reads up to 2000 files of 1 MiB: a long text in one must cost about as much as blank space, not one call per byte.
void longTextSpeedTest() {
    constexpr size_t kBytes = 8u << 20;
    const auto fastest = [](const std::string& text) {
        double best = 1e18;
        for (int i = 0; i < 5; ++i) {
            json::Value v;
            Diagnostic err;
            const auto from = std::chrono::steady_clock::now();
            CHECK(json::parse(text, v, err));
            best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count());
        }
        return best;
    };
    const double blank = fastest(std::string(kBytes, ' ') + "1");
    CHECK(fastest("\"" + std::string(kBytes, 'a') + "\"") < blank * 4);
    // The runs end where they must: quote, backslash, control character, the first byte of a longer character.
    json::Value v;
    Diagnostic err;
    CHECK(json::parse("\"ab\\ncd\\\"ef\xC3\xA4gh\"", v, err) && v.text == "ab\ncd\"ef\xC3\xA4gh");
    CHECK(!json::parse("\"ab\ncd\"", v, err) && !json::parse("\"abcd", v, err));
}

}  // namespace

// Patches with block copies (the block library): the changed mark, back to the original and A/B carry the copies along.
void blockCopyTests() {
    Session session;
    PresetSession presets(session);
    const BlockLibrary& lib = BlockLibrary::builtin();
    CHECK(presets.load(*programPreset(1)).ok);
    const Document plain = session.document();
    const SlotId slot = plain.slots.front().id;  // the oscillator
    const BlockDef* block = nullptr;
    for (const BlockDef& b : lib.blocks()) {
        const BlockInsert in = lib.makeInsertCommand(session.document(), slot, b.id, Lang::En);
        if (in.ok && session.execute(in.command).ok) {
            block = &b;
            break;
        }
    }
    CHECK(block != nullptr && !session.document().blocks.empty() && presets.modified());
    const Document withBlock = session.document();
    CHECK(presets.backToOriginal().ok && !presets.modified() && session.document().blocks == plain.blocks && session.document() == plain);
    CHECK(session.undo().ok && session.document() == withBlock && presets.modified());

    // A/B: each place keeps its own copies and its own mark.
    presets.copyAbToOther();  // B: with the block
    CHECK(presets.backToOriginal().ok && !presets.modified());  // A: without
    CHECK(presets.selectAb(1).ok && session.document() == withBlock && session.status().ok() && presets.modified());
    CHECK(presets.selectAb(0).ok && session.document() == plain && !presets.modified());
    CHECK(presets.selectAb(1).ok && presets.backToOriginal().ok && session.document() == plain);

    // A preset that already carries copies: loaded it is unchanged, after an edit it goes back with them.
    PresetEntry e = *programPreset(1);
    e.doc = withBlock;
    e.doc.source = nullptr;
    CHECK(presets.load(e).ok && !presets.modified() && session.document().blocks == withBlock.blocks);
    knob(session, 0.123f);
    CHECK(presets.modified() && presets.backToOriginal().ok && !presets.modified() && session.document().blocks == withBlock.blocks);
}

int main() {
    longTextSpeedTest();
    tagTests();
    aiFilterTests();
    searchTests();
    SQN_COVERS ("P3-1.9");
    folderTests();
    suggestionTests();
    unknownFieldsSaveTests();
#if !defined(_WIN32)
    favouriteProcessTests();
#endif
    SQN_COVERS_END ();
    nameTests();
    SQN_COVERS ("P3-1.9");
    fileActionTests();
    SQN_COVERS_END ();
    importTests();
    throwTests();
    SQN_COVERS ("P3-1.9");
    favouriteTests();
    SQN_COVERS_END ();
    programTests();
    sessionTests();
    reloadTests();
    savedTests();
    blockCopyTests();
    std::printf("sqn_preset_tests: %d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
