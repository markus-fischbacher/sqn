// Names of macros and knobs that ship with the plug-in (docs/SPEC-presetverwaltung-v0.1.md section 3a): the sounds store
// one German name, the English interface shows the English word of this list. Only the display goes through it: files,
// commands, host parameter names and diagnostics keep the stored name, and a name that is not in the list is shown as typed.
// A new name in a shipped sound, dice recipe or built-in block needs a line here (sqn_param_names_tests).
#pragma once

#include <string>
#include <string_view>

#include "sqn/ui_logic.h"

namespace sqn {

struct ParamName {
    const char* de;
    const char* en;               // at most 14 characters, like the names themselves
    const char* enMacro = nullptr;  // where a macro of this name means something else than a knob
};

// Grouped by topic; the German words are unique.
inline constexpr ParamName kParamNames[] = {
    // Macros of the shipped sounds and of the dice.
    {"Helligkeit", "Brightness"},
    {"Ausklang", "Tail"},
    {"L\xC3\xA4nge", "Length"},
    {"H\xC3\xA4rte", "Hardness"},
    {"Bewegung", "Movement"},
    {"Knack", "Snap"},
    {"Quietschen", "Squeal"},
    {"Resonanz", "Resonance"},
    {"Tempo", "Tempo"},  // an English word as well: what an English speaker types stays
    {"Abstand", "Interval"},
    {"Anstieg", "Attack", "Rise"},
    // Knobs of the stab and FX recipes of the dice.
    {"Akzent", "Accent"},
    {"Akzent-Filter", "Accent cutoff"},
    {"Akzent-Muster", "Accent pattern"},
    {"Bogen", "Arc"},
    {"Dauer", "Duration"},
    {"FM-Tempo", "FM rate"},
    {"Hub", "Range"},
    {"Oktav-Anteil", "Octave blend"},
    {"Puls-Tempo", "Pulse rate"},
    {"Ring-Tempo", "Ring rate"},
    {"Stufen", "Steps"},
    {"Wackeltempo", "Wobble rate"},
    // Envelopes and levels.
    {"Abklingen", "Decay"},
    {"Abfall", "Decay"},
    {"Loslassen", "Release"},
    {"Einschwingen", "Attack"},
    {"Haltezeit", "Hold"},
    {"Aufblenden", "Fade in"},
    {"Ausschwingen", "Ring out"},
    {"Nachklang", "Ring time"},
    {"Sockel", "Floor"},
    {"Anschlag", "Strike"},
    {"Spitze", "Spike"},
    {"K\xC3\xBCrze", "Tightness"},
    {"Fell kurz", "Skin damp"},
    {"Rasseln kurz", "Rattle damp"},
    {"Zu kurz", "Closed damp"},
    {"Offen kurz", "Open damp"},
    {"D\xC3\xA4mpfer", "Damper"},
    {"Erholung", "Recovery"},
    {"Pump-Tiefe", "Pump depth"},
    {"Tremolo", "Tremolo"},
    // Pitch.
    {"Stimmung", "Tune"},
    {"Verstimmung", "Detune"},
    {"Vibrato", "Vibrato"},
    {"Vib-Tempo", "Vib rate"},
    {"Anschub", "Push"},
    {"Anschub-Zeit", "Push time"},
    {"Anlauf", "Scoop"},
    {"Absacken", "Sag"},
    {"Tonabfall", "Pitch drop"},
    {"Tonsturz", "Pitch drop"},
    {"Sturztempo", "Drop speed"},
    {"Drop-Tiefe", "Drop depth"},
    {"Drop-Tempo", "Drop speed"},
    {"Fallh\xC3\xB6he", "Drop"},
    {"Fallzeit", "Fall time"},
    {"Falltempo", "Fall speed"},
    {"Steigtempo", "Rise speed"},
    // Tone.
    {"Oberton", "Overtone"},
    {"Obert\xC3\xB6ne", "Overtones"},
    {"Quint-Oberton", "Third harm."},
    {"Glanz", "Shine"},
    {"Glanz-Tempo", "Shine rate"},
    {"Glockigkeit", "Bell tone"},
    {"Schimmer", "Shimmer"},
    {"Schimmertempo", "Shimmer rate"},
    {"Biss", "Bite"},
    {"Sch\xC3\xA4rfe", "Sharpness"},
    {"Metall", "Metal"},
    {"Holz-Metall", "Wood-Metal"},
    {"Steifheit", "Stiffness"},
    {"Verh\xC3\xA4ltnis", "Ratio"},
    {"FM-St\xC3\xA4rke", "FM amount"},
    {"FM-Abfall", "FM decay"},
    {"S\xC3\xA4geanteil", "Saw mix"},
    {"Rechteck", "Square"},
    {"Pulsbreite", "Pulse width"},
    {"Schweb-Tiefe", "PWM depth"},
    {"Schweb-Tempo", "PWM rate"},
    {"Klick", "Click"},
    {"Zupfen", "Pluck"},
    {"Zupfstelle", "Pluck point"},
    {"Zugriegel", "Drawbars"},
    {"Anschlagton", "Percussion"},
    {"St\xC3\xA4" "bchen", "Tine"},
    {"Tonabnehmer", "Pickup"},
    {"Atem", "Breath"},
    {"Formant 1", "Formant 1"},
    {"Formant 2", "Formant 2"},
    {"Drive", "Drive"},
    {"R\xC3\xB6hre", "Tube"},
    {"S\xC3\xA4ttigung", "Saturation"},
    {"Faltung", "Folds"},
    {"Faltdauer", "Fold time"},
    {"Knurren", "Growl"},
    {"Rauigkeit", "Grit"},
    {"Kratzen", "Scratch"},
    // Drums and noise.
    {"Fell", "Skin"},
    {"Fellton", "Skin tune"},
    {"Fellsturz", "Skin drop"},
    {"Teppich", "Rattle"},
    {"Schl\xC3\xA4gel", "Mallet"},
    {"Knallabstand", "Clap spacing"},
    {"Rauschanteil", "Noise mix"},
    {"Wind", "Wind"},
    {"Wetter", "Weather"},
    {"Wucht", "Impact"},
    {"H\xC3\xBCpfen", "Bounce"},
    {"Sprungzeit", "Bounce time"},
    // Filter.
    {"Filter", "Filter"},
    {"Grundfilter", "Base cutoff"},
    {"Filterschlag", "Filter hit"},
    {"Schlagtempo", "Env speed"},
    {"Filterhub", "Env depth"},
    {"Filterzeit", "Env time"},
    {"Filterwelle", "Sweep"},
    {"Wellentempo", "Sweep rate"},
    {"Filterweg", "Filter depth"},
    {"Filteranstieg", "Filter rise"},
    {"Zu", "Closed"},
    {"Auf", "Open"},
    {"Zufallen", "Closing"},
    {"Schnitt Hz", "Cutoff Hz"},
    {"Grenze Hz", "Cutoff Hz"},
    {"Mittenfrequenz", "Center freq"},
    // Rhythm, sequence and motion.
    {"Schl\xC3\xA4ge", "Hits"},
    {"Schl\xC3\xA4ge/s", "Beats/s"},
    {"Drehung", "Rotation"},
    {"Dichte", "Density"},
    {"Muster", "Pattern"},
    {"Akzentmuster", "Accent pattern"},
    {"Figur", "Pattern"},
    {"Zahl", "Number"},
    {"Zerhacken", "Chop"},
    {"Torl\xC3\xA4nge", "Gate length"},
    {"Notenl\xC3\xA4nge", "Note length"},
    {"Noten/Beat", "Notes/beat"},
    {"L\xC3\xA4nge Beats", "Beats"},
    {"Tonumfang", "Range"},
    {"H\xC3\xB6he", "Climb"},
    {"Sprung", "Jump"},
    {"Sprungweite", "Jump size"},
    {"Spr\xC3\xBCnge/s", "Jumps/s"},
    {"Akkordfarbe", "Chord color"},
    {"Weg", "Travel"},
    {"Weite", "Depth"},
    {"Strudel", "Swirl"},
    {"Chaostempo", "Chaos speed"},
    {"Maultempo", "Mouth speed"},
    {"Pulstiefe", "Pulse depth"},
    {"Breite", "Width"},
    {"Tempo m/s", "Speed m/s"},
    {"Tempo s/Okt", "s/octave"},
    {"Abstand m", "Distance m"},
    {"Vorbei bei s", "Passes at s"},
};

// The entry of a stored name, nullptr if the name is not in the list (then it is the person's own word).
inline const ParamName* findParamName(std::string_view stored) {
    for (const ParamName& n : kParamNames)
        if (stored == n.de) return &n;
    return nullptr;
}

// The word to show for a stored name. German shows what is stored. `macro`: the name belongs to a macro.
inline std::string shownParamName(std::string_view stored, Lang lang, bool macro) {
    if (lang == Lang::De) return std::string(stored);
    const auto english = [macro](const ParamName& n) { return std::string(macro && n.enMacro ? n.enMacro : n.en); };
    if (const ParamName* n = findParamName(stored)) return english(*n);
    // A second block of a kind gets a numbered name ("Glanz 2"): the word is translated, the number stays.
    const size_t digits = stored.find_last_not_of("0123456789");
    if (digits != std::string_view::npos && digits + 1 < stored.size() && stored[digits] == ' ')
        if (const ParamName* n = findParamName(stored.substr(0, digits))) return english(*n) + std::string(stored.substr(digits));
    return std::string(stored);
}

}  // namespace sqn
