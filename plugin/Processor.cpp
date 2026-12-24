#include "Processor.h"

class StudioEditor : public juce::AudioProcessorEditor
{
public:
    explicit StudioEditor (StudioProcessor& p) : AudioProcessorEditor (p), processor (p), view (p.studio, p.midi, nullptr)
    {
        view.onTapes = [this] { tapesMenu(); };
        addAndMakeVisible (view);
        setResizable (true, true);
        setResizeLimits (1120, 760, 6000, 4000);
        setSize (p.windowSize.x, p.windowSize.y);
        p.onRestored = [this] { view.reload(); report(); };
        report();
    }
    ~StudioEditor() override { processor.onRestored = nullptr; }
    void resized() override { view.setBounds (getLocalBounds()); processor.windowSize = { getWidth(), getHeight() }; }

private:
    void report()
    {
        view.deviceNote = processor.problem.isNotEmpty() ? processor.problem : "Tapes for this song are kept in " + processor.store.folder.getFullPathName();
    }
    void tapesMenu()
    {
        juce::PopupMenu m;
        const auto lost = processor.studio.lostTapes();
        m.addSectionHeader ("Tapes are kept in " + processor.store.folder.getFullPathName());
        m.addItem ("Keep them in another folder, such as this song's...", [this] { choose ("Folder for this song's tapes", [this] (juce::File f)
        {
            view.say (processor.keepTapesIn (f) ? "Tapes copied to " + f.getFullPathName() + ". Save the song to remember this." : processor.problem); report();
        }); });
        m.addItem ("Show the folder", processor.store.folder.isDirectory(), false, [this] { processor.store.folder.revealToUser(); });
        m.addItem (lost.isEmpty() ? "No tapes are missing" : "Look for " + juce::String (lost.size()) + " missing...", ! lost.isEmpty(), false, [this] { choose ("Folder with the missing tapes", [this] (juce::File f)
        {
            const int n = processor.lookForTapes (f); const auto left = processor.studio.lostTapes().size();
            if (left == 0) processor.problem = {};
            view.reload(); view.say (juce::String (n) + " found, " + juce::String (left) + " still missing"); report();
        }); });
        m.showMenuAsync (juce::PopupMenu::Options().withParentComponent (this));
    }
    void choose (const juce::String& title, std::function<void (juce::File)> then)
    {
        chooser = std::make_unique<juce::FileChooser> (title, processor.store.folder);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [then] (const juce::FileChooser& c) { if (c.getResult() != juce::File()) then (c.getResult()); });
    }

    StudioProcessor& processor;
    MainView view;
    std::unique_ptr<juce::FileChooser> chooser;
};

juce::AudioProcessorEditor* StudioProcessor::createEditor() { return new StudioEditor (*this); }

#ifdef JucePlugin_Name
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new StudioProcessor (JucePlugin_IsSynth != 0); }
#endif
