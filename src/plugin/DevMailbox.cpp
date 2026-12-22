// SPDX-License-Identifier: AGPL-3.0-only
#if defined(SQN_DEV_TOOLS)
#include "DevMailbox.h"

#include "PluginProcessor.h"
#include "UserSettings.h"
#include "sqn/commands.h"
#include "sqn/effects.h"

#include <cstdlib>

namespace ui::dev
{
namespace
{
// A string in the binary that only a build with SQN_DEV_TOOLS contains (see tools/check_dev_tools_absent.py).
const char* const kMailboxMarker = "SQN-DEV-MAILBOX-MARKER";

juce::var failure (const juce::String& why)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("ok", false);
    o->setProperty ("error", why);
    return juce::var (o);
}

juce::var success()
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("ok", true);
    return juce::var (o);
}

// "k3" / "m1" / "3" -> 0-based index; -1 if it is none.
int indexOf (const juce::var& v, juce::juce_wchar prefix, int count)
{
    auto s = v.toString().trim();
    if (s.isNotEmpty() && s[0] == prefix)
        s = s.substring (1);
    if (s.isEmpty() || ! s.containsOnly ("0123456789"))
        return -1;
    const int n = s.getIntValue() - 1;
    return n >= 0 && n < count ? n : -1;
}

int fxOf (const juce::String& hostId)
{
    for (int i = 0; i < sqn::kFxCount; ++i)
        if (hostId == sqn::fxInfo (static_cast<sqn::Fx> (i)).hostId)
            return i;
    return -1;
}

bool inside (const juce::File& f, const juce::File& root)
{
    return root != juce::File() && f.getFullPathName().startsWith (root.getFullPathName() + juce::File::getSeparatorString());
}

juce::File repoDir()
{
#if defined(SQN_DEV_REPO_DIR)
    return juce::File (juce::CharPointer_UTF8 (SQN_DEV_REPO_DIR));
#else
    return {};
#endif
}
}  // namespace

juce::File DevMailbox::folder() { return UserSettings::folder().getChildFile ("dev"); }

void DevMailbox::poll()
{
    // The mailbox is for the plug-in under test in a host. A standalone app running next to it (same user folder) must not take its commands.
    if (proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone && std::getenv ("SQN_DEV_MAILBOX_STANDALONE") == nullptr)
        return;
    const auto commands = folder().getChildFile ("commands");
    if (! commands.isDirectory())
        return;  // inert until run.py makes the folder
    auto files = commands.findChildFiles (juce::File::findFiles, false, "*.json");
    if (files.isEmpty())
        return;
    files.sort();
    for (const auto& f : files)
    {
        // Claim it: only one instance gets the rename.
        const auto mine = f.getSiblingFile (f.getFileName() + ".claimed");
        if (! f.moveFileTo (mine))
            continue;
        const auto id = f.getFileNameWithoutExtension();
        juce::var result;
        const auto cmd = juce::JSON::parse (mine);
        if (! cmd.isObject())
            result = failure ("not a JSON object");
        else
            result = handle (cmd);
        if (auto* o = result.getDynamicObject())
            o->setProperty ("id", id);
        mine.deleteFile();
        const auto results = folder().getChildFile ("results");
        results.createDirectory();
        const auto tmp = results.getChildFile (id + ".tmp");
        tmp.replaceWithText (juce::JSON::toString (result), false, false, "\n");
        tmp.moveFileTo (results.getChildFile (id + ".json"));
    }
}

void DevMailbox::noteIgnoredAutomation (bool effect, int index, int macro)
{
    ignored.push_back ({ effect, index, macro, juce::Time::getMillisecondCounterHiRes() });
    if (ignored.size() > 200)
        ignored.erase (ignored.begin());
}

juce::var DevMailbox::state() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("ok", true);
    o->setProperty ("marker", kMailboxMarker);
    auto& session = proc.session();
    const auto& d = session.document();
    o->setProperty ("patch_name", juce::String (d.name));
    o->setProperty ("tail_seconds", proc.getTailLengthSeconds());
    o->setProperty ("now_ms", juce::Time::getMillisecondCounterHiRes());
    o->setProperty ("session_ok", session.status().ok());

    juce::Array<juce::var> names;
    for (int k = 0; k < sqn::kNumKnobs; ++k)
        if (! d.knobs[static_cast<size_t> (k)].name.empty())
        {
            auto* n = new juce::DynamicObject();
            n->setProperty ("knob", k + 1);
            n->setProperty ("name", juce::String (d.knobs[static_cast<size_t> (k)].name));
            names.add (juce::var (n));
        }
    o->setProperty ("knob_names", names);

    juce::Array<juce::var> bindings;
    for (const auto& b : d.macroBindings)
    {
        auto* n = new juce::DynamicObject();
        n->setProperty ("knob", b.knob + 1);
        n->setProperty ("macro", b.macro + 1);
        n->setProperty ("lo", b.lo);
        n->setProperty ("hi", b.hi);
        bindings.add (juce::var (n));
    }
    o->setProperty ("macro_bindings", bindings);
    juce::Array<juce::var> fxBindings;
    for (const auto& b : d.fxMacroBindings)
    {
        auto* n = new juce::DynamicObject();
        n->setProperty ("id", juce::String (sqn::fxInfo (static_cast<sqn::Fx> (b.fx)).hostId));
        n->setProperty ("macro", b.macro + 1);
        fxBindings.add (juce::var (n));
    }
    o->setProperty ("fx_bindings", fxBindings);

    // The document's own value of every effect control, in the control's own units (not normalised).
    auto* fx = new juce::DynamicObject();
    for (int i = 0; i < sqn::kFxCount; ++i)
    {
        const auto& fi = sqn::fxInfo (static_cast<sqn::Fx> (i));
        fx->setProperty (fi.hostId, d.setting (sqn::settingOf (static_cast<sqn::Fx> (i))));
    }
    o->setProperty ("effects", juce::var (fx));
    juce::Array<juce::var> slotsOn;
    for (const auto& s : d.slots)
        slotsOn.add (! s.bypass);
    o->setProperty ("slot_on", slotsOn);

    juce::Array<juce::var> ev;
    for (const auto& e : ignored)
    {
        auto* n = new juce::DynamicObject();
        n->setProperty ("effect", e.effect);
        n->setProperty ("index", e.index);
        n->setProperty ("macro", e.macro + 1);
        n->setProperty ("ms", e.ms);
        ev.add (juce::var (n));
    }
    o->setProperty ("ignored", ev);
    return juce::var (o);
}

juce::var DevMailbox::handle (const juce::var& c)
{
    const auto cmd = c.getProperty ("cmd", {}).toString();
    auto& session = proc.session();
    if (cmd == "ping")
    {
        auto r = success();
        r.getDynamicObject()->setProperty ("marker", kMailboxMarker);
        return r;
    }
    if (cmd == "state")
        return state();
    if (cmd == "clear_ignored")
    {
        ignored.clear();
        return success();
    }
    if (cmd == "host_param")  // what the plug-in calls a host parameter now, and its normalised value
    {
        const auto id = c.getProperty ("id", {}).toString().toStdString();
        const auto name = proc.hostParamName (id);
        if (name.isEmpty())
            return failure ("unknown host parameter " + juce::String (id));
        auto r = success();
        r.getDynamicObject()->setProperty ("name", name);
        for (auto* p : proc.hostParams())
            if (p->spec.id == id)
                r.getDynamicObject()->setProperty ("norm", p->get());
        return r;
    }
    if (cmd == "set_param")  // like a controller moving it: a gesture towards the host
    {
        if (! proc.setHostParamNorm (c.getProperty ("id", {}).toString().toStdString(), static_cast<float> (double (c.getProperty ("norm", 0.0)))))
            return failure ("unknown host parameter");
        proc.pollHostParams();  // takes the move into the document now, not at the next timer tick
        return success();
    }
    if (cmd == "load_patch")  // a patch file inside the dev folder or the repository
    {
        const juce::File f (c.getProperty ("path", {}).toString());
        if (! (inside (f, folder()) || inside (f, repoDir())))
            return failure ("path must be inside the dev folder or the repository");
        juce::MemoryBlock bytes;
        if (! f.loadFileAsData (bytes))
            return failure ("cannot read " + f.getFullPathName());
        const auto r = session.loadFromBytes (std::string_view (static_cast<const char*> (bytes.getData()), bytes.getSize()));
        if (! r.ok)
            return failure ("patch rejected: " + (r.errors.empty() ? juce::String ("?") : juce::String (r.errors[0].code) + " " + juce::String (r.errors[0].message)));
        auto ok = success();  // formulas with errors still load: say so
        ok.getDynamicObject()->setProperty ("session_ok", session.status().ok());
        return ok;
    }
    if (cmd == "bind")
    {
        const int knob = indexOf (c.getProperty ("knob", {}), 'k', sqn::kNumKnobs);
        const int macro = indexOf (c.getProperty ("macro", {}), 'm', sqn::kNumMacros);
        if (knob < 0 || macro < 0)
            return failure ("knob or macro out of range");
        const auto r = proc.execute (sqn::BindMacro { knob, macro, 0.0f, 1.0f });
        return r.ok ? success() : failure ("bind refused: " + (r.errors.empty() ? juce::String ("?") : juce::String (r.errors[0].code)));
    }
    if (cmd == "bind_fx")
    {
        const int fx = fxOf (c.getProperty ("id", {}).toString());
        const int macro = indexOf (c.getProperty ("macro", {}), 'm', sqn::kNumMacros);
        if (fx < 0 || macro < 0)
            return failure ("effect control or macro unknown");
        const auto& fi = sqn::fxInfo (static_cast<sqn::Fx> (fx));
        return proc.execute (sqn::BindEffectMacro { fx, macro, static_cast<float> (fi.min), static_cast<float> (fi.max) }).ok ? success() : failure ("bind refused");
    }
    if (cmd == "unbind")
    {
        const int knob = indexOf (c.getProperty ("knob", {}), 'k', sqn::kNumKnobs);
        if (knob < 0)
            return failure ("knob out of range");
        return proc.execute (sqn::UnbindMacro { knob }).ok ? success() : failure ("unbind refused");
    }
    if (cmd == "rename")  // the name of a knob ("" = back to "k1")
    {
        const int knob = indexOf (c.getProperty ("knob", {}), 'k', sqn::kNumKnobs);
        if (knob < 0)
            return failure ("knob out of range");
        return proc.execute (sqn::RenameParam { sqn::ParamKind::Knob, knob, c.getProperty ("name", {}).toString().toStdString() }).ok ? success() : failure ("rename refused");
    }
    return failure ("unknown command '" + cmd + "'");
}
}  // namespace ui::dev
#endif
