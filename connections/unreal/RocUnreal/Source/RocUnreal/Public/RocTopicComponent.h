// RocTopicComponent.h - one ROS 2 topic on an actor.
//
// Add "ROC Topic" to an actor and give it a topic.  With Receive on, the
// event On Message fires for every message of that topic while the game
// runs.  Publish sends on the same topic.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RocTopicComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FRocComponentMessage, const TArray<double>&, Numbers, const TArray<FString>&, Texts);

UCLASS(ClassGroup = (ROC), meta = (BlueprintSpawnableComponent, DisplayName = "ROC Topic"))
class ROCUNREAL_API URocTopicComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URocTopicComponent();

	/** The ROS topic, like /chatter or /live/song/get/tempo. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ROC")
	FString Topic;

	/** Ask roc osc for the topic while the game runs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ROC")
	bool bReceive = true;

	/** Optional message type for publishing, like geometry_msgs/msg/Twist. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ROC")
	FString Type;

	/** A message of the topic arrived. */
	UPROPERTY(BlueprintAssignable, Category = "ROC")
	FRocComponentMessage OnMessage;

	/** The numbers of the latest message. */
	UPROPERTY(BlueprintReadOnly, Category = "ROC")
	TArray<double> LastNumbers;

	/** The texts of the latest message. */
	UPROPERTY(BlueprintReadOnly, Category = "ROC")
	TArray<FString> LastTexts;

	/** How many messages have arrived. */
	UPROPERTY(BlueprintReadOnly, Category = "ROC")
	int32 Count = 0;

	UFUNCTION(BlueprintCallable, Category = "ROC", meta = (AutoCreateRefTerm = "Numbers"))
	void Publish(const TArray<double>& Numbers);

	UFUNCTION(BlueprintCallable, Category = "ROC")
	void PublishNumber(double Number);

	/** Publishes X, Y and Z, in that order. */
	UFUNCTION(BlueprintCallable, Category = "ROC")
	void PublishVector(const FVector& Vector);

	UFUNCTION(BlueprintCallable, Category = "ROC")
	void PublishText(const FString& Text);

	/** Starts receiving.  BeginPlay calls it when Receive is on. */
	UFUNCTION(BlueprintCallable, Category = "ROC")
	void StartReceiving();

	/** Stops receiving.  EndPlay calls it. */
	UFUNCTION(BlueprintCallable, Category = "ROC")
	void StopReceiving();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void HandleMessage(const FString& InTopic, const TArray<double>& Numbers, const TArray<FString>& Texts);

	/** The topic that was asked for; empty while not receiving. */
	FString Asked;
};
