// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#pragma once

#include <string>
#include <vector>

#include "Json.h"

namespace mmb
{
	/** One running app, as its instances/<id>.json describes it. */
	struct Instance
	{
		std::string Url;
		std::string Token;
		std::string Id;
		std::string Name;
		std::string Host;
		std::string AppVersion;
		std::string EngineVersion;
		std::string Exe;
		std::string StartedUtc;
		std::string Path;
		unsigned long Pid = 0;
		int Slot = 0;
		int Port = 0;
		long long ProcessCreated = 0;
	};

	/** The MeshMorpher folders to read, most likely first. A non-empty override is the only one. */
	std::vector<std::wstring> SettingsFolders(const std::string& dirOverride);

	/** True when the pid is running; fills the image path and the creation FILETIME. */
	bool QueryProcess(unsigned long pid, std::wstring& exe, long long& created);

	/** The pid runs the recorded exe and, when recorded, was created at the recorded time. */
	bool IsLive(const Instance& instance);

	bool ParseInstance(const Json& data, const std::string& path, Instance& out);

	/** Every instance, standalone apps before editor hosts, then lowest slot first. An older app that wrote only mcp-endpoint.json counts when instances/ has none. */
	std::vector<Instance> ListInstances(const std::string& dirOverride, bool bLiveOnly);

	/**
	 * The index into live (sorted standalone first, then lowest slot) of the instance to talk to, or -1.
	 * 1. A non-empty selector: an id, an exact name (case-insensitive), a slot number or pid:<n>; no match means -1.
	 * 2. The name bound before, so a restarted app is found again.
	 * 3. The lowest live slot of a standalone app; an editor host only when no standalone app runs.
	 */
	int SelectInstance(const std::vector<Instance>& live, const std::string& selector, const std::string& previousName);

	/** Identity of the running app; the token is left out unless requested. */
	Json InstanceToJson(const Instance& instance);
	std::string DescribeInstances(const std::vector<Instance>& instances);
}
