// fields.hpp — a ROS message as a flat list of values, and back.
//
// This is how "roc osc" maps the arguments of an OSC message onto a message
// type it has never seen: field by field, in the order the type declares
// them, nested messages included.
//
//   geometry_msgs/msg/Twist          6 values: linear x y z, angular x y z
//   std_msgs/msg/ColorRGBA           4 values: r, g, b, a
//   std_msgs/msg/Float64MultiArray   any number of values: its data
//
// The rules, in both directions:
//   - A field of type std_msgs/Header takes no values.  When filling, its
//     stamp is set to the time given and its frame_id stays empty.
//   - The layout of a std_msgs MultiArray takes no values.
//   - A sequence (unbounded or bounded array) of numbers or texts takes all
//     values that are left, so it only works as the last field.
//
// Filling only:
//   - Fewer values than fields: the remaining fields keep their defaults.
//     More values than fields: refused.
//   - A whole-number field takes the nearest whole number, limited to the
//     range of its type.  A text field needs a text, a number field a number.
//   - A sequence of messages cannot be filled and stays empty.
//
// Reading only:
//   - A sequence of messages is flattened like everything else.
//   - bool becomes 0 or 1.

#ifndef ROC_TOOL__FIELDS_HPP_
#define ROC_TOOL__FIELDS_HPP_

#include <cstdint>
#include <string>
#include <vector>

#include "osc.hpp"
#include "typesupport.hpp"

namespace roc
{
namespace tool
{

struct Stamp
{
  int32_t sec = 0;
  uint32_t nanosec = 0;
};

// Writes `values` into the fields of `message`.  Returns an empty string on
// success, otherwise the reason the values do not fit; the message may then
// be partly filled and must not be used.
std::string fill_fields(
  const MessageMembers * members, void * message,
  const std::vector<osc::Argument> & values, const Stamp & stamp);

// Appends the fields of `message` to `values`.  Stops and returns false when
// `values` would grow beyond `limit` entries.  With wide_floats, 64 bit
// fields are marked to go out as 64 bit OSC numbers.
bool read_fields(
  const MessageMembers * members, const void * message,
  std::vector<osc::Argument> & values, size_t limit, bool wide_floats);

}  // namespace tool
}  // namespace roc

#endif  // ROC_TOOL__FIELDS_HPP_
