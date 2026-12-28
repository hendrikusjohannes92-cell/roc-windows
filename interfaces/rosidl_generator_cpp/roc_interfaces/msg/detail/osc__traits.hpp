// generated from rosidl_generator_cpp/resource/idl__traits.hpp.em
// with input from roc_interfaces:msg/Osc.idl
// generated code does not contain a copyright notice

// IWYU pragma: private, include "roc_interfaces/msg/osc.hpp"


#ifndef ROC_INTERFACES__MSG__DETAIL__OSC__TRAITS_HPP_
#define ROC_INTERFACES__MSG__DETAIL__OSC__TRAITS_HPP_

#include <stdint.h>

#include <sstream>
#include <string>
#include <type_traits>

#include "roc_interfaces/msg/detail/osc__struct.hpp"
#include "rosidl_runtime_cpp/traits.hpp"

namespace roc_interfaces
{

namespace msg
{

inline void to_flow_style_yaml(
  const Osc & msg,
  std::ostream & out)
{
  out << "{";
  // member: address
  {
    out << "address: ";
    rosidl_generator_traits::value_to_yaml(msg.address, out);
    out << ", ";
  }

  // member: types
  {
    out << "types: ";
    rosidl_generator_traits::value_to_yaml(msg.types, out);
    out << ", ";
  }

  // member: numbers
  {
    if (msg.numbers.size() == 0) {
      out << "numbers: []";
    } else {
      out << "numbers: [";
      size_t pending_items = msg.numbers.size();
      for (auto item : msg.numbers) {
        rosidl_generator_traits::value_to_yaml(item, out);
        if (--pending_items > 0) {
          out << ", ";
        }
      }
      out << "]";
    }
    out << ", ";
  }

  // member: strings
  {
    if (msg.strings.size() == 0) {
      out << "strings: []";
    } else {
      out << "strings: [";
      size_t pending_items = msg.strings.size();
      for (auto item : msg.strings) {
        rosidl_generator_traits::value_to_yaml(item, out);
        if (--pending_items > 0) {
          out << ", ";
        }
      }
      out << "]";
    }
  }
  out << "}";
}  // NOLINT(readability/fn_size)

inline void to_block_style_yaml(
  const Osc & msg,
  std::ostream & out, size_t indentation = 0)
{
  // member: address
  {
    if (indentation > 0) {
      out << std::string(indentation, ' ');
    }
    out << "address: ";
    rosidl_generator_traits::value_to_yaml(msg.address, out);
    out << "\n";
  }

  // member: types
  {
    if (indentation > 0) {
      out << std::string(indentation, ' ');
    }
    out << "types: ";
    rosidl_generator_traits::value_to_yaml(msg.types, out);
    out << "\n";
  }

  // member: numbers
  {
    if (indentation > 0) {
      out << std::string(indentation, ' ');
    }
    if (msg.numbers.size() == 0) {
      out << "numbers: []\n";
    } else {
      out << "numbers:\n";
      for (auto item : msg.numbers) {
        if (indentation > 0) {
          out << std::string(indentation, ' ');
        }
        out << "- ";
        rosidl_generator_traits::value_to_yaml(item, out);
        out << "\n";
      }
    }
  }

  // member: strings
  {
    if (indentation > 0) {
      out << std::string(indentation, ' ');
    }
    if (msg.strings.size() == 0) {
      out << "strings: []\n";
    } else {
      out << "strings:\n";
      for (auto item : msg.strings) {
        if (indentation > 0) {
          out << std::string(indentation, ' ');
        }
        out << "- ";
        rosidl_generator_traits::value_to_yaml(item, out);
        out << "\n";
      }
    }
  }
}  // NOLINT(readability/fn_size)

inline std::string to_yaml(const Osc & msg, bool use_flow_style = false)
{
  std::ostringstream out;
  if (use_flow_style) {
    to_flow_style_yaml(msg, out);
  } else {
    to_block_style_yaml(msg, out);
  }
  return out.str();
}

}  // namespace msg

}  // namespace roc_interfaces

namespace rosidl_generator_traits
{

[[deprecated("use roc_interfaces::msg::to_block_style_yaml() instead")]]
inline void to_yaml(
  const roc_interfaces::msg::Osc & msg,
  std::ostream & out, size_t indentation = 0)
{
  roc_interfaces::msg::to_block_style_yaml(msg, out, indentation);
}

[[deprecated("use roc_interfaces::msg::to_yaml() instead")]]
inline std::string to_yaml(const roc_interfaces::msg::Osc & msg)
{
  return roc_interfaces::msg::to_yaml(msg);
}

template<>
inline const char * data_type<roc_interfaces::msg::Osc>()
{
  return "roc_interfaces::msg::Osc";
}

template<>
inline const char * name<roc_interfaces::msg::Osc>()
{
  return "roc_interfaces/msg/Osc";
}

template<>
struct has_fixed_size<roc_interfaces::msg::Osc>
  : std::integral_constant<bool, false> {};

template<>
struct has_bounded_size<roc_interfaces::msg::Osc>
  : std::integral_constant<bool, false> {};

template<>
struct is_message<roc_interfaces::msg::Osc>
  : std::true_type {};

}  // namespace rosidl_generator_traits

#endif  // ROC_INTERFACES__MSG__DETAIL__OSC__TRAITS_HPP_
