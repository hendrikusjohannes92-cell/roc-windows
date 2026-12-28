// RocClient.h - one UDP socket that talks to "roc osc".
//
// Publishes on topics, asks for topics and keeps asking so the request does
// not run out.  Nothing here runs on a thread of its own: Poll() renews the
// requests and reads what has arrived, and is called from one thread, by
// URocSubsystem once per frame.

#pragma once

#include "CoreMinimal.h"
#include "RocOsc.h"

class FInternetAddr;
class FSocket;

class ROCUNREAL_API FRocClient
{
public:
	static constexpr int32 DefaultPort = 11010;

	FRocClient();
	~FRocClient();

	FRocClient(const FRocClient&) = delete;
	FRocClient& operator=(const FRocClient&) = delete;

	/** Opens the socket.  Host is an IPv4 address; roc osc listens on 127.0.0.1. */
	bool Open(const FString& Host = TEXT("127.0.0.1"), int32 Port = DefaultPort);
	void Close();
	bool IsOpen() const { return Socket != nullptr; }

	/** True if roc osc answered within the last three seconds. */
	bool IsConnected() const;

	/**
	 * Publishes on a topic.  With a type the values fill the fields of that
	 * message type; without, roc osc chooses the type from the values.
	 */
	bool Publish(const FString& Topic, const FString& Type, const TArray<FRocOscArgument>& Values);

	/** Asks roc osc for a topic, now and every two seconds from then on. */
	bool Subscribe(const FString& Topic);
	void Unsubscribe(const FString& Topic);

	/** False if the message does not fit a UDP packet or the socket is closed. */
	bool Send(const FRocOscMessage& Message);

	/**
	 * Renews the requests when they are due and hands every message that has
	 * arrived to OnMessage, /roc/error and /roc/topics included.  /roc/pong is
	 * not passed on.
	 */
	void Poll(TFunctionRef<void(const FRocOscMessage&)> OnMessage);

private:
	FSocket* Socket = nullptr;
	TSharedPtr<FInternetAddr> Bridge;
	TSharedPtr<FInternetAddr> Sender;
	TSet<FString> Topics;
	TArray<uint8> Buffer;
	TArray<uint8> Packet;
	TArray<FRocOscMessage> Messages;
	double NextRenewal = 0.0;
	double LastPong = -1.0;
};
