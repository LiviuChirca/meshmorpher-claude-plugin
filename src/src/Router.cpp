// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#include "Router.h"

#include <algorithm>
#include <chrono>
#include <memory>

#include "BridgeTools.h"
#include "Log.h"
#include "Modern.h"
#include "Util.h"

namespace mmb
{
	namespace
	{
		const char* const StaticInstructions =
			"Mesh Morpher is not connected yet. Call meshmorpher_status to see why; meshmorpher_launch starts the app when the "
			"user asks. Once connected, read the resource meshmorpher://app/instructions for the working rules.";

		const char* const BridgeToolsLine =
			"Bridge tools: meshmorpher_status, meshmorpher_instances, meshmorpher_use_instance and meshmorpher_launch manage "
			"the connection to the Mesh Morpher app.\n\n";

		const char* const DisconnectedText =
			"Mesh Morpher closed or restarted during this call; the call may or may not have run. "
			"Check with get_app_state before retrying.";

		Json ProgressTokenOf(const Json& message)
		{
			const Json* params = Member(message, "params");
			const Json* meta = params ? Member(*params, "_meta") : nullptr;
			const Json* token = meta ? Member(*meta, "progressToken") : nullptr;
			return token && (token->is_string() || token->is_number()) ? *token : Json();
		}

		/** Sends the client increasing progress while the app has not started answering. */
		class FHeartbeat
		{
		public:
			FHeartbeat(const Json& InToken, double InIntervalSeconds, std::function<void(const Json&)> InSend)
				: Token(InToken)
				, Interval(InIntervalSeconds)
				, Send(std::move(InSend))
			{
				if (!Token.is_null() && Interval > 0.0)
				{
					Worker = std::thread([this]() { Run(); });
				}
			}

			~FHeartbeat() { Stop(); }

			/** The app answers as a stream and reports progress itself. */
			void Stop()
			{
				{
					std::lock_guard<std::mutex> lock(Mutex);
					bStop = true;
				}
				Wake.notify_all();
				if (Worker.joinable())
				{
					Worker.join();
				}
			}

		private:
			void Run()
			{
				ProgressCounter counter;
				std::unique_lock<std::mutex> lock(Mutex);
				while (!bStop)
				{
					if (Wake.wait_for(lock, std::chrono::duration<double>(Interval), [this]() { return bStop; }))
					{
						break;
					}
					Json params = Json::object();
					params["progressToken"] = Token;
					params["progress"] = counter.Next();
					params["message"] = "Waiting for Mesh Morpher";
					Json notification = Json::object();
					notification["jsonrpc"] = "2.0";
					notification["method"] = "notifications/progress";
					notification["params"] = params;
					Send(notification);
				}
			}

			Json Token;
			double Interval;
			std::function<void(const Json&)> Send;
			std::thread Worker;
			std::mutex Mutex;
			std::condition_variable Wake;
			bool bStop = false;
		};
	}

	Router::Router(const Options& InOptions, AppLink& InLink, FEmit InEmit)
		: Opts(InOptions)
		, Link(InLink)
		, Emit(std::move(InEmit))
	{
		Link.SetChangeCallback([this]() { NotifyListChanged(); });
	}

	Router::~Router()
	{
		StopMonitor();
		Link.SetChangeCallback(nullptr);
	}

	Json Router::ServerInfo() const
	{
		Json info = Json::object();
		info["name"] = "mesh-morpher";
		info["title"] = "Mesh Morpher";
		info["version"] = BridgeVersion();
		return info;
	}

	void Router::Send(const Json& message)
	{
		Emit(Dump(message));
	}

	void Router::OnLine(const std::string& line)
	{
		Json message = ParseJson(line);
		if (message.is_discarded())
		{
			Send(modern::MakeError(Json(), -32700, "Parse error"));
			return;
		}
		if (message.is_array())
		{
			for (const Json& entry : message)
			{
				if (entry.is_object())
				{
					OnLine(Dump(entry));
				}
			}
			return;
		}
		if (!message.is_object())
		{
			Send(modern::MakeError(Json(), -32600, "Invalid Request"));
			return;
		}

		const bool bRequest = message.contains("method") && message.contains("id") && !message["id"].is_null();
		if (!bRequest || bSynchronous)
		{
			Dispatch(message);
			return;
		}
		std::thread([this, message]() { Dispatch(message); }).detach();
	}

	void Router::Dispatch(const Json& message)
	{
		const Json* methodField = Member(message, "method");
		if (!methodField || !methodField->is_string())
		{
			return;
		}
		const std::string method = methodField->get<std::string>();
		const bool bIsRequest = message.contains("id") && !message["id"].is_null();
		if (!bIsRequest)
		{
			HandleNotification(method, message);
			return;
		}

		const Json id = message["id"];
		const bool bModern = modern::IsModernRequest(message);
		if (bModern)
		{
			const Json invalid = modern::Validate(message);
			if (!invalid.is_null())
			{
				Send(invalid);
				return;
			}
			if (const Json* params = Member(message, "params"))
			{
				if (const Json* meta = Member(*params, "_meta"))
				{
					if (const Json* info = Member(*meta, modern::MetaClientInfoKey))
					{
						Link.SetClientInfo(*info);
					}
				}
			}
		}

		std::function<void()> after;
		Json response = HandleRequest(message, method, bModern, after);
		if (response.is_null())
		{
			return;
		}
		if (bModern)
		{
			modern::Decorate(response, method, ServerInfo());
			bReady = true;
		}
		Send(response);
		if (after)
		{
			after();
		}
	}

	void Router::HandleNotification(const std::string& method, const Json& message)
	{
		if (method == "notifications/initialized")
		{
			bReady = true;
			return;
		}

		if (method == "notifications/cancelled")
		{
			const Json* params = Member(message, "params");
			const Json* requestId = params ? Member(*params, "requestId") : nullptr;
			if (requestId)
			{
				std::lock_guard<std::mutex> lock(SubscriptionMutex);
				Subscriptions.erase(std::remove_if(Subscriptions.begin(), Subscriptions.end(),
				                                   [&](const FSubscription& sub) { return sub.RequestId == *requestId; }),
				                    Subscriptions.end());
			}
		}

		Json forwarded = message;
		modern::StripModernMeta(forwarded);
		AppLink::FExchangeHooks hooks;
		Link.Exchange(forwarded, hooks, false);
	}

	std::string Router::ServerInstructions()
	{
		std::string error;
		if (Link.EnsureReady(error, Opts.InitWaitSeconds))
		{
			const std::string instructions = Link.Instructions();
			if (!instructions.empty())
			{
				return BridgeToolsLine + instructions;
			}
		}
		return StaticInstructions;
	}

	Json Router::HandleRequest(const Json& message, const std::string& method, bool bModern, std::function<void()>& After)
	{
		const Json id = message["id"];

		if (method == "initialize")
		{
			return HandleInitialize(message);
		}
		if (method == "server/discover")
		{
			return HandleDiscover(message);
		}
		if (method == "ping" || method == "logging/setLevel")
		{
			if (bModern)
			{
				return modern::MakeError(id, -32601, "Method not found: " + method);
			}
			if (method == "ping")
			{
				return modern::MakeResult(id, Json::object());
			}
		}
		if (method == "subscriptions/listen")
		{
			return HandleListen(message);
		}
		if (method == "tools/list")
		{
			return HandleToolsList(message, bModern);
		}
		if (method == "tools/call")
		{
			return HandleToolsCall(message, After);
		}
		if (method == "resources/list" || method == "resources/templates/list" || method == "resources/read")
		{
			return HandleResources(message, method);
		}
		return Forward(message, false, false);
	}

	Json Router::HandleInitialize(const Json& message)
	{
		const Json id = message["id"];
		const Json* params = Member(message, "params");
		std::string requested;
		if (params)
		{
			requested = StringOr(*params, "protocolVersion");
			if (const Json* info = Member(*params, "clientInfo"))
			{
				Link.SetClientInfo(*info);
			}
		}
		bLegacy = true;

		Json capabilities = Json::object();
		capabilities["tools"] = {{"listChanged", true}};
		capabilities["resources"] = {{"listChanged", true}};

		Json result = Json::object();
		result["protocolVersion"] = modern::NegotiateLegacyVersion(requested);
		result["capabilities"] = capabilities;
		result["serverInfo"] = ServerInfo();
		result["instructions"] = ServerInstructions();
		return modern::MakeResult(id, result);
	}

	Json Router::HandleDiscover(const Json& message)
	{
		return modern::MakeDiscoverResult(message["id"], ServerInstructions(), ServerInfo());
	}

	Json Router::Forward(const Json& message, bool bAllowWait, bool bHeartbeat, AppLink::FExchangeResult::EKind* OutKind)
	{
		const Json id = message["id"];
		Json forwarded = message;
		modern::StripModernMeta(forwarded);

		std::unique_ptr<FHeartbeat> heartbeat;
		AppLink::FExchangeHooks hooks;
		hooks.OnNotification = [this](const Json& notification) { Send(notification); };
		if (bHeartbeat)
		{
			heartbeat.reset(new FHeartbeat(ProgressTokenOf(forwarded), Opts.HeartbeatSeconds, [this](const Json& note) { Send(note); }));
			hooks.OnHeaders = [&heartbeat]() { heartbeat->Stop(); };
		}

		const AppLink::FExchangeResult result = Link.Exchange(forwarded, hooks, bAllowWait);
		heartbeat.reset();
		if (OutKind)
		{
			*OutKind = result.Kind;
		}

		const std::string method = StringOr(message, "method");
		switch (result.Kind)
		{
		case AppLink::FExchangeResult::EKind::Ok:
			return result.Response;
		case AppLink::FExchangeResult::EKind::Disconnected:
			return modern::MakeError(id, -32603, DisconnectedText);
		default:
			return modern::MakeError(id, -32601, "Method not found (Mesh Morpher is not connected): " + method);
		}
	}

	Json Router::HandleToolsList(const Json& message, bool bModern)
	{
		std::vector<Json> tools;
		Json forwarded = message;
		modern::StripModernMeta(forwarded);
		AppLink::FExchangeHooks hooks;
		const AppLink::FExchangeResult result = Link.Exchange(forwarded, hooks, false);

		if (result.Kind == AppLink::FExchangeResult::EKind::Ok)
		{
			const Json* resultField = Member(result.Response, "result");
			const Json* appTools = resultField ? Member(*resultField, "tools") : nullptr;
			if (appTools && appTools->is_array())
			{
				for (const Json& tool : *appTools)
				{
					if (!tools::IsBridgeTool(StringOr(tool, "name")))
					{
						tools.push_back(tool);
					}
				}
			}
		}
		for (const Json& tool : tools::ToolList())
		{
			tools.push_back(tool);
		}
		if (bModern)
		{
			std::stable_sort(tools.begin(), tools.end(), [](const Json& a, const Json& b)
			{
				return StringOr(a, "name") < StringOr(b, "name");
			});
		}

		Json list = Json::array();
		for (const Json& tool : tools)
		{
			list.push_back(tool);
		}
		Json body = Json::object();
		body["tools"] = list;
		return modern::MakeResult(message["id"], body);
	}

	Json Router::HandleToolsCall(const Json& message, std::function<void()>& After)
	{
		const Json id = message["id"];
		const Json* params = Member(message, "params");
		const std::string name = params ? StringOr(*params, "name") : std::string();

		if (tools::IsBridgeTool(name))
		{
			const Json* arguments = Member(*params, "arguments");
			return modern::MakeResult(id, tools::Call(name, arguments ? *arguments : Json::object(), Link, Opts));
		}

		AppLink::FExchangeResult::EKind kind = AppLink::FExchangeResult::EKind::Ok;
		Json response = Forward(message, true, true, &kind);
		if (kind == AppLink::FExchangeResult::EKind::NotConnected)
		{
			return modern::MakeResult(id, tools::ErrorResult(tools::NotConnectedText(), "app_not_connected"));
		}
		if (kind == AppLink::FExchangeResult::EKind::Disconnected)
		{
			return modern::MakeResult(id, tools::ErrorResult(DisconnectedText, "app_disconnected"));
		}
		if (response.contains("error"))
		{
			return response;
		}

		if (name == "load_toolset")
		{
			const Json* result = Member(response, "result");
			if (result && !result->value("isError", false))
			{
				After = [this]() { NotifyListChanged(); };
			}
		}
		return response;
	}

	Json Router::HandleResources(const Json& message, const std::string& method)
	{
		const Json id = message["id"];
		const Json* params = Member(message, "params");

		if (method == "resources/read" && params && StringOr(*params, "uri") == tools::StatusResourceUri)
		{
			Json body = Json::object();
			body["contents"] = tools::StatusResourceContents(Link);
			return modern::MakeResult(id, body);
		}

		AppLink::FExchangeHooks hooks;
		Json forwarded = message;
		modern::StripModernMeta(forwarded);
		const AppLink::FExchangeResult result = Link.Exchange(forwarded, hooks, false);

		if (result.Kind == AppLink::FExchangeResult::EKind::Ok)
		{
			Json response = result.Response;
			if (method == "resources/list" && response.contains("result") && response["result"].is_object()
				&& !(params && Member(*params, "cursor")))
			{
				Json& body = response["result"];
				if (!body.contains("resources") || !body["resources"].is_array())
				{
					body["resources"] = Json::array();
				}
				body["resources"].push_back(tools::StatusResourceEntry());
			}
			return response;
		}
		if (result.Kind == AppLink::FExchangeResult::EKind::Disconnected)
		{
			return modern::MakeError(id, -32603, "Mesh Morpher closed or restarted during this call.");
		}

		if (method == "resources/list")
		{
			Json body = Json::object();
			body["resources"] = Json::array({tools::StatusResourceEntry()});
			return modern::MakeResult(id, body);
		}
		if (method == "resources/templates/list")
		{
			Json body = Json::object();
			body["resourceTemplates"] = Json::array();
			return modern::MakeResult(id, body);
		}
		Json data = Json::object();
		data["reason"] = "app_not_connected";
		if (params)
		{
			data["uri"] = StringOr(*params, "uri");
		}
		return modern::MakeError(id, -32002, "Mesh Morpher is not connected", data);
	}

	Json Router::HandleListen(const Json& message)
	{
		const Json id = message["id"];
		const Json* params = Member(message, "params");
		Json filter = Json::object();
		if (params)
		{
			const Json* nested = Member(*params, "notifications");
			if (!nested)
			{
				nested = Member(*params, "filter");
			}
			filter = nested && nested->is_object() ? *nested : *params;
		}
		const auto flag = [&](const char* key)
		{
			const Json* value = Member(filter, key);
			return value && value->is_boolean() && value->get<bool>();
		};

		FSubscription subscription;
		subscription.RequestId = id;
		subscription.Id = modern::SubscriptionId(id);
		subscription.bTools = flag("toolsListChanged");
		subscription.bResources = flag("resourcesListChanged");

		Send(modern::MakeSubscriptionAck(subscription.Id, subscription.bTools, subscription.bResources));
		{
			std::lock_guard<std::mutex> lock(SubscriptionMutex);
			Subscriptions.push_back(subscription);
		}
		bReady = true;
		return Json();
	}

	void Router::NotifyListChanged()
	{
		if (!bReady || bShuttingDown)
		{
			return;
		}
		std::vector<FSubscription> subscriptions;
		{
			std::lock_guard<std::mutex> lock(SubscriptionMutex);
			subscriptions = Subscriptions;
		}
		for (const FSubscription& subscription : subscriptions)
		{
			if (subscription.bTools)
			{
				Send(modern::MakeListChanged("notifications/tools/list_changed", subscription.Id));
			}
			if (subscription.bResources)
			{
				Send(modern::MakeListChanged("notifications/resources/list_changed", subscription.Id));
			}
		}
		if (bLegacy)
		{
			Send(modern::MakeListChanged("notifications/tools/list_changed", std::string()));
			Send(modern::MakeListChanged("notifications/resources/list_changed", std::string()));
		}
	}

	void Router::Shutdown()
	{
		bShuttingDown = true;
		StopMonitor();
		std::vector<FSubscription> subscriptions;
		{
			std::lock_guard<std::mutex> lock(SubscriptionMutex);
			subscriptions.swap(Subscriptions);
		}
		for (const FSubscription& subscription : subscriptions)
		{
			Send(modern::MakeSubscriptionClosure(subscription.RequestId));
		}
		Link.EndSession(2.0);
	}

	void Router::StartMonitor()
	{
		Monitor = std::thread([this]()
		{
			std::unique_lock<std::mutex> lock(MonitorMutex);
			while (!bMonitorStop)
			{
				if (MonitorWake.wait_for(lock, std::chrono::milliseconds(1500), [this]() { return bMonitorStop; }))
				{
					break;
				}
				if (bReady)
				{
					lock.unlock();
					Link.Resolve(0.0);
					lock.lock();
				}
			}
		});
	}

	void Router::StopMonitor()
	{
		{
			std::lock_guard<std::mutex> lock(MonitorMutex);
			bMonitorStop = true;
		}
		MonitorWake.notify_all();
		if (Monitor.joinable())
		{
			Monitor.join();
		}
	}
}
