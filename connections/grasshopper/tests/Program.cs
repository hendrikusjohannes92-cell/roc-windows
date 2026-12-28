// The Rhino-free parts of the Grasshopper plugin.
//
//   dotnet run --project connections/grasshopper/tests
//       the OSC codec on its own
//   dotnet run --project connections/grasshopper/tests -- <dir with roc>
//       also the UDP client against a real "roc osc", started from there

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading;

namespace Roc.Tests
{
    internal static class Program
    {
        private static int failures;

        private static void Check(bool condition, string what)
        {
            Console.WriteLine("[grasshopper] {0,-62} {1}", what, condition ? "ok" : "FAILED");
            if (!condition)
            {
                ++failures;
            }
        }

        private static bool DecodeOne(byte[] bytes, out OscMessage message)
        {
            var messages = new List<OscMessage>();
            message = null;
            if (!Osc.Decode(bytes, bytes.Length, messages) || messages.Count != 1)
            {
                return false;
            }
            message = messages[0];
            return true;
        }

        private static void Codec()
        {
            // The first example of the OSC 1.0 specification, as "roc osc"
            // would send it (32 bit float) and as this code sends it (64 bit).
            byte[] spec =
            {
                0x2f, 0x6f, 0x73, 0x63, 0x69, 0x6c, 0x6c, 0x61, 0x74, 0x6f, 0x72, 0x2f, 0x34, 0x2f, 0x66, 0x72,
                0x65, 0x71, 0x75, 0x65, 0x6e, 0x63, 0x79, 0x00, 0x2c, 0x66, 0x00, 0x00, 0x43, 0xdc, 0x00, 0x00,
            };
            OscMessage message;
            Check(DecodeOne(spec, out message) && message.Address == "/oscillator/4/frequency" &&
                  message.Arguments.Count == 1 && (double)message.Arguments[0] == 440.0,
                  "decodes the example of the OSC specification");

            // The second example: /foo 1000 -1 "hello" 1.234 5.678
            byte[] second =
            {
                0x2f, 0x66, 0x6f, 0x6f, 0x00, 0x00, 0x00, 0x00, 0x2c, 0x69, 0x69, 0x73, 0x66, 0x66, 0x00, 0x00,
                0x00, 0x00, 0x03, 0xe8, 0xff, 0xff, 0xff, 0xff, 0x68, 0x65, 0x6c, 0x6c, 0x6f, 0x00, 0x00, 0x00,
                0x3f, 0x9d, 0xf3, 0xb6, 0x40, 0xb5, 0xb2, 0x2d,
            };
            Check(DecodeOne(second, out message) && message.Arguments.Count == 5 &&
                  (long)message.Arguments[0] == 1000 && (long)message.Arguments[1] == -1 &&
                  (string)message.Arguments[2] == "hello" &&
                  Math.Abs((double)message.Arguments[3] - 1.234) < 1e-6,
                  "decodes whole numbers, texts and floats in one message");

            // What Encode writes, Decode reads back unchanged.
            var original = new OscMessage("/round/trip", 7L, 5000000000L, 0.1, "h\u00e9llo \u20ac", true, false);
            Check(DecodeOne(Osc.Encode(original), out message) && message.Arguments.Count == 6 &&
                  (long)message.Arguments[0] == 7 && (long)message.Arguments[1] == 5000000000L &&
                  (double)message.Arguments[2] == 0.1 && (string)message.Arguments[3] == "h\u00e9llo \u20ac" &&
                  (bool)message.Arguments[4] && !(bool)message.Arguments[5],
                  "encode and decode agree, 64 bit values and UTF-8 included");

            // The start of a message as roc osc must see it.
            byte[] encoded = Osc.Encode(new OscMessage("/a", 1L, "b"));
            byte[] expected = { 0x2f, 0x61, 0, 0, 0x2c, 0x69, 0x73, 0, 0, 0, 0, 1, 0x62, 0, 0, 0 };
            Check(encoded.SequenceEqual(expected), "encodes /a 1 \"b\" byte for byte");

            Check(Osc.Number(3.0) is long && Osc.Number(2.5) is double && Osc.Number(double.NaN) is double &&
                  Osc.Number(1e12) is double,
                  "whole numbers are sent as integers, others as they are");

            // Malformed input: refused, never read past the end.
            Check(!DecodeOne(new byte[0], out message) && !DecodeOne(new byte[] { (byte)'x', 0, 0, 0 }, out message),
                  "refuses an empty packet and an address without a slash");
            byte[] valid = Osc.Encode(new OscMessage("/some/address", 1L, 2.5, "a text of some length", 1L << 40));
            bool survived = true;
            for (int length = 0; length < valid.Length; ++length)
            {
                var truncated = new byte[length];
                Array.Copy(valid, truncated, length);
                try
                {
                    Osc.Decode(truncated, truncated.Length, new List<OscMessage>());
                }
                catch (Exception)
                {
                    survived = false;
                }
            }
            var random = new Random(12345);
            for (int round = 0; round < 100000 && survived; ++round)
            {
                byte[] bytes;
                if (round % 2 == 0)
                {
                    bytes = new byte[random.Next(96)];
                    random.NextBytes(bytes);
                    if (bytes.Length > 0 && round % 4 == 0)
                    {
                        bytes[0] = (byte)'/';
                    }
                }
                else
                {
                    bytes = (byte[])valid.Clone();
                    for (int n = random.Next(1, 5); n > 0; --n)
                    {
                        bytes[random.Next(bytes.Length)] = (byte)random.Next(256);
                    }
                }
                try
                {
                    Osc.Decode(bytes, bytes.Length, new List<OscMessage>());
                }
                catch (Exception)
                {
                    survived = false;
                }
            }
            Check(survived, "truncated and random packets never throw");
        }

        private static bool Until(Func<bool> done, Action again, int seconds = 20)
        {
            DateTime deadline = DateTime.UtcNow.AddSeconds(seconds);
            while (DateTime.UtcNow < deadline)
            {
                if (again != null)
                {
                    again();
                }
                for (int n = 0; n < 10; ++n)
                {
                    if (done())
                    {
                        return true;
                    }
                    Thread.Sleep(10);
                }
            }
            return done();
        }

        private static void Bridge(string directory)
        {
            const int port = 47500;
            string roc = Path.Combine(directory, OperatingSystem.IsWindows() ? "roc.exe" : "roc");
            var start = new ProcessStartInfo(roc, "osc --port " + port + " --allow-quit --lease 2") { UseShellExecute = false };
            start.Environment["ROS_DOMAIN_ID"] = "71";
            start.Environment["ROS_AUTOMATIC_DISCOVERY_RANGE"] = "LOCALHOST";
            using (Process bridge = Process.Start(start))
            using (var listener = new RocClient(port))
            using (var sender = new RocClient(port))
            {
                var received = new List<OscMessage>();
                var errors = new List<OscMessage>();
                listener.Received = m => { lock (received) { received.Add(m); } };
                sender.Received = m => { if (m.Address == "/roc/error") { lock (errors) { errors.Add(m); } } };

                int ticks = 0;
                listener.Tick = () => { Interlocked.Increment(ref ticks); };
                Check(Until(() => listener.Connected && sender.Connected, null), "roc osc answers both clients");

                // Numbers: what one client publishes, the other receives.
                listener.Subscribe("/gh_test/numbers");
                Func<string, int, OscMessage> last = (address, count) =>
                {
                    lock (received)
                    {
                        return received.LastOrDefault(m => m.Address == address && m.Arguments.Count == count);
                    }
                };
                Check(Until(() =>
                          {
                              OscMessage m = last("/gh_test/numbers", 3);
                              return m != null && Convert.ToDouble(m.Arguments[0]) == 1 &&
                                     Convert.ToDouble(m.Arguments[1]) == 2.5 && Convert.ToDouble(m.Arguments[2]) == 3;
                          },
                          () => sender.Publish("/gh_test/numbers", null, new object[] { Osc.Number(1), Osc.Number(2.5), Osc.Number(3) })),
                      "numbers published by one client arrive at the other");

                // A text.
                listener.Subscribe("/gh_test/text");
                Check(Until(() =>
                          {
                              OscMessage m = last("/gh_test/text", 1);
                              return m != null && (m.Arguments[0] as string) == "hallo";
                          },
                          () => sender.Publish("/gh_test/text", null, new object[] { "hallo" })),
                      "a text arrives");

                // A typed topic: the values fill a geometry_msgs/Twist.
                listener.Subscribe("/gh_test/twist");
                Check(Until(() =>
                          {
                              OscMessage m = last("/gh_test/twist", 6);
                              return m != null && Convert.ToDouble(m.Arguments[0]) == 1 && Convert.ToDouble(m.Arguments[5]) == 6;
                          },
                          () => sender.Publish("/gh_test/twist", "geometry_msgs/msg/Twist",
                                               new object[] { 1L, 2L, 3L, 4L, 5L, 6L })),
                      "a typed topic: six values fill a Twist and come back as six");

                // What cannot be published comes back as /roc/error.
                sender.Publish("/gh_test/twist", "geometry_msgs/msg/Twist", new object[] { 1L, 2L, 3L, 4L, 5L, 6L, 7L });
                Check(Until(() => { lock (errors) { return errors.Any(e => ((string)e.Arguments[0]).Contains("7 values")); } }, null, 5),
                      "too many values: the client is told with /roc/error");

                // Nothing may end the background thread, or it would end the
                // program the plugin runs in.  A listener that throws, and a
                // topic too long for a packet, leave the client working.
                var plain = listener.Received;
                listener.Received = m => { plain(m); throw new InvalidOperationException("a failing listener"); };
                bool refused = false;
                try
                {
                    listener.Subscribe("/" + new string('x', 70000));
                }
                catch (ArgumentException)
                {
                    refused = true;
                }
                Check(refused, "a topic too long for a packet is refused when it is asked for");
                lock (received) { received.Clear(); }
                Check(Until(() => { lock (received) { return received.Count(m => m.Address == "/gh_test/text") >= 3; } },
                            () => sender.Publish("/gh_test/text", null, new object[] { "again" }), 5),
                      "a listener that throws does not end the client");
                listener.Received = plain;
                Thread.Sleep(2500);     // past a renewal, which repeats every topic asked for
                lock (received) { received.Clear(); }
                Check(Until(() => last("/gh_test/text", 1) != null,
                            () => sender.Publish("/gh_test/text", null, new object[] { "after" }), 5),
                      "and the client still works after the next renewal");

                // After Unsubscribe nothing more arrives.
                listener.Unsubscribe("/gh_test/numbers");
                Thread.Sleep(400);
                lock (received) { received.Clear(); }
                for (int n = 0; n < 5; ++n)
                {
                    sender.Publish("/gh_test/numbers", null, new object[] { 9L });
                    Thread.Sleep(80);
                }
                bool silent;
                lock (received) { silent = !received.Any(m => m.Address == "/gh_test/numbers"); }
                Check(silent, "after Unsubscribe the topic stops");

                // A request is kept alive: the lease is two seconds, the
                // client renews every two; after five the topic still flows.
                Thread.Sleep(5000);
                lock (received) { received.Clear(); }
                Check(Until(() => last("/gh_test/text", 1) != null,
                            () => sender.Publish("/gh_test/text", null, new object[] { "still" }), 5),
                      "a request is renewed and outlives its lease");

                Check(Volatile.Read(ref ticks) >= 3, "the client ticks every two seconds (" + Volatile.Read(ref ticks) + " so far)");

                sender.Send(new OscMessage("/roc/quit"));
                Check(bridge.WaitForExit(10000) && bridge.ExitCode == 0, "roc osc ended cleanly");
                if (!bridge.HasExited)
                {
                    bridge.Kill();
                }
            }
        }

        private static int Main(string[] arguments)
        {
            Codec();
            if (arguments.Length > 0)
            {
                Bridge(arguments[0]);
            }
            else
            {
                Console.WriteLine("[grasshopper] (no directory with roc given: the bridge part was skipped)");
            }
            if (failures != 0)
            {
                Console.WriteLine("[grasshopper] {0} step(s) failed", failures);
                return 1;
            }
            Console.WriteLine("[grasshopper] ok");
            return 0;
        }
    }
}
