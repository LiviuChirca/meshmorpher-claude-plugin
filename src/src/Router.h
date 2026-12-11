// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "AppLink.h"
#include "Json.h"
#include "Options.h"

namespace mmb
{
	/**
	 * Turns client messages into app calls and answers. Serves both protocol eras on one stream: a request
	 * with the 2026-07-28 _meta is answered statelessly, initialize selects the earlier revisions.
	 */
	class Router
	{
	public:
		/** Writes one JSON-RPC message as one line. */
		using FEmit = std::function<void(const std::string& line)>;

		Router(const Options& InOptions, AppLink& InLink, FEmit InEmit);
		~Router();

		/** One line from the client. Requests run on their own thread, notifications inline. */
		void OnLine(const std::string& line);

		/** Handles every message on the calling thread (self test). */
		void SetSynchronous(bool bValue) { bSynchronous = bValue; }

		/** stdin closed: ends subscriptions and the app session. */
		void Shutdown();

		void StartMonitor();
		void StopMonitor();

		/** Pushes list_changed to the client, once it is ready for it. */
		void NotifyListChanged();

		/** Marks the client as ready for notifications (self test; normally set by the protocol flow). */
		void SetReady() { bReady = true; }

	private:
		struct FSubscription
		{
			Json RequestId;
			std::string Id;
			bool bTools = false;
			bool bResources = false;
		};

		void Dispatch(const Json& message);
		void HandleNotification(const std::string& method, const Json& message);
		Json HandleRequest(const Json& message, const std::string& method, bool bModern, std::function<void()>& After);
		Json HandleInitialize(const Json& message);
		Json HandleDiscover(const Json& message);
		Json HandleToolsList(const Json& message, bool bModern);
		Json HandleToolsCall(const Json& message, std::function<void()>& After);
		Json HandleResources(const Json& message, const std::string& method);
		Json HandleListen(const Json& message);
		Json Forward(const Json& message, bool bAllowWait, bool bHeartbeat,
		             AppLink::FExchangeResult::EKind* OutKind = nullptr);

		std::string ServerInstructions();
		Json ServerInfo() const;
		void Send(const Json& message);

		const Options Opts;
		AppLink& Link;
		FEmit Emit;
		bool bSynchronous = false;

		std::atomic<bool> bReady{false};
		std::atomic<bool> bLegacy{false};
		std::atomic<bool> bShuttingDown{false};

		std::mutex SubscriptionMutex;
		std::vector<FSubscription> Subscriptions;

		std::thread Monitor;
		std::mutex MonitorMutex;
		std::condition_variable MonitorWake;
		bool bMonitorStop = false;
	};
}
