// SPDX-License-Identifier: AGPL-3.0-only
#if defined(SQN_DEV_TOOLS)
#include "DevMailbox.h"

#include "PluginProcessor.h"
#include "UserSettings.h"
#include "sqn/commands.h"
#include "sqn/effects.h"
#include "sqn/patch_file.h"
#include "sqn/preset_library.h"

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

// Is the command for this instance? "to": only that instance. "not": any other than these. "where": only an instance whose host
// parameter `id` has the value `norm` (Live can set it on one track, so the test can tell two instances apart without knowing their ids).
bool addressedTo (const juce::var& cmd, const juce::String& me, SqnProcessor& proc)
{
    const auto to = cmd.getProperty ("to", {}).toString();
    if (to.isNotEmpty() && to != me)
        return false;
    if (const auto* others = cmd.getProperty ("not", {}).getArray())
        for (const auto& o : *others)
            if (o.toString() == me)
                return false;
    const auto where = cmd.getProperty ("where", {});
    if (where.isObject())
    {
        const auto id = where.getProperty ("id", {}).toString().toStdString();
        for (auto* p : proc.hostParams())
            if (p->spec.id == id)
                return std::abs (p->get() - static_cast<float> (double (where.getProperty ("norm", -1.0)))) < 1.0e-4f;
        return false;
    }
    return true;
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
        if (const auto peek = juce::JSON::parse (f); peek.isObject() && ! addressedTo (peek, instance, proc))
            continue;  // for another instance: leave it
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
    o->setProperty ("instance", instance);
    // The state a host would get now, as a hash: two equal hashes are two byte-equal states.
    const auto bytes = session.save();
    o->setProperty ("patch_sha", juce::String::toHexString (juce::String::fromUTF8 (bytes.data(), static_cast<int> (bytes.size())).hashCode64()));
    o->setProperty ("program", proc.getCurrentProgram());
    o->setProperty ("preset_key", juce::String (proc.presets().key()));
    o->setProperty ("rolling", proc.dice().rolling());
    o->setProperty ("throws", proc.dice().historySize());
    o->setProperty ("preview_playing", proc.previewPlaying());
    {
        auto* l = new juce::DynamicObject();
        l->setProperty ("blocks", static_cast<int> (proc.devLoad.blocks.load()));
        l->setProperty ("over", static_cast<int> (proc.devLoad.over.load()));
        l->setProperty ("non_finite", static_cast<int> (proc.devLoad.nonFinite.load()));
        l->setProperty ("max", proc.devLoad.max.load());
        o->setProperty ("load", juce::var (l));
    }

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
        r.getDynamicObject()->setProperty ("instance", instance);
        return r;
    }
    if (cmd == "reset_load")
    {
        proc.devLoad.reset();
        return success();
    }
    if (cmd == "preset" || cmd == "preview")  // a factory preset by its DAW program number
    {
        const auto* e = sqn::programPreset (static_cast<int> (c.getProperty ("program", 0)));
        if (e == nullptr)
            return failure ("no factory preset with this program number");
        if (cmd == "preview")
            return proc.startPreview (e->doc, static_cast<int> (c.getProperty ("note", 60)), static_cast<double> (c.getProperty ("seconds", 1.0)))
                       ? success() : failure ("preview refused");
        proc.beginEdit();  // like the browser: one gesture towards the host
        const auto r = proc.presets().load (*e);
        proc.endEdit();
        return r.ok ? success() : failure ("preset refused");
    }
    if (cmd == "stop_preview")
    {
        proc.stopPreview();
        return success();
    }
    if (cmd == "sound")  // a whole sound from a file, the way the library loads one: the whole patch changes (rule K1)
    {
        const juce::File f (c.getProperty ("path", {}).toString());
        if (! (inside (f, folder()) || inside (f, repoDir())))
            return failure ("path must be inside the dev folder or the repository");
        juce::MemoryBlock bytes;
        if (! f.loadFileAsData (bytes))
            return failure ("cannot read " + f.getFullPathName());
        auto parsed = sqn::parsePatch (std::string_view (static_cast<const char*> (bytes.getData()), bytes.getSize()));
        if (! parsed.ok)
            return failure ("patch rejected");
        proc.beginEdit();
        const auto r = proc.presets().loadSound (std::move (parsed.doc));
        proc.endEdit();
        return r.ok ? success() : failure ("sound refused");
    }
    if (cmd == "throw")  // the dice, as its two buttons: answers at once, "state" says when "rolling" is over
    {
        const auto mode = c.getProperty ("mode", "new").toString();
        const auto type = c.getProperty ("type", {}).toString();
        auto& dice = proc.dice();
        if (mode != "new" && mode != "mutate")
            return failure ("mode must be new or mutate");
        if (type.isNotEmpty())
        {
            const auto* t = std::find_if (std::begin (sqn::kDiceTypes), std::end (sqn::kDiceTypes),
                                          [&type] (sqn::DiceType x) { return type == sqn::diceTypeKey (x); });
            if (t == std::end (sqn::kDiceTypes))
                return failure ("type must be kick, bass, arp, pad, stab or fx");
            dice.setType (*t);
        }
        if (const auto seed = c.getProperty ("seed", {}).toString(); seed.isNotEmpty() && ! dice.enterSeed (seed))
            return failure ("seed rejected");
        dice.roll (mode == "new" ? sqn::DiceMode::New : sqn::DiceMode::Mutate);
        return success();
    }
    // The preset browser's other ways to a sound (tools/live-test/live_phase3.py). Saving and renaming answer at once; "state"
    // shows the new preset_key when the preset folder's thread is done. They write into the user folder of SQN_USER_DIR only.
    if (cmd == "initialise" || cmd == "ab")
    {
        proc.beginEdit();
        const auto r = cmd == "ab" ? proc.presets().selectAb (static_cast<int> (c.getProperty ("place", 0))) : proc.presets().initialise();
        proc.endEdit();
        return r.ok ? success() : failure (cmd + " refused");
    }
    if (cmd == "save_as" || cmd == "rename_preset")
    {
        const auto name = c.getProperty ("name", {}).toString().toStdString();
        const auto key = proc.presets().key();
        auto d = session.document();
        d.name = name;
        const bool rename = cmd == "rename_preset";
        auto written = std::make_shared<sqn::PresetWrite>();
        proc.presetService().run ([written, d, key, name, rename] (sqn::PresetFolder& f) { *written = rename ? f.rename (key, name) : f.saveAs (d); },
                                  [written, p = &proc, rename, key, ticket = proc.presets().ticket()]
                                  {
                                      if (rename)
                                          p->presets().renamed (key, *written);
                                      else
                                          p->presets().saved (*written, ticket);
                                  });
        return success();
    }
    if (cmd == "load_preset")  // one of the list by its name, the person's own ones too
    {
        const auto list = proc.presetService().list();
        const auto name = c.getProperty ("name", {}).toString().toStdString();
        for (const auto& e : list->entries)
            if (e.name == name && ! e.factory)
            {
                proc.beginEdit();
                const auto r = proc.presets().load (e);
                proc.endEdit();
                return r.ok ? success() : failure ("preset refused");
            }
        return failure ("no preset of one's own with this name");
    }
    if (cmd == "undo" || cmd == "redo")
    {
        const auto r = cmd == "undo" ? proc.undo() : proc.redo();
        return r.ok ? success() : failure (cmd + " refused");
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
