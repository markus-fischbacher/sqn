#include "BlockFolder.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <vector>

#include "UserSettings.h"
#include "sqn/preset_library.h"

namespace ui
{
namespace
{
const char* const kReadme =
    "Sine Qua Non - eigene Bausteine / own blocks\n"
    "\n"
    "DE: Lege hier Dateien mit der Endung .sqnblock ab. Jede Datei ist ein Baustein für die Bibliothek. SQN liest den Ordner,\n"
    "    wenn Du die Bibliothek öffnest. Dateien, die mit _ beginnen, werden nicht gelesen. Es werden höchstens 256 Dateien mit\n"
    "    je 64 KB gelesen. Fehler zeigt die Bibliothek mit einer Kennung (SQN-B001 bis SQN-B008) und einer Hilfeseite.\n"
    "\n"
    "EN: Put files ending in .sqnblock here. Each file is one block for the library. SQN reads the folder when you open the\n"
    "    library. Files starting with _ are not read. At most 256 files of 64 KB each are read. The library shows errors with\n"
    "    an ID (SQN-B001 to SQN-B008) and a help page.\n";
}

juce::File blocksFolder() { return UserSettings::folder().getChildFile ("Blocks"); }

std::shared_ptr<const sqn::BlockLibrary> loadBlockLibrary (bool createFolder)
{
    const auto dir = blocksFolder();
    if (createFolder && ! dir.exists() && dir.createDirectory().wasOk())
        dir.getChildFile ("README.txt").replaceWithText (juce::String::fromUTF8 (kReadme));

    juce::Array<juce::File> found;
    if (dir.isDirectory())
        dir.findChildFiles (found, juce::File::findFiles, false, juce::String ("*") + sqn::kBlockFileExtension);
    std::vector<juce::File> files;
    for (const auto& f : found)
        if (! f.getFileName().startsWithChar ('_') && ! f.getFileName().startsWithChar ('.'))
            files.push_back (f);
    // The same order as the core uses (bytes of the name), so that both cut at the same files.
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName().toStdString() < b.getFileName().toStdString(); });
    if (files.size() > static_cast<size_t> (sqn::kMaxBlockFiles))
        files.resize (static_cast<size_t> (sqn::kMaxBlockFiles));

    std::vector<sqn::BlockSource> sources;
    for (const auto& f : files)
    {
        sqn::BlockSource s;
        s.file = f.getFileName().toStdString();
        std::error_code ec;
        if (! std::filesystem::is_regular_file (sqn::pathFromUtf8 (f.getFullPathName().toStdString()), ec))
            s.readable = false;  // never open a pipe or a device behind a link: it would be waited for (as in readFileLimited)
        else if (f.getSize() > static_cast<juce::int64> (sqn::kMaxBlockFileBytes))
            s.tooLarge = true;  // not read at all
        else
        {
            juce::FileInputStream in (f);
            juce::MemoryBlock bytes;
            // One byte more than the limit: a file that grew after getSize() is still refused, never read without end.
            if (in.openedOk())
                in.readIntoMemoryBlock (bytes, static_cast<std::ptrdiff_t> (sqn::kMaxBlockFileBytes + 1));
            s.readable = in.openedOk();
            s.tooLarge = bytes.getSize() > sqn::kMaxBlockFileBytes;
            if (s.readable && ! s.tooLarge)
                s.bytes.assign (static_cast<const char*> (bytes.getData()), bytes.getSize());
        }
        sources.push_back (std::move (s));
    }
    return std::make_shared<const sqn::BlockLibrary> (std::move (sources));
}
}
