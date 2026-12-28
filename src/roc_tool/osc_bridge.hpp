// osc_bridge.hpp — "roc osc": Open Sound Control over UDP <-> ROS topics.
//
// The way onto the ROS graph for programs that cannot load ROC themselves
// but can send a UDP packet: Ableton Live (through AbletonOSC), Grasshopper,
// Blender, Max, TouchDesigner, a script.  See osc_bridge.cpp for the
// protocol and README "Connections" for how to use it.

#ifndef ROC_TOOL__OSC_BRIDGE_HPP_
#define ROC_TOOL__OSC_BRIDGE_HPP_

#include <string>
#include <vector>

namespace roc
{
namespace tool
{

// `arguments` is everything after "roc osc".  Runs until Ctrl-C and returns
// the exit code of the program.  rclcpp must be initialised.
int run_osc_bridge(const std::vector<std::string> & arguments);

void osc_usage();

}  // namespace tool
}  // namespace roc

#endif  // ROC_TOOL__OSC_BRIDGE_HPP_
