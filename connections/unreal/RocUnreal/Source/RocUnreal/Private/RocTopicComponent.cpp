#include "RocTopicComponent.h"

#include "Engine/Engine.h"
#include "RocSubsystem.h"

namespace RocTopicPrivate
{
	static URocSubsystem* Subsystem()
	{
		return GEngine != nullptr ? GEngine->GetEngineSubsystem<URocSubsystem>() : nullptr;
	}
}

URocTopicComponent::URocTopicComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URocTopicComponent::BeginPlay()
{
	Super::BeginPlay();
	if (bReceive)
	{
		StartReceiving();
	}
}

void URocTopicComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopReceiving();
	Super::EndPlay(EndPlayReason);
}

void URocTopicComponent::StartReceiving()
{
	URocSubsystem* Roc = RocTopicPrivate::Subsystem();
	if (Roc == nullptr || Topic.IsEmpty() || Asked == Topic)
	{
		return;
	}
	StopReceiving();
	Roc->OnMessage.AddDynamic(this, &URocTopicComponent::HandleMessage);
	Roc->Subscribe(Topic);
	Asked = Topic;
}

void URocTopicComponent::StopReceiving()
{
	if (Asked.IsEmpty())
	{
		return;
	}
	if (URocSubsystem* Roc = RocTopicPrivate::Subsystem())
	{
		Roc->OnMessage.RemoveDynamic(this, &URocTopicComponent::HandleMessage);
		Roc->Unsubscribe(Asked);
	}
	Asked.Reset();
}

void URocTopicComponent::HandleMessage(const FString& InTopic, const TArray<double>& Numbers, const TArray<FString>& Texts)
{
	if (InTopic != Asked)
	{
		return;
	}
	LastNumbers = Numbers;
	LastTexts = Texts;
	++Count;
	OnMessage.Broadcast(Numbers, Texts);
}

void URocTopicComponent::Publish(const TArray<double>& Numbers)
{
	if (URocSubsystem* Roc = RocTopicPrivate::Subsystem())
	{
		Roc->Publish(Topic, Numbers, TArray<FString>(), Type);
	}
}

void URocTopicComponent::PublishNumber(double Number)
{
	TArray<double> Numbers;
	Numbers.Add(Number);
	Publish(Numbers);
}

void URocTopicComponent::PublishVector(const FVector& Vector)
{
	TArray<double> Numbers;
	Numbers.Add(Vector.X);
	Numbers.Add(Vector.Y);
	Numbers.Add(Vector.Z);
	Publish(Numbers);
}

void URocTopicComponent::PublishText(const FString& Text)
{
	if (URocSubsystem* Roc = RocTopicPrivate::Subsystem())
	{
		TArray<FString> Texts;
		Texts.Add(Text);
		Roc->Publish(Topic, TArray<double>(), Texts, Type);
	}
}
