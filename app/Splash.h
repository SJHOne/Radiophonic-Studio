#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <thread>

/** The loading window: a tape deck at work over the studio's name and version. Its pictures are made by art/render.py and art/splash.py.
    It has a thread of its own, so the spools go on turning while the studio is busy opening the audio interface.
    A click puts it away. It never takes the keyboard. */
class Splash
{
public:
    explicit Splash (const juce::String& version);
    ~Splash();
    /** The studio is ready. The window stays until it has been up for this long altogether, then fades. */
    void finish (int shownForMs = 2600);
    /** Puts it away now, as when there is a question to answer. */
    void dismiss();
    void press() { clicked = true; dismiss(); }
    bool wasPressed() const { return clicked; }
    bool isOpen() const { return open; }
    int picturesShown() const { return shown; }

    static constexpr int width = 760, deckHeight = 304, height = 494, pictures = 36, perSecond = 24;
    static juce::Image deck (int picture, int w, int h);
    static juce::Image words (const juce::String& version, float scale);      // the part under the deck

private:
    void run (juce::Image, juce::Rectangle<int>);
    std::atomic<bool> open { true }, leave { false }, clicked { false }; std::atomic<int> shown { 0 }; std::atomic<juce::uint32> until { 0 };
    std::thread thread;
};
