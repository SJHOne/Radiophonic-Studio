#pragma once
#include "Tools.h"

namespace assistant
{
/** One HTTP message. Header names do not mind their case. */
struct Request { juce::String method, path; juce::StringPairArray headers { true }; juce::String body; };
struct Answer { int status = 200; juce::String body; };

/** The Model Context Protocol over HTTP, for a server that offers only tools. Speaks the revision of 2026-07-28, where each request stands
    by itself, and the earlier ones that begin with a handshake. It keeps nothing between requests, so it needs no sessions. */
class Protocol
{
public:
    static constexpr const char* modern = "2026-07-28";
    static juce::StringArray legacy() { return { "2025-11-25", "2025-06-18", "2025-03-26" }; }

    Protocol (int p, juce::String k, juce::String v, std::function<Reply (const juce::String&, const juce::var&)> f) : port (p), key (std::move (k)), version (std::move (v)), call (std::move (f)), tools (juce::JSON::parse (Tools::list())) { jassert (tools.isArray()); }

    Answer answer (const Request& r) const
    {
        // A web page must not reach the studio through the browser: pages send an Origin, and a trick with names shows in Host.
        const auto host = r.headers["Host"]; const auto at = ":" + juce::String (port);
        if (r.headers.containsKey ("Origin") || (host != "127.0.0.1" + at && ! host.equalsIgnoreCase ("localhost" + at))) return { 403, error ({}, -32600, "Only programs on this computer may connect.") };
        if (r.path.upToFirstOccurrenceOf ("?", false, false) != "/mcp") return { 404, {} };
        if (key.isEmpty() || r.headers["Authorization"] != "Bearer " + key) return { 401, error ({}, -32600, "The key is missing or wrong. Copy the set-up command again from the Assistant button in Radiophonic Studio.") };
        if (r.method != "POST") return { 405, {} };

        juce::var m; if (juce::JSON::parse (r.body, m).failed() || m.isVoid()) return { 400, error ({}, -32700, "That is not JSON.") };
        if (m.getDynamicObject() == nullptr || m["jsonrpc"].toString() != "2.0") return { 400, error ({}, -32600, "That is not a single JSON-RPC message.") };
        const auto id = m["id"], params = m["params"]; const auto method = m["method"].toString(), asked = r.headers["MCP-Protocol-Version"];
        if (! m.hasProperty ("id") || method.isEmpty()) return { 202, {} };          // a notification, or an answer to something never asked
        if (! (id.isString() || id.isInt() || id.isInt64() || id.isDouble())) return { 400, error ({}, -32600, "The id must be text or a number.") };

        const auto meta = params["_meta"]; const auto stated = meta["io.modelcontextprotocol/protocolVersion"].toString(); const bool isModern = stated.isNotEmpty() || asked == modern || method == "server/discover";
        if (isModern)
        {
            if (stated.isNotEmpty() && stated != modern) return unsupported (id, stated);
            if (asked != stated || asked.isEmpty()) return { 400, error (id, -32020, "Header mismatch: MCP-Protocol-Version is '" + asked + "' but the message says '" + stated + "'") };
            if (r.headers["Mcp-Method"] != method) return { 400, error (id, -32020, "Header mismatch: Mcp-Method is '" + r.headers["Mcp-Method"] + "' but the message says '" + method + "'") };
            if (method == "tools/call" && r.headers["Mcp-Name"] != params["name"].toString()) return { 400, error (id, -32020, "Header mismatch: Mcp-Name is '" + r.headers["Mcp-Name"] + "' but the message says '" + params["name"].toString() + "'") };
            if (meta["io.modelcontextprotocol/clientCapabilities"].getDynamicObject() == nullptr) return { 400, error (id, -32602, "clientCapabilities is missing from _meta.") };
        }
        else if (asked.isNotEmpty() && method != "initialize" && ! legacy().contains (asked)) return unsupported (id, asked);

        if (method == "server/discover") { juce::Array<juce::var> all { modern }; for (auto& v : legacy()) all.add (v); return result (id, object ({ { "supportedVersions", all }, { "capabilities", capabilities() }, { "instructions", Tools::instructions() } }), true, true); }
        if (method == "initialize" && ! isModern)
        {
            const auto wanted = params["protocolVersion"].toString();
            return result (id, object ({ { "protocolVersion", legacy().contains (wanted) ? wanted : legacy()[0] }, { "capabilities", capabilities() }, { "serverInfo", who() }, { "instructions", Tools::instructions() } }), false);
        }
        if (method == "ping" && ! isModern) return result (id, juce::var (new juce::DynamicObject()), false);
        if (method == "tools/list") return result (id, object ({ { "tools", tools } }), isModern, true);
        if (method == "tools/call")
        {
            const auto name = params["name"].toString(); const auto arguments = params["arguments"]; const juce::var* tool = nullptr; for (auto& t : *tools.getArray()) if (t["name"].toString() == name) tool = &t;
            if (tool == nullptr) return { 200, error (id, -32602, "Unknown tool: " + name) };
            if (! arguments.isVoid() && arguments.getDynamicObject() == nullptr) return { 200, error (id, -32602, "The arguments must be an object.") };
            const auto wrong = check (arguments, (*tool)["inputSchema"], {}); const auto reply = wrong.isNotEmpty() ? refuse (wrong) : call (name, arguments);
            const auto text = reply.value.isString() ? reply.value.toString() : written (reply.value);
            return result (id, object ({ { "content", juce::Array<juce::var> { object ({ { "type", "text" }, { "text", text } }) } }, { "isError", ! reply.ok } }), isModern);
        }
        return { isModern ? 404 : 200, error (id, -32601, "Method not found: " + method) };
    }

    /** What is wrong with the arguments, by the parts of JSON Schema that our own list uses; or nothing. */
    static juce::String check (const juce::var& v, const juce::var& schema, const juce::String& where)
    {
        const auto type = schema["type"].toString(), here = where.isEmpty() ? juce::String ("The arguments") : where; const bool number = v.isInt() || v.isInt64() || v.isDouble();
        if (type == "object")
        {
            auto* o = v.getDynamicObject(); if (o == nullptr && ! v.isVoid()) return here + " must be an object."; const auto known = schema["properties"];
            if (auto* need = schema["required"].getArray()) for (auto& n : *need) if (o == nullptr || ! o->hasProperty (n.toString())) return here + " must include " + n.toString() + ".";
            if (o != nullptr) for (auto& p : o->getProperties()) { if (! known.hasProperty (p.name)) return here + " may not include " + p.name.toString() + "."; if (const auto e = check (p.value, known[p.name], where.isEmpty() ? p.name.toString() : where + "." + p.name.toString()); e.isNotEmpty()) return e; }
        }
        else if (type == "array")
        {
            auto* a = v.getArray(); if (a == nullptr) return here + " must be a list."; if (a->size() > (int) schema.getProperty ("maxItems", 500) || a->size() < (int) schema.getProperty ("minItems", 0)) return here + " has too many items, or too few.";
            for (int i = 0; i < a->size(); ++i) if (const auto e = check (a->getReference (i), schema["items"], where + "[" + juce::String (i) + "]"); e.isNotEmpty()) return e;
        }
        else if (type == "string") { if (! v.isString()) return here + " must be text."; if (auto* e = schema["enum"].getArray(); e != nullptr && ! e->contains (v)) { juce::StringArray t; for (auto& x : *e) t.add (x.toString()); return here + " must be one of: " + t.joinIntoString (", ") + "."; } }
        else if (type == "boolean") { if (! v.isBool()) return here + " must be true or false."; }
        else if (type == "number" || type == "integer")
        {
            const double x = v; if (! number || ! std::isfinite (x) || (type == "integer" && (x != std::round (x) || std::abs (x) > 2e9))) return here + (type == "integer" ? " must be a whole number." : " must be a number.");
            if ((schema.hasProperty ("minimum") && x < (double) schema["minimum"]) || (schema.hasProperty ("maximum") && x > (double) schema["maximum"])) return here + " must be from " + schema["minimum"].toString() + " to " + schema["maximum"].toString() + ".";
        }
        return {};
    }

private:
    const int port; const juce::String key, version; const std::function<Reply (const juce::String&, const juce::var&)> call; const juce::var tools;

    static juce::String written (const juce::var& v) { return juce::JSON::toString (v, juce::JSON::FormatOptions{}.withSpacing (juce::JSON::Spacing::none).withMaxDecimalPlaces (4)); }
    juce::var who() const { return object ({ { "name", "radiophonic-studio" }, { "title", "Radiophonic Studio" }, { "version", version } }); }
    static juce::var capabilities() { return object ({ { "tools", juce::var (new juce::DynamicObject()) } }); }
    static juce::String error (const juce::var& id, int code, const juce::String& why, const juce::var& data = {}) { return written (object ({ { "jsonrpc", "2.0" }, { "id", id }, { "error", object ({ { "code", code }, { "message", why }, { "data", data } }) } })); }
    static Answer unsupported (const juce::var& id, const juce::String& v) { juce::Array<juce::var> all { modern }; for (auto& x : legacy()) all.add (x); return { 400, error (id, -32022, "Unsupported protocol version", object ({ { "supported", all }, { "requested", v } })) }; }
    Answer result (const juce::var& id, const juce::var& r, bool isModern, bool keeps = false) const
    {
        auto* o = r.getDynamicObject();
        if (isModern) { o->setProperty ("resultType", "complete"); auto* m = new juce::DynamicObject(); m->setProperty ("io.modelcontextprotocol/serverInfo", who()); o->setProperty ("_meta", juce::var (m)); if (keeps) { o->setProperty ("ttlMs", 60000); o->setProperty ("cacheScope", "private"); } }
        return { 200, written (object ({ { "jsonrpc", "2.0" }, { "id", id }, { "result", r } })) };
    }
};
}
