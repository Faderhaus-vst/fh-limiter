// FH Limiter: Wörterbuch Englisch/Deutsch (Schlüssel, Englisch, Deutsch). Anleitung: FH Kit\I18N.md.
// Preset-Namen: Schlüssel = bisheriger deutscher Name (steht so in gespeicherten Projekten), nie ändern.
#include "PbI18n.h"

const pb::i18n::Table& pb::i18n::pluginStrings()
{
    static const Table table {
        // Parameter (Host und Editor)
        { "param.gain",      "Gain",      "Gain" },
        { "param.ceiling",   "Ceiling",   "Ceiling" },
        { "param.release",   "Release",   "Release" },
        { "param.lookahead", "Lookahead", "Lookahead" },

        // Anzeige
        { "tip.meters", "Input and output level with peak hold - click to reset the hold",
                        "Pegel am Ein- und Ausgang mit Spitzenwert - Klick setzt den Spitzenwert zurück" },
        // Anzeige (gemeinsame HistoryDisplay)
        { "label.legendIn", "In", "Ein" },
        { "label.legendOut", "Out", "Aus" },
        { "label.gainHistory", "Gain history", "Gain-Verlauf" },
        { "label.signal", "Signal", "Signal" },
        { "tip.history", "History: input after Gain (area), output (line), gain reduction (from the top). Drag the ceiling line.",
                         "Verlauf: Eingang nach Gain (Fläche), Ausgang (Linie), Absenkung (von oben) - Ceiling-Linie zum Ziehen" },

        // Preset-Kategorie (nicht im Kit)
        { "Spur", "Track", "Spur" },

        // Werks-Presets (Schlüssel = bisheriger deutscher Name)
        { "Master: nur Spitzen",   "Master: Peaks Only",    "Master: nur Spitzen" },
        { "Master laut",           "Loud Master",           "Master laut" },
        { "Master sehr laut",      "Very Loud Master",      "Master sehr laut" },
        { "Drumbus abfangen",      "Catch Drum Bus",        "Drumbus abfangen" },
        { "Bus dichter",           "Denser Bus",            "Bus dichter" },
        { "Gesang Spitzenbremse",  "Vocal Peak Tamer",      "Gesang Spitzenbremse" },
        { "Bass deckeln",          "Cap the Bass",          "Bass deckeln" },
        { "Snare kurz abfangen",   "Catch Snare Peaks",     "Snare kurz abfangen" },
        { "Schnell und hart",      "Fast and Hard",         "Schnell und hart" },
        { "Pumpen",                "Pumping",               "Pumpen" },
    };
    return table;
}
