// printer_node.hpp — "roc printer": a path that arrives live on a topic, to
// a 3D printer.  Only a simulated printer so far.

#ifndef ROC_TOOL__PRINTER_NODE_HPP_
#define ROC_TOOL__PRINTER_NODE_HPP_

#include <string>
#include <vector>

namespace roc
{
namespace tool
{

// `arguments` is everything after "roc printer".  Runs until Ctrl-C and
// returns the exit code of the program.  rclcpp must be initialised.
int run_printer(const std::vector<std::string> & arguments);

}  // namespace tool
}  // namespace roc

#endif  // ROC_TOOL__PRINTER_NODE_HPP_
