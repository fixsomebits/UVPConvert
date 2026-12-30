// SPDX-License-Identifier: GPL-3.0-or-later
// FixSomeBits UVPConvert - user interface texts (German / English)
// Copyright (c) 2026 Markus Debus

#include "gui_strings.h"

namespace fsb {
namespace {

struct Pair {
    const wchar_t* de;
    const wchar_t* en;
};

const Pair kTexts[] = {
    {L"Dateien", L"Files"},
    {L"Dateien hinzufügen…", L"Add files…"},
    {L"Ordner hinzufügen…", L"Add folder…"},
    {L"Entfernen", L"Remove"},
    {L"Liste leeren", L"Clear list"},
    {L"Datei", L"File"},
    {L"Richtung", L"Direction"},
    {L"Dauer", L"Length"},
    {L"Pegel (Spitze / RMS)", L"Level (peak / RMS)"},
    {L"Ziel / Status", L"Target / status"},
    {L"Vorschau", L"Preview"},
    {L"Original anhören", L"Play original"},
    {L"Ergebnis anhören", L"Play result"},
    {L"Stopp", L"Stop"},
    {L"Original", L"Original"},
    {L"Ergebnis – so wird es klingen", L"Result – as it will sound"},
    {L"Dateien hierher ziehen oder „Dateien hinzufügen…“ wählen",
     L"Drop files here or choose “Add files…”"},
    {L"Klang", L"Sound"},
    {L"Voreinstellung", L"Preset"},
    {L"Benutzerdefiniert", L"Custom"},
    {L"Sprache – lauter, gleichmäßiger", L"Voice – louder, more even"},
    {L"Sauber – weniger Rauschen", L"Clean – less hiss and noise"},
    {L"Alles zurücksetzen", L"Reset all"},
    {L"Normalisieren auf", L"Normalize to"},
    {L"Lautstärke", L"Volume"},
    {L"Kompressor ab", L"Compressor from"},
    {L"Verh.", L"ratio"},
    {L"Rauschsperre unter", L"Noise gate below"},
    {L"Stille kürzen unter", L"Trim silence below"},
    {L"Einblenden", L"Fade in"},
    {L"Ausblenden", L"Fade out"},
    {L"Filter und Equalizer", L"Filters and equalizer"},
    {L"Hochpass (Brummen)", L"High-pass (rumble)"},
    {L"Tiefpass (Rauschen)", L"Low-pass (hiss)"},
    {L"Bass", L"Bass"},
    {L"Höhen", L"Treble"},
    {L"bei", L"at"},
    {L"Equalizer-Bänder (Hz : dB [: Güte])", L"Equalizer bands (Hz : dB [: Q])"},
    {L"z. B. 2500:3:1,5; 800:-2", L"e.g. 2500:3:1.5; 800:-2"},
    {L"Ausgabe", L"Output"},
    {L"Zielordner", L"Output folder"},
    {L"Wie Quelldatei", L"Same as source file"},
    {L"Vorhandene Dateien überschreiben", L"Overwrite existing files"},
    {L"Abtastrate", L"Sample rate"},
    {L"wie Quelle", L"like source"},
    {L"Pausen einer uvp-Quelle als Stille", L"Pauses of uvp sources as silence"},
    {L"uvp-Dateiname", L"uvp file name"},
    {L"wie Quelle", L"like source"},
    {L"Pausen platzsparend unter", L"Store pauses compactly below"},
    {L"Umwandeln", L"Convert"},
    {L"Zielordner öffnen", L"Open folder"},
    {L"Info", L"About"},
    {L"uvp → WAV", L"uvp → WAV"},
    {L"WAV → uvp", L"WAV → uvp"},
    {L"Fehler", L"Error"},
    {L"Bereit", L"Ready"},
    {L"%d Datei(en) in der Liste", L"%d file(s) in the list"},
    {L"%d von %d Datei(en) umgewandelt", L"%d of %d file(s) converted"},
    {L"Fehler: %ls", L"Error: %ls"},
    {L"Übersprungen", L"Skipped"},
    {L"Wandle um: %ls", L"Converting: %ls"},
    {L"„%ls“ existiert bereits.\n\nÜberschreiben?", L"“%ls” already exists.\n\nOverwrite?"},
    {L"Der feste Dateiname „%ls“ ist nur möglich, wenn genau eine Datei nach uvp umgewandelt wird.\n\n"
     L"Bitte beim uvp-Dateinamen „wie Quelle“ wählen oder nur eine Datei umwandeln.",
     L"The fixed file name “%ls” only works when exactly one file is converted to uvp.\n\n"
     L"Please choose “like source” as uvp file name or convert only one file."},
    {L"Ungültiger Wert bei „%ls“.", L"Invalid value for “%ls”."},
    {L"Bitte zuerst Dateien hinzufügen.", L"Please add files first."},
    {L"übersteuert", L"clipped"},
    {L"länger als 60 s", L"longer than 60 s"},
    {L"Ansagen, WAV- und MP3-Dateien", L"Announcements, WAV and MP3 files"},
    {L"Alle Dateien", L"All files"},
    {L"Ordner mit Ansagen wählen", L"Choose a folder with announcements"},
    {L"Original: %.1f s · Spitze %.1f dBFS · RMS %.1f dBFS",
     L"Original: %.1f s · peak %.1f dBFS · RMS %.1f dBFS"},
    {L"Ergebnis: %.1f s · Spitze %.1f dBFS · RMS %.1f dBFS",
     L"Result: %.1f s · peak %.1f dBFS · RMS %.1f dBFS"},
    {L"Tipp: uvp-Datei als uvp.<AB-Nr>.000 in den voicebox-Ordner des Routers kopieren und den Router neu starten.",
     L"Tip: copy the uvp file as uvp.<AB no>.000 into the voicebox folder of the router and restart the router."},
    {L"Wandelt Anrufbeantworter-Ansagen (uvp-Dateien, wie sie die FRITZ!Box verwendet) in WAV und MP3 um und zurück.\n\n"
     L"Lizenz: GNU GPL v3 oder neuer (siehe LICENSE und NOTICE)\n\n"
     L"Projektseite: <a href=\"https://github.com/fixsomebits/UVPConvert\">github.com/fixsomebits/UVPConvert</a>\n"
     L"Website: <a href=\"https://www.fixsomebits.net\">www.fixsomebits.net</a>\n"
     L"Kontakt: <a href=\"mailto:info@fixsomebits.net\">info@fixsomebits.net</a>\n\n"
     L"Enthält Speex (BSD-Lizenz), minimp3 (CC0) und LAME (LGPL) – siehe NOTICE.\n\n"
     L"FRITZ!Box ist eine Marke des jeweiligen Inhabers. Dieses Projekt steht in keiner Verbindung zum Hersteller.",
     L"Converts answering machine announcements (uvp files, as used by the FRITZ!Box) to WAV and MP3 and back.\n\n"
     L"License: GNU GPL v3 or later (see LICENSE and NOTICE)\n\n"
     L"Project page: <a href=\"https://github.com/fixsomebits/UVPConvert\">github.com/fixsomebits/UVPConvert</a>\n"
     L"Website: <a href=\"https://www.fixsomebits.net\">www.fixsomebits.net</a>\n"
     L"Contact: <a href=\"mailto:info@fixsomebits.net\">info@fixsomebits.net</a>\n\n"
     L"Includes Speex (BSD license), minimp3 (CC0) and LAME (LGPL) – see NOTICE.\n\n"
     L"FRITZ!Box is a trademark of its respective owner. This project is not affiliated with the manufacturer."},
    {L"Anrufbeantworter-Ansagen (uvp, WAV, MP3) umwandeln, anhören und verbessern",
     L"Convert, preview and improve answering machine announcements (uvp, WAV, MP3)"},
    {L"Zielformat", L"Target format"},
    {L"Automatisch (je nach Quelle)", L"Automatic (by source)"},
    {L"uvp (für den Router)", L"uvp (for the router)"},
    {L"WAV", L"WAV"},
    {L"MP3", L"MP3"},
    {L"MP3-Bitrate", L"MP3 bit rate"},
    {L"Sprache", L"Language"},
    {L"Automatisch", L"Automatic"},
    {L"Ausgabe wäre eine andere Datei der Liste – bitte anderen Ausgabeordner wählen", L"the output would be another file of the list – choose another output folder"},
};

static_assert(sizeof(kTexts) / sizeof(kTexts[0]) == S_COUNT, "one text pair per Str value");

bool g_german = true;

} // namespace

const wchar_t* T(Str id) { return g_german ? kTexts[id].de : kTexts[id].en; }
void SelectLanguage(bool german) { g_german = german; }
bool IsGerman() { return g_german; }

} // namespace fsb
