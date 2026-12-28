// RocClient.cs - one UDP socket that talks to "roc osc".
//
// Publishes on topics, asks for topics and keeps asking so the request does
// not run out, and hands every message that arrives to a callback, on a
// background thread.  No Rhino or Grasshopper type is used here.

using System;
using System.Collections.Generic;
using System.Net;
using System.Net.Sockets;
using System.Threading;

namespace Roc
{
    public sealed class RocClient : IDisposable
    {
        public const int DefaultPort = 11010;

        private readonly IPEndPoint bridge;
        private readonly UdpClient socket;
        private readonly Thread thread;
        private readonly object gate = new object();
        private readonly HashSet<string> topics = new HashSet<string>();
        private volatile bool running = true;
        private long lastPongTicks;                 // Stopwatch-independent: DateTime.UtcNow.Ticks

        // Called on the background thread for every message that arrives,
        // /roc/error and /roc/topics included.  /roc/pong is not passed on.
        public Action<OscMessage> Received;

        // Called on the background thread when Connected changes.
        public Action ConnectedChanged;

        // Called on the background thread every two seconds, when the
        // requests are renewed.
        public Action Tick;
        private bool wasConnected;

        public RocClient(int port)
        {
            bridge = new IPEndPoint(IPAddress.Loopback, port);
            socket = new UdpClient(new IPEndPoint(IPAddress.Loopback, 0));
            socket.Client.ReceiveTimeout = 250;
            try
            {
                // Windows reports "port unreachable" for an earlier send as an
                // error of the next receive; roc osc not running is not an error.
                const int SioUdpConnReset = unchecked((int)0x9800000C);
                socket.Client.IOControl(SioUdpConnReset, new byte[] { 0, 0, 0, 0 }, null);
            }
            catch (Exception)
            {
                // Not Windows.
            }
            thread = new Thread(Run) { IsBackground = true, Name = "ROC OSC" };
            thread.Start();
        }

        public int BridgePort { get { return bridge.Port; } }

        // True if roc osc answered within the last three seconds.
        public bool Connected
        {
            get
            {
                long last = Interlocked.Read(ref lastPongTicks);
                return last != 0 && (DateTime.UtcNow.Ticks - last) < TimeSpan.FromSeconds(3).Ticks;
            }
        }

        // Publishes on a topic.  With a type the values fill the fields of that
        // message type; without, roc osc chooses the type from the values.
        public void Publish(string topic, string type, IEnumerable<object> values)
        {
            OscMessage message;
            if (string.IsNullOrEmpty(type))
            {
                message = new OscMessage(topic);
            }
            else
            {
                message = new OscMessage("/roc/pub", topic, type);
            }
            if (values != null)
            {
                message.Arguments.AddRange(values);
            }
            Send(message);
        }

        // Asks roc osc for a topic, now and every two seconds from then on.
        public void Subscribe(string topic)
        {
            // Refused here, on the caller's thread, and not later on the
            // background thread that repeats the request.
            if (topic == null)
            {
                throw new ArgumentNullException("topic");
            }
            if (Osc.Encode(new OscMessage("/roc/sub", topic)).Length > Osc.MaxPacket)
            {
                throw new ArgumentException("The topic name does not fit a UDP packet.");
            }
            lock (gate)
            {
                if (!topics.Add(topic))
                {
                    return;
                }
            }
            Send(new OscMessage("/roc/sub", topic));
        }

        public void Unsubscribe(string topic)
        {
            lock (gate)
            {
                if (!topics.Remove(topic))
                {
                    return;
                }
            }
            Send(new OscMessage("/roc/unsub", topic));
        }

        public void Send(OscMessage message)
        {
            byte[] bytes = Osc.Encode(message);
            if (bytes.Length > Osc.MaxPacket)
            {
                throw new ArgumentException("The message does not fit a UDP packet (" + bytes.Length + " bytes).");
            }
            try
            {
                socket.Send(bytes, bytes.Length, bridge);
            }
            catch (SocketException)
            {
                // Nobody there; Connected says so.
            }
            catch (ObjectDisposedException)
            {
            }
        }

        private void Run()
        {
            var messages = new List<OscMessage>();
            DateTime nextRenewal = DateTime.MinValue;
            while (running)
            {
                // Nothing may leave this thread: an exception that does ends
                // the program the plugin runs in, Rhino included.
                try
                {
                    if (!Step(messages, ref nextRenewal))
                    {
                        return;
                    }
                }
                catch (Exception)
                {
                    if (running)
                    {
                        Thread.Sleep(50);
                    }
                }
            }
        }

        // One round of the background thread.  False ends the thread.
        private bool Step(List<OscMessage> messages, ref DateTime nextRenewal)
        {
            if (DateTime.UtcNow >= nextRenewal)
            {
                nextRenewal = DateTime.UtcNow.AddSeconds(2);
                Send(new OscMessage("/roc/ping"));
                string[] wanted;
                lock (gate)
                {
                    wanted = new string[topics.Count];
                    topics.CopyTo(wanted);
                }
                foreach (string topic in wanted)
                {
                    Send(new OscMessage("/roc/sub", topic));
                }
                Action tick = Tick;
                if (tick != null)
                {
                    try
                    {
                        tick();
                    }
                    catch (Exception)
                    {
                    }
                }
            }

            bool connected = Connected;
            if (connected != wasConnected)
            {
                wasConnected = connected;
                Action changed = ConnectedChanged;
                if (changed != null)
                {
                    try
                    {
                        changed();
                    }
                    catch (Exception)
                    {
                    }
                }
            }

            byte[] data;
            try
            {
                IPEndPoint from = null;
                data = socket.Receive(ref from);
            }
            catch (SocketException)
            {
                return true;    // the receive timeout, or nobody listening on the other side
            }
            catch (ObjectDisposedException)
            {
                return false;
            }

            messages.Clear();
            if (!Osc.Decode(data, data.Length, messages))
            {
                return true;
            }
            foreach (OscMessage message in messages)
            {
                if (message.Address == "/roc/pong")
                {
                    Interlocked.Exchange(ref lastPongTicks, DateTime.UtcNow.Ticks);
                    continue;
                }
                Action<OscMessage> handler = Received;
                if (handler != null)
                {
                    try
                    {
                        handler(message);
                    }
                    catch (Exception)
                    {
                        // A failing listener must not end the thread.
                    }
                }
            }
            return true;
        }

        public void Dispose()
        {
            if (!running)
            {
                return;
            }
            string[] wanted;
            lock (gate)
            {
                wanted = new string[topics.Count];
                topics.CopyTo(wanted);
                topics.Clear();
            }
            foreach (string topic in wanted)
            {
                try
                {
                    Send(new OscMessage("/roc/unsub", topic));
                }
                catch (Exception)
                {
                    // Ending the connection must not fail; the request runs out by itself.
                }
            }
            running = false;
            try
            {
                socket.Close();
            }
            catch (Exception)
            {
            }
            if (Thread.CurrentThread != thread)
            {
                thread.Join(1000);
            }
        }
    }
}
