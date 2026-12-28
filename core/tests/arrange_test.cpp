// "Arrange" in the canvas, by numbers: over all factory presets, templates and large generated patches no nodes overlap, no cable
// runs backwards or through a node, there are never more crossings than in the default layout, a second run changes nothing, one
// undo restores everything and the positions survive the patch file.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

#include "sqn/graph.h"
#include "sqn/patch_file.h"
#include "sqn/session.h"

using namespace sqn;
namespace fs = std::filesystem;

namespace {

int failures = 0;
#define CHECK_AT(x, what) \
    do { \
        if (!(x)) ++failures, std::printf("FAIL %s:%d %s: %s\n", __FILE__, __LINE__, #x, std::string(what).c_str()); \
    } while (false)

// The canvas of the default window and of the smallest one.
constexpr float kAreas[][2] = {{950.0f, 440.0f}, {790.0f, 340.0f}, {1400.0f, 700.0f}};

Command batchOf(const std::vector<SetNodePos>& changes) {
    std::vector<Command> items(changes.begin(), changes.end());
    return Batch{std::make_shared<const std::vector<Command>>(std::move(items))};
}

bool samePositions(const Document& a, const Document& b) {
    const Graph g = buildGraph(a);
    for (const GraphNode& n : g.nodes)
        if (n.kind != CanvasKind::Effect && !(nodePos(a, n.kind, n.id) == nodePos(b, n.kind, n.id))) return false;
    return true;
}

struct Totals {
    int patches = 0, crossingsBefore = 0, crossings = 0, larger = 0, smaller = 0;
    double slowestMs = 0.0;
};

void check(const Document& d, const std::string& name, Totals& t) {
    for (const auto& area : kAreas) {
        Document plain = d;
        plain.canvas.clear();
        const LayoutScore before = scoreLayout(plain, area[0], area[1]);
        const auto t0 = std::chrono::steady_clock::now();
        const auto changes = arrangeCanvas(d, area[0], area[1]);
        t.slowestMs = std::max(t.slowestMs, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        Session session;
        CHECK_AT(session.load(d).ok, name);
        if (changes.empty()) continue;
        CHECK_AT(session.execute(batchOf(changes)).ok, name);
        CHECK_AT(session.undoDepth() == 1, name);
        const Document& next = session.document();
        const LayoutScore s = scoreLayout(next, area[0], area[1]);
        CHECK_AT(s.overlaps == 0 && s.throughNodes == 0 && s.backward == 0, name + " " + std::to_string(s.overlaps) + "/" + std::to_string(s.throughNodes) + "/" + std::to_string(s.backward));
        CHECK_AT(s.crossings <= before.crossings, name + " crossings " + std::to_string(s.crossings) + " > " + std::to_string(before.crossings));
        // a clean usual layout that fits "show all" is never given up for one that does not (its nodes would be out of view)
        CHECK_AT(s.zoom >= kMinFitZoom || before.zoom < kMinFitZoom || before.overlaps + before.throughNodes + before.backward > 0, name + " out of view");
        // slots stand in the order of their numbers
        float x = -1.0e9f;
        for (const SlotDoc& slot : next.slots) {
            const Point2 p = nodePos(next, CanvasKind::Slot, slot.id);
            CHECK_AT(p.x >= x, name);
            x = p.x;
        }
        for (const CanvasPos& p : next.canvas) CHECK_AT(p.x >= 0.0f && p.y >= 0.0f && p.x < kMaxCanvasCoord && p.y < kMaxCanvasCoord, name);
        CHECK_AT(arrangeCanvas(next, area[0], area[1]).empty(), name + " not idempotent");
        const ParseResult back = parsePatch(serializePatch(next));
        CHECK_AT(back.ok && samePositions(next, back.doc), name + " file round trip");
        Document sound = next;
        sound.canvas = d.canvas;
        CHECK_AT(sound == d, name + " changed more than positions");
        CHECK_AT(session.undo().ok && session.document() == d, name + " undo");
        if (area[0] == kAreas[0][0]) {
            ++t.patches;
            t.crossingsBefore += before.crossings, t.crossings += s.crossings;
            t.larger += std::min(s.zoom, 1.25f) > std::min(before.zoom, 1.25f) + 0.01f;
            t.smaller += std::min(s.zoom, 1.25f) < std::min(before.zoom, 1.25f) - 0.01f;
        }
    }
}

// A large patch: 8 slots reading each other, macros on knobs, the resonance and the effects, morph nodes and the pad.
Document generated(unsigned seed) {
    std::mt19937 rng(seed);
    auto pick = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
    const Role roles[] = {Role::Osc, Role::Osc, Role::Shaper, Role::Amp, Role::Shaper, Role::Filter, Role::Osc, Role::Shaper};
    Document d;
    int knob = 0;
    for (int i = 0; i < kNumSlots; ++i) {
        SlotDoc s;
        s.id = static_cast<SlotId>(i + 1);
        s.role = roles[(i + static_cast<int>(seed)) % 8];
        s.formula = s.role == Role::Osc ? "sin(tau * ph)" : "0.5";
        for (int r = 0; r < 2 && i > 0; ++r)
            if (pick(2)) s.formula += " + s" + std::to_string(1 + pick(i));
        if (pick(2)) {
            s.formula += " + k" + std::to_string(knob + 1);
            d.macroBindings.push_back({knob++, pick(kNumMacros), 0.0f, 1.0f});
        }
        if (pick(3) == 0) s.formula += " + m" + std::to_string(1 + pick(kNumMacros));
        d.slots.push_back(s);
    }
    for (int k = 0; k < 2; ++k) {
        MorphDoc& m = d.morphs[static_cast<size_t>(k)];
        m.present = true;
        m.a = {false, 1u}, m.b = {false, 2u};
    }
    d.xy.corners = seed % 2 == 0;
    for (size_t c = 0; d.xy.corners && c < 4; ++c) d.xy.corner[c] = {false, static_cast<uint32_t>(1 + c % 2)};
    d.resonanceMacro = {pick(kNumMacros), 0.1f, 0.9f};
    for (Setting s : {Setting::ChorusMix, Setting::DelayMix, Setting::DelayFeedback, Setting::ReverbMix, Setting::ReverbDecay}) {
        const SettingInfo& info = settingInfo(s);
        d.fxMacroBindings.push_back({static_cast<int>(s) - kFirstEffectSetting, pick(kNumMacros), static_cast<float>(info.min), static_cast<float>(info.def)});
    }
    return d;
}

}  // namespace

int main() {
    Totals presets, large;
    std::vector<fs::path> files;
    for (const char* sub : {"factory", "templates"})
        for (const auto& e : fs::directory_iterator(fs::path(SQN_REPO_ROOT) / "presets" / sub))
            if (e.path().extension() == kPatchFileExtension) files.push_back(e.path());
    std::sort(files.begin(), files.end());
    for (const auto& file : files) {
        std::ifstream in(file, std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(in)), {});
        const ParseResult r = parsePatch(bytes);
        CHECK_AT(r.ok, file.string());
        if (r.ok) check(r.doc, file.filename().string(), presets);
    }
    for (unsigned seed = 0; seed < 20; ++seed) check(generated(seed), "generated " + std::to_string(seed), large);
    for (const Totals* t : {&presets, &large})
        std::printf("arrange: %d patches, crossings %d (default %d), larger %d, smaller %d, slowest %.0f ms\n", t->patches, t->crossings, t->crossingsBefore,
                    t->larger, t->smaller, t->slowestMs);
    CHECK_AT(presets.patches > 40 && large.patches == 20, "count");
    std::printf("arrange tests: %d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
