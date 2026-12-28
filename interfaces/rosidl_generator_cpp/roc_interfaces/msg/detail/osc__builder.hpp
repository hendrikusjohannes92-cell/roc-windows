// generated from rosidl_generator_cpp/resource/idl__builder.hpp.em
// with input from roc_interfaces:msg/Osc.idl
// generated code does not contain a copyright notice

// IWYU pragma: private, include "roc_interfaces/msg/osc.hpp"


#ifndef ROC_INTERFACES__MSG__DETAIL__OSC__BUILDER_HPP_
#define ROC_INTERFACES__MSG__DETAIL__OSC__BUILDER_HPP_

#include <algorithm>
#include <utility>

#include "roc_interfaces/msg/detail/osc__struct.hpp"
#include "rosidl_runtime_cpp/message_initialization.hpp"


namespace roc_interfaces
{

namespace msg
{

namespace builder
{

class Init_Osc_strings
{
public:
  explicit Init_Osc_strings(::roc_interfaces::msg::Osc & msg)
  : msg_(msg)
  {}
  ::roc_interfaces::msg::Osc strings(::roc_interfaces::msg::Osc::_strings_type arg)
  {
    msg_.strings = std::move(arg);
    return std::move(msg_);
  }

private:
  ::roc_interfaces::msg::Osc msg_;
};

class Init_Osc_numbers
{
public:
  explicit Init_Osc_numbers(::roc_interfaces::msg::Osc & msg)
  : msg_(msg)
  {}
  Init_Osc_strings numbers(::roc_interfaces::msg::Osc::_numbers_type arg)
  {
    msg_.numbers = std::move(arg);
    return Init_Osc_strings(msg_);
  }

private:
  ::roc_interfaces::msg::Osc msg_;
};

class Init_Osc_types
{
public:
  explicit Init_Osc_types(::roc_interfaces::msg::Osc & msg)
  : msg_(msg)
  {}
  Init_Osc_numbers types(::roc_interfaces::msg::Osc::_types_type arg)
  {
    msg_.types = std::move(arg);
    return Init_Osc_numbers(msg_);
  }

private:
  ::roc_interfaces::msg::Osc msg_;
};

class Init_Osc_address
{
public:
  Init_Osc_address()
  : msg_(::rosidl_runtime_cpp::MessageInitialization::SKIP)
  {}
  Init_Osc_types address(::roc_interfaces::msg::Osc::_address_type arg)
  {
    msg_.address = std::move(arg);
    return Init_Osc_types(msg_);
  }

private:
  ::roc_interfaces::msg::Osc msg_;
};

}  // namespace builder

}  // namespace msg

template<typename MessageType>
auto build();

template<>
inline
auto build<::roc_interfaces::msg::Osc>()
{
  return roc_interfaces::msg::builder::Init_Osc_address();
}

}  // namespace roc_interfaces

#endif  // ROC_INTERFACES__MSG__DETAIL__OSC__BUILDER_HPP_
