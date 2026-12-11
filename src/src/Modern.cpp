// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#include "Modern.h"

namespace mmb
{
	namespace modern
	{
		const char* const Version = "2026-07-28";
		const char* const MetaVersionKey = "io.modelcontextprotocol/protocolVersion";
		const char* const MetaCapabilitiesKey = "io.modelcontextprotocol/clientCapabilities";
		const char* const MetaClientInfoKey = "io.modelcontextprotocol/clientInfo";
		const char* const MetaServerInfoKey = "io.modelcontextprotocol/serverInfo";
		const char* const MetaSubscriptionKey = "io.modelcontextprotocol/subscriptionId";

		namespace
		{
			constexpr int CodeUnsupportedVersion = -32022;

			const Json* ParamsMeta(const Json& message)
			{
				const Json* params = Member(message, "params");
				const Json* meta = params ? Member(*params, "_meta") : nullptr;
				return meta && meta->is_object() ? meta : nullptr;
			}

			bool IsModernKey(const std::string& key)
			{
				return key.rfind("io.modelcontextprotocol/", 0) == 0;
			}

			bool WantsCaching(const std::string& method)
			{
				return method == "server/discover" || method == "tools/list" || method == "resources/list"
					|| method == "resources/templates/list" || method == "resources/read";
			}
		}

		const std::vector<std::string>& SupportedVersions()
		{
			static const std::vector<std::string> Versions = {Version, "2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};
			return Versions;
		}

		std::string NegotiateLegacyVersion(const std::string& requested)
		{
			if (requested == "2025-11-25" || requested == "2025-06-18" || requested == "2025-03-26" || requested == "2024-11-05")
			{
				return requested;
			}
			return "2025-11-25";
		}

		bool IsModernRequest(const Json& message)
		{
			const Json* method = Member(message, "method");
			if (!method || !method->is_string() || method->get<std::string>() == "initialize")
			{
				return false;
			}
			const Json* meta = ParamsMeta(message);
			return meta && (Member(*meta, MetaVersionKey) || Member(*meta, MetaCapabilitiesKey));
		}

		Json Validate(const Json& message)
		{
			const Json id = message.value("id", Json());
			const Json* meta = ParamsMeta(message);
			const Json* version = meta ? Member(*meta, MetaVersionKey) : nullptr;
			if (!version || !version->is_string())
			{
				return MakeError(id, -32602, std::string("Missing ") + MetaVersionKey);
			}
			if (version->get<std::string>() != Version)
			{
				Json data = Json::object();
				data["supported"] = SupportedVersions();
				data["requested"] = *version;
				return MakeError(id, CodeUnsupportedVersion, "Unsupported protocol version", data);
			}
			const Json* capabilities = Member(*meta, MetaCapabilitiesKey);
			if (!capabilities || !capabilities->is_object())
			{
				return MakeError(id, -32602, std::string("Missing ") + MetaCapabilitiesKey);
			}
			return Json();
		}

		void StripModernMeta(Json& message)
		{
			if (!message.is_object() || !message.contains("params") || !message["params"].is_object())
			{
				return;
			}
			Json& params = message["params"];
			if (!params.contains("_meta") || !params["_meta"].is_object())
			{
				return;
			}
			Json& meta = params["_meta"];
			std::vector<std::string> doomed;
			for (auto it = meta.begin(); it != meta.end(); ++it)
			{
				if (IsModernKey(it.key()))
				{
					doomed.push_back(it.key());
				}
			}
			for (const std::string& key : doomed)
			{
				meta.erase(key);
			}
			if (meta.empty())
			{
				params.erase("_meta");
			}
		}

		void Decorate(Json& response, const std::string& method, const Json& serverInfo)
		{
			if (!response.is_object())
			{
				return;
			}
			if (response.contains("error") && response["error"].is_object())
			{
				Json& error = response["error"];
				if (method == "resources/read" && error.value("code", 0) == -32002)
				{
					error["code"] = -32602;
				}
				return;
			}
			if (!response.contains("result") || !response["result"].is_object())
			{
				return;
			}
			Json& result = response["result"];
			if (!result.contains("resultType"))
			{
				result["resultType"] = "complete";
			}
			if (!result.contains("_meta") || !result["_meta"].is_object())
			{
				result["_meta"] = Json::object();
			}
			result["_meta"][MetaServerInfoKey] = serverInfo;
			if (WantsCaching(method))
			{
				if (!result.contains("ttlMs"))
				{
					result["ttlMs"] = 0;
				}
				if (!result.contains("cacheScope"))
				{
					result["cacheScope"] = "private";
				}
			}
		}

		Json MakeError(const Json& id, int code, const std::string& message, const Json& data)
		{
			Json error = Json::object();
			error["code"] = code;
			error["message"] = message;
			if (!data.is_null())
			{
				error["data"] = data;
			}
			Json envelope = Json::object();
			envelope["jsonrpc"] = "2.0";
			envelope["id"] = id;
			envelope["error"] = error;
			return envelope;
		}

		Json MakeResult(const Json& id, const Json& result)
		{
			Json envelope = Json::object();
			envelope["jsonrpc"] = "2.0";
			envelope["id"] = id;
			envelope["result"] = result;
			return envelope;
		}

		Json MakeDiscoverResult(const Json& id, const std::string& instructions, const Json& serverInfo)
		{
			Json capabilities = Json::object();
			capabilities["tools"] = {{"listChanged", true}};
			capabilities["resources"] = {{"listChanged", true}};

			Json result = Json::object();
			result["supportedVersions"] = SupportedVersions();
			result["capabilities"] = capabilities;
			result["instructions"] = instructions;
			Json envelope = MakeResult(id, result);
			Decorate(envelope, "server/discover", serverInfo);
			return envelope;
		}

		std::string SubscriptionId(const Json& requestId)
		{
			return requestId.is_string() ? requestId.get<std::string>() : requestId.dump();
		}

		Json MakeSubscriptionAck(const std::string& subscriptionId, bool bTools, bool bResources)
		{
			Json honoured = Json::object();
			if (bTools)
			{
				honoured["toolsListChanged"] = true;
			}
			if (bResources)
			{
				honoured["resourcesListChanged"] = true;
			}
			Json params = Json::object();
			params["_meta"] = {{MetaSubscriptionKey, subscriptionId}};
			params["notifications"] = honoured;
			Json notification = Json::object();
			notification["jsonrpc"] = "2.0";
			notification["method"] = "notifications/subscriptions/acknowledged";
			notification["params"] = params;
			return notification;
		}

		Json MakeListChanged(const char* method, const std::string& subscriptionId)
		{
			Json notification = Json::object();
			notification["jsonrpc"] = "2.0";
			notification["method"] = method;
			if (!subscriptionId.empty())
			{
				notification["params"] = {{"_meta", {{MetaSubscriptionKey, subscriptionId}}}};
			}
			return notification;
		}

		Json MakeSubscriptionClosure(const Json& requestId)
		{
			Json result = Json::object();
			result["resultType"] = "complete";
			result["_meta"] = {{MetaSubscriptionKey, SubscriptionId(requestId)}};
			return MakeResult(requestId, result);
		}
	}
}
