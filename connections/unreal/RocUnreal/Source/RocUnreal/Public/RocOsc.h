// RocOsc.h - Open Sound Control 1.0 messages, the part "roc osc" speaks.
//
//   encode   whole numbers as  i  (or  h  beyond 32 bits), other numbers as
//            d , texts as  s , true and false as  T  and  F
//   decode   messages and bundles.  i h c r m  become whole numbers,  f d
//            numbers,  s S  texts,  T F  true and false.  b t N I [ ]  are
//            skipped.
//
// Every length comes from the network: Decode checks each read against the
// size of the packet and refuses what does not fit.

#pragma once

#include "CoreMinimal.h"

/** One argument of an OSC message. */
struct ROCUNREAL_API FRocOscArgument
{
	enum class EKind : uint8
	{
		Integer,
		Real,
		Text,
		Boolean
	};

	EKind Kind = EKind::Real;
	int64 Integer = 0;
	double Real = 0.0;
	FString Text;

	/** A number as roc osc should see it: a whole number stays whole. */
	static FRocOscArgument MakeNumber(double Value);
	static FRocOscArgument MakeInteger(int64 Value);
	static FRocOscArgument MakeReal(double Value);
	static FRocOscArgument MakeText(const FString& Value);
	static FRocOscArgument MakeBoolean(bool bValue);

	bool IsNumber() const { return Kind != EKind::Text; }

	/** The value of a number; true is 1 and false is 0. */
	double AsNumber() const;
};

/** An OSC message: an address and its arguments. */
struct ROCUNREAL_API FRocOscMessage
{
	FString Address;
	TArray<FRocOscArgument> Arguments;

	/** The numbers and the texts of the arguments, each in their order. */
	void Split(TArray<double>& OutNumbers, TArray<FString>& OutTexts) const;
};

namespace RocOsc
{
	inline constexpr int32 MaxPacket = 65507;            // the largest UDP payload
	inline constexpr int32 MaxArguments = 8192;
	inline constexpr int32 MaxMessagesPerPacket = 256;
	inline constexpr int32 MaxBundleDepth = 4;

	ROCUNREAL_API void Encode(const FRocOscMessage& Message, TArray<uint8>& OutBytes);

	/**
	 * One datagram: a message, or a bundle of messages and bundles.
	 * False, with OutMessages unusable, if any part is malformed.
	 */
	ROCUNREAL_API bool Decode(const uint8* Data, int32 Length, TArray<FRocOscMessage>& OutMessages);
}
