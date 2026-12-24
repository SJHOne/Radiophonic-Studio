#pragma once
#include "TapeStore.h"

/** The app's safety copy of unsaved work, in a folder of its own: the user's projects are never touched.
    A session's copy goes once its work is saved or knowingly discarded, so one that is still there at the next start
    belongs to a session that ended badly. Message thread, apart from the writing. In a host the song does this job. */
class Autosave
{
public:
    static juce::File defaultFolder() { return juce::File::getSpecialLocation (juce::File::windowsLocalAppData).getChildFile ("Radiophonic Studio").getChildFile ("Autosave"); }

    int seconds = 60;                                    // between copies, while there is something to copy
    std::function<juce::File()> project;                 // where the work was last saved, if it was
    std::function<void (juce::String)> onProblem;

    explicit Autosave (Studio& s, const juce::File& where = defaultFolder())
        : studio (s), base (where), folder (base.getChildFile ("session-" + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S-") + juce::Uuid().toString().substring (0, 6))) {}
    ~Autosave() { while (pool.getNumJobs() > 0) juce::Thread::sleep (2); }      // finish what was asked, above all clearing up

    /** Call about once a second. */
    void check()
    {
        report();
        if (! studio.changedSinceSave)
        {
            waiting = false;
            if (live) clear();
            return;
        }
        const auto now = juce::Time::getMillisecondCounter();
        if (! waiting) { waiting = true; since = now; }
        if (now - since >= (juce::uint32) seconds * 1000 && pool.getNumJobs() == 0) { since = now; copyNow(); }
    }

    /** Knobs, marks and names are noted at once; tapes, which never change once made, are written in the background. */
    void copyNow()
    {
        auto xml = std::make_shared<juce::XmlElement> ("radiophonicStudio"); auto tapes = std::make_shared<std::vector<tape::Strip>>(); juce::String error;
        if (! studio.lostTapes().isEmpty()) return;
        if (! studio.toXml (*xml, [&] (juce::XmlElement&, const juce::String&, const tape::Strip& s, juce::String&) { tapes->push_back (s); return true; }, error)) return;
        if (project) xml->setAttribute ("autosavedFrom", project().getFullPathName());
        live = true;
        pool.addJob ([this, xml, tapes] { write (*xml, *tapes); });
    }

    /** The user has finished with this session's work: saved it, or chosen to discard it. */
    void clear()
    {
        live = false;
        pool.addJob ([this, f = folder] { written.clear(); lastText.clear(); f.deleteRecursively(); const juce::ScopedLock l (lock); at = {}; });
    }
    void wait() { while (pool.getNumJobs() > 0) juce::Thread::sleep (2); report(); }

    /** "Autosaved 21:43", or nothing. */
    juce::String note() const { const juce::ScopedLock l (lock); return at == juce::Time() ? juce::String() : "Autosaved " + at.formatted ("%H:%M"); }

    // What an earlier session left behind -------------------------------------------------------------

    struct Leftover { juce::File folder, project; juce::Time when; };
    /** Newest first. */
    std::vector<Leftover> leftovers() const
    {
        std::vector<Leftover> found;
        for (auto& f : base.findChildFiles (juce::File::findDirectories, false, "session-*"))
        {
            const auto file = f.getChildFile ("project.xml");
            if (f == folder || ! file.existsAsFile()) continue;
            const auto xml = juce::parseXML (file); const auto from = xml != nullptr ? xml->getStringAttribute ("autosavedFrom") : juce::String();
            found.push_back ({ f, juce::File::isAbsolutePath (from) ? juce::File (from) : juce::File(), file.getLastModificationTime() });
        }
        std::sort (found.begin(), found.end(), [] (auto& a, auto& b) { return a.when > b.when; });
        return found;
    }
    /** Its work is now open here: carry on in the same folder, so that it is never without a copy. */
    void adopt (const Leftover& x)
    {
        if (live) { clear(); wait(); }
        pool.addJob ([this] { written.clear(); lastText.clear(); }); wait();
        folder = x.folder; live = true;
    }
    void remove (const Leftover& x) { if (x.folder.isAChildOf (base) && x.folder != folder) x.folder.deleteRecursively(); }

private:
    void write (juce::XmlElement& xml, const std::vector<tape::Strip>& tapes)
    {
        juce::String error; TapeStore store; store.folder = folder;
        std::vector<std::pair<tape::Strip, juce::String>> now; juce::StringArray used; size_t n = 0;
        if (! folder.createDirectory()) { finished ("could not create " + folder.getFullPathName()); return; }
        for (auto* e : xml.getChildIterator())
        {
            if (! (e->hasTagName ("machine") || e->hasTagName ("shelf")) || n >= tapes.size()) continue;
            const auto& s = tapes[n++];
            // Most tapes are the same as last time, and need not even be read.
            const auto same = std::find_if (written.begin(), written.end(), [&] (auto& w) { return w.first.sharesAllWith (s) && (w.second.isEmpty() || folder.getChildFile (w.second).existsAsFile()); });
            if (same != written.end())
            {
                e->setAttribute ("length", juce::String (s.length())); e->setAttribute ("loop", s.isLoop());
                if (same->second.isNotEmpty()) e->setAttribute ("file", same->second);
            }
            else if (! store.write (*e, s, error)) { finished (error); return; }
            now.emplace_back (s, e->getStringAttribute ("file")); used.add (now.back().second);
        }
        written = std::move (now);
        const auto text = xml.toString();
        if (text != lastText)
        {
            if (! xml.writeTo (folder.getChildFile ("project.xml"))) { finished ("could not write in " + folder.getFullPathName()); return; }      // replaces the old one only when complete
            lastText = text;
        }
        for (auto& f : folder.findChildFiles (juce::File::findFiles, false, "tape-*")) if (! used.contains (f.getFileName())) f.deleteFile();
        finished ({});
    }
    void finished (const juce::String& error)
    {
        const juce::ScopedLock l (lock);
        if (error.isEmpty()) { at = juce::Time::getCurrentTime(); told = false; } else problem = error;
    }
    void report()
    {
        juce::String p; { const juce::ScopedLock l (lock); if (problem.isNotEmpty() && ! told) { p = problem; told = true; } problem.clear(); }
        if (p.isNotEmpty() && onProblem) onProblem ("Autosave failed: " + p + ". Save the project yourself.");
    }

    Studio& studio; const juce::File base; juce::File folder;
    bool live = false, waiting = false; juce::uint32 since = 0;
    juce::CriticalSection lock; juce::Time at; juce::String problem; bool told = false;
    std::vector<std::pair<tape::Strip, juce::String>> written; juce::String lastText;       // writing thread only
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("Autosave").withNumberOfThreads (1).withDesiredThreadPriority (juce::Thread::Priority::low) };
};
