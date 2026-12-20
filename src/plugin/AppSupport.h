// What the standalone app adds to the processor (docs/SPEC-oberflaeche-v1.0.md section 10): its own tempo and transport, the recording,
// MIDI messages from the on-screen keyboard and the computer keyboard, and MIDI learn. Off in a plug-in (the host owns all of that);
// the app (or a test) turns it on with SqnProcessor::setAppMode. Threads: the message thread starts and stops things and posts MIDI, the
// audio thread reads the queues and the transport once per block. No lock, no allocation on the audio thread.
#pragma once
#include <juce_audio_devices/juce_audio_devices.h>

#include <array>
#include <atomic>
#include <functional>

#include "AppTransport.h"
#include "MidiLearnMap.h"
#include "Recorder.h"

class AppSupport
{
public:
    bool enabled() const { return enabled_.load (std::memory_order_relaxed); }
    void setEnabled (bool on) { enabled_.store (on, std::memory_order_relaxed); }

    sqn::app::AppTransport transport;
    sqn::app::Recorder recorder;
    sqn::app::MidiLearn learn;  // message thread only

    // The app's audio device manager (not owned); null in a plug-in and when a test has none.
    juce::AudioDeviceManager* deviceManager = nullptr;
    // The beat the engine will render next (published by the audio thread, shown by the app bar).
    std::atomic<double> beat { 0.0 };
    std::atomic<double> sampleRate { 0.0 };
    std::atomic<bool> midiSeen { false };  // a MIDI device sent something since the app bar last asked (the MIDI lamp)

    // ---- message thread -> audio thread: MIDI from the screen and the computer keyboard.
    // A short message (status + two data bytes). Never blocks; a full queue drops the message (it holds 512, far more than a person plays in one block).
    void postMidi (int status, int data1, int data2) noexcept
    {
        int s1, n1, s2, n2;
        uiFifo.prepareToWrite (1, s1, n1, s2, n2);
        if (n1 > 0)
        {
            uiQueue[static_cast<size_t> (s1)] = pack (status, data1, data2);
            uiFifo.finishedWrite (1);
        }
    }
    // Audio thread: calls f (status, data1, data2) for every posted message, oldest first.
    template <typename F> void drainUiMidi (F&& f) noexcept
    {
        int s1, n1, s2, n2;
        uiFifo.prepareToRead (uiFifo.getNumReady(), s1, n1, s2, n2);
        for (int i = 0; i < n1; ++i)
            call (f, uiQueue[static_cast<size_t> (s1 + i)]);
        for (int i = 0; i < n2; ++i)
            call (f, uiQueue[static_cast<size_t> (s2 + i)]);
        uiFifo.finishedRead (n1 + n2);
    }

    // ---- audio thread -> message thread: controller messages for MIDI learn.
    void pushController (int cc, int value) noexcept
    {
        int s1, n1, s2, n2;
        ccFifo.prepareToWrite (1, s1, n1, s2, n2);
        if (n1 > 0)
        {
            ccQueue[static_cast<size_t> (s1)] = pack (0, cc, value);
            ccFifo.finishedWrite (1);
        }
    }
    bool popController (int& cc, int& value)
    {
        int s1, n1, s2, n2;
        ccFifo.prepareToRead (1, s1, n1, s2, n2);
        if (n1 == 0)
            return false;
        const auto v = ccQueue[static_cast<size_t> (s1)];
        ccFifo.finishedRead (1);
        cc = static_cast<int> ((v >> 8) & 0xff);
        value = static_cast<int> (v & 0xff);
        return true;
    }

private:
    static uint32_t pack (int a, int b, int c) noexcept
    {
        return (static_cast<uint32_t> (a & 0xff) << 16) | (static_cast<uint32_t> (b & 0xff) << 8) | static_cast<uint32_t> (c & 0xff);
    }
    template <typename F> static void call (F& f, uint32_t v) noexcept { f (static_cast<int> ((v >> 16) & 0xff), static_cast<int> ((v >> 8) & 0xff), static_cast<int> (v & 0xff)); }

    std::atomic<bool> enabled_ { false };
    static constexpr int kQueue = 512;
    juce::AbstractFifo uiFifo { kQueue }, ccFifo { kQueue };
    std::array<uint32_t, kQueue> uiQueue {}, ccQueue {};
};
