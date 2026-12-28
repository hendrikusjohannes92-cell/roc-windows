// ROC Send: publishes numbers and texts on a ROS topic.

using System;
using System.Collections.Generic;
using Grasshopper.Kernel;

namespace Roc.Gh
{
    public class RocSend : RocComponent
    {
        private int sent;

        public RocSend()
            : base("ROC Send", "Send",
                   "Publishes on a ROS topic each time the component is solved. Without a type, numbers alone " +
                   "become a std_msgs/Float64MultiArray and one text a std_msgs/String. With a type, " +
                   "the values fill the fields of that message in the order the type declares them. " +
                   "Needs roc osc running on this computer.")
        {
        }

        public override Guid ComponentGuid { get { return new Guid("e7c4a9b0-2d5f-4b61-a3f8-5c0e1d7b9a26"); } }
        protected override System.Drawing.Bitmap Icon { get { return Icons.Send; } }
        public override GH_Exposure Exposure { get { return GH_Exposure.primary; } }

        protected override void RegisterInputParams(GH_InputParamManager pManager)
        {
            pManager.AddTextParameter("Topic", "T", "The topic, like /my/topic or /live/song/set/tempo.", GH_ParamAccess.item);
            pManager.AddNumberParameter("Numbers", "N", "The numbers to send, in order. Whole numbers are sent as integers.", GH_ParamAccess.list);
            pManager.AddTextParameter("Texts", "S", "The texts to send, after the numbers.", GH_ParamAccess.list);
            pManager.AddTextParameter("Type", "Ty", "Optional message type, like geometry_msgs/msg/Twist.", GH_ParamAccess.item, "");
            pManager.AddBooleanParameter("Send", "Se", "False sends nothing.", GH_ParamAccess.item, true);
            pManager.AddIntegerParameter("Port", "P", "The UDP port of roc osc.", GH_ParamAccess.item, RocClient.DefaultPort);
            pManager[1].Optional = true;
            pManager[2].Optional = true;
        }

        protected override void RegisterOutputParams(GH_OutputParamManager pManager)
        {
            pManager.AddIntegerParameter("Sent", "C", "How many messages have been sent.", GH_ParamAccess.item);
        }

        protected override void SolveInstance(IGH_DataAccess DA)
        {
            string topic = null;
            var numbers = new List<double>();
            var texts = new List<string>();
            string type = "";
            bool send = true;
            int port = RocClient.DefaultPort;
            if (!DA.GetData(0, ref topic))
            {
                return;
            }
            DA.GetDataList(1, numbers);
            DA.GetDataList(2, texts);
            DA.GetData(3, ref type);
            DA.GetData(4, ref send);
            DA.GetData(5, ref port);
            topic = topic.Trim();
            type = (type ?? "").Trim();

            if (!ValidTopic(topic))
            {
                AddRuntimeMessage(GH_RuntimeMessageLevel.Error, TopicRule);
                return;
            }
            if (!ValidPort(port))
            {
                AddRuntimeMessage(GH_RuntimeMessageLevel.Error, "The port goes from 1 to 65535.");
                return;
            }

            RocClient connection = Connect(port);

            // An input that is wired but has no values yet holds the message
            // back.  Without this a ROC Send behind a ROC Receive would send
            // an empty message before the first one arrived, and an empty
            // message gives a new topic the type for numbers.  With nothing
            // wired to Numbers and Texts an empty message is what is meant,
            // as for /live/song/start_playing.
            bool waiting = (Params.Input[1].SourceCount > 0 && numbers.Count == 0) ||
                           (Params.Input[2].SourceCount > 0 && texts.Count == 0);
            if (send && waiting)
            {
                AddRuntimeMessage(GH_RuntimeMessageLevel.Remark, "Nothing sent: an input that is wired has no values yet.");
            }
            else if (send)
            {
                var values = new List<object>(numbers.Count + texts.Count);
                foreach (double number in numbers)
                {
                    values.Add(Osc.Number(number));
                }
                foreach (string text in texts)
                {
                    values.Add(text ?? "");
                }
                try
                {
                    ForgetError();      // what roc osc says about this message comes after it
                    connection.Publish(topic, type, values);
                    ++sent;
                }
                catch (ArgumentException error)
                {
                    AddRuntimeMessage(GH_RuntimeMessageLevel.Error, error.Message);
                }
            }
            DA.SetData(0, sent);

            ReportStatus(connection);
            Message = !send ? "off" : waiting ? "waiting" : sent.ToString();
        }
    }
}
