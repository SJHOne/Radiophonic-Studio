#include <juce_audio_devices/juce_audio_devices.h>
#include <iostream>

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::AudioDeviceManager manager;
    for (auto* type : manager.getAvailableDeviceTypes())
    {
        type->scanForDevices();
        std::cout << type->getTypeName() << '\n';
        for (bool input : { true, false })
            for (auto& name : type->getDeviceNames (input))
                std::cout << (input ? "   in   " : "   out  ") << name << '\n';
    }
    std::cout << "MIDI inputs\n";
    for (auto& d : juce::MidiInput::getAvailableDevices()) std::cout << "   " << d.name << '\n';
}
