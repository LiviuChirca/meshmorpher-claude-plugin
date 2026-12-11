// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#include "Util.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>
#include <thread>

#include <windows.h>

namespace mmb
{
	std::wstring Widen(const std::string& utf8)
	{
		if (utf8.empty())
		{
			return std::wstring();
		}
		const int count = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
		if (count <= 0)
		{
			return std::wstring();
		}
		std::wstring out(static_cast<size_t>(count), L'\0');
		MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), &out[0], count);
		return out;
	}

	std::string Narrow(const std::wstring& wide)
	{
		if (wide.empty())
		{
			return std::string();
		}
		const int count = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
		if (count <= 0)
		{
			return std::string();
		}
		std::string out(static_cast<size_t>(count), '\0');
		WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), &out[0], count, nullptr, nullptr);
		return out;
	}

	std::string LowerAscii(std::string text)
	{
		for (char& c : text)
		{
			if (c >= 'A' && c <= 'Z')
			{
				c = static_cast<char>(c - 'A' + 'a');
			}
		}
		return text;
	}

	std::string Trim(const std::string& text)
	{
		size_t begin = 0;
		size_t end = text.size();
		while (begin < end && (text[begin] == ' ' || text[begin] == '\t' || text[begin] == '\r' || text[begin] == '\n'))
		{
			++begin;
		}
		while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r' || text[end - 1] == '\n'))
		{
			--end;
		}
		return text.substr(begin, end - begin);
	}

	bool StartsWith(const std::string& text, const std::string& prefix)
	{
		return text.size() >= prefix.size() && text.compare(0, prefix.size(), prefix) == 0;
	}

	bool IsDigits(const std::string& text)
	{
		if (text.empty())
		{
			return false;
		}
		for (const char c : text)
		{
			if (c < '0' || c > '9')
			{
				return false;
			}
		}
		return true;
	}

	std::string GetEnv(const char* name)
	{
		const std::wstring wideName = Widen(name);
		const DWORD needed = GetEnvironmentVariableW(wideName.c_str(), nullptr, 0);
		if (needed == 0)
		{
			return std::string();
		}
		std::wstring value(static_cast<size_t>(needed), L'\0');
		const DWORD written = GetEnvironmentVariableW(wideName.c_str(), &value[0], needed);
		value.resize(written);
		return Narrow(value);
	}

	std::string NowUtcIso()
	{
		SYSTEMTIME t;
		GetSystemTime(&t);
		char buffer[40];
		snprintf(buffer, sizeof(buffer), "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", t.wYear, t.wMonth, t.wDay, t.wHour,
		         t.wMinute, t.wSecond, t.wMilliseconds);
		return buffer;
	}

	double NowSeconds()
	{
		using Clock = std::chrono::steady_clock;
		return std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
	}

	void SleepMs(unsigned milliseconds)
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
	}

	bool FileExists(const std::wstring& path)
	{
		const DWORD attributes = GetFileAttributesW(path.c_str());
		return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
	}

	std::string ReadTextFile(const std::wstring& path)
	{
		std::ifstream stream(path.c_str(), std::ios::binary);
		if (!stream)
		{
			return std::string();
		}
		std::ostringstream buffer;
		buffer << stream.rdbuf();
		std::string text = buffer.str();
		if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB
			&& static_cast<unsigned char>(text[2]) == 0xBF)
		{
			text.erase(0, 3);
		}
		return text;
	}

	std::string NormalisePath(const std::string& path)
	{
		std::string out = LowerAscii(path);
		for (char& c : out)
		{
			if (c == '\\')
			{
				c = '/';
			}
		}
		return out;
	}
}
