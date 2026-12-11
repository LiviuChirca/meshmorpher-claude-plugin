// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#include "AppLink.h"

#include "Http.h"
#include "Log.h"
#include "Sse.h"
#include "Util.h"

namespace mmb
{
	namespace
	{
		const char* const LatestLegacy = "2025-11-25";
		const char* const FallbackLegacy = "2025-06-18";

		bool SameInstance(const Instance& a, const Instance& b)
		{
			return a.Pid == b.Pid && a.Id == b.Id && a.Url == b.Url;
		}

		Json NotificationOf(const char* method)
		{
			Json message = Json::object();
			message["jsonrpc"] = "2.0";
			message["method"] = method;
			return message;
		}
	}

	AppLink::AppLink(const Options& InOptions)
		: Opts(InOptions)
		, Selector(InOptions.Instance)
	{
	}

	void AppLink::SetChangeCallback(std::function<void()> Callback)
	{
		std::lock_guard<std::mutex> lock(StateMutex);
		OnChanged = std::move(Callback);
	}

	void AppLink::SetClientInfo(const Json& ClientInfo)
	{
		if (!ClientInfo.is_object())
		{
			return;
		}
		std::lock_guard<std::mutex> lock(StateMutex);
		ClientInfoJson = ClientInfo;
	}

	void AppLink::SetSelector(const std::string& NewSelector)
	{
		std::lock_guard<std::mutex> lock(StateMutex);
		Selector = Trim(NewSelector);
	}

	std::string AppLink::GetSelector() const
	{
		std::lock_guard<std::mutex> lock(StateMutex);
		return Selector;
	}

	std::optional<Instance> AppLink::Bound() const
	{
		std::lock_guard<std::mutex> lock(StateMutex);
		return BoundInstance;
	}

	bool AppLink::EverBound() const
	{
		std::lock_guard<std::mutex> lock(StateMutex);
		return bEverBound;
	}

	std::string AppLink::LastError() const
	{
		std::lock_guard<std::mutex> lock(StateMutex);
		return LastErrorText;
	}

	std::string AppLink::Instructions() const
	{
		std::lock_guard<std::mutex> lock(StateMutex);
		return AppInstructions;
	}

	std::vector<Instance> AppLink::Live() const
	{
		return ListInstances(Opts.DescriptorDir, true);
	}

	void AppLink::SetBound(const std::optional<Instance>& Target, bool bEndOldSession)
	{
		std::optional<Instance> oldInstance;
		std::string oldSession;
		bool bChanged = false;
		std::function<void()> callback;
		{
			std::lock_guard<std::mutex> lock(StateMutex);
			if (Target.has_value() && BoundInstance.has_value() && SameInstance(*Target, *BoundInstance))
			{
				// The token changes when the user regenerates it; the session stays valid.
				BoundInstance->Token = Target->Token;
				return;
			}
			if (!Target.has_value() && !BoundInstance.has_value())
			{
				return;
			}
			oldInstance = BoundInstance;
			oldSession = SessionId;
			BoundInstance = Target;
			SessionId.clear();
			Protocol.clear();
			AppInstructions.clear();
			bReady = false;
			if (Target.has_value())
			{
				bEverBound = true;
				PreviousName = Target->Name;
				LastErrorText.clear();
			}
			bChanged = true;
			callback = OnChanged;
		}

		if (bChanged)
		{
			if (bEndOldSession && oldInstance.has_value() && !oldSession.empty())
			{
				Post(*oldInstance, "DELETE", oldSession, LatestLegacy, std::string(), nullptr, 2000, 2000);
			}
			logger::Write(Target.has_value() ? "bound to '" + Target->Name + "' (pid " + std::to_string(Target->Pid) + ")"
			                              : std::string("no Mesh Morpher instance is bound"));
			if (callback)
			{
				callback();
			}
		}
	}

	bool AppLink::Resolve(double WaitSeconds)
	{
		const double deadline = NowSeconds() + WaitSeconds;
		for (;;)
		{
			std::string selector;
			std::string previous;
			{
				std::lock_guard<std::mutex> lock(StateMutex);
				selector = Selector;
				previous = PreviousName;
			}
			const std::vector<Instance> live = Live();
			const int index = SelectInstance(live, selector, previous);
			if (index >= 0)
			{
				SetBound(live[static_cast<size_t>(index)], false);
				return true;
			}
			if (NowSeconds() >= deadline)
			{
				SetBound(std::nullopt, false);
				std::string reason;
				if (!selector.empty() && !live.empty())
				{
					reason = "no running Mesh Morpher matches '" + selector + "'. Running instances: " + DescribeInstances(live) + ".";
				}
				else if (!selector.empty())
				{
					reason = "no running Mesh Morpher matches '" + selector + "'.";
				}
				else
				{
					reason = "no running Mesh Morpher instance was found.";
				}
				std::lock_guard<std::mutex> lock(StateMutex);
				LastErrorText = reason;
				return false;
			}
			SleepMs(250);
		}
	}

	std::vector<std::pair<std::string, std::string>> AppLink::MakeHeaders(const Instance& Target, const std::string& Session,
	                                                                       const std::string& ProtocolVersion) const
	{
		std::vector<std::pair<std::string, std::string>> headers;
		headers.emplace_back("Content-Type", "application/json");
		headers.emplace_back("Accept", "application/json, text/event-stream");
		if (!ProtocolVersion.empty())
		{
			headers.emplace_back("MCP-Protocol-Version", ProtocolVersion);
		}
		if (!Session.empty())
		{
			headers.emplace_back("Mcp-Session-Id", Session);
		}
		if (!Target.Token.empty())
		{
			headers.emplace_back("Authorization", "Bearer " + Target.Token);
		}
		return headers;
	}

	AppLink::FPostResult AppLink::Post(const Instance& Target, const std::string& Verb, const std::string& Session,
	                                   const std::string& ProtocolVersion, const std::string& Body, const FExchangeHooks* Hooks,
	                                   unsigned ConnectTimeoutMs, unsigned ReceiveTimeoutMs)
	{
		HttpRequest request;
		request.Verb = Verb;
		request.Url = Target.Url;
		request.Body = Body;
		request.ConnectTimeoutMs = ConnectTimeoutMs;
		request.ReceiveTimeoutMs = ReceiveTimeoutMs;
		request.Headers = MakeHeaders(Target, Session, ProtocolVersion);
		if (Verb == "DELETE")
		{
			request.Headers.erase(request.Headers.begin());
		}

		bool bStream = false;
		SseParser parser;
		std::string accumulated;
		Json final;

		const auto handleMessage = [&](const std::string& text)
		{
			const Json message = ParseJson(text);
			if (message.is_discarded() || !message.is_object())
			{
				return;
			}
			if (message.contains("method"))
			{
				if (Hooks && Hooks->OnNotification)
				{
					Hooks->OnNotification(message);
				}
			}
			else if (message.contains("result") || message.contains("error"))
			{
				final = message;
			}
		};
		const SseParser::Handler onEvent = [&](const std::string&, const std::string& data) { handleMessage(data); };

		const HttpResponse response = HttpExchange(
			request,
			[&](int, const std::string& contentType)
			{
				bStream = LowerAscii(contentType).find("text/event-stream") != std::string::npos;
				if (Hooks && Hooks->OnHeaders)
				{
					Hooks->OnHeaders();
				}
			},
			[&](const char* data, size_t size)
			{
				if (bStream)
				{
					parser.Feed(data, size, onEvent);
				}
				else
				{
					accumulated.append(data, size);
				}
			});

		FPostResult out;
		out.Status = response.Status;
		out.SessionId = response.SessionId;
		if (response.Failure == HttpResponse::EFailure::NotReached)
		{
			out.Outcome = FPostResult::EOutcome::NotReached;
			return out;
		}
		if (response.Failure == HttpResponse::EFailure::Lost)
		{
			out.Outcome = FPostResult::EOutcome::Lost;
			return out;
		}
		if (bStream)
		{
			parser.Finish(onEvent);
		}
		else if (!accumulated.empty())
		{
			handleMessage(accumulated);
		}
		out.Final = final;
		return out;
	}

	bool AppLink::EnsureSession(const Instance& Target, std::string& Error, double ConnectSeconds, bool& bNotReached)
	{
		std::lock_guard<std::mutex> sessionLock(SessionMutex);
		bNotReached = false;
		{
			std::lock_guard<std::mutex> lock(StateMutex);
			if (bReady && BoundInstance.has_value() && SameInstance(*BoundInstance, Target))
			{
				return true;
			}
		}

		Json clientInfo;
		{
			std::lock_guard<std::mutex> lock(StateMutex);
			clientInfo = ClientInfoJson;
		}
		if (!clientInfo.is_object())
		{
			clientInfo = {{"name", "meshmorpher-mcp-bridge"}, {"version", BridgeVersion()}};
		}

		const unsigned connectMs = static_cast<unsigned>(ConnectSeconds * 1000.0);
		for (const char* version : {LatestLegacy, FallbackLegacy})
		{
			Json params = Json::object();
			params["protocolVersion"] = version;
			params["capabilities"] = Json::object();
			params["clientInfo"] = clientInfo;
			params["_meta"] = {{"meshmorpher/via", "stdio-bridge"}, {"meshmorpher/bridge_version", BridgeVersion()}};
			Json request = Json::object();
			request["jsonrpc"] = "2.0";
			request["id"] = "mm-bridge-initialize";
			request["method"] = "initialize";
			request["params"] = params;

			const FPostResult posted = Post(Target, "POST", std::string(), std::string(), Dump(request), nullptr, connectMs, 30000);
			if (posted.Outcome == FPostResult::EOutcome::NotReached)
			{
				bNotReached = true;
				Error = "Mesh Morpher is not accepting connections at " + Target.Url + ".";
				return false;
			}
			if (posted.Outcome == FPostResult::EOutcome::Lost)
			{
				Error = "Mesh Morpher closed the connection during initialize.";
				return false;
			}
			if (posted.Status == 400 && std::string(version) == LatestLegacy)
			{
				continue;
			}
			if (posted.Status == 401 || posted.Status == 403)
			{
				Error = "Mesh Morpher refused the bearer token (HTTP " + std::to_string(posted.Status) + ").";
				return false;
			}
			const Json* result = Member(posted.Final, "result");
			if (posted.Status < 200 || posted.Status >= 300 || !result)
			{
				Error = "Mesh Morpher answered initialize with HTTP " + std::to_string(posted.Status) + ".";
				return false;
			}

			const std::string negotiated = StringOr(*result, "protocolVersion", version);
			Json initialized = NotificationOf("notifications/initialized");
			Post(Target, "POST", posted.SessionId, negotiated, Dump(initialized), nullptr, connectMs, 30000);

			std::lock_guard<std::mutex> lock(StateMutex);
			if (BoundInstance.has_value() && SameInstance(*BoundInstance, Target))
			{
				SessionId = posted.SessionId;
				Protocol = negotiated;
				AppInstructions = StringOr(*result, "instructions");
				bReady = true;
				LastErrorText.clear();
			}
			return true;
		}
		Error = "Mesh Morpher did not accept a supported protocol version.";
		return false;
	}

	bool AppLink::EnsureReady(std::string& Error, double ConnectSeconds)
	{
		if (!Resolve(0.0))
		{
			Error = LastError();
			return false;
		}
		const std::optional<Instance> target = Bound();
		if (!target.has_value())
		{
			Error = LastError();
			return false;
		}
		bool bNotReached = false;
		if (!EnsureSession(*target, Error, ConnectSeconds, bNotReached))
		{
			std::lock_guard<std::mutex> lock(StateMutex);
			LastErrorText = Error;
			return false;
		}
		return true;
	}

	void AppLink::RefreshToken()
	{
		const std::optional<Instance> current = Bound();
		if (!current.has_value())
		{
			return;
		}
		for (const Instance& candidate : Live())
		{
			if (SameInstance(candidate, *current))
			{
				SetBound(candidate, false);
				return;
			}
		}
	}

	void AppLink::DropSession()
	{
		std::lock_guard<std::mutex> lock(StateMutex);
		SessionId.clear();
		Protocol.clear();
		bReady = false;
	}

	AppLink::FExchangeResult AppLink::Exchange(const Json& Request, const FExchangeHooks& Hooks, bool bAllowWait)
	{
		const bool bIsRequest = Request.contains("id") && !Request["id"].is_null();
		const std::string body = Dump(Request);
		bool bRetried401 = false;
		bool bRetried404 = false;
		bool bRetriedConnect = false;
		double resolveWait = (bAllowWait && EverBound()) ? Opts.CallWaitSeconds : 0.0;
		FExchangeResult result;

		for (;;)
		{
			if (!bIsRequest && !Bound().has_value() && !Resolve(0.0))
			{
				result.Kind = FExchangeResult::EKind::NotConnected;
				return result;
			}
			if (!Resolve(resolveWait))
			{
				result.Kind = FExchangeResult::EKind::NotConnected;
				result.Detail = LastError();
				return result;
			}
			resolveWait = 0.0;

			const std::optional<Instance> target = Bound();
			if (!target.has_value())
			{
				result.Kind = FExchangeResult::EKind::NotConnected;
				return result;
			}

			std::string error;
			bool bNotReached = false;
			if (!EnsureSession(*target, error, 5.0, bNotReached))
			{
				{
					std::lock_guard<std::mutex> lock(StateMutex);
					LastErrorText = error;
				}
				if (bNotReached && !bRetriedConnect)
				{
					bRetriedConnect = true;
					SetBound(std::nullopt, false);
					resolveWait = bAllowWait ? Opts.CallWaitSeconds : Opts.InitWaitSeconds;
					continue;
				}
				result.Kind = FExchangeResult::EKind::NotConnected;
				result.Detail = error;
				return result;
			}

			std::string session;
			std::string protocol;
			std::optional<Instance> current;
			{
				std::lock_guard<std::mutex> lock(StateMutex);
				session = SessionId;
				protocol = Protocol;
				current = BoundInstance;
			}
			if (!current.has_value())
			{
				continue;
			}

			const FPostResult posted = Post(*current, "POST", session, protocol, body, &Hooks, 5000);
			if (posted.Outcome == FPostResult::EOutcome::NotReached)
			{
				SetBound(std::nullopt, false);
				if (!bRetriedConnect)
				{
					bRetriedConnect = true;
					resolveWait = bAllowWait ? Opts.CallWaitSeconds : Opts.InitWaitSeconds;
					continue;
				}
				result.Kind = FExchangeResult::EKind::NotConnected;
				result.Detail = "Mesh Morpher is not accepting connections.";
				return result;
			}
			if (posted.Outcome == FPostResult::EOutcome::Lost)
			{
				result.Kind = FExchangeResult::EKind::Disconnected;
				result.Detail = "The connection to Mesh Morpher dropped.";
				return result;
			}
			if (posted.Status == 401 && !bRetried401)
			{
				bRetried401 = true;
				RefreshToken();
				continue;
			}
			if (posted.Status == 404 && !session.empty() && !bRetried404)
			{
				const Json* error404 = Member(posted.Final, "error");
				if (error404 && error404->is_object() && error404->value("code", 0) == -32001)
				{
					bRetried404 = true;
					DropSession();
					continue;
				}
			}

			result.Kind = FExchangeResult::EKind::Ok;
			if (!bIsRequest)
			{
				return result;
			}
			if (posted.Final.is_object())
			{
				result.Response = posted.Final;
			}
			else
			{
				Json envelope = Json::object();
				envelope["jsonrpc"] = "2.0";
				envelope["id"] = Request["id"];
				envelope["error"] = {{"code", -32603},
				                     {"message", "Mesh Morpher answered HTTP " + std::to_string(posted.Status) + " without a JSON-RPC message"}};
				result.Response = envelope;
			}
			return result;
		}
	}

	void AppLink::UseInstance(const Instance& Target)
	{
		{
			std::lock_guard<std::mutex> lock(StateMutex);
			Selector = !Target.Id.empty() ? Target.Id : "pid:" + std::to_string(Target.Pid);
		}
		SetBound(Target, true);
	}

	void AppLink::EndSession(double TimeoutSeconds)
	{
		std::optional<Instance> current;
		std::string session;
		{
			std::lock_guard<std::mutex> lock(StateMutex);
			current = BoundInstance;
			session = SessionId;
		}
		if (current.has_value() && !session.empty())
		{
			Post(*current, "DELETE", session, LatestLegacy, std::string(), nullptr, static_cast<unsigned>(TimeoutSeconds * 1000.0),
			     static_cast<unsigned>(TimeoutSeconds * 1000.0));
		}
	}

	Json AppLink::ReadResource(const Instance& Target, const std::string& Uri, double TimeoutSeconds)
	{
		Json request = Json::object();
		request["jsonrpc"] = "2.0";
		request["id"] = "mm-bridge-read";
		request["method"] = "resources/read";
		request["params"] = {{"uri", Uri}};

		HttpRequest http;
		http.Url = Target.Url;
		http.Body = Dump(request);
		http.ConnectTimeoutMs = static_cast<unsigned>(TimeoutSeconds * 1000.0);
		http.ReceiveTimeoutMs = static_cast<unsigned>(TimeoutSeconds * 1000.0);
		http.Headers = MakeHeaders(Target, std::string(), std::string());
		const HttpResponse response = HttpExchange(http, nullptr, nullptr);
		if (response.Failure != HttpResponse::EFailure::None)
		{
			return Json();
		}
		const Json envelope = ParseJson(response.Body);
		const Json* result = envelope.is_object() ? Member(envelope, "result") : nullptr;
		const Json* contents = result ? Member(*result, "contents") : nullptr;
		if (!contents || !contents->is_array() || contents->empty())
		{
			return Json();
		}
		const std::string text = StringOr((*contents)[0], "text");
		const Json parsed = ParseJson(text);
		return parsed.is_discarded() ? Json(text) : parsed;
	}
}
