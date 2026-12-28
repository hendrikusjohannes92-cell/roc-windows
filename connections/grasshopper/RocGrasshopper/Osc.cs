// Osc.cs - Open Sound Control 1.0 messages, the part "roc osc" speaks.
//
// No Rhino or Grasshopper type is used here, so this file is also compiled
// into the tests, which run without Rhino.
//
//   encode   whole numbers as  i  (or  h  beyond 32 bits), other numbers as
//            d , texts as  s , true/false as  T / F
//   decode   messages and bundles.  i h c r m  become long,  f d  double,
//            s S  string,  T F  bool.  b t N I [ ]  are skipped.
//
// Every length comes from the network: Decode checks each read against the
// size of the packet and refuses what does not fit.

using System;
using System.Collections.Generic;
using System.Text;

namespace Roc
{
    public sealed class OscMessage
    {
        public string Address;
        public readonly List<object> Arguments = new List<object>();   // long, double, string, bool

        public OscMessage(string address, params object[] arguments)
        {
            Address = address;
            if (arguments != null)
            {
                Arguments.AddRange(arguments);
            }
        }

        public override string ToString()
        {
            var text = new StringBuilder(Address);
            foreach (object argument in Arguments)
            {
                text.Append(' ');
                if (argument is string)
                {
                    text.Append('"').Append((string)argument).Append('"');
                }
                else
                {
                    text.Append(Convert.ToString(argument, System.Globalization.CultureInfo.InvariantCulture));
                }
            }
            return text.ToString();
        }
    }

    public static class Osc
    {
        public const int MaxPacket = 65507;        // the largest UDP payload
        public const int MaxArguments = 8192;
        public const int MaxMessagesPerPacket = 256;
        public const int MaxBundleDepth = 4;

        // A number as "roc osc" should see it: a whole number stays whole, so
        // that a program which needs an index gets an integer.
        public static object Number(double value)
        {
            if (!double.IsNaN(value) && !double.IsInfinity(value) &&
                Math.Abs(value) < 2147483648.0 && value == Math.Floor(value))
            {
                return (long)value;
            }
            return value;
        }

        public static byte[] Encode(OscMessage message)
        {
            var bytes = new List<byte>(64);
            PutText(bytes, message.Address);
            var tags = new StringBuilder(",");
            foreach (object argument in message.Arguments)
            {
                if (argument is string) { tags.Append('s'); }
                else if (argument is bool) { tags.Append((bool)argument ? 'T' : 'F'); }
                else if (argument is double || argument is float) { tags.Append('d'); }
                else
                {
                    long whole = Convert.ToInt64(argument);
                    tags.Append(whole >= int.MinValue && whole <= int.MaxValue ? 'i' : 'h');
                }
            }
            PutText(bytes, tags.ToString());
            for (int n = 0; n < message.Arguments.Count; ++n)
            {
                object argument = message.Arguments[n];
                switch (tags[n + 1])
                {
                    case 's': PutText(bytes, (string)argument); break;
                    case 'd': PutUInt64(bytes, (ulong)BitConverter.DoubleToInt64Bits(Convert.ToDouble(argument))); break;
                    case 'i': PutUInt32(bytes, unchecked((uint)(int)Convert.ToInt64(argument))); break;
                    case 'h': PutUInt64(bytes, unchecked((ulong)Convert.ToInt64(argument))); break;
                }
            }
            return bytes.ToArray();
        }

        // One datagram: a message, or a bundle of messages and bundles.
        // Returns false, with `messages` unusable, if any part is malformed.
        public static bool Decode(byte[] data, int length, List<OscMessage> messages)
        {
            if (data == null || length < 0 || length > data.Length)
            {
                return false;
            }
            return DecodePacket(data, 0, length, messages, 0);
        }

        private static readonly byte[] BundleMark = { (byte)'#', (byte)'b', (byte)'u', (byte)'n', (byte)'d', (byte)'l', (byte)'e', 0 };

        private static bool DecodePacket(byte[] data, int start, int end, List<OscMessage> messages, int depth)
        {
            if (end - start >= 16 && StartsWith(data, start, BundleMark))
            {
                if (depth >= MaxBundleDepth)
                {
                    return false;
                }
                int position = start + 16;     // "#bundle" and the time tag
                while (position < end)
                {
                    uint size;
                    if (!GetUInt32(data, end, ref position, out size)) { return false; }
                    if (size == 0 || size % 4 != 0 || size > (uint)(end - position)) { return false; }
                    if (!DecodePacket(data, position, position + (int)size, messages, depth + 1)) { return false; }
                    position += (int)size;
                }
                return true;
            }
            if (messages.Count >= MaxMessagesPerPacket)
            {
                return false;
            }
            OscMessage message;
            if (!DecodeMessage(data, start, end, out message))
            {
                return false;
            }
            messages.Add(message);
            return true;
        }

        private static bool DecodeMessage(byte[] data, int start, int end, out OscMessage message)
        {
            message = null;
            int position = start;
            string address;
            if (!GetText(data, end, ref position, out address) || address.Length == 0 || address[0] != '/')
            {
                return false;
            }
            var decoded = new OscMessage(address);
            if (position >= end)
            {
                message = decoded;      // an address and nothing else
                return true;
            }
            string tags;
            if (!GetText(data, end, ref position, out tags) || tags.Length == 0 || tags[0] != ',')
            {
                return false;
            }
            if (tags.Length - 1 > MaxArguments)
            {
                return false;
            }
            for (int t = 1; t < tags.Length; ++t)
            {
                uint word;
                ulong wide;
                switch (tags[t])
                {
                    case 'i':
                        if (!GetUInt32(data, end, ref position, out word)) { return false; }
                        decoded.Arguments.Add((long)unchecked((int)word));
                        break;
                    case 'h':
                        if (!GetUInt64(data, end, ref position, out wide)) { return false; }
                        decoded.Arguments.Add(unchecked((long)wide));
                        break;
                    case 'f':
                        if (!GetUInt32(data, end, ref position, out word)) { return false; }
                        decoded.Arguments.Add((double)BitConverter.ToSingle(BitConverter.GetBytes(word), 0));
                        break;
                    case 'd':
                        if (!GetUInt64(data, end, ref position, out wide)) { return false; }
                        decoded.Arguments.Add(BitConverter.Int64BitsToDouble(unchecked((long)wide)));
                        break;
                    case 's':
                    case 'S':
                        string text;
                        if (!GetText(data, end, ref position, out text)) { return false; }
                        decoded.Arguments.Add(text);
                        break;
                    case 'T': decoded.Arguments.Add(true); break;
                    case 'F': decoded.Arguments.Add(false); break;
                    case 'c':
                    case 'r':
                    case 'm':
                        if (!GetUInt32(data, end, ref position, out word)) { return false; }
                        decoded.Arguments.Add((long)word);
                        break;
                    case 't':
                        if (!GetUInt64(data, end, ref position, out wide)) { return false; }
                        break;
                    case 'b':
                        if (!GetUInt32(data, end, ref position, out word)) { return false; }
                        if (word > (uint)(end - position)) { return false; }
                        uint padded = (word + 3) & ~3u;
                        if (padded > (uint)(end - position)) { return false; }
                        position += (int)padded;
                        break;
                    case 'N':
                    case 'I':
                    case '[':
                    case ']':
                        break;
                    default:
                        return false;
                }
            }
            message = decoded;
            return true;
        }

        private static bool StartsWith(byte[] data, int start, byte[] mark)
        {
            for (int n = 0; n < mark.Length; ++n)
            {
                if (data[start + n] != mark[n]) { return false; }
            }
            return true;
        }

        private static void PutText(List<byte> bytes, string text)
        {
            byte[] encoded = Encoding.UTF8.GetBytes(text ?? "");
            foreach (byte b in encoded)
            {
                if (b == 0) { break; }      // a text ends at its first zero byte
                bytes.Add(b);
            }
            bytes.Add(0);
            while (bytes.Count % 4 != 0) { bytes.Add(0); }
        }

        private static void PutUInt32(List<byte> bytes, uint value)
        {
            bytes.Add((byte)(value >> 24));
            bytes.Add((byte)(value >> 16));
            bytes.Add((byte)(value >> 8));
            bytes.Add((byte)value);
        }

        private static void PutUInt64(List<byte> bytes, ulong value)
        {
            PutUInt32(bytes, (uint)(value >> 32));
            PutUInt32(bytes, (uint)value);
        }

        private static bool GetText(byte[] data, int end, ref int position, out string text)
        {
            text = null;
            int begin = position;
            while (position < end && data[position] != 0) { ++position; }
            if (position >= end) { return false; }
            text = Encoding.UTF8.GetString(data, begin, position - begin);
            position = (position + 4) & ~3;     // the terminator and the padding
            return position <= end;
        }

        private static bool GetUInt32(byte[] data, int end, ref int position, out uint value)
        {
            value = 0;
            if (end - position < 4) { return false; }
            value = ((uint)data[position] << 24) | ((uint)data[position + 1] << 16) |
                    ((uint)data[position + 2] << 8) | data[position + 3];
            position += 4;
            return true;
        }

        private static bool GetUInt64(byte[] data, int end, ref int position, out ulong value)
        {
            value = 0;
            uint high, low;
            if (!GetUInt32(data, end, ref position, out high) || !GetUInt32(data, end, ref position, out low))
            {
                return false;
            }
            value = ((ulong)high << 32) | low;
            return true;
        }
    }
}
