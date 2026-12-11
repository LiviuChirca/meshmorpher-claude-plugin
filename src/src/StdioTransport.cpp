// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#include "StdioTransport.h"

#include <vector>

#include <windows.h>

namespace mmb
{
	void LineSplitter::Emit(const Handler& handler)
	{
		std::string line;
		line.swap(Pending);
		if (!line.empty() && line.back() == '\r')
		{
			line.pop_back();
		}
		if (!line.empty())
		{
			handler(line);
		}
	}

	void LineSplitter::Feed(const char* data, size_t size, const Handler& handler)
	{
		for (size_t index = 0; index < size; ++index)
		{
			if (data[index] == '\n')
			{
				Emit(handler);
			}
			else
			{
				Pending.push_back(data[index]);
			}
		}
	}

	void LineSplitter::Finish(const Handler& handler)
	{
		Emit(handler);
	}

	bool StdioTransport::SendLine(const std::string& json)
	{
		std::string frame = json;
		frame.push_back('\n');

		std::lock_guard<std::mutex> lock(WriteMutex);
		HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
		if (out == INVALID_HANDLE_VALUE || out == nullptr)
		{
			return false;
		}
		size_t written = 0;
		while (written < frame.size())
		{
			DWORD chunk = 0;
			if (!WriteFile(out, frame.data() + written, static_cast<DWORD>(frame.size() - written), &chunk, nullptr) || chunk == 0)
			{
				return false;
			}
			written += chunk;
		}
		return true;
	}

	void StdioTransport::ReadLoop(const LineSplitter::Handler& handler)
	{
		HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
		if (in == INVALID_HANDLE_VALUE || in == nullptr)
		{
			return;
		}
		LineSplitter splitter;
		std::vector<char> buffer(65536);
		for (;;)
		{
			DWORD read = 0;
			if (!ReadFile(in, buffer.data(), static_cast<DWORD>(buffer.size()), &read, nullptr) || read == 0)
			{
				break;
			}
			splitter.Feed(buffer.data(), read, handler);
		}
		splitter.Finish(handler);
	}
}
