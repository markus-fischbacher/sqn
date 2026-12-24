#include "PresetService.h"

#include "UserSettings.h"

namespace ui
{
bool PresetService::SystemTrash::moveToTrash (const std::filesystem::path& p)
{
    if (other != nullptr)
        return other->moveToTrash (p);
    return juce::File (juce::String::fromUTF8 (sqn::utf8FromPath (p).c_str())).moveToTrash();
}

PresetService::PresetService()
    : folder_ (sqn::pathFromUtf8 (UserSettings::folder().getFullPathName().toStdString()), trash_),
      list_ (sqn::scanPresets ({}))
{
}

PresetService::~PresetService()
{
    while (pool_.getNumJobs() > 0)  // the pool's own destructor would drop what has not started
        juce::Thread::sleep (2);
}

void PresetService::run (std::function<void (sqn::PresetFolder&)> job, std::function<void()> done)
{
    ++running_;
    pool_.addJob ([this, work = std::move (job), then = std::move (done), self = juce::WeakReference<PresetService> (this)]
    {
        if (work)
            work (folder_);
        const auto signature = sqn::presetFolderSignature (folder_.userDir());  // before the scan: a change during it is seen next time
        auto list = sqn::scanPresets (folder_.userDir());
        juce::MessageManager::callAsync ([self, signature, list, then]
        {
            if (auto* s = self.get())
            {
                --s->running_;
                s->list_ = list;
                s->signature_ = signature;
                s->scanned_ = true;
                if (s->onList)
                    s->onList (*list);
                if (then)
                    then();
            }
        });
    });
}

void PresetService::refreshIfChanged()
{
    if (running_ > 0)
        return;
    if (! scanned_)
        return refresh();
    ++running_;
    pool_.addJob ([this, known = signature_, self = juce::WeakReference<PresetService> (this)]
    {
        const bool changed = sqn::presetFolderSignature (folder_.userDir()) != known;
        juce::MessageManager::callAsync ([self, changed]
        {
            if (auto* s = self.get())
            {
                --s->running_;
                if (changed)
                    s->refresh();
            }
        });
    });
}
}
