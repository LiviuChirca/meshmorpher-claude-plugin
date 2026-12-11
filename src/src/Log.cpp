// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#include "Log.h"

#include <cstdio>
#include <fstream>
#include <mutex>

#include "Util.h"

namespace mmb
{
	namespace logger
	{
		namespace
		{
			std::mutex Mutex;
			std::wstring FilePath;
		}

		void SetFile(const std::string& path)
		{
			std::lock_guard<std::mutex> lock(Mutex);
			FilePath = Widen(path);
		}

		void Write(const std::string& line)
		{
			const std::string text = "[" + NowUtcIso() + "] " + line + "\n";
			std::lock_guard<std::mutex> lock(Mutex);
			fwrite(text.data(), 1, text.size(), stderr);
			fflush(stderr);
			if (!FilePath.empty())
			{
				std::ofstream file(FilePath.c_str(), std::ios::binary | std::ios::app);
				if (file)
				{
					file.write(text.data(), static_cast<std::streamsize>(text.size()));
				}
			}
		}
	}
}
