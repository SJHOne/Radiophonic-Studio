#pragma once
#include "Studio.h"

/** Tapes as files named after their contents, for sessions that a host saves. A file is never changed once
    written, so older versions of a song, and copies of a plugin, can share them safely. Message thread. */
class TapeStore
{
public:
    static juce::File defaultFolder() { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Radiophonic Studio").getChildFile ("Cubase tapes"); }

    juce::File folder = defaultFolder();                 // where new tapes are written

    bool write (juce::XmlElement& xml, const tape::Strip& s, juce::String& error) const
    {
        const auto x = Studio::soundOn (s);
        xml.setAttribute ("length", juce::String (s.length()));
        xml.setAttribute ("loop", s.isLoop());
        if (x.empty()) return true;
        const auto name = nameFor (x);
        const auto file = folder.getChildFile (name);
        xml.setAttribute ("file", name);
        if (file.getSize() > (juce::int64) (x.size() * sizeof (float))) return true;
        if (! folder.createDirectory()) { error = "Could not create " + folder.getFullPathName(); return false; }
        const auto part = folder.getChildFile (name + "." + juce::Uuid().toString() + ".part");
        if (! Studio::writeRaw (part, x, error)) { part.deleteFile(); return false; }
        if (part.moveFileTo (file)) return true;
        part.deleteFile();
        if (file.existsAsFile()) return true;            // another copy of the plugin got there first
        error = "Could not write " + file.getFullPathName();
        return false;
    }

    /** False if the tape cannot be found or read in any of the folders. */
    static bool read (const juce::XmlElement& xml, const juce::Array<juce::File>& folders, tape::Strip& s)
    {
        juce::String error;
        for (auto& f : folders) if (f != juce::File() && Studio::readStrip (f, xml, s, error)) return true;
        return false;
    }

private:
    static juce::String nameFor (const std::vector<float>& x)
    {
        uint64_t a = 0xcbf29ce484222325ull, b = 0x9e3779b97f4a7c15ull ^ x.size();
        for (float f : x)
        {
            uint32_t v; std::memcpy (&v, &f, 4);
            a = (a ^ v) * 0x100000001b3ull;
            b = (b + v) * 0xff51afd7ed558ccdull; b ^= b >> 32;
        }
        return "tape-" + juce::String::toHexString ((juce::int64) a).paddedLeft ('0', 16) + juce::String::toHexString ((juce::int64) b).paddedLeft ('0', 16) + ".wav";
    }
};
