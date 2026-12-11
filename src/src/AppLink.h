// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#pragma once

#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "Discovery.h"
#include "Json.h"
#include "Options.h"

namespace mmb
{
	/**
	 * The bridge's side of the conversation with the app: which instance it is bound to, the one legacy
	 * streamable-HTTP session on it, and forwarding of requests with the recovery rules (401, 404 on an
	 * unknown session, an app that restarted).
	 */
	class AppLink
	{
	public:
		struct FExchangeHooks
		{
			/** A notification the app sent while the call ran (progress). */
			std::function<void(const Json&)> OnNotification;
			/** The app started answering. A plain JSON answer arrives only when the call is done. */
			std::function<void()> OnHeaders;
		};

		struct FExchangeResult
		{
			enum class EKind
			{
				Ok,
				/** No instance could be reached; the app never saw the request. */
				NotConnected,
				/** The connection dropped after the request went out. */
				Disconnected
			};

			EKind Kind = EKind::NotConnected;
			/** The JSON-RPC envelope the app answered with; null for a notification. */
			Json Response;
			std::string Detail;
		};

		explicit AppLink(const Options& InOptions);

		/** Called, with no lock held, when the bound instance connects, disconnects or changes. */
		void SetChangeCallback(std::function<void()> Callback);

		/** The clientInfo the app sees in its initialize. */
		void SetClientInfo(const Json& ClientInfo);

		void SetSelector(const std::string& Selector);
		std::string GetSelector() const;

		std::optional<Instance> Bound() const;
		bool EverBound() const;
		std::string LastError() const;
		std::string Instructions() const;

		/** Picks the instance by the selection rules and binds it, waiting up to WaitSeconds for one to appear. */
		bool Resolve(double WaitSeconds);

		/** Resolve without waiting, and the session on the result. False carries the reason in Error. */
		bool EnsureReady(std::string& Error, double ConnectSeconds);

		/** Forwards one JSON-RPC message. bAllowWait lets a call wait out an app restart for CallWaitSeconds. */
		FExchangeResult Exchange(const Json& Request, const FExchangeHooks& Hooks, bool bAllowWait);

		/** Binds to this instance for good: the selector becomes its id, and the old session is ended. */
		void UseInstance(const Instance& Target);

		/** DELETE on the app session, best effort. */
		void EndSession(double TimeoutSeconds);

		/** resources/read without a session, for the summary of an instance that is not the bound one. */
		Json ReadResource(const Instance& Target, const std::string& Uri, double TimeoutSeconds);

		std::vector<Instance> Live() const;

	private:
		struct FPostResult
		{
			enum class EOutcome
			{
				Done,
				NotReached,
				Lost
			};

			EOutcome Outcome = EOutcome::Done;
			int Status = 0;
			std::string SessionId;
			Json Final;
		};

		void SetBound(const std::optional<Instance>& Target, bool bEndOldSession);
		bool EnsureSession(const Instance& Target, std::string& Error, double ConnectSeconds, bool& bNotReached);
		FPostResult Post(const Instance& Target, const std::string& Verb, const std::string& SessionId,
		                 const std::string& Protocol, const std::string& Body, const FExchangeHooks* Hooks,
		                 unsigned ConnectTimeoutMs, unsigned ReceiveTimeoutMs = 0);
		std::vector<std::pair<std::string, std::string>> MakeHeaders(const Instance& Target, const std::string& SessionId,
		                                                             const std::string& Protocol) const;
		void RefreshToken();
		void DropSession();

		Options Opts;

		mutable std::mutex StateMutex;
		std::mutex SessionMutex;
		std::optional<Instance> BoundInstance;
		std::string SessionId;
		std::string Protocol;
		std::string AppInstructions;
		std::string Selector;
		std::string PreviousName;
		std::string LastErrorText;
		Json ClientInfoJson;
		bool bReady = false;
		bool bEverBound = false;
		std::function<void()> OnChanged;
	};
}
