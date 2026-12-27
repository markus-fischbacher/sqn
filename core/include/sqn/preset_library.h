// The presets to play (docs/SPEC-presetverwaltung-v0.1.md): factory list, the user folder, search, filters, favourites and
// the DAW program list. JUCE-free. scanPresets() reads files and may run on any thread but the audio thread; its result is
// immutable. The files of the user are untrusted input. The actions that write are in preset_files.h.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "patch_file.h"
#include "tags.h"

namespace sqn {

inline constexpr size_t kMaxUserPresets = 2000;
inline constexpr const char* kPresetsFolderName = "Presets";          // inside the SQN user folder
inline constexpr const char* kFavouritesFileName = "favourites.json";  // also inside the SQN user folder
inline constexpr const char* kFactoryKeyPrefix = "factory:";
inline constexpr const char* kUserKeyPrefix = "user:";

struct PresetEntry {
    std::string key;        // "factory:<id>" or "user:<file name>"
    std::string name;       // what is shown (never empty)
    std::string fileName;   // user presets: the file inside Presets/
    bool factory = false;
    int category = -1;      // index into kTags, -1 = uncategorised
    uint64_t fileHash = 0;  // user presets: hash of the file's bytes, to notice a change from outside
    Document doc;           // what loading it gives; control characters are removed from its texts
    std::string searchText;  // folded name, author, description and tags (filled by the library)
};
struct UnreadablePreset {
    std::string fileName;
    Diagnostic error;  // SQN-F, SQN-C or SQN-R001; the file is never changed or deleted
};
struct PresetList {
    std::vector<PresetEntry> entries;  // factory and user presets mixed: by category, then name without case
    std::vector<UnreadablePreset> unreadable;
    std::set<std::string> favourites;  // keys, also of files that are not there
    size_t userFiles = 0;              // *.sqnpatch files in the folder; more than kMaxUserPresets: only the first by name were read
    std::optional<Diagnostic> folderProblem;    // SQN-R001, the factory presets still work
    std::optional<Diagnostic> limitNote;        // SQN-R008
    std::optional<Diagnostic> favouritesProblem;  // SQN-R009
    const PresetEntry* find(std::string_view key) const;
};
// The factory presets without Init (V5), then the user folder `userDir`/Presets (not there: factory only, no error) and
// `userDir`/favourites.json. An empty `userDir` reads no file at all.
// `wanted`: only the user files whose name it accepts are read (none for a mere count: `userFiles` and the problems stay
// those of the whole folder). It is asked file by file, so it also ends a scan that nobody waits for any more.
std::shared_ptr<const PresetList> scanPresets(const std::filesystem::path& userDir, const std::function<bool(const std::string& fileName)>& wanted = {});
// Names, sizes and time stamps of the presets folder and the favourites file: a different text means "scan again".
std::string presetFolderSignature(const std::filesystem::path& userDir);

enum class PresetOrigin : unsigned char { All, Factory, User };
struct PresetFilter {
    std::string search;                  // words that must all occur; case and umlaut dots do not count
    int category = -1;                   // index into kTags, -1 = all
    std::vector<std::string> tags;       // tag ids, all must be there
    bool favouritesOnly = false;
    PresetOrigin origin = PresetOrigin::All;
    bool aiOnly = false;                 // only presets with the AI mark; without any in the list it filters nothing
};
bool hasAiPreset(const PresetList& list);
// The matching entries in list order. The pointers live as long as `list`.
std::vector<const PresetEntry*> filterPresets(const PresetList& list, const PresetFilter& filter);
// Where the words of a search are in `text` (UTF-8): byte ranges, sorted, not overlapping. The same comparison as the filter.
std::vector<std::pair<size_t, size_t>> findSearchWords(std::string_view text, std::string_view search);
// Why a preset is in the result although a word is not in its name: the other places, each once, in the order of the words.
struct SearchPlace {
    enum class Field : unsigned char { Tag, Author, Description } field = Field::Tag;
    std::string text;  // tag: its id; author: the whole; description: a piece around the word, in one line
    std::string word;  // tag: the spelling that fits (id, German or English word)
};
std::vector<SearchPlace> searchPlaces(const PresetEntry& e, std::string_view search);
// Previous (step -1) and next (+1) within a filtered list, wrapping around; the first entry if `currentKey` is not in it.
const PresetEntry* presetNeighbour(const std::vector<const PresetEntry*>& filtered, std::string_view currentKey, int step);

// Names: lower case, precomposed and decomposed Latin letters alike. `dropMarks`: "Fläche" and "flache" alike (search).
std::string foldName(std::string_view utf8, bool dropMarks = false);
uint64_t presetHash(std::string_view bytes);
// UTF-8 text <-> path.
std::filesystem::path pathFromUtf8(std::string_view s);
std::string utf8FromPath(const std::filesystem::path& p);
// At most `limit` + 1 bytes of a regular file (so that a file that is or became too large is seen as such). nullopt: not readable.
std::optional<std::string> readFileLimited(const std::filesystem::path& p, size_t limit = kMaxPatchFileBytes);
// The keys in a favourites file; nullopt if the bytes are not one.
std::optional<std::vector<std::string>> parseFavourites(std::string_view bytes);
std::string serializeFavourites(const std::vector<std::string>& keys);

// The DAW's program list (section 10): 128 fixed places. 0 is "current sound" and does nothing, then the factory presets in the
// frozen order of programPresetIds() (append only, checked against core/tests/program_list.txt), the rest is free.
inline constexpr int kProgramCount = 128;
const std::vector<const char*>& programPresetIds();
// The factory preset of a program number, nullptr for 0, a free place or a number outside the list.
const PresetEntry* programPreset(int program);
int programOfPreset(std::string_view key);  // 0 if it has no number

}  // namespace sqn
