#include "Assistant.h"
#include "Starters.h"
#include <deque>
#include <iostream>
#include <thread>
using assistant::object;

/** One thread is the studio's desk, with sound running (faster than real time); another is a program that sends it requests. */
static int failures = 0;
static void check (bool ok, const juce::String& what, const juce::String& got = {}) { std::cout << (ok ? "ok    " : "FAIL  ") << what << (got.isEmpty() ? juce::String() : "  (" + got.substring (0, 400) + ")") << std::endl; if (! ok) ++failures; }
/** One of a list, or nothing if there is no such list: a var's own [0] crashes, which would hide why the reply was wrong. */
static juce::var nth (const juce::var& list, int i) { const auto* a = list.getArray(); return a != nullptr && juce::isPositiveAndBelow (i, a->size()) ? a->getReference (i) : juce::var(); }
static void near (double got, double want, double tol, const juce::String& what) { check (std::abs (got - want) <= tol, what, juce::String (got, 3)); }

struct Desk
{
    Studio s; assistant::Tools tools { s }; const int port; const juce::String key = "test-key"; assistant::Protocol protocol; std::unique_ptr<assistant::Server> server;
    std::mutex lock; std::deque<std::function<void()>> queue; std::atomic<double> clock { 0 }; std::atomic<bool> stuck { false }; juce::String said; int page = -1; juce::StringArray ringed;
    juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("radiophonic-assistant-" + juce::Uuid().toString());      // its own, as the groups run side by side

    explicit Desk (int p) : port (p), protocol (p, key, "1.0", [this] (const juce::String& n, const juce::var& a) { return tools.call (n, a); })
    {
        s.prepare (48000); s.master = 1; tools.folder = folder; tools.now = [this] { return clock.load(); };
        tools.post = [this] (std::function<void()> f) { const std::lock_guard<std::mutex> l (lock); queue.push_back (std::move (f)); };
        tools.window.say = [this] (juce::String t) { said = t; }; tools.window.page = [this] (int i) { page = i; }; tools.window.point = [this] (juce::String id) { ringed.add (id); return true; };
        server = std::make_unique<assistant::Server> (tools, protocol);
    }
    ~Desk() { server.reset(); folder.deleteRecursively(); }
    void work (const std::function<bool()>& finished, double speed)
    {
        std::vector<float> l (480), r (480), in (480); float* out[] = { l.data(), r.data() }; const float* ip[] = { in.data() }; int64_t n = 0; auto from = juce::Time::getMillisecondCounterHiRes();
        while (! finished())
        {
            std::deque<std::function<void()>> waiting; { const std::lock_guard<std::mutex> k (lock); if (! stuck) waiting.swap (queue); } for (auto& f : waiting) f();      // only these, so that the sound always gets its turn
            s.process (ip, 1, out, 2, 480); if (++n % 3 == 0) { s.tick(); tools.tick(); } clock = (double) n / 100;
            const double ahead = (double) n * 10 / speed - (juce::Time::getMillisecondCounterHiRes() - from); if (ahead > 2) juce::Thread::sleep (1); if (ahead < -20) from -= ahead;      // held up: lose the time, rather than rush through it while the client waits its turn
        }
    }
    /** For the test's own looking and touching, in the desk's own time. */
    void at (std::function<void()> f) { juce::WaitableEvent e; tools.post ([&] { f(); e.signal(); }); e.wait (-1); }
};

struct Client
{
    Desk& d; int next = 1; explicit Client (Desk& x) : d (x) {}
    juce::String raw (const juce::String& sent, int& status)
    {
        juce::StreamingSocket c; status = 0; if (! c.connect ("127.0.0.1", d.port, 2000)) return {}; c.write (sent.toRawUTF8(), (int) sent.getNumBytesAsUTF8());
        juce::MemoryBlock got; char part[4096]; for (;;) { if (c.waitUntilReady (true, 60000) != 1) break; const int n = c.read (part, sizeof (part), false); if (n <= 0) break; got.append (part, (size_t) n); }
        const auto all = got.toString(); status = all.fromFirstOccurrenceOf (" ", false, false).getIntValue(); return all.fromFirstOccurrenceOf ("\r\n\r\n", false, false);
    }
    juce::String host() const { return "Host: 127.0.0.1:" + juce::String (d.port) + "\r\n"; }
    juce::String auth() const { return "Authorization: Bearer " + d.key + "\r\n"; }
    juce::var post (const juce::var& m, int& status, const juce::String& headers = {}) { const auto body = m.isString() ? m.toString() : juce::JSON::toString (m, true); return juce::JSON::parse (raw ("POST /mcp HTTP/1.1\r\n" + host() + auth() + headers + "Content-Type: application/json\r\nContent-Length: " + juce::String (body.getNumBytesAsUTF8()) + "\r\n\r\n" + body, status)); }
    juce::var message (const juce::String& method, const juce::var& params = {}) { return object ({ { "jsonrpc", "2.0" }, { "id", next++ }, { "method", method }, { "params", params } }); }
    bool ok = false; juce::String text;
    /** Calls a tool with arguments written as JSON; ok says how it went. */
    juce::var tool (const juce::String& name, const juce::String& arguments = "{}")
    {
        int status = 0; const auto a = juce::JSON::parse (arguments); if (a.getDynamicObject() == nullptr) check (false, "the test's own JSON", arguments);
        const auto r = post (message ("tools/call", object ({ { "name", name }, { "arguments", a } })), status)["result"]; text = nth (r["content"], 0)["text"].toString(); ok = status == 200 && ! (bool) r["isError"] && text.isNotEmpty(); return juce::JSON::parse (text);
    }
    void must (const juce::String& name, const juce::String& a) { tool (name, a); if (! ok) check (false, name + " " + a, text); }
    void mustNot (const juce::String& name, const juce::String& a, const juce::String& why) { tool (name, a); check (! ok && text.containsIgnoreCase (why), "refused: " + name + " " + a, text); }
};

static void connection (Desk& d, Client& c)
{
    int status = 0; const juce::String body = R"({"jsonrpc":"2.0","id":1,"method":"ping"})", tail = "Content-Length: " + juce::String (body.length()) + "\r\n\r\n" + body;
    c.raw ("POST /mcp HTTP/1.1\r\n" + c.host() + c.auth() + tail, status); check (status == 200, "a proper request", juce::String (status));
    c.raw ("POST /mcp HTTP/1.1\r\n" + c.host() + tail, status); check (status == 401, "no key", juce::String (status));
    c.raw ("POST /mcp HTTP/1.1\r\n" + c.host() + "Authorization: Bearer nonsense\r\n" + tail, status); check (status == 401, "the wrong key", juce::String (status));
    c.raw ("POST /mcp HTTP/1.1\r\n" + c.host() + c.auth() + "Origin: https://example.com\r\n" + tail, status); check (status == 403, "a web page", juce::String (status));
    c.raw ("POST /mcp HTTP/1.1\r\nHost: example.com\r\n" + c.auth() + tail, status); check (status == 403, "a name that has been made to point here", juce::String (status));
    c.raw ("GET /mcp HTTP/1.1\r\n" + c.host() + c.auth() + "\r\n", status); check (status == 405, "GET", juce::String (status)); c.raw ("DELETE /mcp HTTP/1.1\r\n" + c.host() + c.auth() + "\r\n", status); check (status == 405, "DELETE", juce::String (status));
    c.raw ("GET /.well-known/oauth-protected-resource HTTP/1.1\r\n" + c.host() + "\r\n", status); check (status == 404, "somewhere else", juce::String (status));
    c.raw ("POST /mcp HTTP/1.1\r\n" + c.host() + c.auth() + "Content-Length: 99999999\r\n\r\n", status); check (status == 413, "far too long", juce::String (status)); c.raw ("POST /mcp HTTP/1.1\r\n" + c.host() + c.auth() + "\r\n", status); check (status == 411, "no length", juce::String (status));
    c.raw ("nonsense\r\n\r\n", status); check (status == 400, "nonsense", juce::String (status)); c.raw ("GET / HTTP/1.1\r\nX: " + juce::String::repeatedString ("x", 20000), status); check (status == 431, "endless headers", juce::String (status));
    c.post ("{", status); check (status == 400, "broken JSON", juce::String (status));

    std::vector<std::thread> many; std::atomic<int> good { 0 }; for (int i = 0; i < 12; ++i) many.emplace_back ([&] { Client x (d); x.tool ("read_state", R"({"parts":["machines"]})"); if (x.ok) ++good; }); for (auto& t : many) t.join(); check (good == 12, "twelve at once", juce::String (good.load()));

    // Switching off while something waits must not hang; and it can be switched on again.
    std::thread waiting ([&] { Client x (d); x.tool ("wait", R"({"until":"time","seconds":45})"); }); for (int i = 0; i < 1000 && d.tools.working == 0; ++i) juce::Thread::sleep (10); check (d.tools.working == 1, "something is waiting"); const auto t = juce::Time::getMillisecondCounter(); d.at ([&] { d.server.reset(); }); waiting.join(); check (juce::Time::getMillisecondCounter() - t < 3000, "switched off at once", juce::String (juce::Time::getMillisecondCounter() - t));
    c.raw ("GET / HTTP/1.1\r\n\r\n", status); check (status == 0, "nobody answers when it is off"); d.at ([&] { d.server = std::make_unique<assistant::Server> (d.tools, d.protocol); check (d.server->start (d.port), "on again"); }); c.tool ("read_state"); check (c.ok, "and answering");
    d.stuck = true; const auto before = juce::Time::getMillisecondCounter(); c.tool ("undo"); d.stuck = false; check (! c.ok && c.text.contains ("did not answer") && juce::Time::getMillisecondCounter() - before < 40000, "a desk that is held up is reported", c.text);
}
static void protocols (Desk&, Client& c)
{
    int st = 0; auto r = c.post (c.message ("initialize", juce::JSON::parse (R"({"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"t","version":"1"}})")), st); check (st == 200 && r["result"]["protocolVersion"] == "2025-06-18" && r["result"]["serverInfo"]["name"].isString() && ! r["result"].hasProperty ("resultType"), "the older handshake");
    r = c.post (c.message ("initialize", juce::JSON::parse (R"({"protocolVersion":"1999-01-01","capabilities":{}})")), st); check (r["result"]["protocolVersion"] == "2025-11-25", "an unknown version is offered ours");
    c.post (object ({ { "jsonrpc", "2.0" }, { "method", "notifications/initialized" } }), st, "MCP-Protocol-Version: 2025-11-25\r\n"); check (st == 202, "a notification is accepted", juce::String (st));
    r = c.post (c.message ("tools/list"), st, "MCP-Protocol-Version: 2025-11-25\r\n"); auto* tools = r["result"]["tools"].getArray(); check (tools != nullptr && tools->size() == 15, "the tools", juce::String (tools != nullptr ? tools->size() : 0)); if (tools != nullptr) for (auto& t : *tools) if (t["inputSchema"]["type"] != "object" || t["description"].toString().length() < 20) check (false, "described: " + t["name"].toString());
    c.post (c.message ("tools/list"), st, "MCP-Protocol-Version: 1999-01-01\r\n"); check (st == 400, "an unknown version later on");
    r = c.post (c.message ("resources/list"), st); check ((int) r["error"]["code"] == -32601, "no such method"); r = c.post (c.message ("tools/call", object ({ { "name", "explode" } })), st); check ((int) r["error"]["code"] == -32602, "no such tool");
    r = c.post (object ({ { "jsonrpc", "2.0" }, { "id", "text id" }, { "method", "ping" } }), st); check (r["id"] == "text id" && r["result"].getDynamicObject() != nullptr, "an id in words comes back");

    const auto meta = juce::JSON::parse (R"({"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{}})"); const juce::String v = "MCP-Protocol-Version: 2026-07-28\r\n";
    r = c.post (c.message ("server/discover", object ({ { "_meta", meta } })), st, v + "Mcp-Method: server/discover\r\n"); const auto d = r["result"]; check (st == 200 && d["resultType"] == "complete" && nth (d["supportedVersions"], 0) == "2026-07-28" && d["_meta"]["io.modelcontextprotocol/serverInfo"]["name"].isString() && d.hasProperty ("ttlMs") && d["cacheScope"] == "private", "discover, in the 2026 way");
    r = c.post (c.message ("tools/call", object ({ { "_meta", meta }, { "name", "read_state" }, { "arguments", object ({}) } })), st, v + "Mcp-Method: tools/call\r\nMcp-Name: read_state\r\n"); check (st == 200 && r["result"]["resultType"] == "complete" && nth (r["result"]["content"], 0)["type"] == "text", "a call, with no handshake");
    r = c.post (c.message ("tools/call", object ({ { "_meta", meta }, { "name", "undo" } })), st, v + "Mcp-Method: tools/call\r\nMcp-Name: read_state\r\n"); check (st == 400 && (int) r["error"]["code"] == -32020, "headers that say something else"); r = c.post (c.message ("tools/list", object ({ { "_meta", meta } })), st); check (st == 400 && (int) r["error"]["code"] == -32020, "headers missing");
    const auto later = juce::JSON::parse (R"({"io.modelcontextprotocol/protocolVersion":"2031-01-01","io.modelcontextprotocol/clientCapabilities":{}})"); r = c.post (c.message ("tools/list", object ({ { "_meta", later } })), st, "MCP-Protocol-Version: 2031-01-01\r\nMcp-Method: tools/list\r\n"); check (st == 400 && (int) r["error"]["code"] == -32022 && r["error"]["data"]["supported"].size() == 4 && r["error"]["data"]["requested"] == "2031-01-01", "a version from the future");
}
static void controls (Desk& d, Client& c)
{
    auto r = c.tool ("list_controls", R"({"match":"filter 1"})"); check (c.ok && r["controls"].size() == 3 && c.text.contains ("filter1.low") && c.text.contains ("filter1.high") && ! c.text.contains ("125"), "finds a filter's knobs, and the octave filter's first", c.text); r = c.tool ("list_controls"); check ((int) r["more_not_listed"] > 100, "a long list is cut short"); r = c.tool ("list_controls", R"({"match":"cord"})"); bool cord = false; for (int i = 0; i < r["controls"].size(); ++i) if (nth (r["controls"], i)["id"].toString().startsWith ("cord")) cord = true; check (c.ok && ! cord, "cords are not knobs");
    c.must ("set_controls", R"({"changes":[{"id":"filter1.low","shown":1000},{"id":"noise.on","value":1},{"id":"channel3.fader","shown":-6},{"id":"wob.dial","shown":440}]})");
    d.at ([&] { near (treatments::lowPass[(size_t) d.s.treat.low[0].load()], 1000, 1, "a filter set by its scale"); near (ConsoleControls::decibels (d.s.desk.fader[2]), -6, 0.1, "a fader set in dB"); near (d.s.bench.wobHz(), 440, 1, "the wobbulator set in c/s"); check (d.said.startsWith ("Assistant: ") && d.ringed.contains ("filter1.low"), "and it shows", d.said); check (d.s.changedSinceSave, "work to be saved"); });
    d.at ([&] { d.s.bench.oscillator[0].range = 1; }); c.must ("set_controls", R"({"changes":[{"id":"osc1.dial","shown":440}]})"); d.at ([&] { near (d.s.bench.oscillator[0].hz(), 440, 1, "an oscillator tuned"); }); c.mustNot ("set_controls", R"({"changes":[{"id":"osc1.dial","shown":8000}]})", "change its range");
    c.mustNot ("set_controls", R"({"changes":[{"id":"noise.level","value":0.1},{"id":"nonsense","value":1}]})", "no control"); d.at ([&] { check (std::abs (d.s.bench.noiseLevel - 0.1f) > 0.001f, "all or none"); }); c.mustNot ("set_controls", R"({"changes":[{"id":"noise.level","value":7}]})", "goes from"); c.mustNot ("set_controls", R"({"changes":[{"id":"noise.level"}]})", "number"); c.mustNot ("set_controls", R"({"changes":[{"id":"noise.level","value":"loud"}]})", "must be a number");
    // Gliding, and someone taking hold.
    d.at ([&] { d.s.bench.noiseLevel = 0; }); const double t = d.clock; r = c.tool ("set_controls", R"({"changes":[{"id":"noise.level","value":0.8}],"seconds":4})"); d.at ([&] { near (d.s.bench.noiseLevel, 0.8, 1e-4, "glides there"); }); near (d.clock - t, 4, 0.6, "in four seconds");
    c.must ("plug", R"({"cords":[{"from":"White noise","to":"Machine 3"}]})"); c.must ("transport", R"({"record":["Machine 3"],"wait":false})"); const double u = d.clock; c.must ("set_controls", R"({"changes":[{"id":"noise.level","value":0.7},{"id":"noise.level","value":0.8}],"seconds":2})"); near (d.clock - u, 2.1, 0.6, "a glide does not wait for a recording"); c.must ("transport", R"({"stop":["Machine 3"]})"); check (! c.text.contains ("99999"), "numbers are written plainly");
    c.must ("set_controls", R"({"changes":[{"id":"noise.level","value":0}],"seconds":60,"wait":false})"); c.must ("wait", R"({"until":"time","seconds":2})"); d.at ([&] { check (d.s.bench.noiseLevel < 0.795f && d.s.bench.noiseLevel > 0.5f, "on its way", juce::String (d.s.bench.noiseLevel)); d.s.bench.noiseLevel = 0.3f; }); c.must ("wait", R"({"until":"time","seconds":2})"); d.at ([&] { near (d.s.bench.noiseLevel, 0.3, 1e-6, "a person who takes hold keeps it"); });
    // Cords.
    r = c.tool ("plug"); check (r["from"].size() > 40 && r["to"].size() == sockets + 3, "names of the sockets"); c.must ("plug", R"({"cords":[{"from":"white noise","to":"Filter 1"},{"from":"Filter 1","to":"Machine 1"},{"from":"Machine 1","to":"Channel 9"},{"from":"Osc 3","to":"Crystal Palace 16"},{"from":"Filter 1","to":"Track 8"}]})");
    d.at ([&] { auto& s = d.s; check (s.treat.plugged (intoFilter1) == Source::noise && s.decks[0].source == (int) Source::filter1 && s.desk.plugged (8) == Source::machine1 && s.treat.plugged (intoPalace + 15) == (Source) ((int) Source::oscillator1 + 2) && s.eight.track[7].source == (int) Source::filter1, "each cord in its place"); });
    c.must ("plug", R"({"cords":[{"from":"Nothing","to":"Channel 9"}]})"); d.at ([&] { check (d.s.desk.plugged (8) == Source::none, "unplugged"); }); c.mustNot ("plug", R"({"cords":[{"from":"Machine 2","to":"Machine 2"}]})", "own replay"); c.mustNot ("plug", R"({"cords":[{"from":"8-track 4","to":"Track 4"}]})", "itself"); c.mustNot ("plug", R"({"cords":[{"from":"Kettle","to":"Filter 1"}]})", "Kettle"); c.mustNot ("plug", R"({"cords":[{"from":"Osc 1","to":"Channel 21"}]})", "no socket");
    c.must ("set_up", R"({"machine":2,"kind":"btr/2","inches_a_second":7.5})"); d.at ([&] { check (juce::String (d.s.decks[1].machine().name) == "BTR/2" && d.s.decks[1].nominal == 7.5f, "another machine"); }); c.must ("set_up", R"({"one_tape_through_all_three":true,"tape_sound":false})"); d.at ([&] { check (d.s.laced && ! d.s.tapeSound, "laced, and clean"); });
    c.must ("set_up", R"({"normal_console_plugging":true})"); d.at ([&] { check (d.s.desk.plugged (0) == EightTrack::jack (0), "normal plugging"); }); c.must ("show", R"({"point_at":"palace.speed","message":"Turn this"})"); d.at ([&] { check (d.page == 2 && d.said == "Turn this", "the right page is shown", juce::String (d.page)); });
}
static void taping (Desk& d, Client& c)
{
    c.must ("set_up", R"({"tape_sound":false})"); d.at ([&] { d.s.bench.oscillator[0].range = 1; d.s.bench.oscillator[0].tune (440); }); c.must ("set_controls", R"({"changes":[{"id":"osc1.steady","value":1},{"id":"osc1.level","value":0.8}]})"); c.must ("plug", R"({"cords":[{"from":"Osc 1","to":"Machine 1"},{"from":"Osc 1","to":"Track 3"},{"from":"Osc 1","to":"Channel 1"}]})");
    auto r = c.tool ("transport", R"({"record":["Machine 1"],"from_inches":30,"seconds":3})"); check (c.ok && (bool) r["finished"], "a take of three seconds", c.text); near (nth (r["machines"], 0)["sound_ends_at_inches"], 30 + 1.5 + 45, 5, "as long as it should be"); near (nth (r["result"]["takes"], 0)["sound_begins_near_inches"], 31.5, 0.01, "where it said it would begin");
    const auto m = c.tool ("measure", R"({"machine":1,"from_inches":35,"to_inches":65})"); check (c.ok, "measured", c.text); near (nth (m["strongest_partials"], 0)["hz"], 440, 1.5, "what was recorded"); near (m["seconds"], 2, 0.01, "thirty inches"); check (d.s.canEdit (0), "ready to edit");
    r = c.tool ("measure", R"({"machine":1,"from_inches":0,"to_inches":60})"); near (nth (r["sounds_begin_at_seconds"], 0), 31.5 / 15, 0.12, "the take begins there on the tape");
    c.must ("transport", R"({"record":["Track 3"],"play":["Machine 1"],"from_inches":0,"seconds":2})"); r = c.tool ("measure", R"({"track":3})"); check (c.ok, "on the eight-track", c.text); near (nth (r["strongest_partials"], 0)["hz"], 440, 1.5, "too"); d.at ([&] { check (d.s.decks[0].transport == 0 && d.s.eight.reel.transport == 0, "all stopped"); });
    r = c.tool ("transport", R"({"record":["Master tape"],"seconds":2})"); check (c.ok && r["new_on_the_shelf"].size() == 1, "the master tape goes on the shelf", c.text);
    c.must ("transport", R"({"record":["Machine 1"],"wait":false})"); d.at ([&] { check (d.s.decks[0].record, "running"); }); c.mustNot ("edit_tape", R"({"machine":1,"action":"copy","a":1,"b":4})", "recording"); c.mustNot ("measure", R"({"machine":1})", "recording"); c.must ("transport", R"({"stop":["Machine 1"]})"); r = c.tool ("wait"); check ((bool) r["finished"], "stopped");
    c.must ("transport", R"({"play":["Machine 1"],"from_inches":10,"wait":false})"); d.at ([&] { check (d.s.decks[0].transport == 1 && ! d.s.decks[0].record, "playing"); }); c.must ("transport", R"({"to_start":["Machine 1"]})"); c.must ("wait", R"({"until":"time","seconds":1})"); d.at ([&] { near (d.s.decks[0].place, 0, 0.5, "wound back, and stopped"); });
    c.mustNot ("transport", R"({"record":["8-track"]})", "which track"); c.mustNot ("transport", R"({"play":["Machine 4"]})", "not a machine"); c.mustNot ("transport", "{}", "Name the machines"); d.at ([&] { d.s.decks[1].source = (int) Source::input1; }); c.mustNot ("transport", R"({"record":["Machine 2"]})", "microphone");
    d.at ([&] { d.s.setUnit (SourceControls::extended); d.s.decks[0].source = (int) Source::keying; }); r = c.tool ("press_keys", R"({"notes":[60],"seconds":0.5})"); check (c.ok, "a key", c.text); c.must ("press_keys", R"({"gun":true,"seconds":0.2,"wait":false})"); c.must ("wait", R"({"until":"time","seconds":0.1})"); d.at ([&] { check (d.s.sourceMeter > 0.01f, "the gun is heard", juce::String (d.s.sourceMeter.load())); });
}
static int add (Desk& d, double hz, double seconds, const juce::String& name) { int id = 0; d.at ([&] { std::vector<float> x ((size_t) (seconds * 48000)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.5 * std::sin (2 * tape::pi * hz * (double) i / 48000)); d.s.putOnShelf (tape::fromAudio (x, 48000, 15), name, {}); id = d.s.shelf.back().id; }); return id; }
static void editing (Desk& d, Client& c)
{
    const int a = add (d, 300, 2, "Low"), b = add (d, 900, 1, "High"); const auto A = juce::String (a), B = juce::String (b); c.must ("edit_tape", R"({"machine":1,"action":"lace_up","tape":)" + A + "}"); d.at ([&] { check (d.s.decks[0].name == "Low", "laced up"); });
    auto r = c.tool ("edit_tape", R"({"machine":1,"action":"insert_at_a","a":15,"tape":)" + B + "}"); near (r["tape_inches"], 45, 0.05, "spliced in"); r = c.tool ("measure", R"({"machine":1,"from_inches":17,"to_inches":28})"); near (nth (r["strongest_partials"], 0)["hz"], 900, 2, "in the middle");
    r = c.tool ("edit_tape", R"({"machine":1,"action":"cut_out","a":15,"b":30})"); near (r["tape_inches"], 30, 0.05, "cut out again"); check (r["new_on_the_shelf"]["id"].isInt(), "and on the shelf"); r = c.tool ("edit_tape", R"({"machine":1,"action":"make_loop","a":5,"b":20})"); d.at ([&] { check (d.s.decks[0].strip.isLoop(), "a loop"); });
    c.must ("edit_tape", R"({"machine":2,"action":"lace_up","tape":)" + B + "}"); r = c.tool ("edit_tape", R"({"machine":2,"action":"join_to_end","tape":)" + A + "}"); near (r["tape_inches"], 45, 0.05, "joined on"); r = c.tool ("edit_tape", R"({"machine":2,"action":"leader","a":0,"inches":7.5})"); near (r["tape_inches"], 52.5, 0.05, "leader"); c.must ("edit_tape", R"({"machine":2,"action":"turn_over"})"); r = c.tool ("edit_tape", R"({"machine":2,"action":"keep_only","a":2,"b":12})"); near (r["tape_inches"], 10, 0.05, "trimmed"); c.must ("edit_tape", R"({"machine":3,"action":"blank_reel"})");
    r = c.tool ("dub", R"({"machine":2,"semitones":[-12,0,12],"name":"Scale"})"); check (c.ok && r["new_on_the_shelf"].size() == 3, "three dubs", c.text); near (nth (r["new_on_the_shelf"], 0)["inches"], 20, 0.1, "an octave down is twice as long"); check (nth (r["new_on_the_shelf"], 2)["name"] == "Scale +12", "named", nth (r["new_on_the_shelf"], 2)["name"].toString()); r = c.tool ("measure", R"({"tape":)" + nth (r["new_on_the_shelf"], 0)["id"].toString() + "}"); near (nth (r["strongest_partials"], 0)["hz"], 150, 2, "and lower");
    r = c.tool ("eight_track", R"({"track":2,"action":"lay_at_a","a":30,"tape":)" + A + "}"); check (c.ok, "laid down", c.text); near (nth (r["eight_track"]["tracks"], 1)["sound_ends_at_inches"], 60, 0.2, "from mark A"); r = c.tool ("eight_track", R"({"track":2,"action":"to_shelf","a":30,"b":45})"); near (r["new_on_the_shelf"]["inches"], 15, 0.05, "and copied off"); c.must ("eight_track", R"({"track":2,"action":"wipe"})"); c.mustNot ("eight_track", R"({"track":2,"action":"to_shelf"})", "blank");
    c.mustNot ("edit_tape", R"({"machine":1,"action":"copy","a":3,"b":3})", "marks"); c.mustNot ("edit_tape", R"({"machine":1,"action":"lace_up","tape":99999})", "id"); c.mustNot ("edit_tape", R"({"machine":5,"action":"copy"})", "from 1 to 3"); c.mustNot ("edit_tape", R"({"machine":1,"action":"burn"})", "one of"); c.mustNot ("dub", R"({"machine":3,"semitones":[0]})", "marks"); c.mustNot ("dub", R"({"machine":2,"semitones":[40]})", "to 12");
}
static void listening (Desk& d, Client& c)
{
    int id = 0; d.at ([&]
    {
        std::vector<float> x (48000 * 4, 0.0f); for (int k = 0; k < 4; ++k) for (int i = 0; i < 24000; ++i) { const double t = i / 48000.0; x[(size_t) (k * 48000 + 9600 + i)] = (float) (std::min (1.0, t * 200) * std::min (1.0, (0.5 - t) * 200) * (0.5 * std::sin (2 * tape::pi * 440 * t) + 0.05 * std::sin (2 * tape::pi * 1320 * t))); }
        d.s.putOnShelf (tape::fromAudio (x, 48000, 15), "Beats", {}); id = d.s.shelf.back().id;
    });
    const auto T = R"({"tape":)" + juce::String (id); auto r = c.tool ("measure", T + "}"); check (c.ok, "measured", c.text); check (r["sounds_begin_at_seconds"].size() == 4, "four sounds"); for (int k = 0; k < 4; ++k) near (nth (r["sounds_begin_at_seconds"], k), k + 0.2, 0.021, "where one begins"); near (r["peak_db"], -6.9, 0.2, "peak"); near (r["seconds"], 4, 0.4, "length"); check (r["loudness_db"].size() == 100, "a hundred steps");
    r = c.tool ("measure", T + R"(,"from_inches":4,"to_inches":10})"); near (nth (r["strongest_partials"], 0)["hz"], 440, 1, "the note"); near (nth (r["strongest_partials"], 0)["db"], -6, 0.7, "and its level"); near (nth (r["strongest_partials"], 1)["hz"], 1320, 2, "its harmonic"); near ((double) nth (r["strongest_partials"], 1)["db"] - (double) nth (r["strongest_partials"], 0)["db"], -20, 0.7, "twenty dB below"); near (r["octave_bands_rms_db"]["500 c/s"], -9, 1, "the band it is in");
    c.mustNot ("measure", R"({"machine":1})", "blank"); c.mustNot ("measure", "{}", "Say which"); c.mustNot ("measure", T + R"(,"from_inches":500})", "ends at");
    c.must ("shelf", R"({"action":"rename","name":"Four beats",)" + T.substring (1) + "}"); r = c.tool ("read_state", R"({"parts":["shelf"]})"); check (nth (r["shelf"], 0)["name"] == "Four beats" && ! r.hasProperty ("machines"), "renamed, and only the part asked for"); c.must ("shelf", R"({"action":"preview",)" + T.substring (1) + "}"); c.must ("wait", R"({"until":"time","seconds":0.4})"); d.at ([&] { check (d.s.auditioning() == id, "previewing"); }); c.must ("shelf", R"({"action":"stop_preview"})"); d.at ([&] { check (d.s.auditioning() == 0, "stopped"); });
    const auto e = R"({"action":"export","name":"..\\..\\Beats: \"take\" 1",)" + T.substring (1) + "}"; juce::File one (c.tool ("shelf", e)["written"].toString()), two (c.tool ("shelf", e)["written"].toString()); check (one.existsAsFile() && two.existsAsFile() && one != two, "exported twice, neither over the other", two.getFileName()); check (one.getParentDirectory() == d.folder && two.getParentDirectory() == d.folder, "and nowhere else");
    tape::Strip back; juce::String why; check (Studio::readAudio (one, back, why) && std::abs (back.lengthInches() - 60) < 0.1, "a proper WAV file", why); r = c.tool ("shelf", R"({"action":"save_project_copy","name":"Copy"})"); check (juce::File (r["saved"].toString()).getChildFile ("project.xml").existsAsFile(), "a copy of the project", c.text); d.at ([&] { check (d.s.changedSinceSave, "the person's own work is still unsaved"); }); const juce::File first (r["saved"].toString()); r = c.tool ("shelf", R"({"action":"save_project_copy","name":"Copy"})"); check (juce::File (r["saved"].toString()) != first, "the next copy is another");
}
static void takingBack (Desk& d, Client& c)
{
    const int a = add (d, 300, 2, "Low"); const auto A = juce::String (a); c.mustNot ("undo", "{}", "nothing"); float low = 0, res = 0; d.at ([&] { low = d.s.treat.low[0]; res = d.s.treat.high[0]; });
    c.must ("set_controls", R"({"changes":[{"id":"filter1.low","value":3},{"id":"filter1.high","value":4}]})"); c.must ("plug", R"({"cords":[{"from":"White noise","to":"Filter 1"},{"from":"Osc 2","to":"Machine 1"}]})"); auto r = c.tool ("undo", R"({"steps":2})"); check (c.ok && r["undone"].size() == 2, "two taken back", c.text); d.at ([&] { check (d.s.treat.low[0] == low && d.s.treat.high[0] == res && d.s.treat.plugged (intoFilter1) == Source::none && d.s.decks[0].source == 1, "as it was"); });
    c.must ("set_controls", R"({"changes":[{"id":"filter1.low","value":3},{"id":"filter1.high","value":4}]})"); d.at ([&] { d.s.treat.low[0] = 8; }); c.tool ("undo"); d.at ([&] { check (d.s.treat.low[0] == 8 && d.s.treat.high[0] == res, "what a person has moved since is left alone", c.text); });
    c.must ("set_controls", R"({"changes":[{"id":"noise.level","value":0.9}],"seconds":30,"wait":false})"); c.must ("undo", "{}"); c.must ("wait", R"({"until":"time","seconds":1})"); float level = 0; d.at ([&] { level = d.s.bench.noiseLevel; }); c.must ("wait", R"({"until":"time","seconds":1})"); d.at ([&] { check (d.s.bench.noiseLevel == level, "a glide is stopped"); });
    c.must ("edit_tape", R"({"machine":1,"action":"lace_up","tape":)" + A + "}"); c.must ("edit_tape", R"({"machine":1,"action":"cut_out","a":5,"b":10})"); c.must ("undo", R"({"steps":2})"); d.at ([&] { near (d.s.decks[0].strip.lengthInches(), Studio::reelInches, 0.1, "the reel is back"); check (d.s.decks[0].name == "Blank reel", "with its name", d.s.decks[0].name); });
    c.must ("edit_tape", R"({"machine":1,"action":"lace_up","tape":)" + A + "}"); d.at ([&] { d.s.turnOver (0); }); c.mustNot ("undo", "{}", "changed since"); d.at ([&] { check (d.s.decks[0].undo.size() == 2 && d.s.decks[0].name == "Low", "a person's own edit is not undone"); });
    c.must ("eight_track", R"({"track":1,"action":"lay_at_a","a":0,"tape":)" + A + "}"); c.must ("undo", "{}"); d.at ([&] { check (d.s.eight.track[0].strip.usedLength() == 0, "off the track"); }); c.must ("dub", R"({"machine":1,"semitones":[0,5],"a":1,"b":20})"); d.at ([&] { check (d.s.shelf.size() == 4, "dubs on the shelf", juce::String ((int) d.s.shelf.size())); }); c.must ("undo", R"({"steps":2})"); d.at ([&] { check (d.s.shelf.size() == 2, "and off", juce::String ((int) d.s.shelf.size())); });
    c.must ("plug", R"({"cords":[{"from":"White noise","to":"Machine 2"}]})"); c.must ("transport", R"({"record":["Machine 2"],"seconds":1})"); c.must ("undo", "{}"); d.at ([&] { check (d.s.decks[1].strip.usedLength() == 0, "a recording is taken back", d.said); }); c.must ("set_up", R"({"normal_console_plugging":true})"); c.must ("undo", "{}"); d.at ([&] { check (d.s.desk.plugged (0) == Source::none, "the console's plugging too"); }); c.must ("set_up", R"({"one_tape_through_all_three":true})"); c.must ("undo", "{}"); d.at ([&] { check (! d.s.laced, "and the lacing"); });
}
static void safety (Desk& d, Client& c)
{
    float monitor = 0; d.at ([&] { monitor = d.s.master; d.s.normalPlugging(); }); c.mustNot ("set_controls", R"({"changes":[{"id":"master","value":1}]})", "listener"); d.at ([&] { check (d.s.master == monitor, "the Monitor knob is where it was"); });
    c.mustNot ("set_controls", R"({"changes":[{"id":"treat.hearInputs","value":1}]})", "person"); c.mustNot ("set_controls", R"({"changes":[{"id":"channel12.fader","value":0.7}]})", "microphone"); c.mustNot ("set_controls", R"({"changes":[{"id":"channel12.source","value":3}]})", "cord"); c.mustNot ("set_controls", R"({"changes":[{"id":"cord1","value":1}]})", "cord"); for (auto* x : { "Input 1", "Input 2", "Inputs 1+2" }) c.mustNot ("plug", R"({"cords":[{"from":")" + juce::String (x) + R"(","to":"Machine 1"}]})", "person"); c.mustNot ("transport", R"({"record":["Machine 1"]})", "microphone"); d.at ([&] { check (! d.s.decks[0].record && d.s.decks[0].transport == 0, "nothing was started"); });
    c.mustNot ("read_state", R"({"file":"C:/"})", "may not include"); c.mustNot ("shelf", R"({"action":"delete","tape":1})", "one of"); c.mustNot ("wait", R"({"seconds":1e9})", "from 0"); int st = 0; c.post (c.message ("tools/call", object ({ { "name", "plug" }, { "arguments", "text" } })), st); check (st == 200, "arguments that are not an object");

    // Every starter piece can be read, and hundreds of random calls leave the studio standing.
    for (int p : { (int) starters::multitrack, (int) starters::palaceChord }) { auto kit = starters::make (p, d.s.soundSettings()); d.at ([&] { starters::lay (d.s, kit); }); c.tool ("read_state"); check (c.ok && c.text.length() < 40000, "a whole piece, read", juce::String (c.text.length())); }
    juce::Random r (1963); const juce::StringArray names { "transport", "edit_tape", "eight_track", "set_up", "plug", "undo", "shelf", "press_keys" }; int done = 0; juce::Array<int> ids; d.at ([&] { for (auto& t : d.s.shelf) ids.add (t.id); });
    for (int i = 0; i < 300; ++i)
    {
        const auto n = names[r.nextInt (names.size())]; const auto m = juce::String (1 + r.nextInt (3)), t = juce::String (1 + r.nextInt (8)), tape = juce::String (ids[r.nextInt (ids.size())]), x = juce::String (r.nextFloat() * 60, 2), y = juce::String (r.nextFloat() * 60, 2); juce::String a = "{}";
        const char* edits_[] = { "marks", "to_silence", "copy", "cut_out", "keep_only", "make_loop", "turn_over", "leader", "lace_up", "insert_at_a", "join_to_end", "blank_reel" }; const char* moves[] = { "stop", "to_start", "record", "play", "reverse" };
        if (n == "transport") a = "{\"" + juce::String (moves[r.nextInt (5)]) + "\":[\"Machine " + m + "\"],\"" + moves[r.nextInt (5)] + "\":[\"Track " + t + "\"],\"seconds\":0.3,\"wait\":" + (r.nextBool() ? "true" : "false") + "}"; else if (n == "edit_tape") a = "{\"machine\":" + m + ",\"action\":\"" + edits_[r.nextInt (12)] + "\",\"a\":" + x + ",\"b\":" + y + ",\"tape\":" + tape + ",\"inches\":3}";
        else if (n == "eight_track") a = "{\"track\":" + t + ",\"action\":\"" + juce::String (r.nextBool() ? "lay_at_a" : "to_shelf") + "\",\"tape\":" + tape + ",\"a\":" + x + "}"; else if (n == "set_up") a = "{\"machine\":" + m + ",\"inches_a_second\":7.5,\"one_tape_through_all_three\":" + (r.nextInt (4) == 0 ? "true" : "false") + "}"; else if (n == "plug") a = "{\"cords\":[{\"from\":\"" + Studio::jackName ((Source) r.nextInt (jacks), false) + "\",\"to\":\"Machine " + m + "\"}]}"; else if (n == "shelf") a = "{\"action\":\"preview\",\"tape\":" + tape + "}"; else if (n == "press_keys") a = R"({"notes":[60],"gun":true,"seconds":0.1,"wait":false})";
        c.tool (n, a); if (c.text.isEmpty() || c.text.contains ("did not answer")) { check (false, "no reply: " + n + " " + a, c.text); break; } if (c.ok) ++done;
    }
    check (done > 100, "most random calls do something", juce::String (done)); c.must ("transport", R"({"stop":["Machine 1","Machine 2","Machine 3","8-track","Master tape"]})"); const auto e = c.tool ("wait"); check ((bool) e["finished"], "and it comes to rest", c.text);
}

int main (int argc, char** argv)
{
    const std::vector<std::pair<std::string, void (*)(Desk&, Client&)>> groups { { "connection", connection }, { "protocols", protocols }, { "controls", controls }, { "taping", taping }, { "editing", editing }, { "listening", listening }, { "taking_back", takingBack }, { "safety", safety } };
    if (argc == 3 && std::string (argv[1]) == "serve") { Desk d (47290); if (! d.server->start (d.port)) return 1; const auto until = juce::Time::getMillisecondCounter() + 1000u * (juce::uint32) std::atoi (argv[2]); d.work ([&] { return juce::Time::getMillisecondCounter() > until; }, 1); return 0; }
    int port = 47300;
    for (auto& [name, run] : groups)
    {
        ++port; if (argc >= 2 && name != argv[1]) continue;
        std::cout << "-- " << name << std::endl; Desk d (port); if (! d.server->start (port)) { check (false, "could not listen"); continue; }
        std::atomic<bool> over { false }; std::thread t ([&] { Client c (d); run (d, c); over = true; }); d.work ([&] { return over.load(); }, 4); t.join();
    }
    std::cout << failures << " failure(s)" << std::endl; return failures != 0;
}
