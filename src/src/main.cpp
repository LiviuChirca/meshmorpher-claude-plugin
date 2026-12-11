// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
//
// MeshMorpherMCP: a stdio MCP server that forwards to a running Mesh Morpher app over its local HTTP endpoint.
// stdout carries only JSON-RPC messages; every log line goes to stderr or the log file.

#include <cstdio>
#include <vector>

#include <windows.h>

#include "AppLink.h"
#include "Discovery.h"
#include "Log.h"
#include "Options.h"
#include "Router.h"
#include "SelfTest.h"
#include "StdioTransport.h"
#include "Util.h"

int wmain(int argc, wchar_t** argv)
{
	SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);

	std::vector<std::string> args;
	for (int index = 1; index < argc; ++index)
	{
		args.push_back(mmb::Narrow(argv[index]));
	}
	const mmb::Options options = mmb::ParseOptions(args);
	if (!options.LogFile.empty())
	{
		mmb::logger::SetFile(options.LogFile);
	}
	for (const std::string& warning : options.Warnings)
	{
		mmb::logger::Write(warning);
	}

	if (options.bVersion)
	{
		printf("MeshMorpherMCP %s\n", mmb::BridgeVersion());
		return 0;
	}
	if (options.bSelfTest)
	{
		return mmb::RunSelfTest();
	}
	if (options.bList)
	{
		Json list = Json::array();
		for (const mmb::Instance& instance : mmb::ListInstances(options.DescriptorDir, true))
		{
			list.push_back(mmb::InstanceToJson(instance));
		}
		printf("%s\n", mmb::Dump(list).c_str());
		return 0;
	}

	mmb::logger::Write(std::string("MeshMorpherMCP ") + mmb::BridgeVersion() + " started");

	mmb::AppLink link(options);
	mmb::StdioTransport transport;
	mmb::Router router(options, link, [&transport](const std::string& line) { transport.SendLine(line); });
	router.StartMonitor();
	transport.ReadLoop([&router](const std::string& line) { router.OnLine(line); });

	router.Shutdown();
	mmb::logger::Write("stdin closed, exiting");
	fflush(stderr);
	ExitProcess(0);
}
