#include "PbPlugin.h"
#include "PbLayout.h"
#include "LimiterDsp.h"
#include "DynDemo.h"

using namespace juce;

/** FH Limiter: Gain, Ceiling, Release, Lookahead (= Latenz, wird dem Host gemeldet). */
class LimiterProcessor : public pb::Processor
{
public:
    LimiterProcessor() : pb::Processor (createLayout()) {}

    static pb::Layout createLayout()
    {
        pb::Layout layout;
        layout.add (pb::dbParam ("gain", "param.gain", 0.0f, 24.0f, 0.0f));
        layout.add (pb::dbParam ("ceiling", "param.ceiling", -12.0f, 0.0f, -1.0f));
        layout.add (pb::msParam ("release", "param.release", 1.0f, 1000.0f, 60.0f));
        layout.add (pb::msParam ("lookahead", "param.lookahead", 0.1f, 5.0f, 1.5f));
        return layout;
    }

    Colour getPluginColour() const override { return Colour (0xffff3d5a); }   // Schema §4: Limiter

    // Werks-Presets: je Kategorie von sanft bis extrem. Nur Abweichungen vom Standard
    // (Gain 0, Ceiling -1, Release 60, Lookahead 1,5 ms).
    std::vector<pb::Preset> getFactoryPresets() const override
    {
        return {
            { "Master", "Master: nur Spitzen",    { { "gain", 1 },  { "ceiling", -1 },   { "release", 200 }, { "lookahead", 3 } } },
            { "Master", "Master laut",                { { "gain", 4 },  { "ceiling", -1 },   { "release", 120 }, { "lookahead", 3 } } },
            { "Master", "Master sehr laut",           { { "gain", 8 },  { "ceiling", -0.5f }, { "release", 60 }, { "lookahead", 2 } } },

            { "Bus", "Drumbus abfangen",              { { "gain", 2 },  { "ceiling", -3 },   { "release", 40 },  { "lookahead", 1 } } },
            { "Bus", "Bus dichter",                   { { "gain", 5 },  { "ceiling", -3 },   { "release", 80 },  { "lookahead", 1.5f } } },

            { "Spur", "Gesang Spitzenbremse",         { { "gain", 2 },  { "ceiling", -6 },   { "release", 100 }, { "lookahead", 2 } } },
            { "Spur", "Bass deckeln",                 { { "gain", 3 },  { "ceiling", -6 },   { "release", 150 }, { "lookahead", 4 } } },
            { "Spur", "Snare kurz abfangen",          { { "gain", 4 },  { "ceiling", -4 },   { "release", 10 },  { "lookahead", 0.5f } } },

            { "Kreativ", "Schnell und hart",          { { "gain", 12 }, { "ceiling", -2 },   { "release", 3 },   { "lookahead", 0.1f } } },
            { "Kreativ", "Pumpen",                    { { "gain", 18 }, { "ceiling", -6 },   { "release", 400 }, { "lookahead", 5 } } },
        };
    }

    StringArray getEditorParameters() const override { return { "gain", "ceiling", "release", "lookahead" }; }

    // 7a: Gain ist ein Pegel (Fader), Ceiling in Schwellen-Form
    pb::ControlStyle getControlStyle (const String& id) const override
    {
        pb::ControlStyle s;
        if (id == "gain")    s.widget = pb::Widget::fader;
        if (id == "ceiling") s.function = pb::Function::thresh;
        return s;
    }

    std::unique_ptr<Component> createDisplay() override;

    std::unique_ptr<pb::HistoryDisplay> createHistory()
    {
        auto d = std::make_unique<pb::HistoryDisplay> ([this] { return dyn::takeFrame (dsp.meter); });
        d->gainRangeDb = 60.0f;   // GR-Meter auf der Pegelskala (Alu v2)
        d->lines.push_back ({ "param.ceiling", [this] { return param ("ceiling"); },
                              [this] (float db) { dyn::setParameter (params, "ceiling", jmax (-12.0f, db)); } });
        pb::setTooltipKey (*d, "tip.history");

        if (dyn::demoRequested())
        {
            auto demo = std::make_unique<LimiterDsp>();
            demo->prepare (48000.0, 1600, 2);
            const auto s = settings();
            d->fill (dyn::demoFrames ([&] (AudioBuffer<float>& b) { demo->process (b, s); },
                                      [&] { return dyn::takeFrame (demo->meter); }));
        }
        return d;
    }

    void prepareDsp (double newSampleRate, int maxBlockSize, int numChannels) override
    {
        dsp.prepare (newSampleRate, maxBlockSize, numChannels);
        setDspLatency (dsp.latencyFor (param ("lookahead")));
    }

    void resetDsp() override { dsp.reset(); }

    void processDsp (AudioBuffer<float>& buffer) override
    {
        dsp.process (buffer, settings());
        setDspLatency (dsp.getLatencySamples());
    }

private:
    LimiterDsp::Settings settings() const
    {
        LimiterDsp::Settings s;
        s.gainDb = param ("gain");
        s.ceilingDb = param ("ceiling");
        s.releaseMs = param ("release");
        s.lookaheadMs = param ("lookahead");
        return s;
    }

    LimiterDsp dsp;
};

/** Anzeige: durchsichtige Gruppe aus zwei Mulden - links das Kit-Meter-Panel IN/OUT (pb::MeterPanel, LED-Peak mit
    Peak-Hold, §6.11, 96 px), rechts der Verlauf mit GR-Meter. Die Pegel kommen aus den Frames des Verlaufs. */
class LimiterDisplay : public Component
{
public:
    explicit LimiterDisplay (LimiterProcessor& p)
        : history (p.createHistory()),
          meters ({ { "IN",  [this] { return history->recent (0).inDb; } },
                    { "OUT", [this] { return history->recent (0).outDb; } } }, -48.0f, 12.0f)
    {
        setInterceptsMouseClicks (false, true);
        pb::setTooltipKey (meters, "tip.meters");
        if (dyn::demoRequested())
        {
            // Editor-Bild: Pegel und Hold aus den letzten 1,5 s des vorbelegten Verlaufs (k = 0 ist der älteste Wert)
            constexpr int n = pb::HistoryDisplay::holdFrames;
            meters.setLevelsFromHistory ([this, n] (int k, size_t ch)
            {
                const auto& f = history->recent (n - 1 - k);
                return ch == 0 ? f.inDb : f.outDb;
            }, n);
        }
        addAndMakeVisible (meters);
        addAndMakeVisible (*history);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        meters.setBounds (r.removeFromLeft (96));
        r.removeFromLeft (12);
        history->setBounds (r);
    }

private:
    std::unique_ptr<pb::HistoryDisplay> history;
    pb::MeterPanel meters;
};

std::unique_ptr<Component> LimiterProcessor::createDisplay() { return std::make_unique<LimiterDisplay> (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LimiterProcessor(); }
