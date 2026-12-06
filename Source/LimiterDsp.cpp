#include "LimiterDsp.h"

using namespace juce;

void LimiterDsp::prepare (double sr, int, int)
{
    sampleRate = sr;
    maxL = jmax (1, (int) std::ceil (maxLookaheadMs * 0.001 * sr)) + 1;

    for (auto& d : delay)
        d.assign ((size_t) maxL, 0.0f);
    dequeValue.assign ((size_t) maxL + 1, 1.0f);
    dequeIndex.assign ((size_t) maxL + 1, 0);
    boxRing.assign ((size_t) maxL, 1.0f);

    inputGain.reset (sr, 0.02);
    ceiling.reset (sr, 0.02);
    applyLookahead (L);
    first = true;
}

void LimiterDsp::reset()
{
    applyLookahead (L);
    first = true;
}

void LimiterDsp::applyLookahead (int newL) noexcept
{
    L = jlimit (1, maxL, newL);
    for (auto& d : delay)
        std::fill (d.begin(), d.end(), 0.0f);
    delayPos = 0;
    dequeHead = dequeSize = 0;
    sampleIndex = 0;
    std::fill (boxRing.begin(), boxRing.end(), 1.0f);
    boxPos = 0;
    boxSum = (double) L;
    env = 1.0f;
}

void LimiterDsp::process (AudioBuffer<float>& buffer, const Settings& s)
{
    const int numChannels = jmin (2, buffer.getNumChannels());
    const int n = buffer.getNumSamples();
    if (numChannels <= 0 || n <= 0 || boxRing.empty())
        return;

    if (const int wanted = lookaheadFor (s.lookaheadMs); wanted != L)
        applyLookahead (wanted);

    const float gIn = Decibels::decibelsToGain (s.gainDb);
    const float ceil = Decibels::decibelsToGain (jmin (0.0f, s.ceilingDb));
    if (first)
    {
        inputGain.setCurrentAndTargetValue (gIn);
        ceiling.setCurrentAndTargetValue (ceil);
        first = false;
    }
    inputGain.setTargetValue (gIn);
    ceiling.setTargetValue (ceil);

    const auto releaseCoef = (float) std::exp (-1.0 / (jmax (1.0f, s.releaseMs) * 0.001 * sampleRate));
    const int capacity = maxL + 1;
    const int delaySamples = L - 1;
    float inMax = 0.0f, outMax = 0.0f, minGain = 1.0f;

    for (int i = 0; i < n; ++i)
    {
        const float gi = inputGain.getNextValue();
        // Ceiling, die beim Ausgang dieses Samples gilt (die Änderung ist auf 20 ms geglättet - kleiner Fehler
        // höchstens während des Drehens; die harte Grenze unten benutzt denselben Wert)
        const float c = ceiling.getNextValue();

        float peak = 0.0f;
        float in[2] = { 0.0f, 0.0f };
        for (int ch = 0; ch < numChannels; ++ch)
        {
            in[ch] = buffer.getSample (ch, i) * gi;
            peak = jmax (peak, std::abs (in[ch]));
        }
        inMax = jmax (inMax, peak);
        const float req = peak > c ? c / peak : 1.0f;

        // gleitendes Minimum über L Werte
        while (dequeSize > 0 && dequeValue[(size_t) ((dequeHead + dequeSize - 1) % capacity)] >= req)
            --dequeSize;
        {
            const int slot = (dequeHead + dequeSize) % capacity;
            dequeValue[(size_t) slot] = req;
            dequeIndex[(size_t) slot] = sampleIndex;
            ++dequeSize;
        }
        while (dequeIndex[(size_t) dequeHead] <= sampleIndex - L)
        {
            dequeHead = (dequeHead + 1) % capacity;
            --dequeSize;
        }
        const float h = dequeValue[(size_t) dequeHead];

        env = h < env ? h : h + releaseCoef * (env - h);

        boxSum += (double) env - (double) boxRing[(size_t) boxPos];
        boxRing[(size_t) boxPos] = env;
        boxPos = (boxPos + 1) % L;
        const float g = jmin (1.0f, (float) (boxSum / (double) L));
        minGain = jmin (minGain, g);

        float o = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            float delayed = in[ch];
            if (delaySamples > 0)
            {
                auto& d = delay[(size_t) ch];
                d[(size_t) delayPos] = in[ch];
                delayed = d[(size_t) ((delayPos - delaySamples + maxL) % maxL)];
            }
            const float raw = delayed * g;
            if (std::abs (raw) > c * 1.0001f)
                ++safetyClamps;
            const float y = jlimit (-c, c, raw);
            buffer.setSample (ch, i, y);
            o = jmax (o, std::abs (y));
        }
        outMax = jmax (outMax, o);

        delayPos = (delayPos + 1) % maxL;
        ++sampleIndex;

        if ((sampleIndex & 0xffff) == 0)   // Rundungsdrift der laufenden Summe bereinigen
        {
            double exact = 0.0;
            for (int k = 0; k < L; ++k)
                exact += boxRing[(size_t) k];
            boxSum = exact;
        }
        lastGain = g;
    }

    dyn::Meter::raise (meter.input, inMax);
    dyn::Meter::raise (meter.output, outMax);
    dyn::Meter::raise (meter.reduction, -Decibels::gainToDecibels (minGain, -100.0f));
}
