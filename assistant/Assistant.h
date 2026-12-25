#pragma once
#include "Server.h"
#include <random>

/** Lets an AI assistant on this computer work the studio's controls, when a person switches it on. App only. Message thread. */
class Assistant : private juce::Timer
{
public:
    const int port;
    assistant::Tools tools;

    Assistant (Studio& s, const juce::String& savedKey, const juce::String& version, int where = 47163) : port (where), tools (s), key (savedKey.length() == 32 ? savedKey : freshKey()), protocol (port, key, version, [this] (const juce::String& n, const juce::var& a) { lastCall = juce::Time::getMillisecondCounter(); return tools.call (n, a); }) { startTimerHz (30); }
    ~Assistant() override { stopTimer(); server.reset(); }

    /** Shows what it does in the window. */
    template <typename View> void showIn (View& v)
    {
        auto& w = tools.window; w.say = [&v] (juce::String t) { v.say (t); }; w.page = [&v] (int i) { v.showPage (i); }; w.point = [&v] (juce::String id) { return v.point (id); };
        w.choose = [&v] (int m) { v.choose (m); }; w.shelf = [&v] { v.refreshShelf(); }; w.project = [&v] { return v.project; }; v.assistantState = [this] { return ! isOn() ? 0 : isWorking() ? 2 : 1; };
    }
    bool isOn() const { return server != nullptr; }
    bool isWorking() const { return isOn() && (tools.working > 0 || (lastCall != 0 && juce::Time::getMillisecondCounter() - lastCall < 700)); }
    bool turn (bool on, juce::String& why)
    {
        if (on == isOn()) return true;
        if (! on) { server.reset(); return true; }
        auto x = std::make_unique<assistant::Server> (tools, protocol);
        if (! x->start (port)) { why = "Another program is using the assistant's connection (port " + juce::String (port) + "). Is the studio open twice?"; return false; }
        server = std::move (x); return true;
    }
    juce::String getKey() const { return key; }
    juce::String address() const { return "http://127.0.0.1:" + juce::String (port) + "/mcp"; }
    juce::String claudeCommand() const { return "claude mcp add --scope user --transport http radiophonic-studio " + address() + " --header \"Authorization: Bearer " + key + "\""; }
    juce::String details() const { return juce::JSON::toString (assistant::object ({ { "mcpServers", assistant::object ({ { "radiophonic-studio", assistant::object ({ { "type", "http" }, { "url", address() }, { "headers", assistant::object ({ { "Authorization", "Bearer " + key } }) } }) } }) } })); }

private:
    static juce::String freshKey() { std::random_device d; juce::String k; for (int i = 0; i < 4; ++i) k << juce::String::toHexString ((int) d()).paddedLeft ('0', 8); return k; }
    void timerCallback() override { tools.tick(); }
    std::atomic<juce::uint32> lastCall { 0 };
    const juce::String key; const assistant::Protocol protocol; std::unique_ptr<assistant::Server> server;
};
