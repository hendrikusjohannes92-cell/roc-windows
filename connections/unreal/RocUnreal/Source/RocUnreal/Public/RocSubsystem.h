// RocSubsystem.h - ROS 2 topics for Blueprints and C++, through "roc osc".
//
// One per engine.  It opens its socket the first time something is
// published or asked for, and looks at it once per frame on the game
// thread, so every event arrives on the game thread.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "RocClient.h"
#include "Subsystems/EngineSubsystem.h"
#include "RocSubsystem.generated.h"

/** A message of a topic: its numbers and its texts, each in their order. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FRocTopicMessage, const FString&, Topic, const TArray<double>&, Numbers, const TArray<FString>&, Texts);

/** Something roc osc could not do, in its words. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRocBridgeError, const FString&, Text);

UCLASS(meta = (DisplayName = "ROC Subsystem"))
class ROCUNREAL_API URocSubsystem : public UEngineSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Where roc osc listens.  The default is 127.0.0.1, port 11010. */
	UFUNCTION(BlueprintCallable, Category = "ROC")
	void SetBridge(const FString& Host = TEXT("127.0.0.1"), int32 Port = 11010);

	/**
	 * Publishes on a topic.  Numbers first, then texts.  With a type, such as
	 * geometry_msgs/msg/Twist, the values fill the fields of that type in the
	 * order it declares them.
	 */
	UFUNCTION(BlueprintCallable, Category = "ROC", meta = (AutoCreateRefTerm = "Numbers,Texts"))
	void Publish(const FString& Topic, const TArray<double>& Numbers, const TArray<FString>& Texts, const FString& Type = TEXT(""));

	/** Asks for a topic.  Every Subscribe needs one Unsubscribe. */
	UFUNCTION(BlueprintCallable, Category = "ROC")
	void Subscribe(const FString& Topic);

	UFUNCTION(BlueprintCallable, Category = "ROC")
	void Unsubscribe(const FString& Topic);

	/** True if roc osc answered within the last three seconds. */
	UFUNCTION(BlueprintPure, Category = "ROC")
	bool IsConnected() const;

	/** Every message of every topic that was asked for. */
	UPROPERTY(BlueprintAssignable, Category = "ROC")
	FRocTopicMessage OnMessage;

	UPROPERTY(BlueprintAssignable, Category = "ROC")
	FRocBridgeError OnError;

	/** For C++: every message as it arrived, before OnMessage. */
	DECLARE_MULTICAST_DELEGATE_OneParam(FNativeMessage, const FRocOscMessage&);
	FNativeMessage OnNativeMessage;

private:
	bool EnsureOpen();
	bool Tick(float DeltaSeconds);
	void Dispatch(const FRocOscMessage& Message);

	TUniquePtr<FRocClient> Client;
	FTSTicker::FDelegateHandle TickHandle;
	TMap<FString, int32> Requests;      // topic -> how often it was asked for
	FString BridgeHost = TEXT("127.0.0.1");
	int32 BridgePort = FRocClient::DefaultPort;
};
