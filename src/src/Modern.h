// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#pragma once

#include <string>
#include <vector>

#include "Json.h"

namespace mmb
{
	/** The stateless 2026-07-28 revision: every request carries its version and capabilities in params._meta. */
	namespace modern
	{
		extern const char* const Version;
		extern const char* const MetaVersionKey;
		extern const char* const MetaCapabilitiesKey;
		extern const char* const MetaClientInfoKey;
		extern const char* const MetaServerInfoKey;
		extern const char* const MetaSubscriptionKey;

		/** Every revision the bridge answers, newest first. */
		const std::vector<std::string>& SupportedVersions();

		/** The revision initialize settles on: the client's when the bridge speaks it, else 2025-11-25. */
		std::string NegotiateLegacyVersion(const std::string& requested);

		/** True for a request, other than initialize, whose params._meta carries the revision's required keys. */
		bool IsModernRequest(const Json& message);

		/** Null when the request is well formed, else the error envelope to send. */
		Json Validate(const Json& message);

		/** Removes the io.modelcontextprotocol/* keys from params._meta, and the _meta itself when nothing else is left. */
		void StripModernMeta(Json& message);

		/** resultType, serverInfo and, on lists, reads and discover, ttlMs and cacheScope. Errors are rewritten too. */
		void Decorate(Json& response, const std::string& method, const Json& serverInfo);

		Json MakeError(const Json& id, int code, const std::string& message, const Json& data = Json());
		Json MakeResult(const Json& id, const Json& result);

		Json MakeDiscoverResult(const Json& id, const std::string& instructions, const Json& serverInfo);

		/** The id of a listen request as the string its notifications carry. */
		std::string SubscriptionId(const Json& requestId);
		Json MakeSubscriptionAck(const std::string& subscriptionId, bool bTools, bool bResources);
		Json MakeListChanged(const char* method, const std::string& subscriptionId);
		Json MakeSubscriptionClosure(const Json& requestId);
	}
}
