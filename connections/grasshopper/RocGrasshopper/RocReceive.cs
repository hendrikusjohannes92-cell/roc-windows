// ROC Receive: the latest message of a ROS topic, as numbers and texts.

using System;
using System.Collections.Generic;
using Grasshopper.Kernel;

namespace Roc.Gh
{
    public class RocReceive : RocComponent
    {
        private readonly object gate = new object();
        private OscMessage latest;
        private int count;
        private string topic;
        private RocClient askedOn;      // the connection the topic was asked for on

        public RocReceive()
            : base("ROC Receive", "Receive",
                   "The latest message of a ROS topic. The fields of the message arrive in the order " +
                   "the message type declares them: numbers in Numbers, texts in Texts. " +
                   "Needs roc osc running on this computer.")
        {
        }

        public override Guid ComponentGuid { get { return new Guid("b3a1f6d2-4c7e-4f0a-8e55-1d9c6a2b7f13"); } }
        protected override System.Drawing.Bitmap Icon { get { return Icons.Receive; } }
        public override GH_Exposure Exposure { get { return GH_Exposure.primary; } }

        protected override void RegisterInputParams(GH_InputParamManager pManager)
        {
            pManager.AddTextParameter("Topic", "T", "The topic, like /chatter or /live/song/get/tempo.", GH_ParamAccess.item);
            pManager.AddBooleanParameter("Active", "A", "False stops listening.", GH_ParamAccess.item, true);
            pManager.AddIntegerParameter("Interval", "I", "The least time between two updates, in milliseconds. Messages in between are skipped.", GH_ParamAccess.item, 50);
            pManager.AddIntegerParameter("Port", "P", "The UDP port of roc osc.", GH_ParamAccess.item, RocClient.DefaultPort);
        }

        protected override void RegisterOutputParams(GH_OutputParamManager pManager)
        {
            pManager.AddNumberParameter("Numbers", "N", "The numbers of the latest message, in order. True and false are 1 and 0.", GH_ParamAccess.list);
            pManager.AddTextParameter("Texts", "S", "The texts of the latest message, in order.", GH_ParamAccess.list);
            pManager.AddIntegerParameter("Count", "C", "How many messages have arrived.", GH_ParamAccess.item);
        }

        protected override void SolveInstance(IGH_DataAccess DA)
        {
            string wanted = null;
            bool active = true;
            int interval = 50;
            int port = RocClient.DefaultPort;
            if (DA.Iteration > 0)
            {
                // A list of topics would make the component ask for each in
                // turn and keep the last only.
                AddRuntimeMessage(GH_RuntimeMessageLevel.Warning, "One topic for each ROC Receive; only the first is listened to.");
                return;
            }
            if (!DA.GetData(0, ref wanted))
            {
                return;
            }
            DA.GetData(1, ref active);
            DA.GetData(2, ref interval);
            DA.GetData(3, ref port);
            wanted = wanted.Trim();

            if (!active)
            {
                Disconnect();
                AddRuntimeMessage(GH_RuntimeMessageLevel.Remark, "Not listening.");
                Message = "off";
                return;
            }
            if (!ValidTopic(wanted))
            {
                Disconnect();
                AddRuntimeMessage(GH_RuntimeMessageLevel.Error, TopicRule);
                return;
            }
            if (!ValidPort(port))
            {
                Disconnect();
                AddRuntimeMessage(GH_RuntimeMessageLevel.Error, "The port goes from 1 to 65535.");
                return;
            }
            UpdateInterval = interval;

            // Ask for the topic when it changed, and when the connection is a
            // new one: after another port, or after the component came back.
            RocClient connection = Connect(port);
            string previous;
            lock (gate)
            {
                previous = topic;
                if (previous != wanted)
                {
                    topic = wanted;
                    latest = null;
                    count = 0;
                }
            }
            if (previous != wanted)
            {
                ForgetError();
            }
            if (previous != wanted || !ReferenceEquals(connection, askedOn))
            {
                if (previous != null && previous != wanted && ReferenceEquals(connection, askedOn))
                {
                    connection.Unsubscribe(previous);
                }
                connection.Subscribe(wanted);
                askedOn = connection;
            }

            OscMessage message;
            int arrived;
            MarkShown();        // before the message is read: one that arrives after this asks again
            lock (gate)
            {
                message = latest;
                arrived = count;
            }
            var numbers = new List<double>();
            var texts = new List<string>();
            if (message != null)
            {
                foreach (object argument in message.Arguments)
                {
                    if (argument is string) { texts.Add((string)argument); }
                    else if (argument is bool) { numbers.Add((bool)argument ? 1.0 : 0.0); }
                    else { numbers.Add(Convert.ToDouble(argument)); }
                }
            }
            DA.SetDataList(0, numbers);
            DA.SetDataList(1, texts);
            DA.SetData(2, arrived);

            ReportStatus(connection);
            Message = arrived == 0 ? "waiting" : arrived.ToString();
        }

        // Network thread.
        protected override void OnMessage(OscMessage message)
        {
            lock (gate)
            {
                if (message.Address != topic)
                {
                    return;
                }
                latest = message;
                ++count;
            }
            ForgetError();      // the topic arrives, so what was refused is behind us
            RequestUpdate();
        }
    }
}
