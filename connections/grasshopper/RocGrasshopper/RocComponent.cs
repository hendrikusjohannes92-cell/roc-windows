// What ROC Send and ROC Receive share: the connection to roc osc, its life
// with the document, and waking Grasshopper up from the network thread.
//
// Two things reach a component from that thread, and they are kept apart:
//
//   - a new message for a ROC Receive starts a new solution (RequestUpdate);
//   - what roc osc refused, and whether roc osc answers at all, only change
//     the warnings on the component (RequestStatus).  They must not start a
//     solution: a ROC Send that is solved sends, so a refused message would
//     be sent again and refused again without end, and every Send would fire
//     once more whenever roc osc came back.

using System;
using System.Threading;
using Grasshopper.Kernel;

namespace Roc.Gh
{
    public abstract class RocComponent : GH_Component
    {
        private RocClient client;
        private int updateQueued;                       // a call to UpdateOnUiThread is on its way
        private volatile bool dirty;                    // a message has arrived that no solution has shown
        private long lastUpdateTicks;                   // Rhino's thread: when a solution was last started here
        private int laterArmed;
        private int statusPending;
        private volatile int updateInterval = 50;       // milliseconds
        private readonly object errorGate = new object();
        private string lastError;

        protected RocComponent(string name, string nickname, string description)
            : base(name, nickname, description, "ROC", "Topics")
        {
        }

        // The least time between two solutions this component asks for.
        protected int UpdateInterval
        {
            get { return updateInterval; }
            set { updateInterval = Math.Max(1, Math.Min(value, 10000)); }
        }

        // The connection for this port, made when first needed.
        protected RocClient Connect(int port)
        {
            if (client != null && client.BridgePort == port)
            {
                return client;
            }
            Disconnect();
            client = new RocClient(port);
            client.Received = OnReceived;
            client.ConnectedChanged = RequestStatus;
            client.Tick = OnClientTick;
            return client;
        }

        protected void Disconnect()
        {
            RocClient old = client;
            client = null;
            if (old != null)
            {
                old.Received = null;
                old.ConnectedChanged = null;
                old.Tick = null;
                old.Dispose();
            }
        }

        // Network thread.
        private void OnReceived(OscMessage message)
        {
            if (message.Address == "/roc/error")
            {
                lock (errorGate)
                {
                    lastError = message.Arguments.Count > 0 ? Convert.ToString(message.Arguments[0]) : "roc osc refused a message";
                }
                RequestStatus();
                return;
            }
            OnMessage(message);
        }

        // Network thread.  A message that is not /roc/error or /roc/pong.
        protected virtual void OnMessage(OscMessage message)
        {
        }

        // What roc osc refused stays on the component until it is forgotten:
        // by a ROC Send when it sends again, by a ROC Receive when a message
        // arrives.
        protected void ForgetError()
        {
            lock (errorGate)
            {
                lastError = null;
            }
        }

        // The warnings a component carries about roc osc: whether it answers,
        // and what it last refused.  Called while the component is solved,
        // and by RefreshStatus in between.
        protected void ReportStatus(RocClient connection)
        {
            if (!connection.Connected)
            {
                AddRuntimeMessage(
                    GH_RuntimeMessageLevel.Warning,
                    "No answer from roc osc on port " + connection.BridgePort + ". Start it with:  roc osc");
            }
            string error;
            lock (errorGate)
            {
                error = lastError;
            }
            if (error != null)
            {
                AddRuntimeMessage(GH_RuntimeMessageLevel.Warning, error);
            }
        }

        // Any thread.  Brings the warnings up to date without a new solution.
        protected void RequestStatus()
        {
            if (Interlocked.Exchange(ref statusPending, 1) == 1)
            {
                return;
            }
            try
            {
                Rhino.RhinoApp.InvokeOnUiThread(new Action(RefreshStatus));
            }
            catch (Exception)
            {
                Interlocked.Exchange(ref statusPending, 0);
            }
        }

        // Rhino's own thread: nothing may leave this method.
        private void RefreshStatus()
        {
            Interlocked.Exchange(ref statusPending, 0);
            try
            {
                RocClient connection = client;
                if (connection == null || Locked)
                {
                    return;
                }
                ClearRuntimeMessages();
                ReportStatus(connection);
                Grasshopper.Instances.InvalidateCanvas();
            }
            catch (Exception)
            {
            }
        }

        // Any thread.  A message has arrived: Grasshopper is to solve this
        // component again, at most once per UpdateInterval however many
        // messages arrive.
        //
        // The solution is started here, from Rhino's own thread, and not left
        // to GH_Document.ScheduleSolution.  In Grasshopper 1.0.0007 a solution
        // scheduled while the Grasshopper window was closed never ran, and no
        // scheduled solution of that document ran afterwards either, also
        // with the window open again.  While Grasshopper cannot solve (window
        // closed, solver switched off, a solution running) nothing is asked
        // of it; the message is kept, and the connection asks again every two
        // seconds.
        protected void RequestUpdate()
        {
            dirty = true;
            QueueUpdate();
        }

        // What a ROC Receive calls when it is solved: its latest message is
        // on its outputs now, whatever made Grasshopper solve it.
        protected void MarkShown()
        {
            dirty = false;
        }

        private void QueueUpdate()
        {
            if (Locked)
            {
                return;     // a disabled component is not solved
            }
            if (Interlocked.Exchange(ref updateQueued, 1) == 1)
            {
                return;
            }
            try
            {
                Rhino.RhinoApp.InvokeOnUiThread(new Action(UpdateOnUiThread));
            }
            catch (Exception)
            {
                Interlocked.Exchange(ref updateQueued, 0);
            }
        }

        // Rhino's own thread: nothing may leave this method.
        private void UpdateOnUiThread()
        {
            Interlocked.Exchange(ref updateQueued, 0);
            try
            {
                if (!dirty || Locked)
                {
                    return;
                }
                GH_Document document = OnPingDocument();
                if (document == null || !document.Enabled || !GH_Document.EnableSolutions ||
                    document.SolutionState == GH_ProcessStep.Process)
                {
                    return;     // not now; asked again by the next message or by OnClientTick
                }
                long now = DateTime.UtcNow.Ticks;
                long early = lastUpdateTicks + (long)updateInterval * TimeSpan.TicksPerMillisecond - now;
                if (early > 0)
                {
                    Later((int)(early / TimeSpan.TicksPerMillisecond) + 1);
                    return;
                }
                lastUpdateTicks = now;
                dirty = false;
                ExpireSolution(true);
            }
            catch (Exception)
            {
            }
        }

        // Asks again in a moment, when the interval has passed.
        private void Later(int milliseconds)
        {
            if (Interlocked.Exchange(ref laterArmed, 1) == 1)
            {
                return;
            }
            try
            {
                System.Threading.Timer timer = null;
                timer = new System.Threading.Timer(
                    delegate
                    {
                        // A timer thread: nothing may leave this either.
                        try
                        {
                            Interlocked.Exchange(ref laterArmed, 0);
                            System.Threading.Timer mine = timer;
                            if (mine != null)
                            {
                                mine.Dispose();
                            }
                            QueueUpdate();
                        }
                        catch (Exception)
                        {
                        }
                    },
                    null, milliseconds, Timeout.Infinite);
            }
            catch (Exception)
            {
                Interlocked.Exchange(ref laterArmed, 0);
            }
        }

        // Network thread, every two seconds: a message that could not be
        // shown yet is tried again.
        private void OnClientTick()
        {
            if (dirty)
            {
                QueueUpdate();
            }
        }

        // The socket and its thread end with the component.
        public override void RemovedFromDocument(GH_Document document)
        {
            Disconnect();
            base.RemovedFromDocument(document);
        }

        // A document in the background keeps its connection; a closed one does not.
        public override void DocumentContextChanged(GH_Document document, GH_DocumentContext context)
        {
            if (context == GH_DocumentContext.Close)
            {
                Disconnect();
            }
            base.DocumentContextChanged(document, context);
        }

        protected const int MaxTopicLength = 255;       // what roc osc takes
        protected const string TopicRule = "A topic starts with a slash, has no spaces and at most 255 characters, like /my/topic.";

        protected static bool ValidTopic(string topic)
        {
            return topic != null && topic.Length > 1 && topic.Length <= MaxTopicLength &&
                   topic[0] == '/' && topic.IndexOf(' ') < 0;
        }

        protected static bool ValidPort(int port)
        {
            return port >= 1 && port <= 65535;
        }
    }
}
