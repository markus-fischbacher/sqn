// SPDX-License-Identifier: AGPL-3.0-only
// The tools that change the patch through the command layer: set_formula, edit_slots, set_knob, set_macro,
// number_to_knob, set_constant_binding, set_setting, set_effect, set_morph, load_patch, undo.
#include <algorithm>
#include <cstring>

#include "sqn/number_knob.h"
#include "sqn/patch_file.h"
#include "sqn/tags.h"
#include <cmath>
#include "tools_internal.h"

namespace sqn::mcp {

// A loaded patch carries texts the client wrote: cleaned like a name from set_setting or edit_slots (spec 3.5). Formulas
// stay as they are, the compiler takes nothing invisible.
void cleanTexts(Document& d) {
    const auto clean = [](std::string& s, bool newlines = false) { s = cleanText(s, s.size(), newlines); };
    clean(d.name);
    clean(d.meta.author);
    clean(d.meta.licence);
    clean(d.meta.description, true);
    for (std::string& t : d.meta.tags) clean(t);
    for (SlotDoc& s : d.slots) clean(s.name);
    for (ParamDoc& p : d.knobs) clean(p.name);
    for (ParamDoc& p : d.macros) clean(p.name);
    for (MorphDoc& m : d.morphs) clean(m.pos.name);
    clean(d.xy.x.name);
    clean(d.xy.y.name);
}

namespace {

// Far outside every range: the command layer then refuses it (a plain cast of a huge double would be undefined).
float toFloat(double v) { return static_cast<float>(std::clamp(v, -1e30, 1e30)); }
std::string aiName(const json::Value& args, std::string_view key) { return cleanText(textArg(args, key), 256); }
SlotId slotArg(const json::Value& args) { return static_cast<SlotId>(intArg(args, "slot")); }

ToolResult setFormula(const json::Value& args, ToolContext& ctx) {
    return change(ctx, args, "set_formula", [&](InstanceHost& host, Plan& plan) -> std::optional<ToolResult> {
        const Document& d = host.session().document();
        if (d.slotIndex(slotArg(args)) < 0)
            return diagnosticError(makeDiagnostic(ErrorId::CmdSlotNotFound, 0, 1, {std::to_string(intArg(args, "slot"))}), "Use a slot id from get_patch.");
        // The role in the answer: a model that took the wrong slot sees it (Gemma wrote an envelope into the pitch slot).
        const uint32_t slot = slotArg(args);
        const std::string extra = "\"slot\":" + std::to_string(slot) + ",\"role\":\"" + roleName(d.slots[static_cast<size_t>(d.slotIndex(slot))].role) + "\"";
        return planCommand(host, plan, makeFormulaEdit(d, slot, textArg(args, "text")), {}, extra);
    });
}

// One operation of edit_slots as a command; nothing: the operation lacks a member it needs.
std::optional<Command> slotOperation(const json::Value& op) {
    const std::string kind = textArg(op, "op");
    const auto has = [&op](std::string_view key) { return op.find(key) != nullptr; };
    const auto role = [&op]() {
        const std::string name = textArg(op, "role");
        for (int i = 0; i < kBlockRoleCount; ++i)
            if (name == roleName(static_cast<Role>(i))) return static_cast<Role>(i);
        return Role::Osc;
    };
    if (kind == "add") {
        if (!has("role") || !has("formula")) return std::nullopt;
        SlotDoc s;
        s.role = role();
        s.formula = textArg(op, "formula");
        s.name = aiName(op, "name");
        return Command(AddSlot{0, has("index") ? static_cast<int>(intArg(op, "index")) : -1, std::move(s)});
    }
    if (!has("slot")) return std::nullopt;
    const SlotId slot = slotArg(op);
    if (kind == "remove") return Command(RemoveSlot{slot});
    if (kind == "move") return has("to") ? std::optional<Command>(MoveSlot{slot, static_cast<int>(intArg(op, "to"))}) : std::nullopt;
    if (kind == "set_role") return has("role") ? std::optional<Command>(SetRole{slot, role()}) : std::nullopt;
    if (kind == "rename") return has("name") ? std::optional<Command>(SetSlotName{slot, aiName(op, "name")}) : std::nullopt;
    if (!has("option") || !has("value")) return std::nullopt;
    const std::string option = textArg(op, "option");
    const SlotOption o = option == "pitch_source" ? SlotOption::PitchSource
                         : option == "oversample" ? SlotOption::Oversample
                         : option == "adaa"       ? SlotOption::Adaa
                                                  : SlotOption::Bypass;
    return Command(SetSlotOption{slot, o, static_cast<int>(intArg(op, "value"))});
}

ToolResult editSlots(const json::Value& args, ToolContext& ctx) {
    std::vector<Command> commands;
    for (const json::Value& op : args.find("operations")->items) {
        auto c = slotOperation(op);
        if (!c) return ToolResult::invalid("an operation of edit_slots lacks a member it needs");
        commands.push_back(std::move(*c));
    }
    return change(ctx, args, "edit_slots", [&](InstanceHost& host, Plan& plan) { return planCommand(host, plan, makeBatch(commands)); });
}

ToolResult setKnob(const json::Value& args, ToolContext& ctx) {
    std::vector<Command> commands;
    std::vector<int> valued;
    for (const json::Value& k : args.find("knobs")->items) {
        const auto index = poolIndex(textArg(k, "knob"), 'k', kNumKnobs);
        if (!index) return ToolResult::invalid("knob must be k1 to k64");
        const auto value = numberArg(k, "value"), def = numberArg(k, "default");
        if (const json::Value* range = k.find("range")) {
            SetParamRange r{ParamKind::Knob, *index, toFloat(range->items[0].asDouble()), toFloat(range->items[1].asDouble())};
            if (value) r.value = toFloat(*value);
            if (def) r.def = toFloat(*def);
            commands.emplace_back(r);
        } else {
            if (value) commands.emplace_back(SetParam{ParamKind::Knob, *index, toFloat(*value)});
            if (def) commands.emplace_back(SetParamDefault{ParamKind::Knob, *index, toFloat(*def)});
        }
        if (k.find("name") != nullptr) commands.emplace_back(RenameParam{ParamKind::Knob, *index, aiName(k, "name")});
        if (value) valued.push_back(*index);
    }
    if (commands.empty()) return ToolResult::invalid("set_knob changes nothing");
    return change(ctx, args, "set_knob", [&](InstanceHost& host, Plan& plan) {
        Warnings w;
        for (const MacroBinding& b : host.session().document().macroBindings)
            if (std::find(valued.begin(), valued.end(), b.knob) != valued.end())
                w.add("k" + std::to_string(b.knob + 1) + " follows macro m" + std::to_string(b.macro + 1) + ": its own value has no effect.");
        return planCommand(host, plan, makeBatch(commands), w);
    });
}

ToolResult setMacro(const json::Value& args, ToolContext& ctx) {
    const auto macro = poolIndex(textArg(args, "macro"), 'm', kNumMacros);
    if (!macro) return ToolResult::invalid("macro must be m1 to m8");
    std::vector<Command> commands;
    if (const auto v = numberArg(args, "value")) commands.emplace_back(SetParam{ParamKind::Macro, *macro, toFloat(*v)});
    if (args.find("name") != nullptr) commands.emplace_back(RenameParam{ParamKind::Macro, *macro, aiName(args, "name")});
    bool resonance = false;
    if (const json::Value* bind = args.find("bind"))
        for (const json::Value& b : bind->items) {
            if ((b.find("knob") != nullptr) == (b.find("setting") != nullptr)) return ToolResult::invalid("bind takes a knob or a setting");
            const float lo = toFloat(numberArg(b, "lo").value_or(0)), hi = toFloat(numberArg(b, "hi").value_or(1));
            if (b.find("setting") != nullptr) {  // the schema allows the filter resonance only
                commands.emplace_back(BindResonanceMacro{*macro, lo, hi});
                resonance = true;
                continue;
            }
            const auto knob = poolIndex(textArg(b, "knob"), 'k', kNumKnobs);
            if (!knob) return ToolResult::invalid("knob must be k1 to k64");
            commands.emplace_back(BindMacro{*knob, *macro, lo, hi});
        }
    if (const json::Value* unbind = args.find("unbind"))
        for (const json::Value& u : unbind->items) {
            if (u.text == settingInfo(Setting::FilterResonance).name) {
                commands.emplace_back(UnbindResonanceMacro{});
                continue;
            }
            const auto knob = poolIndex(u.text, 'k', kNumKnobs);
            if (!knob) return ToolResult::invalid("unbind takes k1 to k64 or filter_resonance");
            commands.emplace_back(UnbindMacro{*knob});
        }
    if (commands.empty()) return ToolResult::invalid("set_macro changes nothing");
    return change(ctx, args, "set_macro", [&](InstanceHost& host, Plan& plan) {
        Warnings w;
        const auto& slots = host.session().document().slots;
        if (resonance && std::none_of(slots.begin(), slots.end(), [](const SlotDoc& s) { return s.role == Role::Filter; }))
            w.add("The patch has no Filter slot: the filter resonance has no effect until there is one.");
        return planCommand(host, plan, makeBatch(commands), w);
    });
}

ToolResult setConstantBinding(const json::Value& args, ToolContext& ctx) {
    Command cmd;
    if (args.find("id") != nullptr) {
        cmd = UnbindConstant{static_cast<ConstId>(intArg(args, "id"))};
    } else {
        const auto knob = poolIndex(textArg(args, "knob"), 'k', kNumKnobs);
        if (!knob || args.find("slot") == nullptr || args.find("ordinal") == nullptr)
            return ToolResult::invalid("give slot, ordinal and knob (k1 to k64) to bind, or id to release");
        cmd = BindConstant{0, slotArg(args), static_cast<int>(intArg(args, "ordinal")), *knob};
    }
    return change(ctx, args, "set_constant_binding", [&](InstanceHost& host, Plan& plan) { return planCommand(host, plan, cmd); });
}

// Why planNumberKnob refused, for a client. Free knobs, an unknown number and a bound one have their own errors.
const char* whyNoKnob(NumberKnobIssue why) {
    switch (why) {
        case NumberKnobIssue::FormulaError: return "The formula has an error. Fix it first.";
        case NumberKnobIssue::TooLarge: return "The number is too large for a knob to hold it exactly.";
        case NumberKnobIssue::Calculation: return "SQN computes this place differently for a fixed number, so the sound would change.";
        case NumberKnobIssue::MorphShape: return "A morph node needs both of its formulas to have the same shape.";
        case NumberKnobIssue::TooExpensive: return "The patch would play fewer voices or no longer fit.";
        default: return "Nothing was changed.";
    }
}

float rangeMax(const Command& cmd) {
    for (const Command& c : *std::get<Batch>(cmd.v).items)
        if (const auto* r = std::get_if<SetParamRange>(&c.v)) return r->max;
    return 1.0f;
}

ToolResult numberToKnob(const json::Value& args, ToolContext& ctx) {
    return change(ctx, args, "number_to_knob", [&](InstanceHost& host, Plan& plan) -> std::optional<ToolResult> {
        const Document& d = host.session().document();
        const int at = d.slotIndex(slotArg(args));
        if (at < 0)
            return diagnosticError(makeDiagnostic(ErrorId::CmdSlotNotFound, 0, 1, {std::to_string(intArg(args, "slot"))}), "Use a slot id from get_patch.");
        const int ordinal = static_cast<int>(intArg(args, "ordinal"));
        NumberKnobPlan p = planNumberKnob(d, slotArg(args), ordinal);
        const std::string nothing = "Nothing was changed.";
        switch (p.issue) {
            case NumberKnobIssue::None: break;
            case NumberKnobIssue::NoNumber: {
                const auto count = scanFormula(d.slots[static_cast<size_t>(at)].formula).literals.size();
                return diagnosticError(makeDiagnostic(ErrorId::CmdBadConstantOrdinal, 0, 1, {std::to_string(ordinal), std::to_string(count)}),
                                       "Count the numbers of the formula from 0, left to right.");
            }
            case NumberKnobIssue::AlreadyKnob:
                return diagnosticError(makeDiagnostic(ErrorId::CmdConstantAlreadyBound, 0, 1, {std::to_string(ordinal)}),
                                       "It follows knob k" + std::to_string(p.knob + 1) + " already. Use set_knob, or release it first.");
            case NumberKnobIssue::NoFreeKnob:
                return toolError(ErrorId::McpNoFreeKnob, "Every knob is read, bound, locked or was changed. " + nothing);
            default: return toolError(ErrorId::McpNoKnobForNumber, std::string(whyNoKnob(p.issue)) + " " + nothing);
        }
        Warnings w;
        if (p.pinnedOversampling)
            w.add("The oversampling of this slot is now set to the factor SQN had picked, so the sound stays the same.");
        // The number as the text says it: 0.1 and not the nearest float written out.
        const std::string extra = "\"knob\":\"k" + std::to_string(p.knob + 1) + "\",\"value\":" + numberJson(json::parseNumber(p.number)) + ",\"range\":[0," +
                                  numberJson(rangeMax(*p.command)) + "]";
        return planCommand(host, plan, std::move(*p.command), w, extra);
    });
}

std::optional<Setting> settingNamed(const std::string& name) {
    for (int i = 0; i < kSettingCount; ++i)
        if (name == settingInfo(static_cast<Setting>(i)).name) return static_cast<Setting>(i);
    return std::nullopt;
}
bool locked(Setting s) { return s == Setting::MasterGainDb || s == Setting::Limiter || s == Setting::LimiterCeilingDb; }
ToolResult lockedError() { return toolError(ErrorId::McpSettingLocked, "The volume and the limiter are the person's. Ask them to change it."); }

ToolResult setSetting(const json::Value& args, ToolContext& ctx) {
    const std::string name = textArg(args, "name");
    const json::Value& value = *args.find("value");
    Command cmd;
    if (name == "patch_name") {
        if (value.type != json::Value::Type::String) return ToolResult::invalid("patch_name takes a text");
        cmd = SetPatchName{cleanText(value.text, 256)};
    } else {
        const auto setting = settingNamed(name);
        if (!setting) return ToolResult::invalid("unknown setting");
        if (locked(*setting)) return lockedError();
        if (value.type != json::Value::Type::Number) return ToolResult::invalid("this setting takes a number");
        cmd = SetSetting{*setting, value.asDouble()};
    }
    return change(ctx, args, "set_setting", [&](InstanceHost& host, Plan& plan) {
        Warnings w;
        const int macro = host.session().document().resonanceMacro.macro;
        if (name == settingInfo(Setting::FilterResonance).name && macro >= 0)
            w.add("filter_resonance follows macro m" + std::to_string(macro + 1) + ": its own value has no effect.");
        return planCommand(host, plan, cmd, w);
    });
}

ToolResult setEffect(const json::Value& args, ToolContext& ctx) {
    const auto setting = settingNamed(textArg(args, "name"));
    if (!setting || !isEffectSetting(*setting)) return ToolResult::invalid("unknown effect control");
    const int fx = static_cast<int>(effectOf(*setting));
    const auto value = numberArg(args, "value");
    std::vector<Command> commands;
    if (boolArg(args, "unbind")) commands.emplace_back(UnbindEffectMacro{fx});
    if (value) commands.emplace_back(SetSetting{*setting, *value});
    if (args.find("macro") != nullptr) {
        const auto macro = poolIndex(textArg(args, "macro"), 'm', kNumMacros);
        if (!macro) return ToolResult::invalid("macro must be m1 to m8");
        const SettingInfo& info = settingInfo(*setting);
        commands.emplace_back(BindEffectMacro{fx, *macro, toFloat(numberArg(args, "lo").value_or(info.min)),
                                              toFloat(numberArg(args, "hi").value_or(info.max))});
    }
    if (commands.empty()) return ToolResult::invalid("set_effect changes nothing");
    return change(ctx, args, "set_effect", [&](InstanceHost& host, Plan& plan) {
        Warnings w;
        if (value && !boolArg(args, "unbind"))
            for (const FxMacroBinding& b : host.session().document().fxMacroBindings)
                if (b.fx == fx) w.add("This control follows macro m" + std::to_string(b.macro + 1) + ": its own value has no effect.");
        return planCommand(host, plan, makeBatch(commands), w);
    });
}

NodeInputDoc nodeInput(const json::Value& ref) {
    if (ref.find("morph") != nullptr) return {true, static_cast<uint32_t>(intArg(ref, "morph"))};
    return {false, static_cast<uint32_t>(std::clamp<int64_t>(intArg(ref, "slot"), 0, 1000000000))};
}
MixKind mixKind(const std::string& name) {
    return name == "linear" ? MixKind::Linear : name == "equal_power" ? MixKind::EqualPower : MixKind::Auto;
}

ToolResult setMorph(const json::Value& args, ToolContext& ctx) {
    const bool node = args.find("node") != nullptr;
    const json::Value* xy = args.find("xy");
    if (!node && xy == nullptr) return ToolResult::invalid("give node or xy");
    return change(ctx, args, "set_morph", [&](InstanceHost& host, Plan& plan) -> std::optional<ToolResult> {
        const Document& d = host.session().document();
        std::vector<Command> commands;
        if (node) {
            const int i = static_cast<int>(intArg(args, "node")) - 1;
            MorphDoc m = d.morphs[static_cast<size_t>(i)];
            bool defined = false;
            if (boolArg(args, "remove")) {
                const ParamDoc pos = m.pos;
                m = MorphDoc{};
                m.pos = pos;
                defined = true;
            } else {
                for (const auto& [key, input] : {std::pair<const char*, NodeInputDoc*>{"a", &m.a}, {"b", &m.b}})
                    if (const json::Value* ref = args.find(key)) *input = nodeInput(*ref), defined = true;
                if (args.find("method") != nullptr) m.method = textArg(args, "method") == "params" ? NodeMethod::Params : NodeMethod::Crossfade, defined = true;
                if (args.find("mix") != nullptr) m.mix = mixKind(textArg(args, "mix")), defined = true;
                if (args.find("control") != nullptr) m.control = textArg(args, "control"), defined = true;
                if (defined) m.present = true;
            }
            if (defined) commands.emplace_back(SetMorph{i, m});
            if (const auto p = numberArg(args, "position")) commands.emplace_back(SetParam{ParamKind::Morph, i, toFloat(*p)});
        }
        if (xy != nullptr) {
            XyDoc x = d.xy;
            bool defined = false;
            if (const json::Value* corners = xy->find("corners")) {
                if (!corners->items.empty() && corners->items.size() != 4) return ToolResult::invalid("corners takes four inputs or none");
                x.corners = !corners->items.empty();
                for (size_t c = 0; c < 4; ++c) x.corner[c] = x.corners ? nodeInput(corners->items[c]) : NodeInputDoc{};
                defined = true;
            }
            if (xy->find("mix") != nullptr) x.mix = mixKind(textArg(*xy, "mix")), defined = true;
            if (defined) commands.emplace_back(SetXy{x});
            if (const auto v = numberArg(*xy, "x")) commands.emplace_back(SetParam{ParamKind::XyX, 0, toFloat(*v)});
            if (const auto v = numberArg(*xy, "y")) commands.emplace_back(SetParam{ParamKind::XyY, 0, toFloat(*v)});
        }
        if (commands.empty()) return ToolResult::invalid("set_morph changes nothing");
        return planCommand(host, plan, makeBatch(std::move(commands)));
    });
}

ToolResult loadPatch(const json::Value& args, ToolContext& ctx) {
    const json::Value& patch = *args.find("patch");
    std::string bytes;
    if (patch.type == json::Value::Type::String)
        bytes = patch.text;
    else if (patch.type == json::Value::Type::Object)
        writeValue(bytes, patch);
    else
        return ToolResult::invalid("patch must be an object or a text");
    ParseResult parsed = parsePatch(bytes);
    if (!parsed.ok) {
        if (parsed.errors.empty()) return noServices();
        return diagnosticError(parsed.errors.front(), "Nothing was changed. get_patch shows the format.");
    }
    return change(ctx, args, "load_patch", [&](InstanceHost& host, Plan& plan) -> std::optional<ToolResult> {
        Warnings warnings;
        for (const Diagnostic& w : parsed.warnings) warnings.add(w);
        Document next = parsed.doc;
        cleanTexts(next);
        // The AI mark is SQN's own (spec 13.11): a client neither sets nor removes it on the sound that is there.
        markAi(next.meta.tags, hasAiTag(host.session().document().meta.tags));
        next.locks = host.session().document().locks;  // the server never sets or releases a dice lock (spec 5)
        keepLimiter(host.session().document(), next, warnings);
        // The file's own patch level counts only within the bound (spec 3.4).
        const size_t gain = static_cast<size_t>(Setting::PatchGainDb);
        if (gainTooHigh(host.session(), next.settings[gain])) {
            next.settings[gain] = std::max(host.session().document().settings[gain], gainCeiling(host.session()));
            warnings.add("patch_gain_db was lowered to " + numberJson(std::round(next.settings[gain] * 10.0) / 10.0) +
                         " dB: a loaded patch may raise it at most " + numberJson(kMcpGainRiseDb) + " dB above the person's level.");
        }
        const DryRun d = dryRun(host, switchPatchCommand(host.session().document(), next));
        if (!d.result.ok) return d.result.errors.empty() ? noServices() : diagnosticError(d.result.errors.front(), "Nothing was changed.");
        // A whole patch must compile as it is (O12): the AI does not leave a broken state behind.
        const std::string hint = "Nothing was changed: the patch does not compile.";
        if (!d.status.slots.empty()) return diagnosticError(d.status.slots.front().errors.front(), hint, d.status.slots.front().slot);
        if (!d.status.nodes.empty()) return diagnosticError(d.status.nodes.front().errors.front(), hint);
        if (!d.status.patch.empty()) return diagnosticError(d.status.patch.front(), hint);
        plan.after = std::make_shared<const Document>(d.after);
        plan.summaryExtra = "\"loads\":{\"name\":" + quoteClean(next.name) + "}";
        plan.apply = [next, warnings](InstanceHost& h) {
            CommandResult r;
            {
                const McpStep step(h.session());
                r = h.loadSound(next);
            }
            if (!r.ok) return r.errors.empty() ? noServices() : diagnosticError(r.errors.front(), "Nothing was changed.");
            return ToolResult::ok(changeResult(h, r.changed, warnings));
        };
        return std::nullopt;
    });
}

std::optional<ToolResult> undoRefused(InstanceHost& host) {
    if (!host.session().topStepIsMcp()) return toolError(ErrorId::McpNothingToUndo, "Only the person can undo their own steps.");
    if (const auto back = host.session().undoResult(kPersonsSettings);
        back && gainTooHigh(host.session(), back->setting(Setting::PatchGainDb)))
        return toolError(ErrorId::McpNothingToUndo, "Undoing would raise patch_gain_db too far above the person's level. The person can undo it.");
    if (host.session().undoOverwritesHostValue(kPersonsSettings))
        return toolError(ErrorId::McpNothingToUndo,
                         "A value this step changed was moved from outside since (host automation or the host's controls). Undoing "
                         "would overwrite it.");
    return std::nullopt;
}

ToolResult undo(const json::Value& args, ToolContext& ctx) {
    return change(ctx, args, "undo", [](InstanceHost& host, Plan& plan) -> std::optional<ToolResult> {
        if (auto no = undoRefused(host)) return no;
        const std::optional<Document> back = host.session().undoResult(kPersonsSettings);
        if (!back) return noServices();
        plan.after = std::make_shared<const Document>(*back);
        plan.summaryExtra = "\"restores\":\"the patch before the last change of the AI\"";
        plan.apply = [](InstanceHost& h) {
            if (auto no = undoRefused(h)) return std::move(*no);  // the host may have moved something while it waited
            const McpStep step(h.session());  // not the person's level
            const CommandResult r = h.undo(kPersonsSettings);
            if (!r.ok) return r.errors.empty() ? noServices() : diagnosticError(r.errors.front(), "Nothing was changed.");
            return ToolResult::ok(changeResult(h, r.changed, {}));
        };
        return std::nullopt;
    });
}

}  // namespace

void addPatchFunctions(Functions& f) {
    f.emplace_back("set_formula", setFormula);
    f.emplace_back("edit_slots", editSlots);
    f.emplace_back("set_knob", setKnob);
    f.emplace_back("set_macro", setMacro);
    f.emplace_back("number_to_knob", numberToKnob);
    f.emplace_back("set_constant_binding", setConstantBinding);
    f.emplace_back("set_setting", setSetting);
    f.emplace_back("set_effect", setEffect);
    f.emplace_back("set_morph", setMorph);
    f.emplace_back("load_patch", loadPatch);
    f.emplace_back("undo", undo);
}

}  // namespace sqn::mcp
