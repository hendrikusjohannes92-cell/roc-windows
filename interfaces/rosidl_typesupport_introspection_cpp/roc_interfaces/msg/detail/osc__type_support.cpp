// generated from rosidl_typesupport_introspection_cpp/resource/idl__type_support.cpp.em
// with input from roc_interfaces:msg/Osc.idl
// generated code does not contain a copyright notice

#include "array"
#include "cstddef"
#include "string"
#include "vector"
#include "rosidl_runtime_c/message_type_support_struct.h"
#include "rosidl_typesupport_cpp/message_type_support.hpp"
#include "rosidl_typesupport_interface/macros.h"
#include "roc_interfaces/msg/detail/osc__functions.h"
#include "roc_interfaces/msg/detail/osc__struct.hpp"
#include "rosidl_typesupport_introspection_cpp/field_types.hpp"
#include "rosidl_typesupport_introspection_cpp/identifier.hpp"
#include "rosidl_typesupport_introspection_cpp/message_introspection.hpp"
#include "rosidl_typesupport_introspection_cpp/message_type_support_decl.hpp"
#include "rosidl_typesupport_introspection_cpp/visibility_control.h"

namespace roc_interfaces
{

namespace msg
{

namespace rosidl_typesupport_introspection_cpp
{

void Osc_init_function(
  void * message_memory, rosidl_runtime_cpp::MessageInitialization _init)
{
  new (message_memory) roc_interfaces::msg::Osc(_init);
}

void Osc_fini_function(void * message_memory)
{
  auto typed_message = static_cast<roc_interfaces::msg::Osc *>(message_memory);
  typed_message->~Osc();
}

size_t size_function__Osc__numbers(const void * untyped_member)
{
  const auto * member = reinterpret_cast<const std::vector<double> *>(untyped_member);
  return member->size();
}

const void * get_const_function__Osc__numbers(const void * untyped_member, size_t index)
{
  const auto & member =
    *reinterpret_cast<const std::vector<double> *>(untyped_member);
  return &member[index];
}

void * get_function__Osc__numbers(void * untyped_member, size_t index)
{
  auto & member =
    *reinterpret_cast<std::vector<double> *>(untyped_member);
  return &member[index];
}

void fetch_function__Osc__numbers(
  const void * untyped_member, size_t index, void * untyped_value)
{
  const auto & item = *reinterpret_cast<const double *>(
    get_const_function__Osc__numbers(untyped_member, index));
  auto & value = *reinterpret_cast<double *>(untyped_value);
  value = item;
}

void assign_function__Osc__numbers(
  void * untyped_member, size_t index, const void * untyped_value)
{
  auto & item = *reinterpret_cast<double *>(
    get_function__Osc__numbers(untyped_member, index));
  const auto & value = *reinterpret_cast<const double *>(untyped_value);
  item = value;
}

void resize_function__Osc__numbers(void * untyped_member, size_t size)
{
  auto * member =
    reinterpret_cast<std::vector<double> *>(untyped_member);
  member->resize(size);
}

size_t size_function__Osc__strings(const void * untyped_member)
{
  const auto * member = reinterpret_cast<const std::vector<std::string> *>(untyped_member);
  return member->size();
}

const void * get_const_function__Osc__strings(const void * untyped_member, size_t index)
{
  const auto & member =
    *reinterpret_cast<const std::vector<std::string> *>(untyped_member);
  return &member[index];
}

void * get_function__Osc__strings(void * untyped_member, size_t index)
{
  auto & member =
    *reinterpret_cast<std::vector<std::string> *>(untyped_member);
  return &member[index];
}

void fetch_function__Osc__strings(
  const void * untyped_member, size_t index, void * untyped_value)
{
  const auto & item = *reinterpret_cast<const std::string *>(
    get_const_function__Osc__strings(untyped_member, index));
  auto & value = *reinterpret_cast<std::string *>(untyped_value);
  value = item;
}

void assign_function__Osc__strings(
  void * untyped_member, size_t index, const void * untyped_value)
{
  auto & item = *reinterpret_cast<std::string *>(
    get_function__Osc__strings(untyped_member, index));
  const auto & value = *reinterpret_cast<const std::string *>(untyped_value);
  item = value;
}

void resize_function__Osc__strings(void * untyped_member, size_t size)
{
  auto * member =
    reinterpret_cast<std::vector<std::string> *>(untyped_member);
  member->resize(size);
}

static const ::rosidl_typesupport_introspection_cpp::MessageMember Osc_message_member_array[4] = {
  {
    "address",  // name
    ::rosidl_typesupport_introspection_cpp::ROS_TYPE_STRING,  // type
    0,  // upper bound of string
    nullptr,  // members of sub message
    false,  // is key
    false,  // is array
    0,  // array size
    false,  // is upper bound
    offsetof(roc_interfaces::msg::Osc, address),  // bytes offset in struct
    nullptr,  // default value
    nullptr,  // size() function pointer
    nullptr,  // get_const(index) function pointer
    nullptr,  // get(index) function pointer
    nullptr,  // fetch(index, &value) function pointer
    nullptr,  // assign(index, value) function pointer
    nullptr  // resize(index) function pointer
  },
  {
    "types",  // name
    ::rosidl_typesupport_introspection_cpp::ROS_TYPE_STRING,  // type
    0,  // upper bound of string
    nullptr,  // members of sub message
    false,  // is key
    false,  // is array
    0,  // array size
    false,  // is upper bound
    offsetof(roc_interfaces::msg::Osc, types),  // bytes offset in struct
    nullptr,  // default value
    nullptr,  // size() function pointer
    nullptr,  // get_const(index) function pointer
    nullptr,  // get(index) function pointer
    nullptr,  // fetch(index, &value) function pointer
    nullptr,  // assign(index, value) function pointer
    nullptr  // resize(index) function pointer
  },
  {
    "numbers",  // name
    ::rosidl_typesupport_introspection_cpp::ROS_TYPE_DOUBLE,  // type
    0,  // upper bound of string
    nullptr,  // members of sub message
    false,  // is key
    true,  // is array
    0,  // array size
    false,  // is upper bound
    offsetof(roc_interfaces::msg::Osc, numbers),  // bytes offset in struct
    nullptr,  // default value
    size_function__Osc__numbers,  // size() function pointer
    get_const_function__Osc__numbers,  // get_const(index) function pointer
    get_function__Osc__numbers,  // get(index) function pointer
    fetch_function__Osc__numbers,  // fetch(index, &value) function pointer
    assign_function__Osc__numbers,  // assign(index, value) function pointer
    resize_function__Osc__numbers  // resize(index) function pointer
  },
  {
    "strings",  // name
    ::rosidl_typesupport_introspection_cpp::ROS_TYPE_STRING,  // type
    0,  // upper bound of string
    nullptr,  // members of sub message
    false,  // is key
    true,  // is array
    0,  // array size
    false,  // is upper bound
    offsetof(roc_interfaces::msg::Osc, strings),  // bytes offset in struct
    nullptr,  // default value
    size_function__Osc__strings,  // size() function pointer
    get_const_function__Osc__strings,  // get_const(index) function pointer
    get_function__Osc__strings,  // get(index) function pointer
    fetch_function__Osc__strings,  // fetch(index, &value) function pointer
    assign_function__Osc__strings,  // assign(index, value) function pointer
    resize_function__Osc__strings  // resize(index) function pointer
  }
};

static const ::rosidl_typesupport_introspection_cpp::MessageMembers Osc_message_members = {
  "roc_interfaces::msg",  // message namespace
  "Osc",  // message name
  4,  // number of fields
  sizeof(roc_interfaces::msg::Osc),
  false,  // has_any_key_member_
  Osc_message_member_array,  // message members
  Osc_init_function,  // function to initialize message memory (memory has to be allocated)
  Osc_fini_function  // function to terminate message instance (will not free memory)
};

static const rosidl_message_type_support_t Osc_message_type_support_handle = {
  ::rosidl_typesupport_introspection_cpp::typesupport_identifier,
  &Osc_message_members,
  get_message_typesupport_handle_function,
  &roc_interfaces__msg__Osc__get_type_hash,
  &roc_interfaces__msg__Osc__get_type_description,
  &roc_interfaces__msg__Osc__get_type_description_sources,
};

}  // namespace rosidl_typesupport_introspection_cpp

}  // namespace msg

}  // namespace roc_interfaces


namespace rosidl_typesupport_introspection_cpp
{

template<>
ROSIDL_TYPESUPPORT_INTROSPECTION_CPP_PUBLIC
const rosidl_message_type_support_t *
get_message_type_support_handle<roc_interfaces::msg::Osc>()
{
  return &::roc_interfaces::msg::rosidl_typesupport_introspection_cpp::Osc_message_type_support_handle;
}

}  // namespace rosidl_typesupport_introspection_cpp

#ifdef __cplusplus
extern "C"
{
#endif

ROSIDL_TYPESUPPORT_INTROSPECTION_CPP_PUBLIC
const rosidl_message_type_support_t *
ROSIDL_TYPESUPPORT_INTERFACE__MESSAGE_SYMBOL_NAME(rosidl_typesupport_introspection_cpp, roc_interfaces, msg, Osc)() {
  return &::roc_interfaces::msg::rosidl_typesupport_introspection_cpp::Osc_message_type_support_handle;
}

#ifdef __cplusplus
}
#endif
