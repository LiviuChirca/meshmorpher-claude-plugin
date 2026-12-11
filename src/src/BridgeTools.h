// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#pragma once

#include <string>
#include <vector>

#include "AppLink.h"
#include "Json.h"
#include "Options.h"

namespace mmb
{
	/** The tools the bridge answers itself. The prefix is reserved: the app never registers a tool under it. */
	namespace tools
	{
		extern const char* const ReservedPrefix;

		/** Every tool name the bridge serves. */
		const std::vector<std::string>& ReservedNames();

		/** tools/list entries, with annotations. */
		Json ToolList();

		bool IsBridgeTool(const std::string& name);

		/** The text a caller sees while no app is reachable. */
		std::string NotConnectedText();

		/** A tools/call result that failed, with a code the client can read in _meta. */
		Json ErrorResult(const std::string& text, const std::string& code);

		/** The resource a client reads to see the bridge's state when no app answers. */
		extern const char* const StatusResourceUri;
		Json StatusResourceEntry();
		Json StatusResourceContents(AppLink& Link);

		/** Runs one bridge tool and returns the tools/call result. */
		Json Call(const std::string& name, const Json& arguments, AppLink& Link, const Options& Opts);
	}
}
