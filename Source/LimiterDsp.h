#pragma once

#include "DynCore.h"
#include <array>

/**
    DSP von FH Limiter: Brickwall-Limiter mit kurzem Lookahead, Kanäle gekoppelt.

    Pro Sample (L = Lookahead in Samples + 1):
      1. req[n] = Verstärkung, damit die lauteste Kanal-Spitze (nach Gain) genau die Ceiling erreicht (<= 1)
      2. h[n]   = Minimum von req über die letzten L Samples
      3. env[n] = h[n], wenn tiefer (sofort), sonst mit Release zurück Richtung h[n]
      4. g[n]   = Mittelwert von env über die letzten L Samples (weicher Einsatz statt Sprung)
      5. y[n]   = x[n - (L-1)] * g[n]

    Nie über der Ceiling: Eine Spitze bei p braucht r. Für n in [p, p+L-1] liegt p im Fenster, also env <= r;
    der Mittelwert bei n = p+L-1 läuft genau über diese Samples, also g <= r - genau dann kommt die um L-1
    verzögerte Spitze raus. Eine harte Grenze am Ende fängt Rundungsfehler ab (Zähler zeigt, ob sie je mehr tat).

    Latenz = L - 1 Samples = Lookahead. Ändern des Lookahead setzt den Zustand zurück.
*/
class LimiterDsp
{
public:
    struct Settings
    {
        float gainDb = 0.0f;
        float ceilingDb = -1.0f;
        float releaseMs = 60.0f;
        float lookaheadMs = 1.5f;
    };

    static constexpr double maxLookaheadMs = 5.0;

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();
    void process (juce::AudioBuffer<float>&, const Settings&);

    /** Latenz in Samples für eine Lookahead-Zeit (so wie process() sie anwendet). */
    int latencyFor (double lookaheadMs) const noexcept { return lookaheadFor (lookaheadMs) - 1; }
    int getLatencySamples() const noexcept             { return L - 1; }

    int getSafetyClampCount() const noexcept { return safetyClamps; }
    float getGain() const noexcept           { return lastGain; }   // für Tests
    dyn::Meter meter;

private:
    int lookaheadFor (double ms) const noexcept { return juce::jlimit (1, maxL, (int) std::lround (ms * 0.001 * sampleRate) + 1); }
    void applyLookahead (int newL) noexcept;

    double sampleRate = 44100.0;
    int maxL = 1, L = 1;
    bool first = true;

    std::array<std::vector<float>, 2> delay;
    int delayPos = 0;

    std::vector<float> dequeValue;
    std::vector<juce::int64> dequeIndex;
    int dequeHead = 0, dequeSize = 0;
    juce::int64 sampleIndex = 0;

    std::vector<float> boxRing;
    int boxPos = 0;
    double boxSum = 1.0;

    float env = 1.0f, lastGain = 1.0f;
    int safetyClamps = 0;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> inputGain { 1.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> ceiling { 1.0f };
};
