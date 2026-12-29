// What Grasshopper shows about this plugin, and the two component icons.

using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using Grasshopper.Kernel;

namespace Roc.Gh
{
    public class RocInfo : GH_AssemblyInfo
    {
        public override string Name { get { return "ROC"; } }
        public override string Description
        {
            get { return "ROS topics in Grasshopper, through the roc osc bridge of ROC."; }
        }
        public override Guid Id { get { return new Guid("6f0d2c5e-8a4b-4e37-9d1c-2b7a5f3e9c41"); } }
        public override string AuthorName { get { return "Studio Drikus"; } }
        public override string AuthorContact { get { return ""; } }
        public override string Version { get { return "0.3.1"; } }
        public override Bitmap Icon { get { return Icons.Receive; } }
    }

    internal static class Icons
    {
        private static Bitmap send;
        private static Bitmap receive;

        public static Bitmap Send { get { return send ?? (send = Draw(true)); } }
        public static Bitmap Receive { get { return receive ?? (receive = Draw(false)); } }

        // A dark disc with an arrow leaving it (send) or entering it (receive).
        private static Bitmap Draw(bool outgoing)
        {
            var bitmap = new Bitmap(24, 24);
            using (Graphics graphics = Graphics.FromImage(bitmap))
            {
                graphics.SmoothingMode = SmoothingMode.AntiAlias;
                graphics.Clear(Color.Transparent);
                using (var disc = new SolidBrush(Color.FromArgb(45, 45, 48)))
                {
                    graphics.FillEllipse(disc, 2, 2, 20, 20);
                }
                using (var pen = new Pen(Color.White, 2.2f))
                {
                    pen.StartCap = LineCap.Round;
                    pen.EndCap = LineCap.Round;
                    graphics.DrawLine(pen, 7, 12, 17, 12);
                    int tip = outgoing ? 17 : 7;
                    int back = outgoing ? 13 : 11;
                    graphics.DrawLine(pen, tip, 12, back, 8);
                    graphics.DrawLine(pen, tip, 12, back, 16);
                }
            }
            return bitmap;
        }
    }
}
