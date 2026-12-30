// SPDX-License-Identifier: GPL-3.0-or-later
// FixSomeBits UVPConvert - graphical user interface (Win32)
// Copyright (c) 2026 Markus Debus

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601 // task dialog declarations
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <mmsystem.h>
#include <uxtheme.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "app.h"
#include "converter.h"
#include "gui_strings.h"
#include "version.h"

namespace fs = std::filesystem;
using namespace fsb;

namespace {

// ---------------------------------------------------------------------------
// Control IDs
// ---------------------------------------------------------------------------
enum : int {
    IDC_FIRST = 100,
    IDC_GRP_FILES, IDC_LIST, IDC_ADD, IDC_ADDDIR, IDC_REMOVE, IDC_CLEAR,
    IDC_GRP_PREVIEW, IDC_WAVE, IDC_PLAYORIG, IDC_PLAYRES, IDC_STOP, IDC_INFO_ORIG, IDC_INFO_RES,
    IDC_GRP_SOUND, IDC_LBL_PRESET, IDC_PRESET,
    IDC_NORMALIZE, IDC_NORMALIZE_V, IDC_LBL_NORM_U,
    IDC_LBL_GAIN, IDC_GAIN, IDC_LBL_GAIN_U,
    IDC_COMPRESS, IDC_COMP_THR, IDC_LBL_COMP_U, IDC_LBL_RATIO, IDC_COMP_RATIO, IDC_LBL_RATIO_U,
    IDC_GATE, IDC_GATE_V, IDC_LBL_GATE_U,
    IDC_TRIM, IDC_TRIM_V, IDC_LBL_TRIM_U,
    IDC_LBL_FADEIN, IDC_FADEIN, IDC_LBL_FADEIN_U, IDC_LBL_FADEOUT, IDC_FADEOUT, IDC_LBL_FADEOUT_U,
    IDC_GRP_FILTER,
    IDC_HP, IDC_HP_V, IDC_LBL_HP_U,
    IDC_LP, IDC_LP_V, IDC_LBL_LP_U,
    IDC_LBL_BASS, IDC_BASS, IDC_LBL_BASS_U, IDC_LBL_BASS_AT, IDC_BASS_F, IDC_LBL_BASS_F,
    IDC_LBL_TREBLE, IDC_TREBLE, IDC_LBL_TREBLE_U, IDC_LBL_TREBLE_AT, IDC_TREBLE_F, IDC_LBL_TREBLE_F,
    IDC_LBL_EQ, IDC_EQ, IDC_LBL_EQHINT,
    IDC_GRP_OUTPUT, IDC_LBL_TARGET, IDC_TARGET, IDC_LBL_OUTDIR, IDC_OUTDIR, IDC_BROWSE, IDC_OVERWRITE,
    IDC_LBL_RATE, IDC_RATE, IDC_LBL_BITRATE, IDC_BITRATE, IDC_SILENCE, IDC_LBL_NAME, IDC_NAME, IDC_DTX, IDC_DTX_V,
    IDC_LBL_DTX_U,
    IDC_ABOUT, IDC_PROGRESS, IDC_OPENDIR, IDC_CONVERT, IDC_STATUS,
    IDC_LANG,
};

enum : UINT_PTR { TIMER_PREVIEW = 1, TIMER_PLAY = 2 };

const int kRates[] = {8000, 11025, 16000, 22050, 32000, 44100, 48000}; // combo index 0 = like the source
const int kBitrates[] = {32, 48, 64, 96, 128, 160, 192, 256, 320};
const int kDefaultBitrate = 2; // 64 kbit/s

// Target combo: 0 = automatic, 1 = uvp, 2 = WAV, 3 = MP3
Target CurrentTargetFromIndex(int i) {
    switch (i) {
    case 1: return Target::Uvp;
    case 2: return Target::Wav;
    case 3: return Target::Mp3;
    default: return Target::Auto;
    }
}

// ---------------------------------------------------------------------------
// Application state
// ---------------------------------------------------------------------------
struct Item {
    fs::path path;
    SourceAudio src;
    bool ok = false;
    std::wstring error;
    // Result of the conversion; the text is made in StatusText(), so that it follows the language
    enum class St { None, Done, Skipped, Failed, Clash } st = St::None;
    std::wstring stDetail; // Done: file name, Failed: reason
    bool stClipped = false, stLong = false;
};

struct App {
    HINSTANCE inst = nullptr;
    HWND wnd = nullptr;
    HWND list = nullptr, wave = nullptr, status = nullptr, progress = nullptr;
    HFONT font = nullptr, fontSmall = nullptr, fontBold = nullptr, fontTitle = nullptr;
    HICON icon = nullptr;
    HBRUSH bgBrush = nullptr;
    int dpi = 96;
    std::vector<std::unique_ptr<Item>> items;
    int current = -1;            // item shown in the preview
    Rendered rendered;           // preview result for the current item
    bool renderedOk = false;
    std::wstring renderError;
    bool suppress = false;       // ignore change notifications while filling controls
    std::vector<uint8_t> playBuf;
    int playing = 0;             // 0 = none, 1 = original, 2 = result
    DWORD playStart = 0;
    double playSeconds = 0;
    fs::path lastOutDir;
    std::function<std::wstring()> statusText; // text of the status bar in the current language
    int langMode = 0;            // 0 = automatic (Windows display language), 1 = German, 2 = English
} g;

int S(int v) { return MulDiv(v, g.dpi, 96); }

HWND Ctl(int id) { return GetDlgItem(g.wnd, id); }

std::wstring Widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), &w[0], n);
    return w;
}

std::wstring Fmt(const wchar_t* fmt, ...) {
    wchar_t buf[1024];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(buf, 1023, fmt, ap);
    va_end(ap);
    buf[1023] = 0;
    return buf;
}

std::wstring GetText(int id) {
    HWND h = Ctl(id);
    const int n = GetWindowTextLengthW(h);
    std::wstring s(n, L'\0');
    if (n) GetWindowTextW(h, &s[0], n + 1);
    return s;
}

void SetText(int id, const std::wstring& s) { SetWindowTextW(Ctl(id), s.c_str()); }
bool Checked(int id) { return SendMessageW(Ctl(id), BM_GETCHECK, 0, 0) == BST_CHECKED; }
void SetCheck(int id, bool on) { SendMessageW(Ctl(id), BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0); }
int ComboSel(int id) { return int(SendMessageW(Ctl(id), CB_GETCURSEL, 0, 0)); }
void SetComboSel(int id, int i) { SendMessageW(Ctl(id), CB_SETCURSEL, i, 0); }

// Accepts both decimal comma and decimal point.
bool ParseNum(std::wstring s, double& v) {
    for (wchar_t& c : s) {
        if (c == L',') c = L'.';
        if (c == 0x2212) c = L'-'; // typographic minus
    }
    while (!s.empty() && iswspace(s.back())) s.pop_back();
    while (!s.empty() && iswspace(s.front())) s.erase(s.begin());
    if (s.empty()) return false;
    wchar_t* end = nullptr;
    v = wcstod(s.c_str(), &end);
    return end && *end == 0 && std::isfinite(v);
}

// ---------------------------------------------------------------------------
// Settings <-> controls
// ---------------------------------------------------------------------------
struct NumField {
    int id;
    Str label;
    double* target;
    bool active; // greyed out fields are not checked and keep the default value
};

// Reads all controls. 'badLabel' receives the label of the first invalid field.
bool ReadSettings(ConvertSettings& cs, std::wstring& badLabel) {
    cs = ConvertSettings();
    ProcessOptions& p = cs.proc;
    double hp = 100, lp = 3800, dtx = -50;
    const bool comp = Checked(IDC_COMPRESS);
    const Target tgt = CurrentTargetFromIndex(ComboSel(IDC_TARGET));
    const bool dtxOn = Checked(IDC_DTX) && (tgt == Target::Auto || tgt == Target::Uvp);
    const NumField fields[] = {
        {IDC_NORMALIZE_V, S_CHK_NORMALIZE, &p.normalizeDb, Checked(IDC_NORMALIZE)},
        {IDC_GAIN, S_LBL_GAIN, &p.gainDb, true},
        {IDC_COMP_THR, S_CHK_COMPRESS, &p.compThresholdDb, comp},
        {IDC_COMP_RATIO, S_LBL_RATIO, &p.compRatio, comp},
        {IDC_GATE_V, S_CHK_GATE, &p.gateThresholdDb, Checked(IDC_GATE)},
        {IDC_TRIM_V, S_CHK_TRIM, &p.trimThresholdDb, Checked(IDC_TRIM)},
        {IDC_FADEIN, S_LBL_FADEIN, &p.fadeInMs, true},
        {IDC_FADEOUT, S_LBL_FADEOUT, &p.fadeOutMs, true},
        {IDC_HP_V, S_CHK_HP, &hp, Checked(IDC_HP)},
        {IDC_LP_V, S_CHK_LP, &lp, Checked(IDC_LP)},
        {IDC_BASS, S_LBL_BASS, &p.bassDb, true},
        {IDC_BASS_F, S_LBL_BASS, &p.bassHz, true},
        {IDC_TREBLE, S_LBL_TREBLE, &p.trebleDb, true},
        {IDC_TREBLE_F, S_LBL_TREBLE, &p.trebleHz, true},
        {IDC_DTX_V, S_CHK_DTX, &dtx, dtxOn},
    };
    for (const NumField& f : fields) {
        if (!f.active) continue;
        double v;
        if (!ParseNum(GetText(f.id), v)) {
            badLabel = T(f.label);
            return false;
        }
        *f.target = v;
    }
    if (p.compRatio < 1 || p.bassHz <= 0 || p.trebleHz <= 0 || hp <= 0 || lp <= 0 || p.fadeInMs < 0 ||
        p.fadeOutMs < 0) {
        badLabel = p.compRatio < 1 ? T(S_LBL_RATIO) : T(S_GRP_FILTER);
        return false;
    }
    p.normalize = Checked(IDC_NORMALIZE);
    p.compress = Checked(IDC_COMPRESS);
    p.gate = Checked(IDC_GATE);
    p.trim = Checked(IDC_TRIM);
    p.highpassHz = Checked(IDC_HP) ? hp : 0;
    p.lowpassHz = Checked(IDC_LP) ? lp : 0;

    // Equalizer: "Hz:dB[:Q]; ..."
    std::wstring eq = GetText(IDC_EQ);
    size_t start = 0;
    while (start <= eq.size()) {
        size_t end = eq.find(L';', start);
        if (end == std::wstring::npos) end = eq.size();
        std::wstring band = eq.substr(start, end - start);
        start = end + 1;
        bool blank = true;
        for (wchar_t c : band) if (!iswspace(c)) blank = false;
        if (blank) continue;
        std::vector<std::wstring> parts;
        size_t s0 = 0;
        for (;;) {
            const size_t c = band.find(L':', s0);
            parts.push_back(band.substr(s0, c == std::wstring::npos ? std::wstring::npos : c - s0));
            if (c == std::wstring::npos) break;
            s0 = c + 1;
        }
        EqBand b;
        if (parts.size() < 2 || parts.size() > 3 || !ParseNum(parts[0], b.freq) || !ParseNum(parts[1], b.gainDb) ||
            (parts.size() == 3 && !ParseNum(parts[2], b.q)) || b.freq <= 0 || b.q <= 0) {
            badLabel = T(S_LBL_EQ);
            return false;
        }
        p.eq.push_back(b);
        if (end == eq.size()) break;
    }

    const int r = ComboSel(IDC_RATE);
    cs.outRate = (r >= 1 && r <= int(std::size(kRates))) ? kRates[r - 1] : 0;
    const int b = ComboSel(IDC_BITRATE);
    cs.mp3Kbps = (b >= 0 && b < int(std::size(kBitrates))) ? kBitrates[b] : 64;
    cs.target = CurrentTargetFromIndex(ComboSel(IDC_TARGET));
    cs.fill = Checked(IDC_SILENCE) ? NoiseFill::Silence : NoiseFill::Noise;
    cs.enc.dtx = Checked(IDC_DTX);
    cs.enc.dtxThresholdDb = dtx;
    return true;
}

void EnableDependents() {
    EnableWindow(Ctl(IDC_NORMALIZE_V), Checked(IDC_NORMALIZE));
    EnableWindow(Ctl(IDC_COMP_THR), Checked(IDC_COMPRESS));
    EnableWindow(Ctl(IDC_COMP_RATIO), Checked(IDC_COMPRESS));
    EnableWindow(Ctl(IDC_GATE_V), Checked(IDC_GATE));
    EnableWindow(Ctl(IDC_TRIM_V), Checked(IDC_TRIM));
    EnableWindow(Ctl(IDC_HP_V), Checked(IDC_HP));
    EnableWindow(Ctl(IDC_LP_V), Checked(IDC_LP));
    const Target t = CurrentTargetFromIndex(ComboSel(IDC_TARGET));
    const bool uvpOut = (t == Target::Auto || t == Target::Uvp);
    const bool pcmOut = (t != Target::Uvp);
    for (int id : {IDC_LBL_RATE, IDC_RATE}) EnableWindow(Ctl(id), pcmOut);
    for (int id : {IDC_LBL_BITRATE, IDC_BITRATE}) EnableWindow(Ctl(id), t == Target::Mp3);
    for (int id : {IDC_LBL_NAME, IDC_NAME, IDC_DTX, IDC_LBL_DTX_U}) EnableWindow(Ctl(id), uvpOut);
    EnableWindow(Ctl(IDC_DTX_V), uvpOut && Checked(IDC_DTX));
}

void ResetSound() {
    SetCheck(IDC_NORMALIZE, false); SetText(IDC_NORMALIZE_V, L"-1");
    SetText(IDC_GAIN, L"0");
    SetCheck(IDC_COMPRESS, false); SetText(IDC_COMP_THR, L"-24"); SetText(IDC_COMP_RATIO, L"3");
    SetCheck(IDC_GATE, false); SetText(IDC_GATE_V, L"-50");
    SetCheck(IDC_TRIM, false); SetText(IDC_TRIM_V, L"-45");
    SetText(IDC_FADEIN, L"0"); SetText(IDC_FADEOUT, L"0");
    SetCheck(IDC_HP, false); SetText(IDC_HP_V, L"100");
    SetCheck(IDC_LP, false); SetText(IDC_LP_V, L"3800");
    SetText(IDC_BASS, L"0"); SetText(IDC_BASS_F, L"200");
    SetText(IDC_TREBLE, L"0"); SetText(IDC_TREBLE_F, L"3000");
    SetText(IDC_EQ, L"");
}

void ApplyPreset(int preset) {
    g.suppress = true;
    ResetSound();
    if (preset == 1) { // voice
        SetCheck(IDC_HP, true);
        SetText(IDC_HP_V, L"100");
        SetCheck(IDC_COMPRESS, true);
        SetCheck(IDC_NORMALIZE, true);
    } else if (preset == 2) { // clean
        SetCheck(IDC_HP, true);
        SetText(IDC_HP_V, L"80");
        SetCheck(IDC_LP, true);
        SetCheck(IDC_GATE, true);
        SetCheck(IDC_NORMALIZE, true);
    }
    SetComboSel(IDC_PRESET, (preset == 1 || preset == 2) ? preset : 0);
    EnableDependents();
    g.suppress = false;
}

// ---------------------------------------------------------------------------
// Persistent settings (HKCU\Software\fixsomebits\UVPConvert)
// ---------------------------------------------------------------------------
const wchar_t kRegKey[] = L"Software\\fixsomebits\\UVPConvert";

// User interface language: value "Language" = "auto" (default), "de" or "en".
const wchar_t* const kLangValues[] = {L"auto", L"de", L"en"};

int ReadLanguageSetting() {
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegKey, 0, KEY_READ, &k) != ERROR_SUCCESS) return 0;
    wchar_t buf[16];
    DWORD size = sizeof(buf), type = 0;
    int mode = 0;
    if (RegQueryValueExW(k, L"Language", nullptr, &type, reinterpret_cast<BYTE*>(buf), &size) == ERROR_SUCCESS &&
        type == REG_SZ) {
        buf[15] = 0;
        for (int i = 1; i < 3; ++i)
            if (_wcsicmp(buf, kLangValues[i]) == 0) mode = i;
    }
    RegCloseKey(k);
    return mode;
}

void SaveLanguageSetting(HKEY k) {
    const wchar_t* v = kLangValues[g.langMode >= 0 && g.langMode < 3 ? g.langMode : 0];
    RegSetValueExW(k, L"Language", 0, REG_SZ, reinterpret_cast<const BYTE*>(v), DWORD((wcslen(v) + 1) * sizeof(wchar_t)));
}

void ApplyLanguageMode() {
    if (g.langMode == 1) SelectLanguage(true);
    else if (g.langMode == 2) SelectLanguage(false);
    else SelectLanguage(PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN);
}
struct Persist {
    int id;
    const wchar_t* name; // registry value name (stable across versions)
};
const Persist kPersist[] = {
    {IDC_PRESET, L"Preset"}, {IDC_NORMALIZE, L"Normalize"}, {IDC_NORMALIZE_V, L"NormalizeDb"},
    {IDC_GAIN, L"GainDb"}, {IDC_COMPRESS, L"Compress"}, {IDC_COMP_THR, L"CompressThresholdDb"},
    {IDC_COMP_RATIO, L"CompressRatio"}, {IDC_GATE, L"Gate"}, {IDC_GATE_V, L"GateDb"}, {IDC_TRIM, L"Trim"},
    {IDC_TRIM_V, L"TrimDb"}, {IDC_FADEIN, L"FadeInMs"}, {IDC_FADEOUT, L"FadeOutMs"}, {IDC_HP, L"Highpass"},
    {IDC_HP_V, L"HighpassHz"}, {IDC_LP, L"Lowpass"}, {IDC_LP_V, L"LowpassHz"}, {IDC_BASS, L"BassDb"},
    {IDC_BASS_F, L"BassHz"}, {IDC_TREBLE, L"TrebleDb"}, {IDC_TREBLE_F, L"TrebleHz"}, {IDC_EQ, L"Equalizer"},
    {IDC_TARGET, L"Target"}, {IDC_OUTDIR, L"OutputFolder"}, {IDC_OVERWRITE, L"Overwrite"},
    {IDC_RATE, L"SampleRate"}, {IDC_BITRATE, L"Mp3Bitrate"}, {IDC_SILENCE, L"PausesAsSilence"},
    {IDC_NAME, L"UvpName"}, {IDC_DTX, L"CompactPauses"}, {IDC_DTX_V, L"CompactPausesDb"},
};

enum class Kind { Check, Combo, Edit };
Kind KindOf(int id) {
    wchar_t cls[32];
    GetClassNameW(Ctl(id), cls, 32);
    if (_wcsicmp(cls, L"ComboBox") == 0) return Kind::Combo;
    if (_wcsicmp(cls, L"Button") == 0) return Kind::Check;
    return Kind::Edit;
}

void SaveSettings() {
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRegKey, 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) != ERROR_SUCCESS)
        return;
    for (const Persist& pe : kPersist) {
        const int id = pe.id;
        std::wstring v;
        switch (KindOf(id)) {
        case Kind::Check: v = Checked(id) ? L"1" : L"0"; break;
        case Kind::Combo: v = std::to_wstring(ComboSel(id)); break;
        case Kind::Edit: v = GetText(id); break;
        }
        RegSetValueExW(k, pe.name, 0, REG_SZ, reinterpret_cast<const BYTE*>(v.c_str()),
                       DWORD((v.size() + 1) * sizeof(wchar_t)));
    }
    SaveLanguageSetting(k);
    WINDOWPLACEMENT wp = {};
    wp.length = sizeof(wp);
    if (GetWindowPlacement(g.wnd, &wp))
        RegSetValueExW(k, L"Window", 0, REG_BINARY, reinterpret_cast<const BYTE*>(&wp.rcNormalPosition),
                       sizeof(RECT));
    RegCloseKey(k);
}

bool LoadSettings(RECT* windowRect) {
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegKey, 0, KEY_READ, &k) != ERROR_SUCCESS) return false;
    g.suppress = true;
    for (const Persist& pe : kPersist) {
        const int id = pe.id;
        wchar_t buf[512];
        DWORD size = sizeof(buf), type = 0;
        if (RegQueryValueExW(k, pe.name, nullptr, &type, reinterpret_cast<BYTE*>(buf), &size) != ERROR_SUCCESS ||
            type != REG_SZ)
            continue;
        buf[511] = 0;
        switch (KindOf(id)) {
        case Kind::Check: SetCheck(id, buf[0] == L'1'); break;
        case Kind::Combo: {
            const int n = int(SendMessageW(Ctl(id), CB_GETCOUNT, 0, 0));
            const int sel = _wtoi(buf);
            if (sel >= 0 && sel < n) SetComboSel(id, sel);
            break;
        }
        case Kind::Edit: SetText(id, buf); break;
        }
    }
    DWORD size = sizeof(RECT), type = 0;
    const bool haveRect = windowRect &&
        RegQueryValueExW(k, L"Window", nullptr, &type, reinterpret_cast<BYTE*>(windowRect), &size) == ERROR_SUCCESS &&
        type == REG_BINARY && size == sizeof(RECT);
    RegCloseKey(k);
    EnableDependents();
    g.suppress = false;
    return haveRect;
}

// ---------------------------------------------------------------------------
// Playback
// ---------------------------------------------------------------------------
void StopPlayback() {
    PlaySoundW(nullptr, nullptr, 0);
    g.playing = 0;
    KillTimer(g.wnd, TIMER_PLAY);
    InvalidateRect(g.wave, nullptr, FALSE);
}

void StartPlayback(int which) {
    StopPlayback();
    if (g.current < 0) return;
    const Item& it = *g.items[g.current];
    if (which == 1) {
        if (!it.ok) return;
        g.playBuf = MakeWavImage(it.src.samples, it.src.rate);
        g.playSeconds = it.src.Seconds();
    } else {
        if (!g.renderedOk) return;
        g.playBuf = MakeWavImage(g.rendered.samples, g.rendered.rate);
        g.playSeconds = double(g.rendered.samples.size()) / g.rendered.rate;
    }
    if (PlaySoundW(reinterpret_cast<LPCWSTR>(g.playBuf.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT)) {
        g.playing = which;
        g.playStart = GetTickCount();
        SetTimer(g.wnd, TIMER_PLAY, 30, nullptr);
    }
}

// ---------------------------------------------------------------------------
// Preview
// ---------------------------------------------------------------------------
void UpdateInfoLabels() {
    if (g.current < 0 || !g.items[g.current]->ok) {
        SetText(IDC_INFO_ORIG, g.current < 0 ? L"" : g.items[g.current]->error);
        SetText(IDC_INFO_RES, L"");
        return;
    }
    const SourceAudio& s = g.items[g.current]->src;
    SetText(IDC_INFO_ORIG, Fmt(T(S_INFO_ORIG), s.Seconds(), PeakDb(s.samples), RmsDb(s.samples)));
    if (g.renderedOk) {
        std::wstring t = Fmt(T(S_INFO_RES), double(g.rendered.samples.size()) / g.rendered.rate,
                             PeakDb(g.rendered.samples), RmsDb(g.rendered.samples));
        if (g.rendered.clipped) t += L"  (" + std::wstring(T(S_WARN_CLIP)) + L")";
        SetText(IDC_INFO_RES, t);
    } else {
        SetText(IDC_INFO_RES, g.renderError);
    }
}

void RecomputePreview() {
    KillTimer(g.wnd, TIMER_PREVIEW);
    if (g.playing == 2) StopPlayback();
    g.renderedOk = false;
    g.renderError.clear();
    if (g.current >= 0 && g.items[g.current]->ok) {
        ConvertSettings cs;
        std::wstring bad;
        if (!ReadSettings(cs, bad)) {
            g.renderError = Fmt(T(S_MSG_BADVALUE), bad.c_str());
        } else {
            std::string err;
            g.renderedOk = Render(g.items[g.current]->src, cs, g.rendered, err);
            if (!g.renderedOk) g.renderError = Widen(err);
        }
    }
    EnableWindow(Ctl(IDC_PLAYORIG), g.current >= 0 && g.items[g.current]->ok);
    EnableWindow(Ctl(IDC_PLAYRES), g.renderedOk);
    UpdateInfoLabels();
    InvalidateRect(g.wave, nullptr, FALSE);
}

void SchedulePreview() { SetTimer(g.wnd, TIMER_PREVIEW, 250, nullptr); }

void SettingsChanged(bool fromPresetRelevantControl) {
    if (g.suppress) return;
    if (fromPresetRelevantControl && ComboSel(IDC_PRESET) != 0) SetComboSel(IDC_PRESET, 0);
    EnableDependents();
    SchedulePreview();
}

// ---------------------------------------------------------------------------
// Waveform view
// ---------------------------------------------------------------------------
void DrawLane(HDC dc, const RECT& r, const std::vector<float>& s, int rate, double tMax, COLORREF col,
              const wchar_t* label, bool cursor) {
    HBRUSH lane = CreateSolidBrush(RGB(0xF4, 0xF6, 0xF9));
    FillRect(dc, &r, lane);
    DeleteObject(lane);
    const int w = r.right - r.left, h = r.bottom - r.top, mid = r.top + h / 2;
    HPEN axis = CreatePen(PS_SOLID, 1, RGB(0xD8, 0xDE, 0xE4));
    HGDIOBJ old = SelectObject(dc, axis);
    MoveToEx(dc, r.left, mid, nullptr);
    LineTo(dc, r.right, mid);
    SelectObject(dc, old);
    DeleteObject(axis);

    if (!s.empty() && rate > 0 && tMax > 0 && w > 0) {
        HPEN pen = CreatePen(PS_SOLID, 1, col);
        old = SelectObject(dc, pen);
        const double half = (h - S(6)) / 2.0;
        for (int x = 0; x < w; ++x) {
            const size_t a = size_t(double(x) / w * tMax * rate);
            size_t b = size_t(double(x + 1) / w * tMax * rate);
            if (a >= s.size()) break;
            b = std::min(std::max(b, a + 1), s.size());
            float lo = 0, hi = 0;
            for (size_t i = a; i < b; ++i) {
                lo = std::min(lo, s[i]);
                hi = std::max(hi, s[i]);
            }
            const int y0 = mid - int(std::min(1.0f, hi) * half);
            const int y1 = mid - int(std::max(-1.0f, lo) * half);
            MoveToEx(dc, r.left + x, y0, nullptr);
            LineTo(dc, r.left + x, y1 + 1);
        }
        SelectObject(dc, old);
        DeleteObject(pen);
    }

    // Label in the top-left corner.
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(0x57, 0x60, 0x6A));
    HGDIOBJ of = SelectObject(dc, g.fontSmall);
    RECT tr = {r.left + S(6), r.top + S(3), r.right - S(6), r.top + S(20)};
    DrawTextW(dc, label, -1, &tr, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, of);

    if (cursor && g.playing) {
        const double t = (GetTickCount() - g.playStart) / 1000.0;
        if (t <= tMax) {
            const int x = r.left + int(t / tMax * w);
            HPEN cp = CreatePen(PS_SOLID, std::max(1, S(2)), RGB(0xE5, 0x53, 0x4B));
            old = SelectObject(dc, cp);
            MoveToEx(dc, x, r.top, nullptr);
            LineTo(dc, x, r.bottom);
            SelectObject(dc, old);
            DeleteObject(cp);
        }
    }
}

LRESULT CALLBACK WaveProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
        HGDIOBJ ob = SelectObject(mem, bmp);
        FillRect(mem, &rc, g.bgBrush);

        const bool have = g.current >= 0 && g.items[g.current]->ok;
        if (!have) {
            HBRUSH lane = CreateSolidBrush(RGB(0xF4, 0xF6, 0xF9));
            FillRect(mem, &rc, lane);
            DeleteObject(lane);
            SetBkMode(mem, TRANSPARENT);
            SetTextColor(mem, RGB(0x8C, 0x95, 0x9F));
            HGDIOBJ of = SelectObject(mem, g.font);
            DrawTextW(mem, T(S_NOFILE), -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(mem, of);
        } else {
            const SourceAudio& s = g.items[g.current]->src;
            double tMax = s.Seconds();
            if (g.renderedOk) tMax = std::max(tMax, double(g.rendered.samples.size()) / g.rendered.rate);
            const int gap = S(4);
            const int laneH = (rc.bottom - gap) / 2;
            RECT r1 = {0, 0, rc.right, laneH};
            RECT r2 = {0, laneH + gap, rc.right, rc.bottom};
            DrawLane(mem, r1, s.samples, s.rate, tMax, RGB(0x7D, 0x8F, 0xA9), T(S_LANE_ORIG), g.playing == 1);
            static const std::vector<float> empty;
            DrawLane(mem, r2, g.renderedOk ? g.rendered.samples : empty, g.renderedOk ? g.rendered.rate : 0, tMax,
                     RGB(0x1F, 0x6F, 0xEB), T(S_LANE_RES), g.playing == 2);
        }
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, ob);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// File list
// ---------------------------------------------------------------------------
void SetItemText(int row, int col, const std::wstring& s) {
    LVITEMW li = {};
    li.iSubItem = col;
    li.pszText = const_cast<wchar_t*>(s.c_str());
    SendMessageW(g.list, LVM_SETITEMTEXTW, row, reinterpret_cast<LPARAM>(&li));
}

std::wstring StatusText(const Item& it) {
    switch (it.st) {
    case Item::St::Skipped: return T(S_ST_SKIP);
    case Item::St::Failed: return Fmt(T(S_ST_FAIL), it.stDetail.c_str());
    case Item::St::Clash: return Fmt(T(S_ST_FAIL), T(S_ERR_CLASH));
    case Item::St::Done: {
        std::wstring s = L"→ " + it.stDetail;
        if (it.stClipped) s += L"  (" + std::wstring(T(S_WARN_CLIP)) + L")";
        if (it.stLong) s += L"  (" + std::wstring(T(S_WARN_LONG)) + L")";
        return s;
    }
    default: return {};
    }
}

void ShowStatus() {
    SendMessageW(g.status, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(g.statusText ? g.statusText().c_str() : T(S_ST_READY)));
}
void SetStatus(std::function<std::wstring()> text) {
    g.statusText = std::move(text);
    ShowStatus();
}

void FillRow(int row) {
    const Item& it = *g.items[row];
    SetItemText(row, 0, it.path.filename().wstring());
    if (!it.ok) {
        SetItemText(row, 1, T(S_TYPE_ERR));
        SetItemText(row, 2, L"");
        SetItemText(row, 3, L"");
        SetItemText(row, 4, it.error);
        return;
    }
    // The codec belongs to the uvp side: "uvp (Speex) → MP3", "WAV → uvp (G.722)".
    std::wstring from;
    switch (it.src.format) {
    case Format::Uvp: from = it.src.uvp.codec == UvpCodec::Speex ? L"uvp (Speex)" : L"uvp (G.722)"; break;
    case Format::Mp3: from = L"MP3"; break;
    default: from = L"WAV"; break;
    }
    const Format target = ResolveTarget(it.src, CurrentTargetFromIndex(ComboSel(IDC_TARGET)));
    const wchar_t* to = target == Format::Uvp ? L"uvp (G.722)" : target == Format::Mp3 ? L"MP3" : L"WAV";
    SetItemText(row, 1, from + L" → " + to);
    SetItemText(row, 2, Fmt(L"%.1f s", it.src.Seconds()));
    SetItemText(row, 3, Fmt(L"%.1f / %.1f dBFS", PeakDb(it.src.samples), RmsDb(it.src.samples)));
    SetItemText(row, 4, StatusText(it));
}

void UpdateStatusCount() {
    SetStatus([] { return Fmt(T(S_ST_LOADED), int(g.items.size())); });
}

void SelectRow(int row) {
    const int n = int(g.items.size());
    for (int i = 0; i < n; ++i) {
        LVITEMW li = {};
        li.stateMask = LVIS_SELECTED | LVIS_FOCUSED;
        li.state = (i == row) ? (LVIS_SELECTED | LVIS_FOCUSED) : 0;
        SendMessageW(g.list, LVM_SETITEMSTATE, i, reinterpret_cast<LPARAM>(&li));
    }
    if (row >= 0) SendMessageW(g.list, LVM_ENSUREVISIBLE, row, FALSE);
}

bool AddFile(const fs::path& p, bool quietOnError) {
    for (const auto& it : g.items) {
        std::error_code ec;
        if (fs::equivalent(it->path, p, ec)) return false;
    }
    auto it = std::make_unique<Item>();
    it->path = p;
    std::string err;
    it->ok = LoadSource(p, it->src, err);
    if (!it->ok) {
        if (quietOnError) return false;
        it->error = Widen(err);
    }
    const int row = int(g.items.size());
    g.items.push_back(std::move(it));
    LVITEMW li = {};
    li.mask = LVIF_TEXT;
    li.iItem = row;
    li.pszText = const_cast<wchar_t*>(L"");
    SendMessageW(g.list, LVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&li));
    FillRow(row);
    return true;
}

void AddPaths(const std::vector<fs::path>& paths) {
    HCURSOR old = SetCursor(LoadCursor(nullptr, IDC_WAIT));
    const int before = int(g.items.size());
    for (const fs::path& p : paths) {
        std::error_code ec;
        if (fs::is_directory(p, ec)) {
            std::vector<fs::path> files;
            for (fs::directory_iterator e(p, ec), end; !ec && e != end; e.increment(ec)) {
                std::error_code ef;
                if (e->is_regular_file(ef)) files.push_back(e->path());
            }
            std::sort(files.begin(), files.end());
            for (const fs::path& f : files) AddFile(f, true);
        } else {
            AddFile(p, false);
        }
    }
    SetCursor(old);
    if (int(g.items.size()) > before) SelectRow(before);
    UpdateStatusCount();
}

void RemoveSelected() {
    StopPlayback();
    for (int i = int(g.items.size()) - 1; i >= 0; --i) {
        if (SendMessageW(g.list, LVM_GETITEMSTATE, i, LVIS_SELECTED) & LVIS_SELECTED) {
            SendMessageW(g.list, LVM_DELETEITEM, i, 0);
            g.items.erase(g.items.begin() + i);
        }
    }
    g.current = -1;
    const int n = int(g.items.size());
    if (n > 0) SelectRow(0);
    RecomputePreview();
    UpdateStatusCount();
}

void ClearList() {
    StopPlayback();
    SendMessageW(g.list, LVM_DELETEALLITEMS, 0, 0);
    g.items.clear();
    g.current = -1;
    RecomputePreview();
    UpdateStatusCount();
}

// ---------------------------------------------------------------------------
// Dialogs
// ---------------------------------------------------------------------------
std::vector<fs::path> PickFiles() {
    std::vector<fs::path> result;
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return result;
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_ALLOWMULTISELECT | FOS_FILEMUSTEXIST | FOS_FORCEFILESYSTEM);
    std::wstring f1 = T(S_FILTER_AUDIO), f2 = T(S_FILTER_ALL);
    COMDLG_FILTERSPEC spec[] = {{f1.c_str(), L"uvp.*;*.uvp;*.wav;*.mp3"}, {f2.c_str(), L"*.*"}};
    dlg->SetFileTypes(2, spec);
    if (SUCCEEDED(dlg->Show(g.wnd))) {
        IShellItemArray* arr = nullptr;
        if (SUCCEEDED(dlg->GetResults(&arr))) {
            DWORD n = 0;
            arr->GetCount(&n);
            for (DWORD i = 0; i < n; ++i) {
                IShellItem* si = nullptr;
                if (SUCCEEDED(arr->GetItemAt(i, &si))) {
                    PWSTR path = nullptr;
                    if (SUCCEEDED(si->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                        result.emplace_back(path);
                        CoTaskMemFree(path);
                    }
                    si->Release();
                }
            }
            arr->Release();
        }
    }
    dlg->Release();
    return result;
}

bool PickFolder(fs::path& out) {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return false;
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    dlg->SetTitle(T(S_PICK_FOLDER));
    bool ok = false;
    if (SUCCEEDED(dlg->Show(g.wnd))) {
        IShellItem* si = nullptr;
        if (SUCCEEDED(dlg->GetResult(&si))) {
            PWSTR path = nullptr;
            if (SUCCEEDED(si->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                out = path;
                CoTaskMemFree(path);
                ok = true;
            }
            si->Release();
        }
    }
    dlg->Release();
    return ok;
}

// About dialog: a task dialog, so that the links can be clicked.
HRESULT CALLBACK AboutCallback(HWND h, UINT msg, WPARAM, LPARAM lp, LONG_PTR) {
    if (msg == TDN_HYPERLINK_CLICKED && lp)
        ShellExecuteW(h, L"open", reinterpret_cast<LPCWSTR>(lp), nullptr, nullptr, SW_SHOWNORMAL);
    return S_OK;
}

void ShowAbout() {
    const std::wstring title = Widen(FSB_PRODUCT_NAME);
    const std::wstring heading = title + L" " + Widen(FSB_VERSION_STRING);
    const std::wstring content = Widen(FSB_COPYRIGHT) + L"\n\n" + T(S_ABOUT);

    typedef HRESULT(WINAPI * TaskDialogIndirectFn)(const TASKDIALOGCONFIG*, int*, int*, BOOL*);
    HMODULE cc = GetModuleHandleW(L"comctl32.dll");
    TaskDialogIndirectFn taskDialog = cc ? reinterpret_cast<TaskDialogIndirectFn>(
                                               reinterpret_cast<void*>(GetProcAddress(cc, "TaskDialogIndirect")))
                                         : nullptr;
    if (taskDialog) {
        TASKDIALOGCONFIG c = {};
        c.cbSize = sizeof(c);
        c.hwndParent = g.wnd;
        c.hInstance = g.inst;
        c.dwFlags = TDF_ENABLE_HYPERLINKS | TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
        c.dwCommonButtons = TDCBF_OK_BUTTON;
        c.pszWindowTitle = title.c_str();
        c.pszMainIcon = MAKEINTRESOURCEW(1); // program icon
        c.pszMainInstruction = heading.c_str();
        c.pszContent = content.c_str();
        c.pfCallback = AboutCallback;
        if (SUCCEEDED(taskDialog(&c, nullptr, nullptr, nullptr))) return;
    }

    // Fallback without task dialog: plain message box, links shown as text.
    std::wstring plain = heading + L"\n" + content;
    for (size_t a; (a = plain.find(L"<a href=\"")) != std::wstring::npos;) {
        const size_t q = plain.find(L"\">", a);
        const size_t e = plain.find(L"</a>", a);
        if (q == std::wstring::npos || e == std::wstring::npos) break;
        plain.erase(e, 4);
        plain.erase(a, q + 2 - a);
    }
    MessageBoxW(g.wnd, plain.c_str(), title.c_str(), MB_OK | MB_ICONINFORMATION);
}

// ---------------------------------------------------------------------------
// Conversion
// ---------------------------------------------------------------------------
void ConvertAll() {
    StopPlayback();
    if (g.items.empty()) {
        MessageBoxW(g.wnd, T(S_MSG_NOFILES), Widen(FSB_PRODUCT_NAME).c_str(), MB_OK | MB_ICONINFORMATION);
        return;
    }
    ConvertSettings cs;
    std::wstring bad;
    if (!ReadSettings(cs, bad)) {
        MessageBoxW(g.wnd, Fmt(T(S_MSG_BADVALUE), bad.c_str()).c_str(), Widen(FSB_PRODUCT_NAME).c_str(),
                    MB_OK | MB_ICONWARNING);
        return;
    }
    const int nameSel = ComboSel(IDC_NAME); // 0 = like source, 1.. = uvp.(n-1).000
    if (nameSel > 0) {
        int uvpCount = 0;
        for (const auto& it : g.items)
            if (it->ok && ResolveTarget(it->src, cs.target) == Format::Uvp) ++uvpCount;
        if (uvpCount > 1) {
            const std::wstring fixed = Fmt(L"uvp.%d.000", nameSel - 1);
            MessageBoxW(g.wnd, Fmt(T(S_MSG_NAMECONFLICT), fixed.c_str()).c_str(), Widen(FSB_PRODUCT_NAME).c_str(),
                        MB_OK | MB_ICONWARNING);
            return;
        }
    }
    const std::wstring outDirText = GetText(IDC_OUTDIR);
    const bool overwrite = Checked(IDC_OVERWRITE);

    HCURSOR oldCur = SetCursor(LoadCursor(nullptr, IDC_WAIT));
    EnableWindow(Ctl(IDC_CONVERT), FALSE);
    const int total = int(g.items.size());
    SendMessageW(g.progress, PBM_SETRANGE32, 0, total);
    int done = 0;
    bool anyUvp = false;
    std::vector<fs::path> written;
    for (int i = 0; i < total; ++i) {
        Item& it = *g.items[i];
        SendMessageW(g.progress, PBM_SETPOS, i, 0);
        if (!it.ok) continue;
        SetStatus([&it] { return Fmt(T(S_ST_WORKING), it.path.filename().wstring().c_str()); });
        UpdateWindow(g.status);

        const Format target = ResolveTarget(it.src, cs.target);
        const fs::path dir = outDirText.empty() ? it.path.parent_path() : fs::path(outDirText);
        fs::path fixedName;
        if (target == Format::Uvp && nameSel > 0) fixedName = Fmt(L"uvp.%d.000", nameSel - 1);
        const fs::path out = DefaultOutputPath(it.path, dir, it.src, target, fixedName);

        it.stClipped = it.stLong = false;
        // Another file of the list or a result of this run must not be replaced, not even with "overwrite".
        bool clash = false;
        for (const fs::path& w : written) clash = clash || SamePath(w, out);
        for (const auto& o : g.items) clash = clash || (o->ok && o.get() != &it && SamePath(o->path, out));
        if (clash) {
            it.st = Item::St::Clash;
            FillRow(i);
            continue;
        }

        std::error_code ec;
        if (!overwrite && fs::exists(out, ec)) {
            const int a = MessageBoxW(g.wnd, Fmt(T(S_MSG_EXISTS), out.wstring().c_str()).c_str(),
                                      Widen(FSB_PRODUCT_NAME).c_str(), MB_YESNOCANCEL | MB_ICONQUESTION);
            if (a == IDCANCEL) break;
            if (a == IDNO) {
                it.st = Item::St::Skipped;
                FillRow(i);
                continue;
            }
        }
        fs::create_directories(dir, ec);
        Rendered r;
        std::string err;
        if (!Render(it.src, cs, r, err) || !WriteRendered(r, out, err)) {
            it.st = Item::St::Failed;
            it.stDetail = Widen(err);
        } else {
            ++done;
            written.push_back(out);
            it.st = Item::St::Done;
            it.stDetail = out.filename().wstring();
            it.stClipped = r.clipped > 0;
            if (r.format == Format::Uvp) {
                anyUvp = true;
                it.stLong = r.uvp.seconds > 60.0;
            }
            g.lastOutDir = dir;
        }
        FillRow(i);
    }
    SendMessageW(g.progress, PBM_SETPOS, total, 0);
    SetStatus([=] {
        std::wstring st = Fmt(T(S_ST_DONE), done, total);
        if (anyUvp) st += L"   " + std::wstring(T(S_HINT_UVP));
        return st;
    });
    EnableWindow(Ctl(IDC_CONVERT), TRUE);
    EnableWindow(Ctl(IDC_OPENDIR), !g.lastOutDir.empty());
    SetCursor(oldCur);
}

// ---------------------------------------------------------------------------
// Control creation and layout
// ---------------------------------------------------------------------------
enum class C { Group, Label, Check, Edit, Combo, Button, Hint };

HWND Make(C type, int id, const wchar_t* text) {
    const wchar_t* cls = L"STATIC";
    DWORD style = WS_CHILD | WS_VISIBLE, ex = 0;
    switch (type) {
    case C::Group: cls = L"BUTTON"; style |= BS_GROUPBOX; break;
    case C::Label: style |= SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX; break;
    case C::Hint: style |= SS_LEFT | SS_NOPREFIX; break;
    case C::Check: cls = L"BUTTON"; style |= BS_AUTOCHECKBOX | WS_TABSTOP; break;
    case C::Edit: cls = L"EDIT"; style |= ES_AUTOHSCROLL | WS_TABSTOP; ex = WS_EX_CLIENTEDGE; break;
    case C::Combo: cls = L"COMBOBOX"; style |= CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP; break;
    case C::Button: cls = L"BUTTON"; style |= BS_PUSHBUTTON | WS_TABSTOP; break;
    }
    HWND h = CreateWindowExW(ex, cls, text, style, 0, 0, 10, 10, g.wnd,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g.inst, nullptr);
    return h;
}

// One row in an options group: items placed left to right with fixed widths (96-dpi units, 0 = rest).
struct RowItem {
    int id;
    int width;
};
struct Row {
    std::vector<RowItem> items;
};

const std::vector<Row> kSoundRows = {
    {{{IDC_LBL_PRESET, 92}, {IDC_PRESET, 0}}},
    {{{IDC_NORMALIZE, 140}, {IDC_NORMALIZE_V, 46}, {IDC_LBL_NORM_U, 40}}},
    {{{IDC_LBL_GAIN, 140}, {IDC_GAIN, 46}, {IDC_LBL_GAIN_U, 40}}},
    {{{IDC_COMPRESS, 140}, {IDC_COMP_THR, 46}, {IDC_LBL_COMP_U, 30}, {IDC_LBL_RATIO, 28}, {IDC_COMP_RATIO, 30}, {IDC_LBL_RATIO_U, 14}}},
    {{{IDC_GATE, 140}, {IDC_GATE_V, 46}, {IDC_LBL_GATE_U, 40}}},
    {{{IDC_TRIM, 140}, {IDC_TRIM_V, 46}, {IDC_LBL_TRIM_U, 40}}},
    {{{IDC_LBL_FADEIN, 72}, {IDC_FADEIN, 44}, {IDC_LBL_FADEIN_U, 28}, {IDC_LBL_FADEOUT, 72}, {IDC_FADEOUT, 44}, {IDC_LBL_FADEOUT_U, 24}}},
};
const std::vector<Row> kFilterRows = {
    {{{IDC_HP, 150}, {IDC_HP_V, 52}, {IDC_LBL_HP_U, 30}}},
    {{{IDC_LP, 150}, {IDC_LP_V, 52}, {IDC_LBL_LP_U, 30}}},
    {{{IDC_LBL_BASS, 60}, {IDC_BASS, 44}, {IDC_LBL_BASS_U, 22}, {IDC_LBL_BASS_AT, 26}, {IDC_BASS_F, 52}, {IDC_LBL_BASS_F, 24}}},
    {{{IDC_LBL_TREBLE, 60}, {IDC_TREBLE, 44}, {IDC_LBL_TREBLE_U, 22}, {IDC_LBL_TREBLE_AT, 26}, {IDC_TREBLE_F, 52}, {IDC_LBL_TREBLE_F, 24}}},
    {{{IDC_LBL_EQ, 0}}},
    {{{IDC_EQ, 0}}},
    {{{IDC_LBL_EQHINT, 0}}},
};
const std::vector<Row> kOutputRows = {
    {{{IDC_LBL_TARGET, 112}, {IDC_TARGET, 0}}},
    {{{IDC_LBL_OUTDIR, 112}, {IDC_OUTDIR, -34}, {IDC_BROWSE, 30}}},
    {{{IDC_OVERWRITE, 0}}},
    {{{IDC_LBL_RATE, 112}, {IDC_RATE, 0}}},
    {{{IDC_LBL_BITRATE, 112}, {IDC_BITRATE, 0}}},
    {{{IDC_LBL_NAME, 112}, {IDC_NAME, 0}}},
    {{{IDC_DTX, 186}, {IDC_DTX_V, 44}, {IDC_LBL_DTX_U, 36}}},
    {{{IDC_SILENCE, 0}}},
};

void LayoutRows(const std::vector<Row>& rows, int gx, int gy, int gw, int rowH) {
    const int ctlH = S(23), gap = S(4);
    int y = gy + S(24);
    for (const Row& row : rows) {
        int x = gx + S(12);
        const int right = gx + gw - S(12);
        for (size_t i = 0; i < row.items.size(); ++i) {
            const RowItem& ri = row.items[i];
            int w;
            if (ri.width > 0) w = S(ri.width);
            else if (ri.width == 0) w = right - x;
            else w = right - x - S(-ri.width);
            w = std::max(w, S(10));
            HWND h = Ctl(ri.id);
            wchar_t cls[16];
            GetClassNameW(h, cls, 16);
            int hh = ctlH;
            if (_wcsicmp(cls, L"ComboBox") == 0) hh = S(200);
            MoveWindow(h, x, y, w, hh, TRUE);
            x += w + gap;
        }
        y += rowH;
    }
}

int HeaderHeight() { return S(66); }

// Position of the language selection in the header (top right, below the version line).
RECT LangComboRect() {
    RECT rc;
    GetClientRect(g.wnd, &rc);
    const int w = S(130);
    return RECT{rc.right - S(16) - w, S(26), rc.right - S(16), S(26) + S(23)};
}

void PaintHeader(HDC dc) {
    RECT rc;
    GetClientRect(g.wnd, &rc);
    const int hh = HeaderHeight() - S(10);
    RECT band = {0, 0, rc.right, hh};
    if (HWND lang = Ctl(IDC_LANG)) {
        RECT cr;
        GetWindowRect(lang, &cr);
        MapWindowPoints(nullptr, g.wnd, reinterpret_cast<POINT*>(&cr), 2);
        ExcludeClipRect(dc, cr.left, cr.top, cr.right, cr.bottom);
    }
    HBRUSH b = CreateSolidBrush(RGB(0xF6, 0xF8, 0xFB));
    FillRect(dc, &band, b);
    DeleteObject(b);
    RECT line = {0, hh - 1, rc.right, hh};
    HBRUSH lb = CreateSolidBrush(RGB(0xDD, 0xE3, 0xEA));
    FillRect(dc, &line, lb);
    DeleteObject(lb);
    if (g.icon) DrawIconEx(dc, S(14), (hh - S(40)) / 2, g.icon, S(40), S(40), 0, nullptr, DI_NORMAL);
    SetBkMode(dc, TRANSPARENT);
    const int tx = S(14) + S(40) + S(12);
    HGDIOBJ of = SelectObject(dc, g.fontTitle);
    SetTextColor(dc, RGB(0x1F, 0x23, 0x28));
    RECT t1 = {tx, S(6), rc.right - S(270), S(32)};
    DrawTextW(dc, L"UVPConvert", -1, &t1, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_BOTTOM);
    SelectObject(dc, g.font);
    SetTextColor(dc, RGB(0x57, 0x60, 0x6A));
    RECT t2 = {tx, S(32), rc.right - S(270), hh - S(4)};
    DrawTextW(dc, T(S_SUBTITLE), -1, &t2, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(dc, g.fontSmall);
    SetTextColor(dc, RGB(0x8C, 0x95, 0x9F));
    const std::wstring ver = L"Version " + Widen(FSB_VERSION_STRING) + L"  ·  fixsomebits";
    RECT t3 = {rc.right - S(260), S(6), rc.right - S(16), S(24)};
    DrawTextW(dc, ver.c_str(), -1, &t3, DT_RIGHT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    // Label in front of the language selection (the combo box itself is a child window)
    SelectObject(dc, g.font);
    SetTextColor(dc, RGB(0x57, 0x60, 0x6A));
    const RECT lr = LangComboRect();
    RECT t4 = {lr.left - S(110), lr.top, lr.left - S(8), lr.top + S(23)};
    DrawTextW(dc, T(S_LBL_LANG), -1, &t4, DT_RIGHT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    SelectObject(dc, of);
}

void Layout() {
    RECT rc;
    GetClientRect(g.wnd, &rc);
    SendMessageW(g.status, WM_SIZE, 0, 0);
    RECT sr;
    GetWindowRect(g.status, &sr);
    const int statusH = sr.bottom - sr.top;
    const int cx = rc.right, cy = rc.bottom - statusH;
    const int m = S(12), gap = S(8);
    const int headerH = HeaderHeight();
    const RECT lr = LangComboRect();
    MoveWindow(Ctl(IDC_LANG), lr.left, lr.top, lr.right - lr.left, S(120), TRUE);

    const int bottomH = S(32);
    // Not enough height (small screen, high scaling): first the waveform gets smaller, then the
    // rows move together, and the four buttons of the file list go side by side.
    int waveH = S(118), rowH = S(28);
    auto rest = [&] {
        return cy - headerH - gap - (S(70) + waveH) - gap - (S(32) + 8 * rowH) - gap - bottomH - m;
    };
    const int stacked = S(178);
    if (rest() < stacked) waveH = std::max(S(56), waveH - (stacked - rest()));
    if (rest() < stacked) rowH = S(25);
    const int filesH = std::max(rest(), S(100));
    const bool twoCols = filesH < stacked;
    const int optH = S(32) + 8 * rowH;
    const int prevH = S(70) + waveH;

    int y = headerH;
    // Files
    MoveWindow(Ctl(IDC_GRP_FILES), m, y, cx - 2 * m, filesH, TRUE);
    const int btnW = S(150), btnH = S(28);
    const int btnX = btnW + S(6), btnY = btnH + S(6);
    const int bx = cx - m - S(12) - btnW - (twoCols ? btnX : 0);
    MoveWindow(g.list, m + S(12), y + S(24), bx - S(10) - m - S(12), filesH - S(36), TRUE);
    MoveWindow(Ctl(IDC_ADD), bx, y + S(24), btnW, btnH, TRUE);
    MoveWindow(Ctl(IDC_ADDDIR), bx, y + S(24) + btnY, btnW, btnH, TRUE);
    MoveWindow(Ctl(IDC_REMOVE), twoCols ? bx + btnX : bx, y + S(24) + (twoCols ? 0 : 2 * btnY + S(10)), btnW, btnH, TRUE);
    MoveWindow(Ctl(IDC_CLEAR), twoCols ? bx + btnX : bx, y + S(24) + (twoCols ? btnY : 3 * btnY + S(10)), btnW, btnH, TRUE);
    y += filesH + gap;

    // Preview
    MoveWindow(Ctl(IDC_GRP_PREVIEW), m, y, cx - 2 * m, prevH, TRUE);
    MoveWindow(g.wave, m + S(12), y + S(24), cx - 2 * m - S(24), waveH, TRUE);
    const int py = y + S(24) + waveH + S(8);
    const int pb = S(118);
    MoveWindow(Ctl(IDC_PLAYORIG), m + S(12), py, pb, btnH, TRUE);
    MoveWindow(Ctl(IDC_PLAYRES), m + S(12) + pb + S(6), py, pb, btnH, TRUE);
    MoveWindow(Ctl(IDC_STOP), m + S(12) + 2 * (pb + S(6)), py, S(96), btnH, TRUE);
    const int ix = m + S(12) + 2 * (pb + S(6)) + S(96) + S(16);
    const int iw = cx - m - S(12) - ix;
    MoveWindow(Ctl(IDC_INFO_ORIG), ix, py - S(2), iw, S(16), TRUE);
    MoveWindow(Ctl(IDC_INFO_RES), ix, py + S(14), iw, S(16), TRUE);
    y += prevH + gap;

    // Options: three groups side by side
    const int gw = (cx - 2 * m - 2 * gap) / 3;
    const int gx1 = m, gx2 = m + gw + gap, gx3 = m + 2 * (gw + gap);
    MoveWindow(Ctl(IDC_GRP_SOUND), gx1, y, gw, optH, TRUE);
    MoveWindow(Ctl(IDC_GRP_FILTER), gx2, y, gw, optH, TRUE);
    MoveWindow(Ctl(IDC_GRP_OUTPUT), gx3, y, cx - m - gx3, optH, TRUE);
    LayoutRows(kSoundRows, gx1, y, gw, rowH);
    LayoutRows(kFilterRows, gx2, y, gw, rowH);
    LayoutRows(kOutputRows, gx3, y, cx - m - gx3, rowH);
    y += optH + gap;

    // Bottom row
    const int convW = S(170), openW = S(150), aboutW = S(80);
    MoveWindow(Ctl(IDC_ABOUT), m, y, aboutW, bottomH, TRUE);
    MoveWindow(Ctl(IDC_CONVERT), cx - m - convW, y, convW, bottomH, TRUE);
    MoveWindow(Ctl(IDC_OPENDIR), cx - m - convW - S(8) - openW, y, openW, bottomH, TRUE);
    MoveWindow(g.progress, m + aboutW + S(12), y + S(8), cx - 2 * m - aboutW - S(12) - convW - openW - S(24), S(16),
               TRUE);
    InvalidateRect(g.wnd, nullptr, TRUE);
}

void ApplyFonts() {
    if (g.font) DeleteObject(g.font);
    if (g.fontSmall) DeleteObject(g.fontSmall);
    if (g.fontBold) DeleteObject(g.fontBold);
    if (g.fontTitle) DeleteObject(g.fontTitle);
    if (g.icon) DestroyIcon(g.icon);
    g.icon = static_cast<HICON>(LoadImageW(g.inst, MAKEINTRESOURCEW(1), IMAGE_ICON, S(40), S(40), 0));
    auto mk = [](int pt, int weight) {
        return CreateFontW(-MulDiv(pt, g.dpi, 72), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                           L"Segoe UI");
    };
    g.font = mk(9, FW_NORMAL);
    g.fontSmall = mk(8, FW_NORMAL);
    g.fontBold = mk(10, FW_SEMIBOLD);
    g.fontTitle = mk(15, FW_SEMIBOLD);
    for (HWND c = GetWindow(g.wnd, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT))
        SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g.font), TRUE);
    SendMessageW(Ctl(IDC_CONVERT), WM_SETFONT, reinterpret_cast<WPARAM>(g.fontBold), TRUE);
    SendMessageW(Ctl(IDC_LBL_EQHINT), WM_SETFONT, reinterpret_cast<WPARAM>(g.fontSmall), TRUE);
    SendMessageW(Ctl(IDC_INFO_ORIG), WM_SETFONT, reinterpret_cast<WPARAM>(g.fontSmall), TRUE);
    SendMessageW(Ctl(IDC_INFO_RES), WM_SETFONT, reinterpret_cast<WPARAM>(g.fontSmall), TRUE);
}

void SetListColumns() {
    const int widths[] = {200, 140, 64, 150, 320};
    for (int i = 0; i < 5; ++i)
        SendMessageW(g.list, LVM_SETCOLUMNWIDTH, i, S(widths[i]));
}

void CreateControls() {
    Make(C::Group, IDC_GRP_FILES, T(S_GRP_FILES));
    g.list = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS, 0, 0, 10, 10, g.wnd,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_LIST)), g.inst, nullptr);
    SendMessageW(g.list, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    SetWindowTheme(g.list, L"Explorer", nullptr);
    const Str cols[] = {S_COL_FILE, S_COL_TYPE, S_COL_LEN, S_COL_LEVEL, S_COL_STATUS};
    for (int i = 0; i < 5; ++i) {
        LVCOLUMNW c = {};
        c.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
        c.pszText = const_cast<wchar_t*>(T(cols[i]));
        c.cx = 100;
        c.iSubItem = i;
        SendMessageW(g.list, LVM_INSERTCOLUMNW, i, reinterpret_cast<LPARAM>(&c));
    }
    Make(C::Button, IDC_ADD, T(S_BTN_ADD));
    Make(C::Button, IDC_ADDDIR, T(S_BTN_ADDDIR));
    Make(C::Button, IDC_REMOVE, T(S_BTN_REMOVE));
    Make(C::Button, IDC_CLEAR, T(S_BTN_CLEAR));

    Make(C::Group, IDC_GRP_PREVIEW, T(S_GRP_PREVIEW));
    g.wave = CreateWindowExW(0, L"FSBWaveView", L"", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, g.wnd,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_WAVE)), g.inst, nullptr);
    Make(C::Button, IDC_PLAYORIG, T(S_BTN_PLAYORIG));
    Make(C::Button, IDC_PLAYRES, T(S_BTN_PLAYRES));
    Make(C::Button, IDC_STOP, T(S_BTN_STOP));
    Make(C::Hint, IDC_INFO_ORIG, L"");
    Make(C::Hint, IDC_INFO_RES, L"");

    Make(C::Group, IDC_GRP_SOUND, T(S_GRP_SOUND));
    Make(C::Label, IDC_LBL_PRESET, T(S_LBL_PRESET));
    HWND preset = Make(C::Combo, IDC_PRESET, L"");
    for (Str s : {S_PRESET_CUSTOM, S_PRESET_VOICE, S_PRESET_CLEAN, S_PRESET_RESET})
        SendMessageW(preset, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(T(s)));
    Make(C::Check, IDC_NORMALIZE, T(S_CHK_NORMALIZE));
    Make(C::Edit, IDC_NORMALIZE_V, L"");
    Make(C::Label, IDC_LBL_NORM_U, L"dBFS");
    Make(C::Label, IDC_LBL_GAIN, T(S_LBL_GAIN));
    Make(C::Edit, IDC_GAIN, L"");
    Make(C::Label, IDC_LBL_GAIN_U, L"dB");
    Make(C::Check, IDC_COMPRESS, T(S_CHK_COMPRESS));
    Make(C::Edit, IDC_COMP_THR, L"");
    Make(C::Label, IDC_LBL_COMP_U, L"dBFS");
    Make(C::Label, IDC_LBL_RATIO, T(S_LBL_RATIO));
    Make(C::Edit, IDC_COMP_RATIO, L"");
    Make(C::Label, IDC_LBL_RATIO_U, L":1");
    Make(C::Check, IDC_GATE, T(S_CHK_GATE));
    Make(C::Edit, IDC_GATE_V, L"");
    Make(C::Label, IDC_LBL_GATE_U, L"dBFS");
    Make(C::Check, IDC_TRIM, T(S_CHK_TRIM));
    Make(C::Edit, IDC_TRIM_V, L"");
    Make(C::Label, IDC_LBL_TRIM_U, L"dBFS");
    Make(C::Label, IDC_LBL_FADEIN, T(S_LBL_FADEIN));
    Make(C::Edit, IDC_FADEIN, L"");
    Make(C::Label, IDC_LBL_FADEIN_U, L"ms");
    Make(C::Label, IDC_LBL_FADEOUT, T(S_LBL_FADEOUT));
    Make(C::Edit, IDC_FADEOUT, L"");
    Make(C::Label, IDC_LBL_FADEOUT_U, L"ms");

    Make(C::Group, IDC_GRP_FILTER, T(S_GRP_FILTER));
    Make(C::Check, IDC_HP, T(S_CHK_HP));
    Make(C::Edit, IDC_HP_V, L"");
    Make(C::Label, IDC_LBL_HP_U, L"Hz");
    Make(C::Check, IDC_LP, T(S_CHK_LP));
    Make(C::Edit, IDC_LP_V, L"");
    Make(C::Label, IDC_LBL_LP_U, L"Hz");
    Make(C::Label, IDC_LBL_BASS, T(S_LBL_BASS));
    Make(C::Edit, IDC_BASS, L"");
    Make(C::Label, IDC_LBL_BASS_U, L"dB");
    Make(C::Label, IDC_LBL_BASS_AT, T(S_LBL_AT));
    Make(C::Edit, IDC_BASS_F, L"");
    Make(C::Label, IDC_LBL_BASS_F, L"Hz");
    Make(C::Label, IDC_LBL_TREBLE, T(S_LBL_TREBLE));
    Make(C::Edit, IDC_TREBLE, L"");
    Make(C::Label, IDC_LBL_TREBLE_U, L"dB");
    Make(C::Label, IDC_LBL_TREBLE_AT, T(S_LBL_AT));
    Make(C::Edit, IDC_TREBLE_F, L"");
    Make(C::Label, IDC_LBL_TREBLE_F, L"Hz");
    Make(C::Label, IDC_LBL_EQ, T(S_LBL_EQ));
    Make(C::Edit, IDC_EQ, L"");
    Make(C::Hint, IDC_LBL_EQHINT, T(S_LBL_EQHINT));

    Make(C::Group, IDC_GRP_OUTPUT, T(S_GRP_OUTPUT));
    Make(C::Label, IDC_LBL_TARGET, T(S_LBL_TARGET));
    HWND target = Make(C::Combo, IDC_TARGET, L"");
    for (Str t : {S_TARGET_AUTO, S_TARGET_UVP, S_TARGET_WAV, S_TARGET_MP3})
        SendMessageW(target, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(T(t)));
    Make(C::Label, IDC_LBL_OUTDIR, T(S_LBL_OUTDIR));
    HWND outdir = Make(C::Edit, IDC_OUTDIR, L"");
    SendMessageW(outdir, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(T(S_CUE_OUTDIR)));
    Make(C::Button, IDC_BROWSE, L"…");
    Make(C::Check, IDC_OVERWRITE, T(S_CHK_OVERWRITE));
    Make(C::Label, IDC_LBL_RATE, T(S_LBL_RATE));
    HWND rate = Make(C::Combo, IDC_RATE, L"");
    SendMessageW(rate, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(T(S_RATE_ORIG)));
    for (int r : kRates) SendMessageW(rate, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Fmt(L"%d Hz", r).c_str()));
    Make(C::Label, IDC_LBL_BITRATE, T(S_LBL_BITRATE));
    HWND bitrate = Make(C::Combo, IDC_BITRATE, L"");
    for (int b : kBitrates)
        SendMessageW(bitrate, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Fmt(L"%d kbit/s", b).c_str()));
    Make(C::Label, IDC_LBL_NAME, T(S_LBL_NAME));
    HWND name = Make(C::Combo, IDC_NAME, L"");
    SendMessageW(name, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(T(S_NAME_SAME)));
    for (int i = 0; i < 5; ++i)
        SendMessageW(name, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Fmt(L"uvp.%d.000", i).c_str()));
    Make(C::Check, IDC_DTX, T(S_CHK_DTX));
    Make(C::Edit, IDC_DTX_V, L"");
    Make(C::Label, IDC_LBL_DTX_U, L"dBFS");
    Make(C::Check, IDC_SILENCE, T(S_CHK_SILENCE));

    Make(C::Button, IDC_ABOUT, T(S_BTN_INFO));
    g.progress = CreateWindowExW(0, PROGRESS_CLASSW, L"", WS_CHILD | WS_VISIBLE | PBS_SMOOTH, 0, 0, 10, 10, g.wnd,
                                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PROGRESS)), g.inst, nullptr);
    Make(C::Button, IDC_OPENDIR, T(S_BTN_OPENDIR));
    HWND conv = Make(C::Button, IDC_CONVERT, T(S_BTN_CONVERT));
    SetWindowLongPtrW(conv, GWL_STYLE, GetWindowLongPtrW(conv, GWL_STYLE) | BS_DEFPUSHBUTTON);
    g.status = CreateWindowExW(0, STATUSCLASSNAMEW, L"", WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP, 0, 0, 0, 0, g.wnd,
                               reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_STATUS)), g.inst, nullptr);

    HWND lang = Make(C::Combo, IDC_LANG, L"");
    SendMessageW(lang, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(T(S_LANG_AUTO)));
    SendMessageW(lang, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Deutsch"));
    SendMessageW(lang, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"English"));
    SetComboSel(IDC_LANG, g.langMode);
    SetWindowPos(lang, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); // first in the tab order

    for (int id : {IDC_GRP_FILES, IDC_GRP_PREVIEW, IDC_GRP_SOUND, IDC_GRP_FILTER, IDC_GRP_OUTPUT})
        SetWindowPos(Ctl(id), HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

    // Defaults
    g.suppress = true;
    ResetSound();
    SetText(IDC_DTX_V, L"-50");
    SetComboSel(IDC_PRESET, 0);
    SetComboSel(IDC_TARGET, 0);
    SetComboSel(IDC_RATE, 0);
    SetComboSel(IDC_BITRATE, kDefaultBitrate);
    SetComboSel(IDC_NAME, 0);
    EnableDependents();
    g.suppress = false;
    EnableWindow(Ctl(IDC_PLAYORIG), FALSE);
    EnableWindow(Ctl(IDC_PLAYRES), FALSE);
    EnableWindow(Ctl(IDC_OPENDIR), FALSE);
}

// Texts of controls that are set once in CreateControls(); used to switch the language at run time.
struct UiText {
    int id;
    Str text;
};
const UiText kUiTexts[] = {
    {IDC_GRP_FILES, S_GRP_FILES}, {IDC_ADD, S_BTN_ADD}, {IDC_ADDDIR, S_BTN_ADDDIR}, {IDC_REMOVE, S_BTN_REMOVE},
    {IDC_CLEAR, S_BTN_CLEAR}, {IDC_GRP_PREVIEW, S_GRP_PREVIEW}, {IDC_PLAYORIG, S_BTN_PLAYORIG},
    {IDC_PLAYRES, S_BTN_PLAYRES}, {IDC_STOP, S_BTN_STOP}, {IDC_GRP_SOUND, S_GRP_SOUND},
    {IDC_LBL_PRESET, S_LBL_PRESET}, {IDC_NORMALIZE, S_CHK_NORMALIZE}, {IDC_LBL_GAIN, S_LBL_GAIN},
    {IDC_COMPRESS, S_CHK_COMPRESS}, {IDC_LBL_RATIO, S_LBL_RATIO}, {IDC_GATE, S_CHK_GATE}, {IDC_TRIM, S_CHK_TRIM},
    {IDC_LBL_FADEIN, S_LBL_FADEIN}, {IDC_LBL_FADEOUT, S_LBL_FADEOUT}, {IDC_GRP_FILTER, S_GRP_FILTER},
    {IDC_HP, S_CHK_HP}, {IDC_LP, S_CHK_LP}, {IDC_LBL_BASS, S_LBL_BASS}, {IDC_LBL_BASS_AT, S_LBL_AT},
    {IDC_LBL_TREBLE, S_LBL_TREBLE}, {IDC_LBL_TREBLE_AT, S_LBL_AT}, {IDC_LBL_EQ, S_LBL_EQ},
    {IDC_LBL_EQHINT, S_LBL_EQHINT}, {IDC_GRP_OUTPUT, S_GRP_OUTPUT}, {IDC_LBL_TARGET, S_LBL_TARGET},
    {IDC_LBL_OUTDIR, S_LBL_OUTDIR}, {IDC_OVERWRITE, S_CHK_OVERWRITE}, {IDC_LBL_RATE, S_LBL_RATE},
    {IDC_LBL_BITRATE, S_LBL_BITRATE}, {IDC_LBL_NAME, S_LBL_NAME}, {IDC_DTX, S_CHK_DTX},
    {IDC_SILENCE, S_CHK_SILENCE}, {IDC_ABOUT, S_BTN_INFO}, {IDC_OPENDIR, S_BTN_OPENDIR},
    {IDC_CONVERT, S_BTN_CONVERT},
};

// Replaces the first n entries of a combo box and keeps its selection.
void ReplaceComboItems(int id, std::initializer_list<Str> texts) {
    HWND h = Ctl(id);
    const int sel = ComboSel(id);
    int i = 0;
    for (Str t : texts) {
        SendMessageW(h, CB_DELETESTRING, i, 0);
        SendMessageW(h, CB_INSERTSTRING, i, reinterpret_cast<LPARAM>(T(t)));
        ++i;
    }
    SetComboSel(id, sel);
}

void RetranslateUi() {
    g.suppress = true;
    for (const UiText& u : kUiTexts) SetText(u.id, T(u.text));
    const Str cols[] = {S_COL_FILE, S_COL_TYPE, S_COL_LEN, S_COL_LEVEL, S_COL_STATUS};
    for (int i = 0; i < 5; ++i) {
        LVCOLUMNW c = {};
        c.mask = LVCF_TEXT;
        c.pszText = const_cast<wchar_t*>(T(cols[i]));
        SendMessageW(g.list, LVM_SETCOLUMNW, i, reinterpret_cast<LPARAM>(&c));
    }
    ReplaceComboItems(IDC_PRESET, {S_PRESET_CUSTOM, S_PRESET_VOICE, S_PRESET_CLEAN, S_PRESET_RESET});
    ReplaceComboItems(IDC_TARGET, {S_TARGET_AUTO, S_TARGET_UVP, S_TARGET_WAV, S_TARGET_MP3});
    ReplaceComboItems(IDC_RATE, {S_RATE_ORIG});
    ReplaceComboItems(IDC_NAME, {S_NAME_SAME});
    ReplaceComboItems(IDC_LANG, {S_LANG_AUTO});
    SendMessageW(Ctl(IDC_OUTDIR), EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(T(S_CUE_OUTDIR)));
    for (int i = 0; i < int(g.items.size()); ++i) FillRow(i);
    ShowStatus();
    g.suppress = false;
    if (g.current >= 0 && !g.renderedOk) RecomputePreview(); // its error text
    else UpdateInfoLabels();
    InvalidateRect(g.wave, nullptr, FALSE);
    InvalidateRect(g.wnd, nullptr, TRUE);
}

bool IsSoundControl(int id) {
    return (id >= IDC_NORMALIZE && id <= IDC_LBL_FADEOUT_U) || (id >= IDC_HP && id <= IDC_LBL_EQHINT);
}

// Smallest window (at 96 dpi); Layout() still shows everything in it.
const int kMinWidth = 1060, kMinHeight = 662;

RECT WorkArea(HMONITOR m) {
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(m, &mi)) return mi.rcWork;
    RECT r = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    return r;
}

// Scaling so high that even the smallest window does not fit on the screen (e.g. 175 % on a
// 1080p notebook): everything is drawn a little smaller, so that every button can be reached.
int FittingDpi(int dpi, HMONITOR m) {
    const RECT wa = WorkArea(m);
    const int fit = std::min(MulDiv(96, wa.right - wa.left, kMinWidth), MulDiv(96, wa.bottom - wa.top, kMinHeight));
    return std::max(72, std::min(dpi, fit));
}

// Moves the window into the work area of its monitor, smaller if necessary.
void PlaceWindow(RECT r) {
    const RECT wa = WorkArea(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST));
    const int w = std::min(r.right - r.left, wa.right - wa.left), h = std::min(r.bottom - r.top, wa.bottom - wa.top);
    const int x = std::max(wa.left, std::min(r.left, wa.right - w)), y = std::max(wa.top, std::min(r.top, wa.bottom - h));
    SetWindowPos(g.wnd, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

void OnDpiChanged(int dpi, const RECT* suggested) {
    g.dpi = FittingDpi(dpi, suggested ? MonitorFromRect(suggested, MONITOR_DEFAULTTONEAREST)
                                      : MonitorFromWindow(g.wnd, MONITOR_DEFAULTTONEAREST));
    ApplyFonts();
    SetListColumns();
    if (suggested) PlaceWindow(*suggested);
    Layout();
}

int WindowDpi(HWND h) {
    typedef UINT(WINAPI * GetDpiForWindowFn)(HWND);
    static GetDpiForWindowFn fn = reinterpret_cast<GetDpiForWindowFn>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow")));
    if (fn) return int(fn(h));
    HDC dc = GetDC(h);
    const int d = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(h, dc);
    return d;
}

LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        g.wnd = h;
        g.dpi = FittingDpi(WindowDpi(h), MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST));
        CreateControls();
        ApplyFonts();
        SetListColumns();
        DragAcceptFiles(h, TRUE);
        ShowStatus();
        return 0;
    case WM_SIZE:
        Layout();
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mm = reinterpret_cast<MINMAXINFO*>(lp);
        mm->ptMinTrackSize.x = S(kMinWidth);
        mm->ptMinTrackSize.y = S(kMinHeight);
        return 0;
    }
    case WM_DPICHANGED:
        OnDpiChanged(HIWORD(wp), reinterpret_cast<RECT*>(lp));
        return 0;
    case WM_CTLCOLORSTATIC: {
        HDC dc = reinterpret_cast<HDC>(wp);
        const int id = GetDlgCtrlID(reinterpret_cast<HWND>(lp));
        SetBkColor(dc, RGB(0xFF, 0xFF, 0xFF));
        if (id == IDC_LBL_EQHINT || id == IDC_INFO_ORIG || id == IDC_INFO_RES)
            SetTextColor(dc, RGB(0x6E, 0x77, 0x81));
        else
            SetTextColor(dc, GetSysColor(IsWindowEnabled(reinterpret_cast<HWND>(lp)) ? COLOR_WINDOWTEXT : COLOR_GRAYTEXT));
        return reinterpret_cast<LRESULT>(g.bgBrush);
    }
    case WM_ERASEBKGND: {
        RECT rc;
        GetClientRect(h, &rc);
        FillRect(reinterpret_cast<HDC>(wp), &rc, g.bgBrush);
        PaintHeader(reinterpret_cast<HDC>(wp));
        return 1;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        PaintHeader(dc);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_DROPFILES: {
        HDROP drop = reinterpret_cast<HDROP>(wp);
        const UINT n = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
        std::vector<fs::path> paths;
        for (UINT i = 0; i < n; ++i) {
            const UINT len = DragQueryFileW(drop, i, nullptr, 0);
            std::wstring s(len, L'\0');
            DragQueryFileW(drop, i, &s[0], len + 1);
            paths.emplace_back(s);
        }
        DragFinish(drop);
        AddPaths(paths);
        return 0;
    }
    case WM_TIMER:
        if (wp == TIMER_PREVIEW) {
            RecomputePreview();
        } else if (wp == TIMER_PLAY) {
            if ((GetTickCount() - g.playStart) / 1000.0 > g.playSeconds + 0.2) {
                g.playing = 0;
                KillTimer(h, TIMER_PLAY);
            }
            InvalidateRect(g.wave, nullptr, FALSE);
        }
        return 0;
    case WM_NOTIFY: {
        const NMHDR* nh = reinterpret_cast<NMHDR*>(lp);
        if (nh->idFrom == IDC_LIST) {
            if (nh->code == LVN_ITEMCHANGED) {
                const NMLISTVIEW* nl = reinterpret_cast<const NMLISTVIEW*>(lp);
                if ((nl->uChanged & LVIF_STATE) && (nl->uNewState & LVIS_SELECTED) && nl->iItem != g.current) {
                    StopPlayback();
                    g.current = nl->iItem;
                    RecomputePreview();
                }
            } else if (nh->code == NM_DBLCLK) {
                StartPlayback(1);
            } else if (nh->code == LVN_KEYDOWN) {
                const NMLVKEYDOWN* kd = reinterpret_cast<const NMLVKEYDOWN*>(lp);
                if (kd->wVKey == VK_DELETE) RemoveSelected();
            }
        }
        return 0;
    }
    case WM_COMMAND: {
        const int id = LOWORD(wp), code = HIWORD(wp);
        switch (id) {
        case IDC_ADD: AddPaths(PickFiles()); return 0;
        case IDC_ADDDIR: {
            fs::path p;
            if (PickFolder(p)) AddPaths({p});
            return 0;
        }
        case IDC_REMOVE: RemoveSelected(); return 0;
        case IDC_CLEAR: ClearList(); return 0;
        case IDC_PLAYORIG: StartPlayback(1); return 0;
        case IDC_PLAYRES: StartPlayback(2); return 0;
        case IDC_STOP: StopPlayback(); return 0;
        case IDC_ABOUT: ShowAbout(); return 0;
        case IDC_LANG:
            if (code == CBN_SELCHANGE && !g.suppress) {
                const int sel = ComboSel(IDC_LANG);
                if (sel >= 0 && sel < 3 && sel != g.langMode) {
                    g.langMode = sel;
                    ApplyLanguageMode();
                    RetranslateUi();
                    SaveSettings();
                }
            }
            return 0;
        case IDC_CONVERT: ConvertAll(); return 0;
        case IDC_OPENDIR:
            if (!g.lastOutDir.empty())
                ShellExecuteW(h, L"open", g.lastOutDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return 0;
        case IDC_BROWSE: {
            fs::path p;
            if (PickFolder(p)) SetText(IDC_OUTDIR, p.wstring());
            return 0;
        }
        case IDC_PRESET:
            if (code == CBN_SELCHANGE && !g.suppress) {
                const int sel = ComboSel(IDC_PRESET);
                if (sel > 0) {
                    ApplyPreset(sel);
                    SchedulePreview();
                }
            }
            return 0;
        case IDC_TARGET:
            if (code == CBN_SELCHANGE) {
                for (int i = 0; i < int(g.items.size()); ++i) FillRow(i);
                SettingsChanged(false);
            }
            return 0;
        case IDC_RATE:
        case IDC_BITRATE:
        case IDC_NAME:
            if (code == CBN_SELCHANGE) SettingsChanged(false);
            return 0;
        case IDC_SILENCE:
        case IDC_DTX:
            if (code == BN_CLICKED) SettingsChanged(false);
            return 0;
        case IDC_DTX_V:
            if (code == EN_CHANGE) SettingsChanged(false);
            return 0;
        default:
            if (IsSoundControl(id) && (code == EN_CHANGE || code == BN_CLICKED)) SettingsChanged(true);
            return 0;
        }
    }
    case WM_CLOSE:
        StopPlayback();
        SaveSettings();
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

} // namespace

int fsb::RunGui(const std::vector<fs::path>& files) {
    HINSTANCE inst = GetModuleHandleW(nullptr);
    g.inst = inst;
    g.langMode = ReadLanguageSetting();
    ApplyLanguageMode();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_PROGRESS_CLASS | ICC_BAR_CLASSES |
                                                 ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);
    g.bgBrush = CreateSolidBrush(RGB(0xFF, 0xFF, 0xFF));

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WaveProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"FSBWaveView";
    RegisterClassExW(&wc);

    WNDCLASSEXW mc = {};
    mc.cbSize = sizeof(mc);
    mc.lpfnWndProc = WndProc;
    mc.hInstance = inst;
    mc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    mc.hIcon = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE));
    mc.hIconSm = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                               GetSystemMetrics(SM_CYSMICON), 0));
    mc.hbrBackground = nullptr;
    mc.lpszClassName = L"FSBUVPConvertMain";
    RegisterClassExW(&mc);

    const std::wstring title = Widen(FSB_PRODUCT_NAME) + L" " + Widen(FSB_VERSION_STRING);
    HWND w = CreateWindowExW(0, mc.lpszClassName, title.c_str(), WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                             1100, 820, nullptr, nullptr, inst, nullptr);
    if (!w) return 1;

    // Initial size for the current DPI, or the saved position.
    RECT saved;
    if (LoadSettings(&saved)) {
        RECT test = saved;
        if (MonitorFromRect(&test, MONITOR_DEFAULTTONULL)) PlaceWindow(saved);
    } else {
        RECT r;
        GetWindowRect(w, &r);
        r.right = r.left + S(1140);
        r.bottom = r.top + S(928);
        PlaceWindow(r);
    }
    ShowWindow(w, SW_SHOWDEFAULT);
    UpdateWindow(w);
    SetForegroundWindow(w);

    // Files passed on the command line (e.g. dropped onto the program icon).
    if (!files.empty()) AddPaths(files);

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0)) {
        if (!IsDialogMessageW(w, &m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    CoUninitialize();
    return 0;
}
