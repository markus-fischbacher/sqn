// The safety net of the dice (docs/SPEC-wuerfel-v0.1.md section 8): one patch per check that fails exactly there, the
// probe render, levelling, cancelling, and a small fixed sample of throws through the whole net. The 10 000 throws of the
// gate are a tool run (sqn_dice_net_run).
#include <atomic>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "dice_remeasure.h"
#include "sqn/patch_file.h"

using namespace sqn;

#define SQN_ROWCOVER_NAME "sqn_dice_net_tests"
#define SQN_ROWCOVER_COUNTERS gChecks, gFailures
#include "row_cover.h"

namespace {

int gChecks = 0, gFailures = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        ++gChecks;                                                            \
        if (!(c)) {                                                           \
            if (++gFailures <= 40) std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
        }                                                                     \
    } while (0)

const std::atomic<uint64_t> kJob{0};
const DiceType kTypes[] = {DiceType::Kick, DiceType::Bass, DiceType::Arp, DiceType::Pad, DiceType::Stab, DiceType::Melody, DiceType::Fx};

Document patch(const std::string& osc, const std::string& amp = "gate") {
    Document d;
    d.slots = {{1, "", Role::Amp, amp}, {2, "", Role::Osc, osc}};
    d.nextSlotId = 3;
    return d;
}

DiceReject probe(Document d, DiceType type) { return diceProbe(d, type).reject; }

void checks() {
    // 3: an absurd level.
    CHECK(probe(patch("1000 * sin(tau * ph)"), DiceType::Kick) == DiceReject::Outlier);
    // 4: silent.
    CHECK(probe(patch("0 * sin(tau * ph)"), DiceType::Kick) == DiceReject::Silent);
    // 5: the pad starts after 2 s.
    CHECK(probe(patch("sin(tau * ph)", "clamp(t - 2, 0, 1) * gate"), DiceType::Pad) == DiceReject::Gap);
    // 6: far over the limiter ceiling all the time.
    CHECK(probe(patch("4 * sqr(ph, 0.5)"), DiceType::Kick) == DiceReject::TooLoud);
    // 7: noise only.
    CHECK(probe(patch("0.5 * noise()"), DiceType::Arp) == DiceReject::Noise);
    // 8: a bass three octaves up; the same sound is fine as a kick.
    CHECK(probe(patch("0.5 * sin(tau * ph * 8)"), DiceType::Bass) == DiceReject::BassHigh);
    CHECK(probe(patch("0.5 * sin(tau * ph * 8)"), DiceType::Kick) == DiceReject::None);
    // 9: still ringing 1 s after the last key.
    CHECK(probe(patch("0.5 * sin(tau * ph)", "exp(-t_off)"), DiceType::Bass) == DiceReject::Tail);
    CHECK(probe(patch("0.5 * sin(tau * ph)", "exp(-t_off * 20)"), DiceType::Bass) == DiceReject::None);
    // 9 for an effect: it must end by itself, with the key still held.
    CHECK(probe(patch("0.3 * sin(tau * ph)", "gate"), DiceType::Fx) == DiceReject::Tail);
    CHECK(probe(patch("0.3 * sin(tau * ph)", "gate * clamp(4 - t, 0, 1)"), DiceType::Fx) == DiceReject::None);
    // 10: a click that cannot reach -18 LUFS with its peak under -1.5 dBFS.
    CHECK(probe(patch("sin(tau * ph * 4)", "exp(-t * 500) * gate"), DiceType::Kick) == DiceReject::Level);

    // A sound that passes gets its gain and is then heard at the target; the user's own master, limiter and effects do
    // not change the decision.
    Document d = patch("0.1 * sin(tau * ph)");
    const DiceMeasure m = diceProbe(d, DiceType::Kick);
    CHECK(m.reject == DiceReject::None && m.gainDb > 0 && d.setting(Setting::PatchGainDb) == m.gainDb && m.renders >= 2 && m.renders <= 4);
    CHECK(std::fabs(m.gainDb / 0.25 - std::floor(m.gainDb / 0.25 + 0.5)) < 1e-9);
    const render::Report r = dicetool::remeasure(d, DiceType::Kick).report;
    CHECK(std::fabs(r.lufs - -18.0) < 0.3 && r.peakDb <= -1.3);
    CHECK(std::fabs(r.lufs - m.finalLufs) < 0.2);
    Document loudMaster = patch("0.1 * sin(tau * ph)");
    loudMaster.settings[static_cast<size_t>(Setting::MasterGainDb)] = -30.0;
    loudMaster.settings[static_cast<size_t>(Setting::Limiter)] = 0.0;
    loudMaster.settings[static_cast<size_t>(Setting::ReverbMix)] = 1.0;
    const DiceMeasure same = diceProbe(loudMaster, DiceType::Kick);
    CHECK(same.gainDb == m.gainDb && same.lufs == m.lufs && same.tailDb == m.tailDb);

    // The probe render is the render of the tools, sample for sample.
    std::vector<float> l, rr;
    CHECK(diceRender(d, "kick", 0.6, m.gainDb, true, l, rr));
    render::Audio a;
    a.l = l, a.r = rr;
    CHECK(render::fnv1a(a) == r.hash);
}

void cancelling() {
    Document d = patch("0.5 * sin(tau * ph)");
    int asked = 0;
    const DiceMeasure m = diceProbe(d, DiceType::Pad, [&] { return ++asked > 3; });
    CHECK(m.reject == DiceReject::Cancelled && asked == 4 && d.setting(Setting::PatchGainDb) == 0.0);

    std::atomic<uint64_t> job{0};
    DiceRequest q;
    q.type = DiceType::Pad;
    q.seed = 1;
    int calls = 0;
    const DiceJudge net = diceSafetyNet();
    const DiceResult res = roll(patch("sin(tau * ph)"), q, job, [&](Document& c, const DiceRequest& r, const std::function<bool()>& cancelled) {
        return net(c, r, [&] {
            if (++calls == 5) job.store(1);
            return cancelled();
        });
    });
    CHECK(res.cancelled && !res.ok && res.rejected.empty() && calls == 5);
}

void allRejected() {
    Document d = patch("0 * sin(tau * ph)");
    d.locks.slots = {2};  // the silent oscillator stays
    DiceRequest q;
    q.type = DiceType::Bass;
    q.seed = 9;
    const DiceResult res = roll(d, q, kJob, diceSafetyNet());
    CHECK(!res.ok && !res.cancelled && res.attempts == kDiceAttempts && res.error.id == ErrorId::DiceAllRejected);
    CHECK(res.rejected == std::vector<DiceReject>(static_cast<size_t>(kDiceAttempts), DiceReject::Silent));
}

// 25 throws per type and 25 mutations (spec 16), each measured again on its own.
void sample() {
    int throws = 0, attempts = 0;
    auto one = [&](const Document& start, const DiceRequest& q) {
        const DiceResult res = roll(start, q, kJob, diceSafetyNet());
        CHECK(res.ok);
        ++throws;
        attempts += res.attempts;
        if (!res.ok) return start;
        const render::Report r = dicetool::remeasure(res.doc, res.doc.dice.type).report;
        CHECK(r.nanCount == 0 && r.infCount == 0);
        CHECK(r.lufs > -21.3 && r.lufs < -17.5 && r.peakDb <= -1.0);
        return res.doc;
    };
    const Document init = patch("sin(tau * ph)");
    for (const DiceType t : kTypes) {
        Document last;
        for (int n = 0; n < 25; ++n) {
            DiceRequest q;
            q.type = t;
            q.seed = static_cast<uint64_t>(100 * static_cast<int>(t) + n);
            q.strength = n % 5 * 25;
            last = one(init, q);
        }
        for (int n = 0; n < (static_cast<int>(t) < 4 ? 4 : 3); ++n) {  // 24 mutations in all, as chains
            DiceRequest q;
            q.type = t;
            q.mode = DiceMode::Mutate;
            q.seed = static_cast<uint64_t>(500 * static_cast<int>(t) + n);
            q.strength = n % 5 * 25;
            last = one(last, q);
        }
    }
    CHECK(throws == 199);  // 25 new throws per type and 24 mutations
    std::printf("  sample: %d throws, %d attempts\n", throws, attempts);

    // The same input gives the same bytes, after the net as well.
    for (const DiceType t : kTypes) {
        DiceRequest q;
        q.type = t;
        q.seed = 4242;
        const DiceResult a = roll(init, q, kJob, diceSafetyNet()), b = roll(init, q, kJob, diceSafetyNet());
        CHECK(a.ok && b.ok && serializePatch(a.doc) == serializePatch(b.doc) && a.rejected == b.rejected);
    }
}

}  // namespace

int main() {
    checks();
    cancelling();
    allRejected();
    SQN_COVERS ("P3-1.1");
    sample();
    SQN_COVERS_END ();
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
