#include "Splash.h"
#include <SplashData.h>
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dwmapi.h>
#include <shellscalingapi.h>
#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>
#pragma comment (lib, "dwmapi.lib")
#pragma comment (lib, "shcore.lib")
#pragma comment (lib, "windowscodecs.lib")
#pragma comment (lib, "ole32.lib")

/** Windows' own decoder also does the scaling. JUCE's took over 100 ms a picture when not on the message thread. */
juce::Image Splash::deck (int picture, int w, int h)
{
    using Microsoft::WRL::ComPtr;
    int size = 0; const auto name = "deck" + juce::String (picture).paddedLeft ('0', 2) + "_jpg";
    auto* data = splashdata::getNamedResource (name.toRawUTF8(), size);
    const bool com = SUCCEEDED (CoInitializeEx (nullptr, COINIT_MULTITHREADED)); juce::Image i;
    {
        ComPtr<IWICImagingFactory> f; ComPtr<IWICStream> in; ComPtr<IWICBitmapDecoder> d; ComPtr<IWICBitmapFrameDecode> frame; ComPtr<IWICFormatConverter> c; ComPtr<IWICBitmapScaler> z;
        if (data != nullptr && SUCCEEDED (CoCreateInstance (CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (&f))) && SUCCEEDED (f->CreateStream (&in))
            && SUCCEEDED (in->InitializeFromMemory (reinterpret_cast<BYTE*> (const_cast<char*> (data)), (DWORD) size)) && SUCCEEDED (f->CreateDecoderFromStream (in.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &d))
            && SUCCEEDED (d->GetFrame (0, &frame)) && SUCCEEDED (f->CreateFormatConverter (&c)) && SUCCEEDED (c->Initialize (frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))
            && SUCCEEDED (f->CreateBitmapScaler (&z)) && SUCCEEDED (z->Initialize (c.Get(), (UINT) w, (UINT) h, WICBitmapInterpolationModeFant)))
        {
            juce::Image made (juce::Image::ARGB, w, h, true, juce::SoftwareImageType()); { juce::Image::BitmapData b (made, juce::Image::BitmapData::writeOnly); if (SUCCEEDED (z->CopyPixels (nullptr, (UINT) b.lineStride, (UINT) (b.lineStride * h), b.data))) i = made; }
        }
    }
    if (com) CoUninitialize();
    return i;
}

juce::Image Splash::words (const juce::String& version, float scale)
{
    const juce::Colour paper { 0xfff7f3e6 }, ink { 0xff201d1b }, brown { 0xff4a2a1d }, red { 0xffc62a1c };
    const juce::Font regular { juce::FontOptions (juce::Typeface::createSystemTypefaceFor (splashdata::CabinRegular_ttf, splashdata::CabinRegular_ttfSize)) },
                     bold { juce::FontOptions (juce::Typeface::createSystemTypefaceFor (splashdata::CabinBold_ttf, splashdata::CabinBold_ttfSize)) };
    const int h = height - deckHeight;
    juce::Image i (juce::Image::ARGB, juce::roundToInt (width * scale), juce::roundToInt (h * scale), true, juce::SoftwareImageType());
    juce::Graphics g (i); g.addTransform (juce::AffineTransform::scale (scale)); g.fillAll (paper);
    g.setColour (brown); g.fillRect (0, 0, width, 4);                 // a length of tape between the picture and the words
    auto r = juce::Rectangle<int> (0, 4, width, h - 4).reduced (32, 0); r.removeFromTop (18);
    auto right = r.removeFromRight (206);
    g.setColour (ink); g.setFont (bold.withHeight (35)); g.drawText ("Instruments from", r.removeFromTop (36), juce::Justification::centredLeft); g.drawText ("the age of tape", r.removeFromTop (36), juce::Justification::centredLeft);
    r.removeFromTop (8); g.setFont (regular.withHeight (17));
    for (auto* t : { "Software instruments for Windows, after the oscillators, tape machines", "and scraped pianos of 1960s electronic sound. They\xe2\x80\x99re all free." })
        g.drawText (juce::String::fromUTF8 (t), r.removeFromTop (21), juce::Justification::centredLeft);
    right.removeFromTop (4); g.setFont (bold.withHeight (22)); g.setColour (red); g.drawText ("Radiophonic Studio", right.removeFromTop (28), juce::Justification::centredRight);
    g.setColour (ink); g.setFont (regular.withHeight (16)); g.drawText ("Version " + version, right.removeFromTop (20), juce::Justification::centredRight);
    g.drawText ("Made by Stephen Hobley", right.removeFromTop (20), juce::Justification::centredRight);
    g.setColour (ink.withAlpha (0.72f)); g.setFont (regular.withHeight (13));
    g.drawText ("An independent tribute, not made or endorsed by the BBC.", juce::Rectangle<int> (32, h - 28, width - 64, 16), juce::Justification::centredLeft);
    return i;
}

namespace
{
/** Copies a picture to the window, dot for dot. */
void show (HDC to, const juce::Image& i, int top)
{
    if (! i.isValid()) return;
    const juce::Image::BitmapData d (i, juce::Image::BitmapData::readOnly);
    BITMAPINFO b {}; b.bmiHeader.biSize = sizeof (b.bmiHeader); b.bmiHeader.biWidth = d.lineStride / 4; b.bmiHeader.biHeight = -d.height; b.bmiHeader.biPlanes = 1; b.bmiHeader.biBitCount = 32;
    SetDIBitsToDevice (to, 0, top, (DWORD) d.width, (DWORD) d.height, 0, 0, 0, (UINT) d.height, d.data, &b, DIB_RGB_COLORS);
}
LRESULT CALLBACK handle (HWND w, UINT m, WPARAM a, LPARAM b)
{
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m == WM_LBUTTONUP || m == WM_CLOSE) { if (auto* s = reinterpret_cast<Splash*> (GetWindowLongPtrW (w, GWLP_USERDATA))) s->press(); return 0; }
    if (m == WM_ERASEBKGND) return 1;
    return DefWindowProcW (w, m, a, b);
}
}

Splash::Splash (const juce::String& version)
{
    // The middle of the screen the pointer is on, at that screen's scale.
    const auto before = SetThreadDpiAwarenessContext (DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    POINT p {}; GetCursorPos (&p); const auto screen = MonitorFromPoint (p, MONITOR_DEFAULTTOPRIMARY); MONITORINFO about { sizeof (MONITORINFO), {}, {}, 0 }; GetMonitorInfoW (screen, &about);
    UINT dpi = 96, same = 96; GetDpiForMonitor (screen, MDT_EFFECTIVE_DPI, &dpi, &same); if (before != nullptr) SetThreadDpiAwarenessContext (before);
    const auto r = about.rcWork; const float scale = juce::jmin ((float) dpi / 96.0f, 0.95f * (float) (r.right - r.left) / width, 0.95f * (float) (r.bottom - r.top) / height);
    auto text = words (version, scale);
    const int w = text.getWidth(), h = juce::roundToInt (deckHeight * scale) + text.getHeight();
    thread = std::thread ([this, text, at = juce::Rectangle<int> ((r.left + r.right - w) / 2, (r.top + r.bottom - h) / 2, w, h)] { run (text, at); });
}
Splash::~Splash() { dismiss(); if (thread.joinable()) thread.join(); }
void Splash::dismiss() { leave = true; }
void Splash::finish (int shownForMs) { until = (juce::uint32) juce::jmax (1, shownForMs); }

void Splash::run (juce::Image text, juce::Rectangle<int> at)
{
    SetThreadDpiAwarenessContext (DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW c {}; c.lpfnWndProc = handle; c.hInstance = GetModuleHandleW (nullptr); c.lpszClassName = L"RadiophonicStudioLoading"; c.hCursor = LoadCursorW (nullptr, MAKEINTRESOURCEW (32512)); RegisterClassW (&c);
    const HWND w = CreateWindowExW (WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED, c.lpszClassName, L"Radiophonic Studio is loading", WS_POPUP, at.getX(), at.getY(), at.getWidth(), at.getHeight(), nullptr, nullptr, c.hInstance, nullptr);
    if (w != nullptr)
    {
        SetWindowLongPtrW (w, GWLP_USERDATA, reinterpret_cast<LONG_PTR> (this));
        const DWORD rounded = 2; DwmSetWindowAttribute (w, 33 /* corners, on Windows 11 */, &rounded, sizeof (rounded));
        SetLayeredWindowAttributes (w, 0, 255, LWA_ALPHA);
        BOOL moves = TRUE; SystemParametersInfoW (SPI_GETCLIENTAREAANIMATION, 0, &moves, 0);       // some people switch movement off in Windows
        const int split = at.getHeight() - text.getHeight(); const auto began = juce::Time::getMillisecondCounter(); int last = -1, fade = 255;
        while (! leave && fade > 0)
        {
            MSG m; while (PeekMessageW (&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW (&m);
            const auto age = juce::Time::getMillisecondCounter() - began; const int now = moves ? (int) (age * perSecond / 1000) : 0;
            if (now != last)
            {
                const auto picture = deck (now % pictures, at.getWidth(), split);
                const auto all = [&] { const HDC to = GetDC (w); show (to, picture, 0); if (last < 0) show (to, text, split); ReleaseDC (w, to); };
                if (last < 0) { all(); ShowWindow (w, SW_SHOWNOACTIVATE); }        // drawn before it is seen, and again in case that was lost
                all();
                last = now; ++shown;
            }
            if (const auto u = until.load(); u != 0 && age >= u) { fade -= moves ? 24 : 255; SetLayeredWindowAttributes (w, 0, (BYTE) juce::jmax (0, fade), LWA_ALPHA); }
            MsgWaitForMultipleObjects (0, nullptr, FALSE, 12, QS_ALLINPUT);
        }
        DestroyWindow (w);
    }
    open = false;
}
