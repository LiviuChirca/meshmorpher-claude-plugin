// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#include "SelfTest.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <set>

#include <windows.h>

#include "AppLink.h"
#include "BridgeTools.h"
#include "Discovery.h"
#include "Json.h"
#include "Modern.h"
#include "Options.h"
#include "Router.h"
#include "Sse.h"
#include "StdioTransport.h"
#include "Util.h"

namespace mmb
{
	namespace
	{
		int Failures = 0;

		void Check(bool bCondition, const char* what)
		{
			if (!bCondition)
			{
				++Failures;
				fprintf(stderr, "selftest FAILED: %s\n", what);
			}
		}

		struct FScratchDir
		{
			std::wstring Path;

			FScratchDir()
			{
				wchar_t temp[MAX_PATH] = {};
				GetTempPathW(MAX_PATH, temp);
				Path = std::wstring(temp) + L"MeshMorpherMCPSelfTest-" + std::to_wstring(GetCurrentProcessId()) + L"-"
					+ std::to_wstring(GetTickCount64());
				CreateDirectoryW(Path.c_str(), nullptr);
			}

			~FScratchDir() { RemoveDirectoryW(Path.c_str()); }
		};

		struct FOutput
		{
			std::mutex Mutex;
			std::vector<Json> Messages;

			void Add(const std::string& line)
			{
				std::lock_guard<std::mutex> lock(Mutex);
				Messages.push_back(ParseJson(line));
			}

			size_t Count()
			{
				std::lock_guard<std::mutex> lock(Mutex);
				return Messages.size();
			}

			Json At(size_t index)
			{
				std::lock_guard<std::mutex> lock(Mutex);
				return index < Messages.size() ? Messages[index] : Json();
			}

			Json Last() { return At(Count() - 1); }
		};

		Instance MakeInstance(int slot, const char* name, const char* id, unsigned long pid, const char* started)
		{
			Instance instance;
			instance.Slot = slot;
			instance.Name = name;
			instance.Id = id;
			instance.Pid = pid;
			instance.StartedUtc = started;
			instance.Url = "http://127.0.0.1:47800/mcp";
			return instance;
		}

		Json Request(const char* id, const char* method, const Json& params)
		{
			Json message = Json::object();
			message["jsonrpc"] = "2.0";
			message["id"] = id;
			message["method"] = method;
			message["params"] = params;
			return message;
		}

		Json ModernParams()
		{
			Json meta = Json::object();
			meta[modern::MetaVersionKey] = modern::Version;
			meta[modern::MetaCapabilitiesKey] = Json::object();
			Json params = Json::object();
			params["_meta"] = meta;
			return params;
		}

		void TestFraming()
		{
			std::vector<std::string> lines;
			LineSplitter splitter;
			const auto handler = [&](const std::string& line) { lines.push_back(line); };
			const auto feed = [&](const char* text) { splitter.Feed(text, std::strlen(text), handler); };
			feed("{\"a\":1}\r\n{\"b\"");
			feed(":2}\n\n\n{\"c\":3}");
			splitter.Finish(handler);
			Check(lines.size() == 3, "framing yields three lines");
			Check(lines.size() == 3 && lines[0] == "{\"a\":1}" && lines[1] == "{\"b\":2}" && lines[2] == "{\"c\":3}",
			      "framing strips CR and joins partial reads");
		}

		void TestSse()
		{
			std::vector<std::pair<std::string, std::string>> events;
			SseParser parser;
			const SseParser::Handler handler = [&](const std::string& name, const std::string& data) { events.emplace_back(name, data); };
			const auto feed = [&](const char* text) { parser.Feed(text, std::strlen(text), handler); };
			feed("data: one\r");
			feed("\ndata: two\r\n\r\n: comment\r\n");
			feed("event: custom\ndata:x\n\nretry: 5\n\ndata: tail");
			parser.Finish(handler);
			Check(events.size() == 3, "sse yields three events");
			Check(events.size() == 3 && events[0].second == "one\ntwo" && events[0].first == "message", "sse joins multi-line data across a split CRLF");
			Check(events.size() == 3 && events[1].first == "custom" && events[1].second == "x", "sse reads event names and no-space values");
			Check(events.size() == 3 && events[2].second == "tail", "sse dispatches an unterminated final event");
		}

		void TestSelection()
		{
			const std::vector<Instance> live = {MakeInstance(1, "Mesh Morpher", "aaa", 100, "2026-01-01T00:00:00Z"),
			                                    MakeInstance(2, "Mesh Morpher 2", "bbb", 200, "2026-01-01T00:00:01Z"),
			                                    MakeInstance(3, "Studio", "ccc", 300, "2026-01-01T00:00:02Z")};
			Check(SelectInstance(live, "", "") == 0, "default selects the lowest slot");
			Check(SelectInstance(live, "studio", "") == 2, "selector matches a name case-insensitively");
			Check(SelectInstance(live, "2", "") == 1, "selector matches a slot");
			Check(SelectInstance(live, "pid:300", "") == 2, "selector matches pid:<n>");
			Check(SelectInstance(live, "BBB", "") == 1, "selector matches an id");
			Check(SelectInstance(live, "nothing", "Studio") == -1, "an unmatched selector selects nothing");
			Check(SelectInstance(live, "", "Studio") == 2, "the previous name wins over the lowest slot");
			Check(SelectInstance(live, "Mesh Morpher", "Studio") == 0, "the selector wins over the previous name");
			Check(SelectInstance(live, "", "Gone") == 0, "an unknown previous name falls back to the lowest slot");
			Check(SelectInstance({}, "", "") == -1, "no instances selects nothing");

			Instance editorLow = MakeInstance(1, "Editor", "eee", 400, "2026-01-01T00:00:00Z");
			editorLow.Host = "editor";
			Instance appHigh = MakeInstance(5, "App", "fff", 500, "2026-01-01T00:00:09Z");
			appHigh.Host = "standalone";
			Instance appNoSlot = MakeInstance(0, "Old App", "ggg", 600, "2026-01-01T00:00:10Z");
			appNoSlot.Host = "standalone";
			Check(SelectInstance({editorLow, appHigh}, "", "") == 1, "a standalone app wins over an editor with a lower slot");
			Check(SelectInstance({appHigh, editorLow}, "", "") == 0, "the order of the list does not matter for the host preference");
			Check(SelectInstance({editorLow, appNoSlot}, "", "") == 1, "a standalone app without a slot still wins over an editor");
			Check(SelectInstance({editorLow}, "", "") == 0, "an editor host is chosen when it is the only instance");
			Check(SelectInstance({editorLow, appHigh}, "editor", "") == 0, "an explicit selector can still pick the editor");
			Check(SelectInstance({editorLow, appHigh}, "", "Editor") == 0, "the previous name wins over the host preference");
		}

		void TestHeartbeat()
		{
			ProgressCounter counter;
			double last = 0.0;
			bool bIncreasing = true;
			for (int i = 0; i < 1000; ++i)
			{
				const double next = counter.Next();
				bIncreasing = bIncreasing && next > last;
				last = next;
			}
			Check(bIncreasing, "progress strictly increases");
		}

		void TestModernHelpers()
		{
			Check(modern::NegotiateLegacyVersion("2025-06-18") == "2025-06-18", "initialize keeps a supported version");
			Check(modern::NegotiateLegacyVersion("2024-11-05") == "2024-11-05", "initialize keeps 2024-11-05");
			Check(modern::NegotiateLegacyVersion("1999-01-01") == "2025-11-25", "initialize falls back to 2025-11-25");
			Check(modern::NegotiateLegacyVersion("") == "2025-11-25", "initialize without a version gets 2025-11-25");

			Json good = Request("1", "tools/list", ModernParams());
			Check(modern::IsModernRequest(good), "modern _meta is detected");
			Check(modern::Validate(good).is_null(), "a well-formed modern request passes");
			Check(!modern::IsModernRequest(Request("1", "initialize", ModernParams())), "initialize is never modern");
			Check(!modern::IsModernRequest(Request("1", "tools/list", Json::object())), "a request without _meta is legacy");

			Json noVersion = Request("2", "tools/list", {{"_meta", {{modern::MetaCapabilitiesKey, Json::object()}}}});
			const Json noVersionError = modern::Validate(noVersion);
			Check(noVersionError.value("error", Json::object()).value("code", 0) == -32602, "missing version gives -32602");

			Json noCaps = Request("3", "tools/list", {{"_meta", {{modern::MetaVersionKey, modern::Version}}}});
			Check(modern::Validate(noCaps).value("error", Json::object()).value("code", 0) == -32602, "missing capabilities gives -32602");

			Json oldVersion = Request("4", "tools/list", ModernParams());
			oldVersion["params"]["_meta"][modern::MetaVersionKey] = "1999-01-01";
			const Json unsupported = modern::Validate(oldVersion);
			const Json error = unsupported.value("error", Json::object());
			Check(error.value("code", 0) == -32022, "an unknown version gives -32022");
			const Json supported = error.value("data", Json::object()).value("supported", Json::array());
			Check(std::find(supported.begin(), supported.end(), Json("2026-07-28")) != supported.end()
				&& std::find(supported.begin(), supported.end(), Json("2025-11-25")) != supported.end(),
			      "-32022 lists the supported versions");

			Json forwarded = Request("5", "tools/call", ModernParams());
			forwarded["params"]["_meta"]["progressToken"] = "tok";
			forwarded["params"]["_meta"]["meshmorpher/via"] = "x";
			forwarded["params"]["_meta"][modern::MetaClientInfoKey] = Json::object();
			modern::StripModernMeta(forwarded);
			const Json& meta = forwarded["params"]["_meta"];
			Check(meta.size() == 2 && meta.contains("progressToken") && meta.contains("meshmorpher/via"),
			      "forwarding strips only io.modelcontextprotocol/ keys");
			Json onlyModern = Request("6", "tools/list", ModernParams());
			modern::StripModernMeta(onlyModern);
			Check(!onlyModern["params"].contains("_meta"), "an emptied _meta is removed");

			Json notFound = modern::MakeError("7", -32002, "missing");
			modern::Decorate(notFound, "resources/read", Json::object());
			Check(notFound["error"]["code"] == -32602, "-32002 becomes -32602 for modern clients");

			Json decorated = modern::MakeResult("8", Json::object());
			modern::Decorate(decorated, "tools/list", {{"name", "mesh-morpher"}});
			Check(decorated["result"]["resultType"] == "complete" && decorated["result"].contains("ttlMs")
				&& decorated["result"]["cacheScope"] == "private"
				&& decorated["result"]["_meta"].contains(modern::MetaServerInfoKey),
			      "modern results carry resultType, caching and serverInfo");
			Json call = modern::MakeResult("9", Json::object());
			modern::Decorate(call, "tools/call", Json::object());
			Check(call["result"]["resultType"] == "complete" && !call["result"].contains("ttlMs"), "tools/call gets no caching fields");
		}

		void TestReservedNames()
		{
			const std::vector<std::string>& names = tools::ReservedNames();
			Check(names.size() == 4, "four bridge tools");
			std::set<std::string> listed;
			bool bAnnotated = true;
			for (const Json& tool : tools::ToolList())
			{
				listed.insert(StringOr(tool, "name"));
				const Json annotations = tool.value("annotations", Json::object());
				bAnnotated = bAnnotated && annotations.contains("title") && annotations.contains("readOnlyHint")
					&& annotations.contains("destructiveHint") && annotations.contains("idempotentHint")
					&& annotations.contains("openWorldHint");
			}
			bool bPrefixed = true;
			for (const std::string& name : names)
			{
				bPrefixed = bPrefixed && StartsWith(name, tools::ReservedPrefix) && listed.count(name) == 1;
			}
			Check(bPrefixed && listed.size() == names.size(), "every bridge tool is prefixed and listed");
			Check(bAnnotated, "every bridge tool carries all annotations");
		}

		void TestRouterWithoutApp()
		{
			FScratchDir scratch;
			Options options;
			options.DescriptorDir = Narrow(scratch.Path);
			options.InitWaitSeconds = 0.2;
			options.CallWaitSeconds = 0.2;
			AppLink link(options);
			FOutput output;
			Router router(options, link, [&](const std::string& line) { output.Add(line); });
			router.SetSynchronous(true);

			const double started = NowSeconds();
			router.OnLine(Dump(Request("i", "initialize", {{"protocolVersion", "2025-06-18"}, {"clientInfo", {{"name", "t"}}}})));
			Check(NowSeconds() - started < 1.0, "initialize without an app answers within a second");
			Json init = output.Last();
			Check(init["result"]["protocolVersion"] == "2025-06-18", "initialize echoes a supported version");
			Check(init["result"]["capabilities"]["tools"]["listChanged"] == true, "initialize advertises tool list changes");
			Check(init["result"]["serverInfo"]["name"] == "mesh-morpher", "initialize names the server");
			Check(StringOr(init["result"], "instructions").find("meshmorpher_status") != std::string::npos,
			      "initialize without an app gives the static instructions");

			router.OnLine(Dump(Request("l", "tools/list", Json::object())));
			Json list = output.Last();
			Check(list["result"]["tools"].size() == 4, "tools/list without an app returns the four bridge tools");

			router.OnLine(Dump(Request("c", "tools/call", {{"name", "meshmorpher_status"}, {"arguments", Json::object()}})));
			Json status = output.Last();
			const std::string statusText = status["result"]["content"][0].value("text", "");
			Check(statusText.find("licence") != std::string::npos, "status without an app mentions the licence");

			router.OnLine(Dump(Request("a", "tools/call", {{"name", "get_app_state"}})));
			Json refused = output.Last();
			Check(refused["result"]["isError"] == true && refused["result"]["_meta"]["meshmorpher/error"] == "app_not_connected",
			      "an app tool call without an app is an error result");

			router.OnLine(Dump(Request("r", "resources/read", {{"uri", "meshmorpher://app/instructions"}})));
			Check(output.Last()["error"]["code"] == -32002, "reading an app resource without an app gives -32002");

			router.OnLine(Dump(Request("p", "ping", Json::object())));
			Check(output.Last().contains("result"), "legacy ping is answered locally");

			Json discoverParams = ModernParams();
			router.OnLine(Dump(Request("d", "server/discover", discoverParams)));
			Json discover = output.Last();
			Check(discover.contains("result") && discover["result"]["resultType"] == "complete", "discover returns a DiscoverResult");
			bool bAllVersions = true;
			for (const char* version : {"2026-07-28", "2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"})
			{
				bAllVersions = bAllVersions && std::find(discover["result"]["supportedVersions"].begin(),
				                                         discover["result"]["supportedVersions"].end(), Json(version))
					!= discover["result"]["supportedVersions"].end();
			}
			Check(bAllVersions, "discover lists every supported version");
			Check(discover["result"]["capabilities"]["tools"]["listChanged"] == true && discover["result"].contains("ttlMs")
				&& discover["result"]["cacheScope"] == "private" && discover["result"]["_meta"].contains(modern::MetaServerInfoKey)
				&& !StringOr(discover["result"], "instructions").empty(),
			      "discover carries capabilities, caching, serverInfo and instructions");

			router.OnLine(Dump(Request("m", "tools/list", ModernParams())));
			const Json modernList = output.Last();
			bool bSorted = true;
			std::string previous;
			for (const Json& tool : modernList["result"]["tools"])
			{
				const std::string name = StringOr(tool, "name");
				bSorted = bSorted && previous <= name;
				previous = name;
			}
			Check(bSorted && modernList["result"]["resultType"] == "complete", "modern tools/list is sorted and decorated");

			router.OnLine(Dump(Request("x", "ping", ModernParams())));
			Check(output.Last()["error"]["code"] == -32601, "modern ping is not found");

			Json bad = Request("v", "tools/list", ModernParams());
			bad["params"]["_meta"][modern::MetaVersionKey] = "1999-01-01";
			router.OnLine(Dump(bad));
			Check(output.Last()["error"]["code"] == -32022, "an unsupported modern version is refused");

			router.OnLine(Dump(Request("s", "subscriptions/listen", {{"notifications", {{"toolsListChanged", true}, {"resourcesListChanged", true}}},
			                                                           {"_meta", ModernParams()["_meta"]}})));
			const Json ack = output.Last();
			Check(ack["method"] == "notifications/subscriptions/acknowledged"
				&& ack["params"]["_meta"][modern::MetaSubscriptionKey] == "s" && ack["params"]["notifications"]["toolsListChanged"] == true,
			      "listen is acknowledged with the subscription id");
			const size_t before = output.Count();
			router.NotifyListChanged();
			Check(output.Count() == before + 4, "list changes reach a subscription and a legacy client");
			Check(output.At(before)["method"] == "notifications/tools/list_changed"
				&& output.At(before)["params"]["_meta"][modern::MetaSubscriptionKey] == "s",
			      "list_changed carries the subscription id");
			router.Shutdown();
			const Json closure = output.Last();
			Check(closure["id"] == "s" && closure["result"]["resultType"] == "complete"
				&& closure["result"]["_meta"][modern::MetaSubscriptionKey] == "s",
			      "shutdown closes a subscription gracefully");
		}
	}

	int RunSelfTest()
	{
		Failures = 0;
		TestFraming();
		TestSse();
		TestSelection();
		TestHeartbeat();
		TestModernHelpers();
		TestReservedNames();
		TestRouterWithoutApp();
		if (Failures == 0)
		{
			fprintf(stderr, "selftest passed\n");
			return 0;
		}
		return 1;
	}
}
