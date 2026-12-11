// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#pragma once

#include <string>

namespace mmb
{
	std::wstring Widen(const std::string& utf8);
	std::string Narrow(const std::wstring& wide);
	std::string LowerAscii(std::string text);
	std::string Trim(const std::string& text);
	bool StartsWith(const std::string& text, const std::string& prefix);
	bool IsDigits(const std::string& text);

	/** The variable as UTF-8, empty when unset. */
	std::string GetEnv(const char* name);

	std::string NowUtcIso();
	double NowSeconds();
	void SleepMs(unsigned milliseconds);
	bool FileExists(const std::wstring& path);
	std::string ReadTextFile(const std::wstring& path);

	/** Lower case, forward slashes: two spellings of one path compare equal. */
	std::string NormalisePath(const std::string& path);

	/** Strictly increasing progress values, one counter per token. */
	class ProgressCounter
	{
	public:
		double Next() { return ++Value; }

	private:
		double Value = 0.0;
	};
}
