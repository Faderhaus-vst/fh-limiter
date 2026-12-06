// Messprogramm für FH Limiter - läuft im Release-CI, Release nur wenn alles grün ist.
#include "LimiterDsp.h"
#include "PbTest.h"
#include <memory>

using namespace pbtest;

namespace
{
    std::unique_ptr<LimiterDsp> make (double sr)
    {
        auto d = std::make_unique<LimiterDsp>();
        d->prepare (sr, 512, 2);
        return d;
    }

    /** In Blöcken verarbeiten (wie im Host), Blockgröße wechselnd. */
    void processInBlocks (LimiterDsp& d, Buffer& x, const LimiterDsp::Settings& s)
    {
        const int sizes[] = { 512, 37, 1024, 256, 1 };
        int start = 0, k = 0;
        while (start < x.getNumSamples())
        {
            const int len = juce::jmin (sizes[k++ % 5], x.getNumSamples() - start);
            juce::AudioBuffer<float> view (x.getArrayOfWritePointers(), x.getNumChannels(), start, len);
            d.process (view, s);
            start += len;
        }
    }
}

int main()
{
    Report r ("FH Limiter");

    // Ceiling hält: lautes Rauschen + Gain, verschiedene Raten, Ceilings und Lookaheads
    {
        float worstOver = -100.0f;
        int clamps = 0, cases = 0;
        for (double sr : { 44100.0, 48000.0, 96000.0 })
            for (float ceilingDb : { -0.1f, -1.0f, -6.0f })
                for (float lookMs : { 0.1f, 1.5f, 5.0f })
                {
                    auto d = make (sr);
                    LimiterDsp::Settings s;
                    s.gainDb = 18.0f;
                    s.ceilingDb = ceilingDb;
                    s.lookaheadMs = lookMs;
                    s.releaseMs = 20.0f;
                    auto x = noise (1.0, sr, 1.0f, 2, (int) sr + cases);
                    processInBlocks (*d, x, s);
                    worstOver = juce::jmax (worstOver, peakDb (x) - ceilingDb);
                    clamps += d->getSafetyClampCount();
                    ++cases;
                }
        r.check (worstOver <= 0.001f, "Ceiling hält (" + juce::String (cases) + " Fälle, Rauschen +18 dB): höchstens "
                                          + fmt (worstOver, 4) + " dB über der Ceiling");
        r.check (clamps == 0, "harte Sicherheitsgrenze musste nie eingreifen (" + juce::String (clamps) + "x)");
    }

    constexpr double sr = 48000.0;

    // Latenz = Lookahead, gemeldet und gemessen
    for (float lookMs : { 0.1f, 1.5f, 5.0f })
    {
        auto d = make (sr);
        LimiterDsp::Settings s;
        s.lookaheadMs = lookMs;
        auto x = impulse (2048, 100);
        x.applyGain (0.1f);
        d->process (x, s);
        const int expected = (int) std::lround (lookMs * 0.001 * sr);
        const int got = indexOfPeak (x) - 100;
        r.check (got == expected && d->getLatencySamples() == expected && d->latencyFor (lookMs) == expected
                     && near (x.getSample (0, 100 + expected), 0.1f, 1.0e-7f),
                 "Lookahead " + fmt (lookMs, 1) + " ms: Latenz " + juce::String (got) + " Samples gemessen = gemeldet ("
                     + juce::String (expected) + ")");
    }

    // unter der Ceiling: bitgenau (nur verzögert)
    {
        auto d = make (sr);
        LimiterDsp::Settings s;
        auto x = sine (440.0, 0.5, sr, 0.5f);
        const auto original = x;
        d->process (x, s);
        const int lat = d->getLatencySamples();
        float diff = 0.0f;
        for (int i = lat; i < x.getNumSamples(); ++i)
            diff = juce::jmax (diff, std::abs (x.getSample (0, i) - original.getSample (0, i - lat)));
        r.check (diff == 0.0f, "unter der Ceiling: bitgenau (um die Latenz verschoben)");
    }

    // Gain +6 dB
    {
        auto d = make (sr);
        LimiterDsp::Settings s;
        s.gainDb = 6.0f;
        auto x = sine (1000.0, 1.0, sr, 0.1f);
        d->process (x, s);
        const float got = peakDb (x, 24000, 12000);
        r.check (near (got, -20.0f + 6.0f, 0.05f), "Gain +6 dB: " + fmt (got) + " dB (soll -14,0)");
    }

    // Lauter Sinus: auf die Ceiling gedrückt
    {
        auto d = make (sr);
        LimiterDsp::Settings s;
        s.gainDb = 12.0f;
        s.ceilingDb = -3.0f;
        auto x = sine (1000.0, 1.0, sr, 0.5f);
        d->process (x, s);
        const float got = peakDb (x, 24000, 12000);
        r.check (near (got, -3.0f, 0.05f), "Sinus +6 dBFS nach Gain, Ceiling -3: Spitze " + fmt (got) + " dB");
    }

    // Release 100 ms: Verstärkung erholt sich zu 63 % nach der Release-Zeit
    {
        auto d = make (sr);
        LimiterDsp::Settings s;
        s.lookaheadMs = 0.1f;
        s.releaseMs = 100.0f;
        s.ceilingDb = -12.0f;
        const int hop = 4;
        auto x = sine (1000.0, 2.0, sr, 0.0f);
        for (int i = 0; i < x.getNumSamples(); ++i)
            for (int ch = 0; ch < 2; ++ch)
                x.setSample (ch, i, (i < (int) sr ? 1.0f : 0.01f) * (float) std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / sr));
        std::vector<float> g;
        juce::AudioBuffer<float> block (2, hop);
        for (int start = 0; start + hop <= x.getNumSamples(); start += hop)
        {
            for (int ch = 0; ch < 2; ++ch)
                block.copyFrom (ch, 0, x, ch, start, hop);
            d->process (block, s);
            g.push_back (d->getGain());
        }
        const int off = (int) sr / hop;
        const float low = g[(size_t) off - 1];
        const float target = low + 0.632f * (1.0f - low);
        int k = off;
        while (k < (int) g.size() && g[(size_t) k] < target)
            ++k;
        const double ms = (k - off) * hop * 1000.0 / sr;
        r.check (near (low, juce::Decibels::decibelsToGain (-12.0f), 0.002f), "Absenkung 12 dB bei 0 dBFS, Ceiling -12");
        r.check (std::abs (ms - 100.0) < 1.0, "Release 100 ms gemessen " + fmt ((float) ms, 1) + " ms (63 % zurück)");
    }

    // Lookahead ändern während des Laufs: Ceiling hält weiter, Latenz folgt
    {
        auto d = make (sr);
        LimiterDsp::Settings s;
        s.gainDb = 12.0f;
        auto x = noise (1.0, sr, 1.0f);
        juce::AudioBuffer<float> a (x.getArrayOfWritePointers(), 2, 0, 24000), b (x.getArrayOfWritePointers(), 2, 24000, 24000);
        d->process (a, s);
        s.lookaheadMs = 4.0f;
        d->process (b, s);
        r.check (peakDb (x) <= -1.0f + 0.001f && d->getLatencySamples() == 192, "Lookahead 1,5 -> 4 ms im Lauf: Ceiling hält, Latenz 192 Samples");
    }

    // Mono, keine ungültigen Werte, Stille bleibt still
    {
        auto d = make (sr);
        LimiterDsp::Settings s;
        s.gainDb = 24.0f;
        auto m = noise (1.0, sr, 1.0f, 1);
        d->process (m, s);
        r.check (allFinite (m) && peakDb (m) <= -1.0f + 0.001f, "Mono: Ceiling hält");

        auto x = noise (1.0, sr, 1.0f);
        s.releaseMs = 1.0f;
        d->process (x, s);
        r.check (allFinite (x), "Gain +24 dB, Release 1 ms: keine ungültigen Werte");
        auto q = silence (1.0, sr);
        d->process (q, s);
        r.check (peak (q, d->getLatencySamples()) == 0.0f, "Stille bleibt still");
    }

    return r.finish();
}
