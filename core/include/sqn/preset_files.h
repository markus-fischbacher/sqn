// The actions that write preset files (docs/SPEC-presetverwaltung-v0.1.md sections 7 and 8). JUCE-free, any thread but the
// audio thread. The rule above all others: SQN never loses a file of the user. A new file is written completely under a
// hidden name first and then given its name; a file that would be replaced goes to the trash first or is moved aside and
// checked before it goes. Every action reads the folder fresh.
#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "preset_library.h"

namespace sqn {

// The system trash; tests replace it. moveToTrash: true only if the file is in the trash now.
class Trash {
public:
    virtual ~Trash() = default;
    virtual bool moveToTrash(const std::filesystem::path& file) = 0;
};

inline constexpr size_t kMaxImportFiles = 100;

struct PresetWrite {
    bool ok = false;
    std::optional<Diagnostic> error;  // SQN-R001..R006, only if !ok
    std::string suggestion;           // R004: a free name
    std::string takenKey;             // R004: the user preset that has the name ("" = a factory preset or not replaceable)
    std::string key;                  // the preset that was written
    uint64_t fileHash = 0;
    Document document;                // what is in that file (name and meta as written)
};
struct PresetImport {
    struct Rejected { std::string file; Diagnostic reason; };  // SQN-R007 {file, code}
    std::vector<std::string> keys;  // imported, or already there byte for byte
    int imported = 0;               // new files
    std::vector<Rejected> rejected;
    std::optional<Diagnostic> error;  // SQN-R001: the folder cannot be used, nothing was tried
};

// 1 to 64 characters, no / \ :, no control characters, not starting with _ or ., and short enough for a file name.
bool validPresetName(std::string_view name);
// Is `d` (by name) free among factory and user presets? Else the next free "Name 2", "Name 3", ...
std::string freePresetName(const PresetList& list, const std::string& name);

class PresetFolder {
public:
    // `userDir` is the SQN user folder (not the Presets folder itself). `trash` must outlive this object.
    PresetFolder(std::filesystem::path userDir, Trash& trash) : dir_(std::move(userDir)), trash_(trash) {}

    const std::filesystem::path& userDir() const { return dir_; }
    std::filesystem::path folder() const { return dir_ / kPresetsFolderName; }
    // Creates the Presets folder with its README.txt (first save, "open folder"). Never changes an existing file.
    std::optional<Diagnostic> createFolder();

    // "Save as": always into Presets/. A taken name gives R004 with a suggestion; `replaceKey` (the takenKey of that answer,
    // after the person confirmed) sends that preset to the trash first (V11).
    // `giveUp`: asked before each file of the folder is read; once true, nothing more is read and nothing is written.
    PresetWrite saveAs(const Document& d, const std::string& replaceKey = {}, const std::function<bool()>& giveUp = {});
    // "Save" over the origin (`key` "user:...", `fileHash` as last seen). R006 if the file was changed or removed from
    // outside; `confirmed` writes anyway and sends what is there to the trash first.
    PresetWrite save(const Document& d, const std::string& key, uint64_t fileHash, bool confirmed = false);
    // New name and new file name; the favourite follows. Only user presets.
    PresetWrite rename(const std::string& key, const std::string& newName);
    // To the trash (only user presets); if the trash does not take it, nothing is deleted.
    std::optional<Diagnostic> remove(const std::string& key);
    // Copies up to kMaxImportFiles .sqnpatch files into Presets/, byte for byte; the originals stay. Never overwrites (a
    // taken file name gets a number); a file that is already there byte for byte is not copied again.
    PresetImport importFiles(const std::vector<std::filesystem::path>& files);
    // The heart of the dice (V13): saved at once as "Würfel <type> <seed>" (German) or "Dice <type> <seed>", type, seed and
    // category from d.dice, and as a favourite. A second heart on the same throw writes nothing (locks and the strength
    // sliders do not make it another one). Only for a diced patch (d.dice.present); else SQN-R001 and nothing is written.
    PresetWrite saveThrow(const Document& d, bool german);
    // Read, change, replace (another instance may have written meanwhile). A damaged file is renamed to
    // favourites.bad.json before (R009 in the result; the change is still made).
    struct FavouriteResult {
        bool ok = false;
        std::optional<Diagnostic> problem;  // R002 (ok false) or R009 (ok true)
    };
    FavouriteResult setFavourite(const std::string& key, bool on);

private:
    FavouriteResult changeFavourites(const std::string& drop, const std::string& add, bool onlyIfDropped);
    PresetWrite writeNew(const Document& d, const std::filesystem::path& file);

    std::filesystem::path dir_;
    Trash& trash_;
};

}  // namespace sqn
