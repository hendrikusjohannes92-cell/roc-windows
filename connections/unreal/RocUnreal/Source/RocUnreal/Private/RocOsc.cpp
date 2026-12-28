#include "RocOsc.h"

#include "Containers/StringConv.h"
#include "HAL/UnrealMemory.h"
#include "Math/UnrealMathUtility.h"

namespace RocOscPrivate
{
	static void PutText(TArray<uint8>& Bytes, const FString& Text)
	{
		const auto Utf8 = StringCast<UTF8CHAR>(*Text);
		const uint8* Source = reinterpret_cast<const uint8*>(Utf8.Get());
		const int32 Count = Utf8.Length();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (Source[Index] == 0)
			{
				break;      // a text ends at its first zero byte
			}
			Bytes.Add(Source[Index]);
		}
		Bytes.Add(0);
		while (Bytes.Num() % 4 != 0)
		{
			Bytes.Add(0);
		}
	}

	static void PutUInt32(TArray<uint8>& Bytes, uint32 Value)
	{
		Bytes.Add(static_cast<uint8>(Value >> 24));
		Bytes.Add(static_cast<uint8>(Value >> 16));
		Bytes.Add(static_cast<uint8>(Value >> 8));
		Bytes.Add(static_cast<uint8>(Value));
	}

	static void PutUInt64(TArray<uint8>& Bytes, uint64 Value)
	{
		PutUInt32(Bytes, static_cast<uint32>(Value >> 32));
		PutUInt32(Bytes, static_cast<uint32>(Value));
	}

	static bool GetText(const uint8* Data, int32 End, int32& Position, FString& OutText)
	{
		const int32 Begin = Position;
		while (Position < End && Data[Position] != 0)
		{
			++Position;
		}
		if (Position >= End)
		{
			return false;
		}
		const auto Converted = StringCast<TCHAR>(reinterpret_cast<const UTF8CHAR*>(Data + Begin), Position - Begin);
		OutText = FString::ConstructFromPtrSize(Converted.Get(), Converted.Length());
		Position = (Position + 4) & ~3;      // the terminator and the padding
		return Position <= End;
	}

	static bool GetUInt32(const uint8* Data, int32 End, int32& Position, uint32& OutValue)
	{
		if (End - Position < 4)
		{
			return false;
		}
		OutValue = (static_cast<uint32>(Data[Position]) << 24) | (static_cast<uint32>(Data[Position + 1]) << 16) |
			(static_cast<uint32>(Data[Position + 2]) << 8) | static_cast<uint32>(Data[Position + 3]);
		Position += 4;
		return true;
	}

	static bool GetUInt64(const uint8* Data, int32 End, int32& Position, uint64& OutValue)
	{
		uint32 High = 0;
		uint32 Low = 0;
		if (!GetUInt32(Data, End, Position, High) || !GetUInt32(Data, End, Position, Low))
		{
			return false;
		}
		OutValue = (static_cast<uint64>(High) << 32) | Low;
		return true;
	}

	static bool DecodeMessage(const uint8* Data, int32 Start, int32 End, FRocOscMessage& OutMessage)
	{
		int32 Position = Start;
		if (!GetText(Data, End, Position, OutMessage.Address) || OutMessage.Address.IsEmpty() ||
			OutMessage.Address[0] != TEXT('/'))
		{
			return false;
		}
		if (Position >= End)
		{
			return true;        // an address and nothing else
		}
		FString Tags;
		if (!GetText(Data, End, Position, Tags) || Tags.IsEmpty() || Tags[0] != TEXT(','))
		{
			return false;
		}
		if (Tags.Len() - 1 > RocOsc::MaxArguments)
		{
			return false;
		}
		for (int32 Index = 1; Index < Tags.Len(); ++Index)
		{
			uint32 Word = 0;
			uint64 Wide = 0;
			switch (Tags[Index])
			{
			case TEXT('i'):
				if (!GetUInt32(Data, End, Position, Word)) { return false; }
				OutMessage.Arguments.Add(FRocOscArgument::MakeInteger(static_cast<int32>(Word)));
				break;
			case TEXT('h'):
				if (!GetUInt64(Data, End, Position, Wide)) { return false; }
				OutMessage.Arguments.Add(FRocOscArgument::MakeInteger(static_cast<int64>(Wide)));
				break;
			case TEXT('f'):
			{
				if (!GetUInt32(Data, End, Position, Word)) { return false; }
				float Single = 0.0f;
				FMemory::Memcpy(&Single, &Word, sizeof(Single));
				OutMessage.Arguments.Add(FRocOscArgument::MakeReal(Single));
				break;
			}
			case TEXT('d'):
			{
				if (!GetUInt64(Data, End, Position, Wide)) { return false; }
				double Double = 0.0;
				FMemory::Memcpy(&Double, &Wide, sizeof(Double));
				OutMessage.Arguments.Add(FRocOscArgument::MakeReal(Double));
				break;
			}
			case TEXT('s'):
			case TEXT('S'):
			{
				FString Text;
				if (!GetText(Data, End, Position, Text)) { return false; }
				OutMessage.Arguments.Add(FRocOscArgument::MakeText(Text));
				break;
			}
			case TEXT('T'):
				OutMessage.Arguments.Add(FRocOscArgument::MakeBoolean(true));
				break;
			case TEXT('F'):
				OutMessage.Arguments.Add(FRocOscArgument::MakeBoolean(false));
				break;
			case TEXT('c'):
			case TEXT('r'):
			case TEXT('m'):
				if (!GetUInt32(Data, End, Position, Word)) { return false; }
				OutMessage.Arguments.Add(FRocOscArgument::MakeInteger(Word));
				break;
			case TEXT('t'):
				if (!GetUInt64(Data, End, Position, Wide)) { return false; }
				break;
			case TEXT('b'):
			{
				if (!GetUInt32(Data, End, Position, Word)) { return false; }
				const uint32 Left = static_cast<uint32>(End - Position);
				if (Word > Left) { return false; }
				const uint32 Padded = (Word + 3u) & ~3u;
				if (Padded > Left) { return false; }
				Position += static_cast<int32>(Padded);
				break;
			}
			case TEXT('N'):
			case TEXT('I'):
			case TEXT('['):
			case TEXT(']'):
				break;
			default:
				return false;
			}
		}
		return true;
	}

	static bool DecodePacket(const uint8* Data, int32 Start, int32 End, TArray<FRocOscMessage>& OutMessages, int32 Depth)
	{
		static const uint8 BundleMark[8] = { '#', 'b', 'u', 'n', 'd', 'l', 'e', 0 };
		if (End - Start >= 16 && FMemory::Memcmp(Data + Start, BundleMark, 8) == 0)
		{
			if (Depth >= RocOsc::MaxBundleDepth)
			{
				return false;
			}
			int32 Position = Start + 16;        // "#bundle" and the time tag
			while (Position < End)
			{
				uint32 Size = 0;
				if (!GetUInt32(Data, End, Position, Size))
				{
					return false;
				}
				if (Size == 0 || Size % 4 != 0 || Size > static_cast<uint32>(End - Position))
				{
					return false;
				}
				const int32 Next = Position + static_cast<int32>(Size);
				if (!DecodePacket(Data, Position, Next, OutMessages, Depth + 1))
				{
					return false;
				}
				Position = Next;
			}
			return true;
		}
		if (OutMessages.Num() >= RocOsc::MaxMessagesPerPacket)
		{
			return false;
		}
		FRocOscMessage Message;
		if (!DecodeMessage(Data, Start, End, Message))
		{
			return false;
		}
		OutMessages.Add(MoveTemp(Message));
		return true;
	}
}

FRocOscArgument FRocOscArgument::MakeNumber(double Value)
{
	if (FMath::IsFinite(Value) && FMath::Abs(Value) < 2147483648.0 && Value == FMath::FloorToDouble(Value))
	{
		return MakeInteger(static_cast<int64>(Value));
	}
	return MakeReal(Value);
}

FRocOscArgument FRocOscArgument::MakeInteger(int64 Value)
{
	FRocOscArgument Argument;
	Argument.Kind = EKind::Integer;
	Argument.Integer = Value;
	return Argument;
}

FRocOscArgument FRocOscArgument::MakeReal(double Value)
{
	FRocOscArgument Argument;
	Argument.Kind = EKind::Real;
	Argument.Real = Value;
	return Argument;
}

FRocOscArgument FRocOscArgument::MakeText(const FString& Value)
{
	FRocOscArgument Argument;
	Argument.Kind = EKind::Text;
	Argument.Text = Value;
	return Argument;
}

FRocOscArgument FRocOscArgument::MakeBoolean(bool bValue)
{
	FRocOscArgument Argument;
	Argument.Kind = EKind::Boolean;
	Argument.Integer = bValue ? 1 : 0;
	return Argument;
}

double FRocOscArgument::AsNumber() const
{
	switch (Kind)
	{
	case EKind::Integer:
	case EKind::Boolean:
		return static_cast<double>(Integer);
	case EKind::Real:
		return Real;
	default:
		return 0.0;
	}
}

void FRocOscMessage::Split(TArray<double>& OutNumbers, TArray<FString>& OutTexts) const
{
	OutNumbers.Reset();
	OutTexts.Reset();
	for (const FRocOscArgument& Argument : Arguments)
	{
		if (Argument.Kind == FRocOscArgument::EKind::Text)
		{
			OutTexts.Add(Argument.Text);
		}
		else
		{
			OutNumbers.Add(Argument.AsNumber());
		}
	}
}

void RocOsc::Encode(const FRocOscMessage& Message, TArray<uint8>& OutBytes)
{
	OutBytes.Reset();
	RocOscPrivate::PutText(OutBytes, Message.Address);

	FString Tags = TEXT(",");
	for (const FRocOscArgument& Argument : Message.Arguments)
	{
		switch (Argument.Kind)
		{
		case FRocOscArgument::EKind::Text:
			Tags.AppendChar(TEXT('s'));
			break;
		case FRocOscArgument::EKind::Boolean:
			Tags.AppendChar(Argument.Integer != 0 ? TEXT('T') : TEXT('F'));
			break;
		case FRocOscArgument::EKind::Real:
			Tags.AppendChar(TEXT('d'));
			break;
		default:
			Tags.AppendChar(Argument.Integer >= MIN_int32 && Argument.Integer <= MAX_int32 ? TEXT('i') : TEXT('h'));
			break;
		}
	}
	RocOscPrivate::PutText(OutBytes, Tags);

	for (int32 Index = 0; Index < Message.Arguments.Num(); ++Index)
	{
		const FRocOscArgument& Argument = Message.Arguments[Index];
		switch (Tags[Index + 1])
		{
		case TEXT('s'):
			RocOscPrivate::PutText(OutBytes, Argument.Text);
			break;
		case TEXT('d'):
		{
			uint64 Bits = 0;
			FMemory::Memcpy(&Bits, &Argument.Real, sizeof(Bits));
			RocOscPrivate::PutUInt64(OutBytes, Bits);
			break;
		}
		case TEXT('i'):
			RocOscPrivate::PutUInt32(OutBytes, static_cast<uint32>(static_cast<int32>(Argument.Integer)));
			break;
		case TEXT('h'):
			RocOscPrivate::PutUInt64(OutBytes, static_cast<uint64>(Argument.Integer));
			break;
		default:
			break;      // T and F carry no data
		}
	}
}

bool RocOsc::Decode(const uint8* Data, int32 Length, TArray<FRocOscMessage>& OutMessages)
{
	OutMessages.Reset();
	if (Data == nullptr || Length <= 0)
	{
		return false;
	}
	return RocOscPrivate::DecodePacket(Data, 0, Length, OutMessages, 0);
}
