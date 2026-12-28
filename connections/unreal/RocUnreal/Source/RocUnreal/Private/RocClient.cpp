#include "RocClient.h"

#include "Common/UdpSocketBuilder.h"
#include "HAL/PlatformTime.h"
#include "IPAddress.h"
#include "Interfaces/IPv4/IPv4Address.h"
#include "SocketSubsystem.h"
#include "Sockets.h"

FRocClient::FRocClient()
{
}

FRocClient::~FRocClient()
{
	Close();
}

bool FRocClient::Open(const FString& Host, int32 Port)
{
	Close();

	ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	FIPv4Address Address;
	if (SocketSubsystem == nullptr || Port <= 0 || Port > 65535 || !FIPv4Address::Parse(Host, Address))
	{
		return false;
	}

	// Bound to the loopback address when the bridge is on this machine, so
	// that nothing from the network can reach the socket.
	const FIPv4Address Local = Address.IsLoopbackAddress() ? Address : FIPv4Address::Any;
	Socket = FUdpSocketBuilder(TEXT("ROC"))
		.AsNonBlocking()
		.BoundToAddress(Local)
		.BoundToPort(0)
		.WithReceiveBufferSize(1 << 20)
		.Build();
	if (Socket == nullptr)
	{
		return false;
	}

	Bridge = SocketSubsystem->CreateInternetAddr();
	Bridge->SetIp(Address.Value);
	Bridge->SetPort(Port);
	Sender = SocketSubsystem->CreateInternetAddr();
	Buffer.SetNumUninitialized(65536);
	NextRenewal = 0.0;
	LastPong = -1.0;
	return true;
}

void FRocClient::Close()
{
	if (Socket != nullptr)
	{
		for (const FString& Topic : Topics)
		{
			FRocOscMessage Message;
			Message.Address = TEXT("/roc/unsub");
			Message.Arguments.Add(FRocOscArgument::MakeText(Topic));
			Send(Message);
		}
		Socket->Close();
		if (ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM))
		{
			SocketSubsystem->DestroySocket(Socket);
		}
		Socket = nullptr;
	}
	Topics.Reset();
	Bridge.Reset();
	Sender.Reset();
	LastPong = -1.0;
}

bool FRocClient::IsConnected() const
{
	return Socket != nullptr && LastPong >= 0.0 && FPlatformTime::Seconds() - LastPong < 3.0;
}

bool FRocClient::Publish(const FString& Topic, const FString& Type, const TArray<FRocOscArgument>& Values)
{
	FRocOscMessage Message;
	if (Type.IsEmpty())
	{
		Message.Address = Topic;
	}
	else
	{
		Message.Address = TEXT("/roc/pub");
		Message.Arguments.Add(FRocOscArgument::MakeText(Topic));
		Message.Arguments.Add(FRocOscArgument::MakeText(Type));
	}
	Message.Arguments.Append(Values);
	return Send(Message);
}

bool FRocClient::Subscribe(const FString& Topic)
{
	FRocOscMessage Message;
	Message.Address = TEXT("/roc/sub");
	Message.Arguments.Add(FRocOscArgument::MakeText(Topic));
	if (!Send(Message))
	{
		return false;
	}
	Topics.Add(Topic);
	return true;
}

void FRocClient::Unsubscribe(const FString& Topic)
{
	if (Topics.Remove(Topic) > 0)
	{
		FRocOscMessage Message;
		Message.Address = TEXT("/roc/unsub");
		Message.Arguments.Add(FRocOscArgument::MakeText(Topic));
		Send(Message);
	}
}

bool FRocClient::Send(const FRocOscMessage& Message)
{
	if (Socket == nullptr || !Bridge.IsValid())
	{
		return false;
	}
	RocOsc::Encode(Message, Packet);
	if (Packet.Num() > RocOsc::MaxPacket)
	{
		return false;
	}
	int32 Sent = 0;
	// Nobody listening is not an error here; IsConnected() says so.
	Socket->SendTo(Packet.GetData(), Packet.Num(), Sent, *Bridge);
	return true;
}

void FRocClient::Poll(TFunctionRef<void(const FRocOscMessage&)> OnMessage)
{
	if (Socket == nullptr)
	{
		return;
	}

	const double Now = FPlatformTime::Seconds();
	if (Now >= NextRenewal)
	{
		NextRenewal = Now + 2.0;
		FRocOscMessage Ping;
		Ping.Address = TEXT("/roc/ping");
		Send(Ping);
		for (const FString& Topic : Topics)
		{
			FRocOscMessage Request;
			Request.Address = TEXT("/roc/sub");
			Request.Arguments.Add(FRocOscArgument::MakeText(Topic));
			Send(Request);
		}
	}

	// At most this many datagrams per call, so a flood cannot hold a frame.
	for (int32 Count = 0; Count < 512; ++Count)
	{
		uint32 Pending = 0;
		if (!Socket->HasPendingData(Pending))
		{
			break;
		}
		int32 Read = 0;
		if (!Socket->RecvFrom(Buffer.GetData(), Buffer.Num(), Read, *Sender) || Read <= 0)
		{
			// On Windows a send to a port nobody listens on comes back as an
			// error of the next receive.  roc osc not running is not an error.
			break;
		}
		if (!RocOsc::Decode(Buffer.GetData(), Read, Messages))
		{
			continue;
		}
		for (const FRocOscMessage& Message : Messages)
		{
			if (Message.Address == TEXT("/roc/pong"))
			{
				LastPong = Now;
				continue;
			}
			OnMessage(Message);
		}
	}
}
