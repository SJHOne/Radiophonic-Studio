#include "Splash.h"

/** Usage: splash_test folder. Opens the loading window, keeps the message thread busy as the audio interface does, and sees that the spools go on turning.
    Also writes what the window shows, at two sizes, for looking at. */
class SplashTest : public juce::JUCEApplication, private juce::Timer
{
public:
    const juce::String getApplicationName() override { return "splash_test"; }
    const juce::String getApplicationVersion() override { return "1"; }
    void initialise (const juce::String& args) override
    {
        folder = juce::File (args.unquoted()); folder.createDirectory();
        for (float scale : { 1.0f, 2.0f })
        {
            const auto text = Splash::words (RS_VERSION, scale); juce::Image all (juce::Image::RGB, text.getWidth(), juce::roundToInt (Splash::height * scale), true, juce::SoftwareImageType());
            { juce::Graphics g (all);
            const int split = juce::roundToInt (Splash::deckHeight * scale); g.drawImageAt (Splash::deck (9, text.getWidth(), split), 0, 0); g.drawImageAt (text, 0, split); }
            const auto f = folder.getChildFile ("splash " + juce::String (scale, 0) + ".png"); f.deleteFile(); juce::FileOutputStream out (f); juce::PNGImageFormat().writeImageToStream (all, out);
        }
        for (int i = 0; i < Splash::pictures; ++i) { const auto d = Splash::deck (i, 760, 304); check (d.isValid() && d.getPixelAt (4, 4).getBlue() > 150, "picture " + juce::String (i) + " is there"); }
        began = juce::Time::getMillisecondCounter(); splash = std::make_unique<Splash> (RS_VERSION); check (juce::Time::getMillisecondCounter() - began < 500, "opening it takes little time");
        juce::Thread::sleep (1500);                                      // busy: no messages are handled
        check (splash->picturesShown() >= 28, "the spools turn while the program is busy: " + juce::String (splash->picturesShown()) + " pictures in 1.5 s");
        check (splash->isOpen(), "it stays until told"); splash->finish(); startTimer (20);
    }
    void timerCallback() override
    {
        const auto age = juce::Time::getMillisecondCounter() - began;
        if (splash->isOpen() && age < 6000) return;
        if (splash->wasPressed()) log << "someone clicked it, so its times mean nothing: run this again\n";
        check (age > 2500 && age < 4500, "it goes after its time: " + juce::String ((int) age) + " ms"); stopTimer();
        splash = std::make_unique<Splash> (RS_VERSION); juce::Thread::sleep (300); splash->dismiss(); juce::Thread::sleep (200); check (! splash->isOpen(), "it goes at once when dismissed");
        splash = std::make_unique<Splash> (RS_VERSION); splash.reset(); check (true, "it can be taken away before it has opened");
        folder.getChildFile ("report.txt").replaceWithText (log); setApplicationReturnValue (failures != 0); quit();
    }
    void shutdown() override { splash.reset(); }
private:
    void check (bool ok, const juce::String& what) { log << (ok ? "ok    " : "FAIL  ") << what << "\n"; if (! ok) ++failures; }
    juce::File folder; juce::String log; int failures = 0; juce::uint32 began = 0; std::unique_ptr<Splash> splash;
};
START_JUCE_APPLICATION (SplashTest)
