// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#pragma once

#include <functional>
#include <mutex>
#include <string>

namespace mmb
{
	/** Splits a byte stream into lines on LF, drops a trailing CR and skips empty lines. */
	class LineSplitter
	{
	public:
		using Handler = std::function<void(const std::string& line)>;

		void Feed(const char* data, size_t size, const Handler& handler);

		/** The last line when the stream ended without a newline. */
		void Finish(const Handler& handler);

	private:
		void Emit(const Handler& handler);

		std::string Pending;
	};

	/** Newline-delimited JSON-RPC on the process's stdin and stdout. Nothing else may write to stdout. */
	class StdioTransport
	{
	public:
		/** Writes one message line. Safe from any thread; frames never interleave. */
		bool SendLine(const std::string& json);

		/** Reads stdin until it closes, handing each line to the handler on the calling thread. */
		void ReadLoop(const LineSplitter::Handler& handler);

	private:
		std::mutex WriteMutex;
	};
}
