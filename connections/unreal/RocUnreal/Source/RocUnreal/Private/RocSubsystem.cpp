#include "RocSubsystem.h"

#include "Misc/CoreMisc.h"

DEFINE_LOG_CATEGORY_STATIC(LogRoc, Log, All);

bool URocSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningCommandlet();
}

void URocSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Client = MakeUnique<FRocClient>();
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &URocSubsystem::Tick));
}

void URocSubsystem::Deinitialize()
{
	FTSTicker::RemoveTicker(TickHandle);
	TickHandle.Reset();
	Client.Reset();
	Requests.Reset();
	Super::Deinitialize();
}

void URocSubsystem::SetBridge(const FString& Host, int32 Port)
{
	BridgeHost = Host;
	BridgePort = Port;
	if (Client.IsValid() && Client->IsOpen())
	{
		// The requests move to the new address.
		Client->Close();
		if (EnsureOpen())
		{
			for (const TPair<FString, int32>& Request : Requests)
			{
				Client->Subscribe(Request.Key);
			}
		}
	}
}

bool URocSubsystem::EnsureOpen()
{
	if (!Client.IsValid())
	{
		return false;
	}
	if (Client->IsOpen())
	{
		return true;
	}
	if (!Client->Open(BridgeHost, BridgePort))
	{
		UE_LOG(LogRoc, Warning, TEXT("ROC: no socket to %s:%d"), *BridgeHost, BridgePort);
		return false;
	}
	return true;
}

void URocSubsystem::Publish(const FString& Topic, const TArray<double>& Numbers, const TArray<FString>& Texts, const FString& Type)
{
	if (Topic.IsEmpty() || !EnsureOpen())
	{
		return;
	}
	TArray<FRocOscArgument> Values;
	Values.Reserve(Numbers.Num() + Texts.Num());
	for (const double Number : Numbers)
	{
		Values.Add(FRocOscArgument::MakeNumber(Number));
	}
	for (const FString& Text : Texts)
	{
		Values.Add(FRocOscArgument::MakeText(Text));
	}
	if (!Client->Publish(Topic, Type, Values))
	{
		UE_LOG(LogRoc, Warning, TEXT("ROC: a message for %s does not fit a UDP packet"), *Topic);
	}
}

void URocSubsystem::Subscribe(const FString& Topic)
{
	if (Topic.IsEmpty() || !EnsureOpen())
	{
		return;
	}
	int32& Count = Requests.FindOrAdd(Topic);
	if (Count == 0 && !Client->Subscribe(Topic))
	{
		Requests.Remove(Topic);
		UE_LOG(LogRoc, Warning, TEXT("ROC: the topic name %s does not fit a UDP packet"), *Topic);
		return;
	}
	++Count;
}

void URocSubsystem::Unsubscribe(const FString& Topic)
{
	int32* Count = Requests.Find(Topic);
	if (Count == nullptr)
	{
		return;
	}
	if (--(*Count) <= 0)
	{
		Requests.Remove(Topic);
		if (Client.IsValid())
		{
			Client->Unsubscribe(Topic);
		}
	}
}

bool URocSubsystem::IsConnected() const
{
	return Client.IsValid() && Client->IsConnected();
}

bool URocSubsystem::Tick(float DeltaSeconds)
{
	if (Client.IsValid() && Client->IsOpen())
	{
		Client->Poll([this](const FRocOscMessage& Message) { Dispatch(Message); });
	}
	return true;
}

void URocSubsystem::Dispatch(const FRocOscMessage& Message)
{
	if (Message.Address == TEXT("/roc/error"))
	{
		FString Text;
		for (const FRocOscArgument& Argument : Message.Arguments)
		{
			if (Argument.Kind == FRocOscArgument::EKind::Text)
			{
				Text = Argument.Text;
				break;
			}
		}
		UE_LOG(LogRoc, Warning, TEXT("roc osc: %s"), *Text);
		OnError.Broadcast(Text);
		return;
	}
	if (Message.Address.StartsWith(TEXT("/roc/")))
	{
		OnNativeMessage.Broadcast(Message);     // /roc/topics and the like
		return;
	}
	OnNativeMessage.Broadcast(Message);
	if (OnMessage.IsBound())
	{
		TArray<double> Numbers;
		TArray<FString> Texts;
		Message.Split(Numbers, Texts);
		OnMessage.Broadcast(Message.Address, Numbers, Texts);
	}
}
