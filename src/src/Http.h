// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace mmb
{
	struct HttpRequest
	{
		std::string Verb = "POST";
		std::string Url;
		std::vector<std::pair<std::string, std::string>> Headers;
		std::string Body;
		unsigned ConnectTimeoutMs = 5000;
		/** 0 waits as long as the app takes. */
		unsigned ReceiveTimeoutMs = 0;
	};

	struct HttpResponse
	{
		enum class EFailure
		{
			None,
			/** Nothing was delivered: the connection or the send failed. Safe to retry. */
			NotReached,
			/** The request went out and the answer was lost. */
			Lost
		};

		EFailure Failure = EFailure::None;
		unsigned long WinError = 0;
		int Status = 0;
		std::string ContentType;
		std::string SessionId;
		/** Filled only when no body callback was given. */
		std::string Body;
	};

	using HttpHeadersCallback = std::function<void(int status, const std::string& contentType)>;
	using HttpChunkCallback = std::function<void(const char* data, size_t size)>;

	/** One loopback HTTP exchange through WinHTTP, without a proxy. Body bytes go to onChunk as they arrive. */
	HttpResponse HttpExchange(const HttpRequest& request, const HttpHeadersCallback& onHeaders, const HttpChunkCallback& onChunk);
}
