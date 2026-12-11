// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#pragma once

#include <string>

namespace mmb
{
	namespace logger
	{
		/** Appends every later line to this file as well. stdout is never used: it carries only protocol frames. */
		void SetFile(const std::string& path);
		void Write(const std::string& line);
	}
}
