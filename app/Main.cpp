#include <juce_audio_utils/juce_audio_utils.h>

/** Empty shell: proves the build and lets the audio device be chosen. The tape bench arrives in phase 2. */
class MainView : public juce::Component
{
public:
    MainView()
    {
        devices.initialiseWithDefaultDevices (2, 2);
        addAndMakeVisible (selector);
        setSize (640, 520);
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
    }
    void resized() override { selector.setBounds (getLocalBounds().reduced (12)); }

private:
    juce::AudioDeviceManager devices;
    juce::AudioDeviceSelectorComponent selector { devices, 0, 2, 0, 2, true, false, false, false };
};

class StudioApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    void initialise (const juce::String&) override      { window = std::make_unique<Window>(); }
    void shutdown() override                            { window.reset(); }

private:
    struct Window : juce::DocumentWindow
    {
        Window() : DocumentWindow (JUCE_APPLICATION_NAME_STRING, juce::Colours::darkgrey, allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainView(), true);
            setResizable (true, false);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        void closeButtonPressed() override { JUCEApplication::getInstance()->systemRequestedQuit(); }
    };
    std::unique_ptr<Window> window;
};

START_JUCE_APPLICATION (StudioApp)
