// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#pragma once

#include <string>
#include <vector>

namespace mmb
{
#ifndef MM_BRIDGE_VERSION
#define MM_BRIDGE_VERSION "0.0.0"
#endif

	inline const char* BridgeVersion()
	{
		return MM_BRIDGE_VERSION;
	}

	struct Options
	{
		/** A name, slot number, pid:<n> or instance id. Empty selects the lowest live slot. */
		std::string Instance;
		/** The MeshMorpher folder that holds mcp-endpoint.json and instances/. Empty means %LOCALAPPDATA%\MeshMorpher. */
		std::string DescriptorDir;
		std::string Exe;
		std::string LogFile;
		double InitWaitSeconds = 3.0;
		double CallWaitSeconds = 90.0;
		double LaunchWaitSeconds = 120.0;
		double HeartbeatSeconds = 10.0;
		bool bVersion = false;
		bool bList = false;
		bool bSelfTest = false;
		std::vector<std::string> Warnings;
	};

	/** args excludes the program name. A value given on the command line beats the environment. */
	Options ParseOptions(const std::vector<std::string>& args);
}
