// The plugin's automation tests.  Run them with
//
//     Automation RunTests RocUnreal
//
//   RocUnreal.Osc.Codec          encode, decode, the OSC specification's
//                                example, bundles, every truncation of a
//                                valid packet
//   RocUnreal.Bridge.RoundTrip   through a running "roc osc": the client,
//                                the subsystem and a component each publish
//                                on a topic of their own and must get the
//                                message back
//   RocUnreal.Bridge.Actor       a ROC Topic component on an actor in a
//                                world that plays, with a listener bound
//                                the way a Blueprint binds: the event
//                                fires, and after the actor ends play the
//                                bridge sends the topic no more
//
// The two Bridge tests need "roc osc" on 127.0.0.1:11010.  Without one they
// only say so, unless the editor was started with -RocRequireBridge: then
// they fail.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "RocClient.h"
#include "RocOsc.h"
#include "RocSubsystem.h"
#include "RocTestListener.h"
#include "RocTopicComponent.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRocOscCodecTest, "RocUnreal.Osc.Codec", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FRocOscCodecTest::RunTest(const FString& Parameters)
{
	// What goes out comes back.
	{
		FRocOscMessage Message;
		Message.Address = TEXT("/roc_unreal/test");
		Message.Arguments.Add(FRocOscArgument::MakeNumber(3.0));
		Message.Arguments.Add(FRocOscArgument::MakeNumber(2.5));
		Message.Arguments.Add(FRocOscArgument::MakeText(TEXT("caf\u00e9")));
		Message.Arguments.Add(FRocOscArgument::MakeBoolean(true));
		Message.Arguments.Add(FRocOscArgument::MakeInteger(5000000000LL));
		Message.Arguments.Add(FRocOscArgument::MakeNumber(-7.0));

		TArray<uint8> Bytes;
		RocOsc::Encode(Message, Bytes);
		TestEqual(TEXT("a packet is a multiple of four bytes"), Bytes.Num() % 4, 0);

		TArray<FRocOscMessage> Decoded;
		TestTrue(TEXT("its own packet decodes"), RocOsc::Decode(Bytes.GetData(), Bytes.Num(), Decoded));
		if (Decoded.Num() == 1 && Decoded[0].Arguments.Num() == 6)
		{
			const TArray<FRocOscArgument>& Arguments = Decoded[0].Arguments;
			TestEqual(TEXT("the address"), Decoded[0].Address, FString(TEXT("/roc_unreal/test")));
			TestTrue(TEXT("a whole number stays whole"), Arguments[0].Kind == FRocOscArgument::EKind::Integer && Arguments[0].Integer == 3);
			TestTrue(TEXT("a number"), Arguments[1].Kind == FRocOscArgument::EKind::Real && Arguments[1].Real == 2.5);
			TestTrue(TEXT("a text, not only ASCII"), Arguments[2].Kind == FRocOscArgument::EKind::Text && Arguments[2].Text == TEXT("caf\u00e9"));
			TestTrue(TEXT("true"), Arguments[3].Kind == FRocOscArgument::EKind::Boolean && Arguments[3].AsNumber() == 1.0);
			TestTrue(TEXT("a whole number beyond 32 bits"), Arguments[4].Kind == FRocOscArgument::EKind::Integer && Arguments[4].Integer == 5000000000LL);
			TestTrue(TEXT("a negative whole number"), Arguments[5].Integer == -7);

			TArray<double> Numbers;
			TArray<FString> Texts;
			Decoded[0].Split(Numbers, Texts);
			TestTrue(TEXT("numbers and texts apart"), Numbers.Num() == 5 && Texts.Num() == 1);
		}
		else
		{
			AddError(TEXT("its own packet decodes to one message with six arguments"));
		}

		// Every truncation is refused or decoded, never read out of bounds.
		for (int32 Length = 0; Length < Bytes.Num(); ++Length)
		{
			TArray<uint8> Cut(Bytes.GetData(), Length);
			TArray<FRocOscMessage> Ignored;
			RocOsc::Decode(Cut.GetData(), Cut.Num(), Ignored);
		}
	}

	// The first example of the OSC 1.0 specification: /oscillator/4/frequency ,f 440.0
	{
		const uint8 Example[] = {
			0x2f, 0x6f, 0x73, 0x63, 0x69, 0x6c, 0x6c, 0x61, 0x74, 0x6f, 0x72, 0x2f, 0x34, 0x2f, 0x66, 0x72,
			0x65, 0x71, 0x75, 0x65, 0x6e, 0x63, 0x79, 0x00, 0x2c, 0x66, 0x00, 0x00, 0x43, 0xdc, 0x00, 0x00 };
		TArray<FRocOscMessage> Decoded;
		TestTrue(TEXT("the specification's example decodes"), RocOsc::Decode(Example, UE_ARRAY_COUNT(Example), Decoded));
		TestTrue(TEXT("and says 440"), Decoded.Num() == 1 && Decoded[0].Address == TEXT("/oscillator/4/frequency") &&
			Decoded[0].Arguments.Num() == 1 && Decoded[0].Arguments[0].AsNumber() == 440.0);
	}

	// A bundle of two messages.
	{
		FRocOscMessage First;
		First.Address = TEXT("/a");
		First.Arguments.Add(FRocOscArgument::MakeNumber(1.0));
		FRocOscMessage Second;
		Second.Address = TEXT("/b");
		Second.Arguments.Add(FRocOscArgument::MakeText(TEXT("two")));
		TArray<uint8> One;
		TArray<uint8> Two;
		RocOsc::Encode(First, One);
		RocOsc::Encode(Second, Two);

		TArray<uint8> Bundle;
		const uint8 Head[16] = { '#', 'b', 'u', 'n', 'd', 'l', 'e', 0, 0, 0, 0, 0, 0, 0, 0, 1 };
		Bundle.Append(Head, 16);
		for (const TArray<uint8>* Part : { &One, &Two })
		{
			const uint32 Size = static_cast<uint32>(Part->Num());
			Bundle.Add(static_cast<uint8>(Size >> 24));
			Bundle.Add(static_cast<uint8>(Size >> 16));
			Bundle.Add(static_cast<uint8>(Size >> 8));
			Bundle.Add(static_cast<uint8>(Size));
			Bundle.Append(*Part);
		}
		TArray<FRocOscMessage> Decoded;
		TestTrue(TEXT("a bundle decodes"), RocOsc::Decode(Bundle.GetData(), Bundle.Num(), Decoded));
		TestTrue(TEXT("to its two messages"), Decoded.Num() == 2 && Decoded[0].Address == TEXT("/a") && Decoded[1].Address == TEXT("/b"));
	}

	// What is not OSC is refused.
	{
		const uint8 Garbage[] = { 'n', 'o', 't', ' ', 'o', 's', 'c', 0 };
		TArray<FRocOscMessage> Decoded;
		TestFalse(TEXT("no leading slash"), RocOsc::Decode(Garbage, UE_ARRAY_COUNT(Garbage), Decoded));
		TestFalse(TEXT("nothing"), RocOsc::Decode(nullptr, 0, Decoded));
	}
	return true;
}

namespace RocTestsPrivate
{
	/** What the three parts of the round trip have seen so far. */
	struct FRoundTrip
	{
		TUniquePtr<FRocClient> Client;
		FString ClientTopic;
		FString SubsystemTopic;
		FString ComponentTopic;
		TStrongObjectPtr<URocTopicComponent> Component;
		FDelegateHandle NativeHandle;
		double Started = 0.0;
		double NextSend = 0.0;
		bool bClientGot = false;
		bool bSubsystemGot = false;
		bool bAnswered = false;
	};

	static bool SameNumbers(const TArray<double>& Numbers)
	{
		return Numbers.Num() == 3 && Numbers[0] == 1.0 && Numbers[1] == 2.5 && Numbers[2] == 3.0;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRocBridgeRoundTripTest, "RocUnreal.Bridge.RoundTrip", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FRocBridgeRoundTripTest::RunTest(const FString& Parameters)
{
	using namespace RocTestsPrivate;

	URocSubsystem* Roc = GEngine != nullptr ? GEngine->GetEngineSubsystem<URocSubsystem>() : nullptr;
	if (!TestNotNull(TEXT("the ROC subsystem exists"), Roc))
	{
		return false;
	}

	const bool bRequired = FParse::Param(FCommandLine::Get(), TEXT("RocRequireBridge"));
	const FString Suffix = FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(8).ToLower();

	TSharedRef<FRoundTrip> State = MakeShared<FRoundTrip>();
	State->ClientTopic = FString::Printf(TEXT("/roc_unreal_test/client_%s"), *Suffix);
	State->SubsystemTopic = FString::Printf(TEXT("/roc_unreal_test/subsystem_%s"), *Suffix);
	State->ComponentTopic = FString::Printf(TEXT("/roc_unreal_test/component_%s"), *Suffix);
	State->Started = FPlatformTime::Seconds();

	// 1. The client on its own.
	State->Client = MakeUnique<FRocClient>();
	TestTrue(TEXT("the client opens its socket"), State->Client->Open());
	State->Client->Subscribe(State->ClientTopic);

	// 2. The subsystem, as C++ sees it.
	Roc->Subscribe(State->SubsystemTopic);
	State->NativeHandle = Roc->OnNativeMessage.AddLambda([State](const FRocOscMessage& Message)
	{
		if (Message.Address == State->SubsystemTopic)
		{
			TArray<double> Numbers;
			TArray<FString> Texts;
			Message.Split(Numbers, Texts);
			State->bSubsystemGot = State->bSubsystemGot || SameNumbers(Numbers);
		}
	});

	// 3. The component, as a Blueprint sees it.
	State->Component.Reset(NewObject<URocTopicComponent>(GetTransientPackage()));
	State->Component->Topic = State->ComponentTopic;
	State->Component->StartReceiving();

	// Publish until everything has come back.  A message sent before roc osc
	// has made the subscription is kept by it for two seconds at most, so it
	// is sent again every second.
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([State, Roc]()
	{
		const double Now = FPlatformTime::Seconds();
		State->Client->Poll([State](const FRocOscMessage& Message)
		{
			if (Message.Address == State->ClientTopic)
			{
				TArray<double> Numbers;
				TArray<FString> Texts;
				Message.Split(Numbers, Texts);
				State->bClientGot = State->bClientGot || SameNumbers(Numbers);
			}
		});
		State->bAnswered = State->bAnswered || State->Client->IsConnected();
		if (Now >= State->NextSend)
		{
			State->NextSend = Now + 1.0;
			TArray<FRocOscArgument> Values;
			Values.Add(FRocOscArgument::MakeNumber(1.0));
			Values.Add(FRocOscArgument::MakeNumber(2.5));
			Values.Add(FRocOscArgument::MakeNumber(3.0));
			State->Client->Publish(State->ClientTopic, FString(), Values);

			TArray<double> Numbers;
			Numbers.Add(1.0);
			Numbers.Add(2.5);
			Numbers.Add(3.0);
			Roc->Publish(State->SubsystemTopic, Numbers, TArray<FString>(), FString());
			State->Component->Publish(Numbers);
		}
		// Without an answer in five seconds there is no roc osc; no point in waiting longer.
		if (!State->bAnswered && Now - State->Started > 5.0)
		{
			return true;
		}
		return State->bClientGot && State->bSubsystemGot && State->Component->Count > 0;
	}, 20.0f));

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State, Roc, bRequired]()
	{
		if (!State->bAnswered)
		{
			if (bRequired)
			{
				AddError(TEXT("roc osc does not answer on 127.0.0.1:11010"));
			}
			else
			{
				AddWarning(TEXT("roc osc does not answer on 127.0.0.1:11010; the round trip was not run"));
			}
		}
		else
		{
			TestTrue(TEXT("the client gets its own message back"), State->bClientGot);
			TestTrue(TEXT("the subsystem gets its message back"), State->bSubsystemGot);
			TestTrue(TEXT("the component gets its message back"), State->Component->Count > 0 && SameNumbers(State->Component->LastNumbers));
			TestTrue(TEXT("the subsystem says roc osc answers"), Roc->IsConnected());
			AddInfo(FString::Printf(TEXT("round trip through roc osc in %.2f s"), FPlatformTime::Seconds() - State->Started));
		}
		State->Component->StopReceiving();
		State->Component.Reset();
		Roc->OnNativeMessage.Remove(State->NativeHandle);
		Roc->Unsubscribe(State->SubsystemTopic);
		State->Client.Reset();
		return true;
	}));
	return true;
}

namespace RocTestsPrivate
{
	/** A world that plays, an actor in it, and a ROC Topic component on the actor. */
	struct FActorTrip
	{
		UWorld* World = nullptr;
		TStrongObjectPtr<URocTestListener> Listener;
		TWeakObjectPtr<AActor> Actor;
		TWeakObjectPtr<URocTopicComponent> Component;
		FDelegateHandle NativeHandle;
		FString Topic;
		double Started = 0.0;
		double NextSend = 0.0;
		double Stopped = 0.0;
		int32 AfterEndOfPlay = 0;
		bool bAnswered = false;

		/** The way the engine's own tests make a world that plays. */
		void Create()
		{
			World = UWorld::CreateWorld(EWorldType::Game, /*bInformEngineOfWorld*/ false, TEXT("RocUnrealTestWorld"));
			World->AddToRoot();
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->GetWorldSettings()->NotifyBeginPlay();   // what the game state does when play starts
		}

		void Destroy()
		{
			if (World != nullptr)
			{
				if (World->HasBegunPlay())
				{
					World->EndPlay(EEndPlayReason::Quit);
				}
				World->DestroyWorld(/*bInformEngineOfWorld*/ false);
				GEngine->DestroyWorldContext(World);
				World->RemoveFromRoot();
				World = nullptr;
			}
			Listener.Reset();
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRocBridgeActorTest, "RocUnreal.Bridge.Actor", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FRocBridgeActorTest::RunTest(const FString& Parameters)
{
	using namespace RocTestsPrivate;

	URocSubsystem* Roc = GEngine != nullptr ? GEngine->GetEngineSubsystem<URocSubsystem>() : nullptr;
	if (!TestNotNull(TEXT("the ROC subsystem exists"), Roc))
	{
		return false;
	}
	const bool bRequired = FParse::Param(FCommandLine::Get(), TEXT("RocRequireBridge"));

	TSharedRef<FActorTrip> State = MakeShared<FActorTrip>();
	State->Topic = FString::Printf(TEXT("/roc_unreal_test/actor_%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(8).ToLower());
	State->Started = FPlatformTime::Seconds();
	State->Create();
	TestTrue(TEXT("the world plays"), State->World->HasBegunPlay());

	// An actor with the component, and a listener bound like a Blueprint event.
	AActor* Actor = State->World->SpawnActor<AActor>();
	State->Actor = Actor;
	URocTopicComponent* Component = NewObject<URocTopicComponent>(Actor, TEXT("Roc"));
	Component->Topic = State->Topic;
	State->Listener.Reset(NewObject<URocTestListener>());
	Component->OnMessage.AddDynamic(State->Listener.Get(), &URocTestListener::Handle);
	Component->RegisterComponent();     // on an actor that plays, this begins play for the component
	State->Component = Component;
	TestTrue(TEXT("the actor has begun play"), Actor->HasActorBegunPlay());
	TestTrue(TEXT("the component has begun play"), Component->HasBegunPlay());

	// 1. Publish through the component until its event has fired.
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([State, Roc]()
	{
		const double Now = FPlatformTime::Seconds();
		State->bAnswered = State->bAnswered || Roc->IsConnected();
		if (Now >= State->NextSend && State->Component.IsValid())
		{
			State->NextSend = Now + 1.0;
			State->Component->PublishVector(FVector(1.0, 2.5, 3.0));
		}
		if (!State->bAnswered && Now - State->Started > 5.0)
		{
			return true;
		}
		return State->Listener->Count > 0;
	}, 20.0f));

	// 2. Look at what arrived, then let the actor end play.
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State, Roc, bRequired]()
	{
		if (!State->bAnswered)
		{
			if (bRequired)
			{
				AddError(TEXT("roc osc does not answer on 127.0.0.1:11010"));
			}
			else
			{
				AddWarning(TEXT("roc osc does not answer on 127.0.0.1:11010; the actor test was not run"));
			}
		}
		else
		{
			TestTrue(TEXT("the event fires with what the component published"),
				State->Listener->Count > 0 && SameNumbers(State->Listener->LastNumbers));
			TestTrue(TEXT("the component keeps the latest message"),
				State->Component.IsValid() && State->Component->Count > 0 && SameNumbers(State->Component->LastNumbers));
			AddInfo(FString::Printf(TEXT("component on an actor: message back in %.2f s"), FPlatformTime::Seconds() - State->Started));
		}

		if (State->Actor.IsValid())
		{
			State->Actor->Destroy();    // end of play for the component: it stops asking for the topic
		}

		// From here on the bridge must send the topic no more, whoever publishes on it.
		const FString Topic = State->Topic;
		State->NativeHandle = Roc->OnNativeMessage.AddLambda([State, Topic](const FRocOscMessage& Message)
		{
			if (Message.Address == Topic)
			{
				++State->AfterEndOfPlay;
			}
		});
		TArray<double> Numbers;
		Numbers.Add(4.0);
		Roc->Publish(State->Topic, Numbers, TArray<FString>(), FString());
		State->Stopped = FPlatformTime::Seconds();
		return true;
	}));

	// 3. Long enough for a message to come back, had the topic still been asked for.
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([State]()
	{
		return !State->bAnswered || FPlatformTime::Seconds() - State->Stopped > 1.0;
	}, 5.0f));

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State, Roc]()
	{
		if (State->bAnswered)
		{
			TestEqual(TEXT("messages of the topic after the actor ended play"), State->AfterEndOfPlay, 0);
		}
		Roc->OnNativeMessage.Remove(State->NativeHandle);
		State->Destroy();
		return true;
	}));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
