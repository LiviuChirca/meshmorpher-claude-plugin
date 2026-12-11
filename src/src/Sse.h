// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#pragma once

#include <functional>
#include <string>

namespace mmb
{
	/** Incremental server-sent-events parser. Lines end in LF, CR or CRLF, also when a chunk boundary splits the pair. */
	class SseParser
	{
	public:
		using Handler = std::function<void(const std::string& eventName, const std::string& data)>;

		void Feed(const char* data, size_t size, const Handler& handler);

		/** Dispatches an event whose closing blank line never arrived. */
		void Finish(const Handler& handler);

	private:
		void EndLine(const Handler& handler);
		void Dispatch(const Handler& handler);

		std::string Line;
		std::string EventName;
		std::string Data;
		bool bHasData = false;
		bool bLastWasCr = false;
	};
}
