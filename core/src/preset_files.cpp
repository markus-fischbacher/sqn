#include "sqn/preset_files.h"

#include "sqn/dice.h"

#include "sqn/json.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <system_error>
#include <thread>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace sqn {

namespace fs = std::filesystem;

namespace {

Diagnostic problem(ErrorId id, std::vector<std::string> args) { return makeDiagnostic(id, 0, 0, std::move(args)); }
std::string nameOf(const fs::path& p) { return utf8FromPath(p.filename()); }

PresetWrite failed(ErrorId id, std::vector<std::string> args) {
    PresetWrite r;
    r.error = problem(id, std::move(args));
    return r;
}

// A name nothing else uses: hidden, so a leftover after a crash is not listed (and still holds its content).
fs::path hiddenBeside(const fs::path& file) {
    static std::atomic<unsigned> counter{0};
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    return file.parent_path() / (".sqn-" + std::to_string(stamp) + "-" + std::to_string(counter++) + ".tmp");
}

// All of `bytes` into a new hidden file beside `target`, on the disk before it returns (the caller removes the old file
// right after); on any failure (disk full, no rights, a sync that fails) nothing stays behind.
std::optional<fs::path> writeTemp(const fs::path& target, const std::string& bytes) {
    const fs::path temp = hiddenBeside(target);
#if defined(_WIN32)
    FILE* f = _wfopen(temp.c_str(), L"wbx");
#else
    FILE* f = std::fopen(temp.c_str(), "wbx");
#endif
    if (f == nullptr) return std::nullopt;
    bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    ok = std::fflush(f) == 0 && ok;
#if defined(_WIN32)
    ok = ok && _commit(_fileno(f)) == 0;
#else
    ok = ok && fsync(fileno(f)) == 0;
#endif
    ok = std::fclose(f) == 0 && ok;
    std::error_code ec;
    if (ok && fs::file_size(temp, ec) == bytes.size() && !ec) return temp;
    fs::remove(temp, ec);
    return std::nullopt;
}

bool present(const fs::path& p) {
    std::error_code ec;
    return fs::exists(fs::symlink_status(p, ec));
}

// Gives `from` the name `to` only if nothing has it. A hard link does that in one step; file systems without links fall
// back to check and rename.
bool moveNoReplace(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    fs::create_hard_link(from, to, ec);
    if (!ec) {
        fs::remove(from, ec);
        return true;
    }
    if (present(to)) return false;
    fs::rename(from, to, ec);
    return !ec;
}

enum class Replace { Done, Changed, Failed };
// Puts `temp` in the place of `target`, but only while `target` still has the content `hash`: the old file is moved aside
// first (whatever is there at that moment), looked at, and only then removed. If it changed, it goes back.
Replace replaceIfUnchanged(const fs::path& temp, const fs::path& target, uint64_t hash) {
    const fs::path aside = hiddenBeside(target);
    std::error_code ec;
    fs::rename(target, aside, ec);
    if (ec) return Replace::Failed;
    const auto old = readFileLimited(aside);
    const bool same = old && presetHash(*old) == hash;
    if (same && moveNoReplace(temp, target)) {
        fs::remove(aside, ec);
        return Replace::Done;
    }
    moveNoReplace(aside, target);  // if the name is taken by now, the old content stays under its hidden name
    return same ? Replace::Failed : Replace::Changed;
}

// Replaces whatever `target` holds (favourites only: rename over it is atomic).
bool writeOver(const fs::path& target, const std::string& bytes) {
    const auto temp = writeTemp(target, bytes);
    if (!temp) return false;
    std::error_code ec;
    fs::rename(*temp, target, ec);
    if (!ec) return true;
    fs::remove(*temp, ec);
    return false;
}

void discard(const fs::path& p) {
    std::error_code ec;
    fs::remove(p, ec);
}

// "user:Name.sqnpatch" -> the file in `folder`; empty for anything else, also for a key that would leave the folder.
fs::path fileOfKey(const fs::path& folder, const std::string& key) {
    const std::string_view prefix = kUserKeyPrefix;
    if (key.rfind(prefix, 0) != 0) return {};
    const std::string name = key.substr(prefix.size());
    if (name.empty() || name.front() == '.' || name.find('/') != std::string::npos || name.find('\\') != std::string::npos ||
        name.find('\0') != std::string::npos)
        return {};
    return folder / pathFromUtf8(name);
}

size_t characters(std::string_view s) {
    size_t n = 0;
    for (const char c : s)
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) ++n;
    return n;
}
constexpr size_t kMaxFileNameBytes = 255;

std::string numbered(std::string base, int n) {
    const std::string suffix = " " + std::to_string(n);
    const size_t room = kMaxFileNameBytes - std::string_view(kPatchFileExtension).size() - suffix.size();
    while (!base.empty() && (characters(base) + suffix.size() > static_cast<size_t>(kMaxPatchNameChars) || base.size() > room)) {
        while (!base.empty() && (static_cast<unsigned char>(base.back()) & 0xC0) == 0x80) base.pop_back();
        if (!base.empty()) base.pop_back();
    }
    return base + suffix;
}

fs::path presetFile(const fs::path& folder, const std::string& name) { return folder / pathFromUtf8(name + kPatchFileExtension); }

std::mutex favouritesMutex;  // several instances in one process

// Several processes (two hosts, the app beside a host) read and rewrite the favourites one after the other: a lock on an
// empty file beside them, held by the system, so a process that dies releases it. It is only ever tried, never waited for:
// after about a second the change is given up (and reported) instead of hanging the message thread.
class FavouritesLock {
public:
    explicit FavouritesLock(const fs::path& file) {
        for (int i = 0; i < 200; ++i) {
#if defined(_WIN32)
            if (_wsopen_s(&fd_, file.c_str(), _O_CREAT | _O_RDWR, _SH_DENYRW, _S_IREAD | _S_IWRITE) == 0) return;
            fd_ = -1;
            if (errno != EACCES) return;  // no lock file possible here: go on without
#else
            if (fd_ < 0) fd_ = ::open(file.c_str(), O_RDWR | O_CREAT | O_NONBLOCK | O_CLOEXEC, 0600);
            if (fd_ < 0 || ::flock(fd_, LOCK_EX | LOCK_NB) == 0) return;
            if (errno != EWOULDBLOCK && errno != EINTR) return;  // a file system without locks: go on without
#endif
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        busy_ = true;
    }
    ~FavouritesLock() {
#if defined(_WIN32)
        if (fd_ >= 0) _close(fd_);
#else
        if (fd_ >= 0) ::close(fd_);
#endif
    }
    FavouritesLock(const FavouritesLock&) = delete;
    FavouritesLock& operator=(const FavouritesLock&) = delete;
    bool busy() const { return busy_; }

private:
    int fd_ = -1;
    bool busy_ = false;
};

}  // namespace

// CON, NUL, COM1 ... are devices on Windows, also with an extension ("con.sqnpatch" cannot be a file there). Superscript
// digits count like 1 to 3.
static bool deviceName(std::string_view name) {
    std::string stem(name.substr(0, name.find('.')));
    while (!stem.empty() && stem.back() == ' ') stem.pop_back();
    for (char& c : stem)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL" || stem == "CONIN$" || stem == "CONOUT$") return true;
    if (stem.rfind("COM", 0) != 0 && stem.rfind("LPT", 0) != 0) return false;
    const std::string digit = stem.substr(3);
    return (digit.size() == 1 && digit[0] >= '0' && digit[0] <= '9') || digit == "\xC2\xB9" || digit == "\xC2\xB2" || digit == "\xC2\xB3";
}

bool validPresetName(std::string_view name) {
    if (name.empty() || !json::validUtf8(name) || characters(name) > static_cast<size_t>(kMaxPatchNameChars) ||
        name.size() + std::string_view(kPatchFileExtension).size() > kMaxFileNameBytes || name.front() == '_' || name.front() == '.' ||
        deviceName(name))
        return false;
    for (size_t i = 0; i < name.size(); ++i) {
        const auto c = static_cast<unsigned char>(name[i]);
        if (c < 0x20 || c == 0x7F || c == '/' || c == '\\' || c == ':') return false;
        if (c == 0xC2 && i + 1 < name.size() && static_cast<unsigned char>(name[i + 1]) <= 0x9F) return false;  // U+0080..U+009F
    }
    return true;
}

std::string freePresetName(const PresetList& list, const std::string& name) {
    std::set<std::string> taken;
    for (const PresetEntry& e : list.entries) {
        taken.insert(foldName(e.name));
        if (!e.fileName.empty()) taken.insert(foldName(e.fileName.substr(0, e.fileName.size() - std::string_view(kPatchFileExtension).size())));
    }
    for (const UnreadablePreset& u : list.unreadable)
        if (u.fileName.size() > std::string_view(kPatchFileExtension).size())
            taken.insert(foldName(u.fileName.substr(0, u.fileName.size() - std::string_view(kPatchFileExtension).size())));
    if (!taken.count(foldName(name))) return name;
    std::string base = name;
    const size_t space = base.find_last_of(' ');  // "Bass 2" counts on from "Bass" if that exists; "808" is no counter
    if (space != std::string::npos && space > 0 && space + 1 < base.size() &&
        base.size() - space <= 3 && base.find_first_not_of("0123456789", space + 1) == std::string::npos && taken.count(foldName(base.substr(0, space))))
        base.resize(space);
    for (int n = 2;; ++n) {
        std::string candidate = numbered(base, n);
        if (!taken.count(foldName(candidate))) return candidate;
    }
}

std::optional<Diagnostic> PresetFolder::createFolder() {
    std::error_code ec;
    fs::create_directories(folder(), ec);
    if (ec || !fs::is_directory(folder(), ec)) return problem(ErrorId::RFolderUnavailable, {kPresetsFolderName});
    const fs::path readme = folder() / "README.txt";
    if (!present(readme)) {
        static const std::string text =
            "Sine Qua Non - eigene Presets / own presets\n"
            "\n"
            "DE: Hier liegen Deine Presets als .sqnpatch-Dateien. Gelesen werden nur Dateien direkt in diesem Ordner, höchstens\n"
            "    2000 mit je 1 MiB. Dateien, die mit _ oder . beginnen, werden nicht gelesen. SQN ändert oder löscht nie eine Datei,\n"
            "    die es nicht lesen kann.\n"
            "\n"
            "EN: Your presets are here as .sqnpatch files. Only files directly in this folder are read, at most 2000 of 1 MiB\n"
            "    each. Files starting with _ or . are not read. SQN never changes or deletes a file it cannot read.\n";
        if (const auto temp = writeTemp(readme, text))
            if (!moveNoReplace(*temp, readme)) discard(*temp);
    }
    return std::nullopt;
}

// A file that does not exist yet.
PresetWrite PresetFolder::writeNew(const Document& d, const fs::path& file) {
    const std::string bytes = serializePatch(d);
    const auto temp = writeTemp(file, bytes);
    if (!temp) return failed(ErrorId::RWriteFailed, {nameOf(file)});
    if (!moveNoReplace(*temp, file)) {
        discard(*temp);
        return failed(ErrorId::RWriteFailed, {nameOf(file)});
    }
    PresetWrite r;
    r.ok = true;
    r.key = kUserKeyPrefix + nameOf(file);
    r.fileHash = presetHash(bytes);
    r.document = d;
    r.document.source = nullptr;
    return r;
}

PresetWrite PresetFolder::saveAs(const Document& d, const std::string& replaceKey, const std::function<bool()>& giveUp) {
    if (!validPresetName(d.name)) return failed(ErrorId::RNameInvalid, {d.name});
    if (!validateDocument(d).empty()) return failed(ErrorId::RNameInvalid, {d.name});  // tags or texts over the file's limits
    if (const auto e = createFolder()) return failed(ErrorId::RFolderUnavailable, e->args);
    bool skipped = false;  // a list with gaps cannot say whether the name is free
    const auto list = scanPresets(dir_, [&](const std::string&) {
        skipped = skipped || (giveUp && giveUp());
        return !skipped;
    });
    if (skipped) return failed(ErrorId::RFolderUnavailable, {kPresetsFolderName});
    const fs::path target = presetFile(folder(), d.name);
    const std::string wanted = foldName(d.name);

    // Who has the name: presets called like that, and whatever file is in the way.
    std::vector<const PresetEntry*> holders;
    for (const PresetEntry& e : list->entries)
        if (foldName(e.name) == wanted) holders.push_back(&e);
    std::error_code ec;
    if (present(target))
        for (const PresetEntry& e : list->entries)
            if (!e.factory && fs::equivalent(folder() / pathFromUtf8(e.fileName), target, ec) && (holders.empty() || holders.front() != &e))
                if (std::find(holders.begin(), holders.end(), &e) == holders.end()) holders.push_back(&e);

    const PresetEntry* replaced = nullptr;
    bool factory = false;
    for (const PresetEntry* e : holders) {
        factory = factory || e->factory;
        if (!replaceKey.empty() && e->key == replaceKey && !e->factory) replaced = e;
    }
    // Only one preset can be replaced; a factory preset, a second holder or a file SQN cannot read never.
    const bool blocked = !holders.empty() && (factory || holders.size() > 1 || !replaced);
    // Something is in the way of the new file that is not the preset to be replaced.
    const bool unknownFile = present(target) && (holders.empty() || (replaced && !fs::equivalent(folder() / pathFromUtf8(replaced->fileName), target, ec)));
    if (blocked || unknownFile) {
        // The offered name must be free on the disk too: a folder of that name, or a file past the reading limit, is not in the list.
        std::string offered = freePresetName(*list, d.name);
        for (int n = 2; present(presetFile(folder(), offered)); ++n) offered = freePresetName(*list, numbered(d.name, n));
        PresetWrite r = failed(ErrorId::RNameTaken, {d.name, offered});
        r.suggestion = offered;
        if (!factory && holders.size() == 1) r.takenKey = holders.front()->key;
        return r;
    }
    if (!replaced) return writeNew(d, target);

    const std::string bytes = serializePatch(d);
    const auto temp = writeTemp(target, bytes);
    if (!temp) return failed(ErrorId::RWriteFailed, {nameOf(target)});
    const fs::path old = folder() / pathFromUtf8(replaced->fileName);
    if (!trash_.moveToTrash(old)) {
        discard(*temp);
        return failed(ErrorId::RTrashFailed, {replaced->fileName});
    }
    if (!moveNoReplace(*temp, target)) {
        discard(*temp);
        return failed(ErrorId::RWriteFailed, {nameOf(target)});
    }
    PresetWrite r;
    r.ok = true;
    r.key = kUserKeyPrefix + nameOf(target);
    r.fileHash = presetHash(bytes);
    r.document = d;
    r.document.source = nullptr;
    return r;
}

PresetWrite PresetFolder::save(const Document& d, const std::string& key, uint64_t fileHash, bool confirmed) {
    const fs::path file = fileOfKey(folder(), key);
    if (file.empty() || !validPresetName(d.name) || !validateDocument(d).empty()) return failed(ErrorId::RNameInvalid, {d.name});
    if (const auto e = createFolder()) return failed(ErrorId::RFolderUnavailable, e->args);
    std::error_code ec;
    if (present(file) && !fs::is_regular_file(file, ec)) return failed(ErrorId::RWriteFailed, {nameOf(file)});  // never move a folder away
    const auto list = scanPresets(dir_);
    const PresetEntry* mine = list->find(key);
    // A new name in the patch must not collide with another preset.
    if (!mine || foldName(mine->name) != foldName(d.name))
        for (const PresetEntry& e : list->entries)
            if (e.key != key && foldName(e.name) == foldName(d.name)) {
                PresetWrite r = failed(ErrorId::RNameTaken, {d.name, freePresetName(*list, d.name)});
                r.suggestion = r.error->args[1];
                return r;
            }
    const std::string bytes = serializePatch(d);
    const auto temp = writeTemp(file, bytes);
    if (!temp) return failed(ErrorId::RWriteFailed, {nameOf(file)});
    PresetWrite r;
    r.key = key;
    r.fileHash = presetHash(bytes);
    r.document = d;
    r.document.source = nullptr;
    // Fields this version does not know would not be in the new file: then the old one is kept in the trash, as in rename().
    const auto old = readFileLimited(file);
    const bool keepOld = old && presetHash(*old) == fileHash && !parsePatch(*old).warnings.empty();
    Replace outcome = Replace::Changed;
    if (keepOld) {
        if (!trash_.moveToTrash(file)) {
            discard(*temp);
            return failed(ErrorId::RTrashFailed, {nameOf(file)});
        }
        outcome = moveNoReplace(*temp, file) ? Replace::Done : Replace::Failed;
    } else if (present(file)) {
        outcome = replaceIfUnchanged(*temp, file, fileHash);
    }
    if (outcome == Replace::Changed) {
        if (!confirmed) {
            discard(*temp);
            return failed(ErrorId::RChangedOutside, {nameOf(file)});
        }
        if (present(file) && !trash_.moveToTrash(file)) {
            discard(*temp);
            return failed(ErrorId::RTrashFailed, {nameOf(file)});
        }
        outcome = moveNoReplace(*temp, file) ? Replace::Done : Replace::Failed;
    }
    if (outcome != Replace::Done) {
        discard(*temp);
        return failed(ErrorId::RWriteFailed, {nameOf(file)});
    }
    r.ok = true;
    return r;
}

PresetWrite PresetFolder::rename(const std::string& key, const std::string& newName) {
    const fs::path file = fileOfKey(folder(), key);
    if (file.empty() || !validPresetName(newName)) return failed(ErrorId::RNameInvalid, {newName});
    const auto bytes = readFileLimited(file);
    if (!bytes) return failed(ErrorId::RChangedOutside, {nameOf(file)});
    ParseResult pr = parsePatch(*bytes);
    if (!pr.ok) return failed(ErrorId::RChangedOutside, {nameOf(file)});  // SQN never rewrites what it cannot read
    Document d = std::move(pr.doc);
    d.name = newName;
    const auto list = scanPresets(dir_);
    for (const PresetEntry& e : list->entries)
        if (e.key != key && foldName(e.name) == foldName(newName)) {
            PresetWrite r = failed(ErrorId::RNameTaken, {newName, freePresetName(*list, newName)});
            r.suggestion = r.error->args[1];
            return r;
        }
    const fs::path target = presetFile(folder(), newName);
    std::error_code ec;
    const bool sameFile = present(target) && fs::equivalent(file, target, ec);  // only case or spelling changes
    if (present(target) && !sameFile) return failed(ErrorId::RNameTaken, {newName, freePresetName(*list, newName)});

    const std::string out = serializePatch(d);
    const auto temp = writeTemp(target, out);
    if (!temp) return failed(ErrorId::RWriteFailed, {nameOf(target)});
    // Fields this version does not know would not be in the new file: then the old one is kept in the trash.
    const bool keepOld = !pr.warnings.empty();
    if (keepOld) {
        if (!trash_.moveToTrash(file)) {
            discard(*temp);
            return failed(ErrorId::RTrashFailed, {nameOf(file)});
        }
        if (!moveNoReplace(*temp, target)) {
            discard(*temp);
            return failed(ErrorId::RWriteFailed, {nameOf(target)});
        }
    } else if (sameFile) {
        const Replace outcome = replaceIfUnchanged(*temp, file, presetHash(*bytes));
        if (outcome == Replace::Done) fs::rename(file, target, ec);
        else {
            discard(*temp);
            return failed(outcome == Replace::Changed ? ErrorId::RChangedOutside : ErrorId::RWriteFailed, {nameOf(file)});
        }
    } else {
        if (!moveNoReplace(*temp, target)) {
            discard(*temp);
            return failed(ErrorId::RWriteFailed, {nameOf(target)});
        }
        const fs::path aside = hiddenBeside(file);
        fs::rename(file, aside, ec);
        const auto old = ec ? std::nullopt : readFileLimited(aside);
        if (!old || *old != *bytes) {  // changed meanwhile: it goes back, the new file goes
            if (!ec) moveNoReplace(aside, file);
            discard(target);
            return failed(ErrorId::RChangedOutside, {nameOf(file)});
        }
        discard(aside);
    }
    PresetWrite r;
    r.ok = true;
    r.key = kUserKeyPrefix + nameOf(target);
    r.fileHash = presetHash(out);
    r.document = std::move(d);
    changeFavourites(key, r.key, true);
    return r;
}

std::optional<Diagnostic> PresetFolder::remove(const std::string& key) {
    const fs::path file = fileOfKey(folder(), key);
    std::error_code ec;
    if (file.empty() || !fs::is_regular_file(file, ec)) return problem(ErrorId::RChangedOutside, {file.empty() ? key : nameOf(file)});
    if (!trash_.moveToTrash(file)) return problem(ErrorId::RTrashFailed, {nameOf(file)});
    return std::nullopt;
}

PresetImport PresetFolder::importFiles(const std::vector<fs::path>& files) {
    PresetImport r;
    if (const auto e = createFolder()) {
        r.error = e;
        return r;
    }
    const size_t ext = std::string_view(kPatchFileExtension).size();
    // What is there already, to copy nothing twice: hash of the bytes and key.
    std::vector<std::pair<uint64_t, std::string>> there;
    const auto before = scanPresets(dir_);
    for (const PresetEntry& e : before->entries)
        if (!e.factory) there.emplace_back(e.fileHash, e.key);
    for (size_t i = 0; i < files.size(); ++i) {
        const std::string source = nameOf(files[i]);
        auto reject = [&](const std::string& code) { r.rejected.push_back({source, problem(ErrorId::RImportRejected, {source, code})}); };
        if (i >= kMaxImportFiles) { reject("SQN-R008"); continue; }
        std::error_code ec;
        if (source.size() <= ext || foldName(source.substr(source.size() - ext)) != kPatchFileExtension || fs::is_directory(files[i], ec)) {
            reject("SQN-F001");
            continue;
        }
        const auto bytes = readFileLimited(files[i]);
        if (!bytes) { reject("SQN-R001"); continue; }
        const ParseResult pr = parsePatch(*bytes);
        if (!pr.ok) { reject(pr.errors.empty() ? std::string("SQN-F001") : pr.errors.front().code); continue; }

        std::string already;
        for (const auto& [hash, key] : there)
            if (hash == presetHash(*bytes) && readFileLimited(fileOfKey(folder(), key)) == bytes) already = key;
        if (!already.empty()) {
            r.keys.push_back(already);
            continue;
        }
        std::string stem = source.substr(0, source.size() - ext);
        if (!validPresetName(stem)) stem = validPresetName(pr.doc.name) ? pr.doc.name : "Import";
        fs::path target = presetFile(folder(), stem);
        for (int n = 2; present(target); ++n) target = presetFile(folder(), numbered(stem, n));
        const auto temp = writeTemp(target, *bytes);
        if (!temp || !moveNoReplace(*temp, target)) {
            if (temp) discard(*temp);
            reject("SQN-R002");
            continue;
        }
        r.keys.push_back(kUserKeyPrefix + nameOf(target));
        there.emplace_back(presetHash(*bytes), r.keys.back());
        ++r.imported;
    }
    return r;
}

PresetWrite PresetFolder::saveThrow(const Document& d, bool german) {
    if (!d.dice.present) return failed(ErrorId::RNameInvalid, {d.name});
    const std::string category = diceTypeKey(d.dice.type);
    const TagInfo& tag = kTags[static_cast<size_t>(tagIndex(category))];
    std::string name = std::string(german ? "Würfel" : "Dice") + " " + (german ? tag.de : tag.en) + " " + formatDiceSeed(d.dice.seed);
    Document wanted = d;
    wanted.source = nullptr;
    wanted.meta.tags = withCategory(d.meta.tags, category);
    if (wanted.meta.tags.size() > static_cast<size_t>(kMaxTags)) wanted.meta.tags.resize(static_cast<size_t>(kMaxTags));

    // The same throw again: a preset that only differs in its (numbered) name and in the listening volume.
    const auto list = scanPresets(dir_);
    const std::string prefix = foldName(name);
    for (const PresetEntry& e : list->entries) {
        if (e.factory || foldName(e.name).rfind(prefix, 0) != 0) continue;
        Document same = wanted;
        same.name = e.doc.name;
        same.settings[static_cast<size_t>(Setting::MasterGainDb)] = e.doc.settings[static_cast<size_t>(Setting::MasterGainDb)];
        same.locks = e.doc.locks;  // neither changes the sound
        same.dice.strengthNew = e.doc.dice.strengthNew;
        same.dice.strengthMutate = e.doc.dice.strengthMutate;
        if (serializePatch(same) != serializePatch(e.doc)) continue;
        PresetWrite r;
        r.ok = true;
        r.key = e.key;
        r.fileHash = e.fileHash;
        r.document = e.doc;
        setFavourite(e.key, true);
        return r;
    }
    wanted.name = freePresetName(*list, validPresetName(name) ? name : std::string(german ? "Würfel" : "Dice"));
    PresetWrite r = saveAs(wanted);
    if (r.ok) r.error = setFavourite(r.key, true).problem;
    return r;
}

PresetFolder::FavouriteResult PresetFolder::changeFavourites(const std::string& drop, const std::string& add, bool onlyIfDropped) {
    const std::lock_guard<std::mutex> lock(favouritesMutex);
    FavouriteResult r;
    std::error_code ec;
    fs::create_directories(dir_, ec);
    const FavouritesLock processes(dir_ / "favourites.lock");
    if (processes.busy()) {
        r.problem = problem(ErrorId::RWriteFailed, {kFavouritesFileName});
        return r;
    }
    const fs::path file = dir_ / kFavouritesFileName;
    std::vector<std::string> keys;
    if (present(file)) {
        const auto bytes = readFileLimited(file);
        auto read = bytes ? parseFavourites(*bytes) : std::nullopt;
        if (read) keys = std::move(*read);
        else {
            fs::path bad = dir_ / "favourites.bad.json";
            for (int n = 2; present(bad); ++n) bad = dir_ / ("favourites.bad." + std::to_string(n) + ".json");
            if (!moveNoReplace(file, bad)) {
                r.problem = problem(ErrorId::RWriteFailed, {kFavouritesFileName});
                return r;
            }
            r.problem = problem(ErrorId::RFavouritesUnreadable, {kFavouritesFileName});
        }
    }
    const auto end = std::remove(keys.begin(), keys.end(), drop);
    const bool dropped = end != keys.end();
    keys.erase(end, keys.end());
    if (onlyIfDropped && !dropped) {
        r.ok = true;
        return r;
    }
    if (!add.empty() && std::find(keys.begin(), keys.end(), add) == keys.end()) keys.push_back(add);
    const std::string out = serializeFavourites(keys);
    if (out.size() > kMaxPatchFileBytes || !writeOver(file, out)) {
        r.problem = problem(ErrorId::RWriteFailed, {kFavouritesFileName});
        return r;
    }
    r.ok = true;
    return r;
}

PresetFolder::FavouriteResult PresetFolder::setFavourite(const std::string& key, bool on) {
    return changeFavourites(on ? std::string() : key, on ? key : std::string(), false);
}

}  // namespace sqn
