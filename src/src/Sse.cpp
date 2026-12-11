// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#include "Sse.h"

namespace mmb
{
	void SseParser::Feed(const char* data, size_t size, const Handler& handler)
	{
		for (size_t index = 0; index < size; ++index)
		{
			const char c = data[index];
			if (c == '\n')
			{
				if (bLastWasCr)
				{
					bLastWasCr = false;
					continue;
				}
				EndLine(handler);
			}
			else if (c == '\r')
			{
				bLastWasCr = true;
				EndLine(handler);
			}
			else
			{
				bLastWasCr = false;
				Line.push_back(c);
			}
		}
	}

	void SseParser::Finish(const Handler& handler)
	{
		if (!Line.empty())
		{
			EndLine(handler);
		}
		Dispatch(handler);
	}

	void SseParser::Dispatch(const Handler& handler)
	{
		if (bHasData)
		{
			handler(EventName.empty() ? std::string("message") : EventName, Data);
		}
		EventName.clear();
		Data.clear();
		bHasData = false;
	}

	void SseParser::EndLine(const Handler& handler)
	{
		std::string line;
		line.swap(Line);
		if (line.empty())
		{
			Dispatch(handler);
			return;
		}
		if (line[0] == ':')
		{
			return;
		}
		std::string field = line;
		std::string value;
		const size_t colon = line.find(':');
		if (colon != std::string::npos)
		{
			field = line.substr(0, colon);
			value = line.substr(colon + 1);
			if (!value.empty() && value[0] == ' ')
			{
				value.erase(0, 1);
			}
		}
		if (field == "data")
		{
			if (bHasData)
			{
				Data.push_back('\n');
			}
			Data += value;
			bHasData = true;
		}
		else if (field == "event")
		{
			EventName = value;
		}
	}
}
