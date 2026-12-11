// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#include "BridgeTools.h"

#include <algorithm>

#include "Launch.h"
#include "Util.h"

namespace mmb
{
	namespace tools
	{
		const char* const ReservedPrefix = "meshmorpher_";
		const char* const StatusResourceUri = "meshmorpher://bridge/status";

		namespace
		{
			Json Annotations(const char* title, bool bReadOnly, bool bDestructive, bool bIdempotent, bool bOpenWorld)
			{
				Json annotations = Json::object();
				annotations["title"] = title;
				annotations["readOnlyHint"] = bReadOnly;
				annotations["destructiveHint"] = bDestructive;
				annotations["idempotentHint"] = bIdempotent;
				annotations["openWorldHint"] = bOpenWorld;
				return annotations;
			}

			Json Entry(const char* name, const char* title, const char* description, const Json& properties, const Json& annotations)
			{
				Json schema = Json::object();
				schema["type"] = "object";
				schema["properties"] = properties;
				schema["additionalProperties"] = false;
				Json tool = Json::object();
				tool["name"] = name;
				tool["title"] = title;
				tool["description"] = description;
				tool["inputSchema"] = schema;
				tool["annotations"] = annotations;
				return tool;
			}

			Json TextResult(const Json& payload, bool bError = false)
			{
				Json block = Json::object();
				block["type"] = "text";
				block["text"] = Dump(payload);
				Json result = Json::object();
				result["content"] = Json::array({block});
				result["isError"] = bError;
				return result;
			}

			Json Status(AppLink& Link)
			{
				std::string error;
				const bool bConnected = Link.EnsureReady(error, 2.0);
				const std::optional<Instance> bound = Link.Bound();

				Json payload = Json::object();
				payload["connected"] = bConnected;
				payload["bridge_version"] = BridgeVersion();
				if (bConnected && bound.has_value())
				{
					payload["instance"] = InstanceToJson(*bound);
				}
				else
				{
					payload["message"] = NotConnectedText();
				}

				Json others = Json::array();
				for (const Instance& instance : Link.Live())
				{
					if (!bound.has_value() || instance.Id != bound->Id || instance.Pid != bound->Pid)
					{
						others.push_back(InstanceToJson(instance));
					}
				}
				payload["other_instances"] = others;
				const std::string selector = Link.GetSelector();
				if (!selector.empty())
				{
					payload["selector"] = selector;
				}
				const std::string lastError = bConnected ? std::string() : (error.empty() ? Link.LastError() : error);
				if (!lastError.empty())
				{
					payload["last_error"] = lastError;
				}
				return payload;
			}

			Json Instances(AppLink& Link)
			{
				Json list = Json::array();
				for (const Instance& instance : Link.Live())
				{
					Json entry = InstanceToJson(instance);
					const Json summary = Link.ReadResource(instance, "meshmorpher://app/summary", 2.0);
					if (!summary.is_null())
					{
						entry["summary"] = summary;
					}
					list.push_back(entry);
				}
				Json payload = Json::object();
				payload["instances"] = list;
				return payload;
			}

			Json UseInstance(const Json& arguments, AppLink& Link)
			{
				const std::string selector = Trim(StringOr(arguments, "instance"));
				if (selector.empty())
				{
					return ErrorResult("Pass instance: a name such as 'Mesh Morpher 2', a slot number, pid:<n> or an instance id.",
					                   "invalid_arguments");
				}
				const std::vector<Instance> live = Link.Live();
				const int index = SelectInstance(live, selector, std::string());
				if (index < 0)
				{
					return ErrorResult("No running Mesh Morpher matches '" + selector + "'. Running instances: " + DescribeInstances(live) + ".",
					                   "no_such_instance");
				}
				Link.UseInstance(live[static_cast<size_t>(index)]);
				Json payload = Json::object();
				payload["bound"] = InstanceToJson(live[static_cast<size_t>(index)]);
				return TextResult(payload);
			}

			Json OpenInEditor(const std::vector<Instance>& editors, AppLink& Link)
			{
				const Instance& target = editors[static_cast<size_t>(std::max(0, SelectInstance(editors, std::string(), std::string())))];
				Link.UseInstance(target);

				Json call = Json::object();
				call["name"] = "open_app";
				call["arguments"] = Json::object();
				Json request = Json::object();
				request["jsonrpc"] = "2.0";
				request["id"] = "meshmorpher-launch-open-app";
				request["method"] = "tools/call";
				request["params"] = call;

				const AppLink::FExchangeResult exchange = Link.Exchange(request, AppLink::FExchangeHooks(), true);
				if (exchange.Kind != AppLink::FExchangeResult::EKind::Ok)
				{
					return ErrorResult("Mesh Morpher runs inside Unreal Editor as '" + target.Name
					                   + "' but the bridge could not reach it" + (exchange.Detail.empty() ? std::string() : ": " + exchange.Detail)
					                   + ". Nothing was launched.",
					                   "app_not_connected");
				}
				if (exchange.Response.contains("error"))
				{
					return ErrorResult("The editor instance '" + target.Name + "' refused open_app: " + Dump(exchange.Response["error"]),
					                   "open_app_failed");
				}
				const Json* result = Member(exchange.Response, "result");
				std::string appText;
				if (result)
				{
					if (const Json* content = Member(*result, "content"))
					{
						if (content->is_array() && !content->empty())
						{
							appText = StringOr((*content)[0], "text");
						}
					}
					if (result->value("isError", false))
					{
						return ErrorResult("The editor instance '" + target.Name + "' could not open Mesh Morpher: " + appText, "open_app_failed");
					}
				}
				Json payload = Json::object();
				payload["opened_in_editor"] = true;
				payload["instance_name"] = target.Name;
				payload["instance"] = InstanceToJson(target);
				if (!appText.empty())
				{
					payload["message"] = appText;
				}
				return TextResult(payload);
			}

			Json Launch(const Json& arguments, AppLink& Link, const Options& Opts)
			{
				const std::string graph = Trim(StringOr(arguments, "graph"));
				double waitSeconds = Opts.LaunchWaitSeconds;
				if (const Json* wait = Member(arguments, "wait_seconds"))
				{
					if (wait->is_number() && wait->get<double>() >= 0.0)
					{
						waitSeconds = wait->get<double>();
					}
				}

				const std::string host = LowerAscii(Trim(StringOr(arguments, "host")));
				if (!host.empty() && host != "standalone" && host != "editor")
				{
					return ErrorResult("host must be 'standalone' or 'editor'.", "invalid_arguments");
				}

				if (graph.empty() && host != "standalone")
				{
					std::vector<Instance> editors;
					bool bStandaloneRunning = false;
					for (const Instance& instance : Link.Live())
					{
						if (instance.Host == "editor")
						{
							editors.push_back(instance);
						}
						else
						{
							bStandaloneRunning = true;
						}
					}
					if (!editors.empty() && (host == "editor" || !bStandaloneRunning))
					{
						return OpenInEditor(editors, Link);
					}
					if (host == "editor" && editors.empty())
					{
						return ErrorResult("No Unreal Editor with the Mesh Morpher plugin is running. Ask the user to open the editor; "
						                   "the bridge never starts it. Pass host 'standalone' to start the Mesh Morpher app instead.",
						                   "editor_not_running");
					}
				}

				if (graph.empty())
				{
					for (const Instance& instance : Link.Live())
					{
						if (instance.Host != "editor")
						{
							return ErrorResult("Mesh Morpher is already running as '" + instance.Name
							                   + "'. Call meshmorpher_status to connect to it, or pass graph to open a file in a new instance.",
							                   "already_running");
						}
					}
				}
				else if (!FileExists(Widen(graph)))
				{
					return ErrorResult("The graph file does not exist: " + graph, "invalid_arguments");
				}

				const FAppLocation location = FindAppExe(Opts);
				if (location.Exe.empty())
				{
					return ErrorResult(location.Error, "app_not_installed");
				}

				FLaunchResult launched = LaunchApp(location.Exe, graph);
				if (!launched.bLaunched)
				{
					return ErrorResult(launched.Error, "launch_failed");
				}

				const double started = NowSeconds();
				std::string state = "starting";
				std::optional<Instance> found;
				for (;;)
				{
					for (const Instance& instance : Link.Live())
					{
						if (instance.Pid == launched.Pid)
						{
							found = instance;
							break;
						}
					}
					if (found.has_value())
					{
						state = "running";
						break;
					}
					if (!IsProcessRunning(launched.ProcessHandle))
					{
						CloseProcessHandle(launched.ProcessHandle);
						return ErrorResult("Mesh Morpher exited before it became ready.", "launch_failed");
					}
					const double elapsed = NowSeconds() - started;
					if (elapsed > 20.0)
					{
						state = "waiting_for_licence";
					}
					if (elapsed >= waitSeconds)
					{
						break;
					}
					SleepMs(250);
				}
				CloseProcessHandle(launched.ProcessHandle);

				if (found.has_value())
				{
					Link.UseInstance(*found);
				}

				Json payload = Json::object();
				payload["launched"] = true;
				payload["pid"] = launched.Pid;
				payload["state"] = state;
				payload["job_bound"] = launched.bJobBound;
				if (found.has_value())
				{
					payload["instance"] = InstanceToJson(*found);
				}
				else
				{
					payload["message"] = "Mesh Morpher is still starting. It publishes its connection only once its licence is active; "
						"call meshmorpher_status in a moment.";
				}
				return TextResult(payload);
			}
		}

		const std::vector<std::string>& ReservedNames()
		{
			static const std::vector<std::string> Names = {"meshmorpher_status", "meshmorpher_instances", "meshmorpher_use_instance",
			                                              "meshmorpher_launch"};
			return Names;
		}

		bool IsBridgeTool(const std::string& name)
		{
			return StartsWith(name, ReservedPrefix);
		}

		std::string NotConnectedText()
		{
			return "Mesh Morpher is not running, still starting, or not licensed. Open Mesh Morpher (the app, or Unreal Editor with the "
				"Mesh Morpher plugin) and activate your licence, or call meshmorpher_launch if the user wants it opened.";
		}

		Json ErrorResult(const std::string& text, const std::string& code)
		{
			Json block = Json::object();
			block["type"] = "text";
			block["text"] = text;
			Json result = Json::object();
			result["content"] = Json::array({block});
			result["isError"] = true;
			result["_meta"] = {{"meshmorpher/error", code}};
			return result;
		}

		Json ToolList()
		{
			Json instanceProperty = Json::object();
			instanceProperty["instance"] = {
				{"type", "string"},
				{"description", "A name such as 'Mesh Morpher 2', a slot number, pid:<n> or an instance id."}};

			Json launchProperties = Json::object();
			launchProperties["graph"] = {{"type", "string"}, {"description", "A .mmgraph file to open in a new standalone instance."}};
			launchProperties["host"] = {
				{"type", "string"}, {"enum", Json::array({"standalone", "editor"})},
				{"description", "standalone starts the app even when an editor instance runs; editor only accepts a running editor."}};
			launchProperties["wait_seconds"] = {
				{"type", "number"}, {"minimum", 0}, {"description", "How long to wait for the app to become ready."}};

			Json list = Json::array();
			list.push_back(Entry("meshmorpher_status", "Mesh Morpher connection status",
			                     "Shows whether the bridge is connected to a running Mesh Morpher, which instance, and what else runs.",
			                     Json::object(), Annotations("Mesh Morpher connection status", true, false, true, false)));
			list.push_back(Entry("meshmorpher_instances", "List Mesh Morpher instances",
			                     "Lists every running Mesh Morpher with its name, slot, version and a short summary of its state.",
			                     Json::object(), Annotations("List Mesh Morpher instances", true, false, true, false)));
			list.push_back(Entry("meshmorpher_use_instance", "Switch Mesh Morpher instance",
			                     "Binds the bridge to another running Mesh Morpher. Later tool calls go to that instance. "
			                     "Without a selection the bridge prefers a standalone app over an Unreal Editor host, then the lowest slot, then the earliest start.",
			                     instanceProperty, Annotations("Switch Mesh Morpher instance", false, false, true, false)));
			list.push_back(Entry("meshmorpher_launch", "Launch Mesh Morpher",
			                     "Opens Mesh Morpher. When Mesh Morpher runs inside Unreal Editor the bridge binds to it and asks the editor to open its window "
			                     "(opened_in_editor); no process is started and Unreal Editor is never launched. Otherwise it starts the installed "
			                     "Mesh Morpher app and connects to it. A running standalone app takes precedence over an editor instance (already_running). Pass host 'standalone' or a graph to start the app even while an editor instance runs. "
			                     "Call it only when the user asks for Mesh Morpher to be opened.",
			                     launchProperties, Annotations("Launch Mesh Morpher", false, false, false, true)));
			return list;
		}

		Json StatusResourceEntry()
		{
			Json entry = Json::object();
			entry["uri"] = StatusResourceUri;
			entry["name"] = "bridge_status";
			entry["title"] = "Mesh Morpher bridge status";
			entry["description"] = "Whether the stdio bridge is connected to a running Mesh Morpher.";
			entry["mimeType"] = "application/json";
			return entry;
		}

		Json StatusResourceContents(AppLink& Link)
		{
			Json content = Json::object();
			content["uri"] = StatusResourceUri;
			content["mimeType"] = "application/json";
			content["text"] = Dump(Status(Link));
			return Json::array({content});
		}

		Json Call(const std::string& name, const Json& arguments, AppLink& Link, const Options& Opts)
		{
			if (name == "meshmorpher_status")
			{
				return TextResult(Status(Link));
			}
			if (name == "meshmorpher_instances")
			{
				return TextResult(Instances(Link));
			}
			if (name == "meshmorpher_use_instance")
			{
				return UseInstance(arguments, Link);
			}
			if (name == "meshmorpher_launch")
			{
				return Launch(arguments, Link, Opts);
			}
			return ErrorResult("Unknown tool: " + name, "unknown_tool");
		}
	}
}
