// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#pragma once

#include <string>

#include "Options.h"

namespace mmb
{
	struct FAppLocation
	{
		std::wstring Exe;
		/** Where the path came from: option, app-location, registry or path. */
		std::string Source;
		std::string Error;
	};

	/** --exe / MESHMORPHER_EXE, then app-location.json, then the installer's registry key, then PATH. */
	FAppLocation FindAppExe(const Options& Opts);

	struct FLaunchResult
	{
		bool bLaunched = false;
		unsigned long Pid = 0;
		/** Windows refused to detach the child from this process's job, so closing the client may close the app. */
		bool bJobBound = false;
		void* ProcessHandle = nullptr;
		std::string Error;
	};

	/** Starts the app detached, with no inherited handles. A non-empty Graph is passed as its file argument. */
	FLaunchResult LaunchApp(const std::wstring& Exe, const std::string& Graph);

	/** True while the launched process still runs. */
	bool IsProcessRunning(void* ProcessHandle);
	void CloseProcessHandle(void* ProcessHandle);
}
