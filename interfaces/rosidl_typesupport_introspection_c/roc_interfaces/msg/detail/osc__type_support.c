// generated from rosidl_typesupport_introspection_c/resource/idl__type_support.c.em
// with input from roc_interfaces:msg/Osc.idl
// generated code does not contain a copyright notice

#include <stddef.h>
#include "roc_interfaces/msg/detail/osc__rosidl_typesupport_introspection_c.h"
#include "roc_interfaces/msg/rosidl_typesupport_introspection_c__visibility_control.h"
#include "rosidl_typesupport_introspection_c/field_types.h"
#include "rosidl_typesupport_introspection_c/identifier.h"
#include "rosidl_typesupport_introspection_c/message_introspection.h"
#include "roc_interfaces/msg/detail/osc__functions.h"
#include "roc_interfaces/msg/detail/osc__struct.h"


// Include directives for member types
// Member `address`
// Member `types`
// Member `strings`
#include "rosidl_runtime_c/string_functions.h"
// Member `numbers`
#include "rosidl_runtime_c/primitives_sequence_functions.h"

#ifdef __cplusplus
extern "C"
{
#endif

void roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__Osc_init_function(
  void * message_memory, enum rosidl_runtime_c__message_initialization _init)
{
  // TODO(karsten1987): initializers are not yet implemented for typesupport c
  // see https://github.com/ros2/ros2/issues/397
  (void) _init;
  roc_interfaces__msg__Osc__init(message_memory);
}

void roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__Osc_fini_function(void * message_memory)
{
  roc_interfaces__msg__Osc__fini(message_memory);
}

size_t roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__size_function__Osc__numbers(
  const void * untyped_member)
{
  const rosidl_runtime_c__double__Sequence * member =
    (const rosidl_runtime_c__double__Sequence *)(untyped_member);
  return member->size;
}

const void * roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__get_const_function__Osc__numbers(
  const void * untyped_member, size_t index)
{
  const rosidl_runtime_c__double__Sequence * member =
    (const rosidl_runtime_c__double__Sequence *)(untyped_member);
  return &member->data[index];
}

void * roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__get_function__Osc__numbers(
  void * untyped_member, size_t index)
{
  rosidl_runtime_c__double__Sequence * member =
    (rosidl_runtime_c__double__Sequence *)(untyped_member);
  return &member->data[index];
}

void roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__fetch_function__Osc__numbers(
  const void * untyped_member, size_t index, void * untyped_value)
{
  const double * item =
    ((const double *)
    roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__get_const_function__Osc__numbers(untyped_member, index));
  double * value =
    (double *)(untyped_value);
  *value = *item;
}

void roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__assign_function__Osc__numbers(
  void * untyped_member, size_t index, const void * untyped_value)
{
  double * item =
    ((double *)
    roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__get_function__Osc__numbers(untyped_member, index));
  const double * value =
    (const double *)(untyped_value);
  *item = *value;
}

bool roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__resize_function__Osc__numbers(
  void * untyped_member, size_t size)
{
  rosidl_runtime_c__double__Sequence * member =
    (rosidl_runtime_c__double__Sequence *)(untyped_member);
  rosidl_runtime_c__double__Sequence__fini(member);
  return rosidl_runtime_c__double__Sequence__init(member, size);
}

size_t roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__size_function__Osc__strings(
  const void * untyped_member)
{
  const rosidl_runtime_c__String__Sequence * member =
    (const rosidl_runtime_c__String__Sequence *)(untyped_member);
  return member->size;
}

const void * roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__get_const_function__Osc__strings(
  const void * untyped_member, size_t index)
{
  const rosidl_runtime_c__String__Sequence * member =
    (const rosidl_runtime_c__String__Sequence *)(untyped_member);
  return &member->data[index];
}

void * roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__get_function__Osc__strings(
  void * untyped_member, size_t index)
{
  rosidl_runtime_c__String__Sequence * member =
    (rosidl_runtime_c__String__Sequence *)(untyped_member);
  return &member->data[index];
}

void roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__fetch_function__Osc__strings(
  const void * untyped_member, size_t index, void * untyped_value)
{
  const rosidl_runtime_c__String * item =
    ((const rosidl_runtime_c__String *)
    roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__get_const_function__Osc__strings(untyped_member, index));
  rosidl_runtime_c__String * value =
    (rosidl_runtime_c__String *)(untyped_value);
  *value = *item;
}

void roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__assign_function__Osc__strings(
  void * untyped_member, size_t index, const void * untyped_value)
{
  rosidl_runtime_c__String * item =
    ((rosidl_runtime_c__String *)
    roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__get_function__Osc__strings(untyped_member, index));
  const rosidl_runtime_c__String * value =
    (const rosidl_runtime_c__String *)(untyped_value);
  *item = *value;
}

bool roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__resize_function__Osc__strings(
  void * untyped_member, size_t size)
{
  rosidl_runtime_c__String__Sequence * member =
    (rosidl_runtime_c__String__Sequence *)(untyped_member);
  rosidl_runtime_c__String__Sequence__fini(member);
  return rosidl_runtime_c__String__Sequence__init(member, size);
}

static rosidl_typesupport_introspection_c__MessageMember roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__Osc_message_member_array[4] = {
  {
    "address",  // name
    rosidl_typesupport_introspection_c__ROS_TYPE_STRING,  // type
    0,  // upper bound of string
    NULL,  // members of sub message
    false,  // is key
    false,  // is array
    0,  // array size
    false,  // is upper bound
    offsetof(roc_interfaces__msg__Osc, address),  // bytes offset in struct
    NULL,  // default value
    NULL,  // size() function pointer
    NULL,  // get_const(index) function pointer
    NULL,  // get(index) function pointer
    NULL,  // fetch(index, &value) function pointer
    NULL,  // assign(index, value) function pointer
    NULL  // resize(index) function pointer
  },
  {
    "types",  // name
    rosidl_typesupport_introspection_c__ROS_TYPE_STRING,  // type
    0,  // upper bound of string
    NULL,  // members of sub message
    false,  // is key
    false,  // is array
    0,  // array size
    false,  // is upper bound
    offsetof(roc_interfaces__msg__Osc, types),  // bytes offset in struct
    NULL,  // default value
    NULL,  // size() function pointer
    NULL,  // get_const(index) function pointer
    NULL,  // get(index) function pointer
    NULL,  // fetch(index, &value) function pointer
    NULL,  // assign(index, value) function pointer
    NULL  // resize(index) function pointer
  },
  {
    "numbers",  // name
    rosidl_typesupport_introspection_c__ROS_TYPE_DOUBLE,  // type
    0,  // upper bound of string
    NULL,  // members of sub message
    false,  // is key
    true,  // is array
    0,  // array size
    false,  // is upper bound
    offsetof(roc_interfaces__msg__Osc, numbers),  // bytes offset in struct
    NULL,  // default value
    roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__size_function__Osc__numbers,  // size() function pointer
    roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__get_const_function__Osc__numbers,  // get_const(index) function pointer
    roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__get_function__Osc__numbers,  // get(index) function pointer
    roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__fetch_function__Osc__numbers,  // fetch(index, &value) function pointer
    roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__assign_function__Osc__numbers,  // assign(index, value) function pointer
    roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__resize_function__Osc__numbers  // resize(index) function pointer
  },
  {
    "strings",  // name
    rosidl_typesupport_introspection_c__ROS_TYPE_STRING,  // type
    0,  // upper bound of string
    NULL,  // members of sub message
    false,  // is key
    true,  // is array
    0,  // array size
    false,  // is upper bound
    offsetof(roc_interfaces__msg__Osc, strings),  // bytes offset in struct
    NULL,  // default value
    roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__size_function__Osc__strings,  // size() function pointer
    roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__get_const_function__Osc__strings,  // get_const(index) function pointer
    roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__get_function__Osc__strings,  // get(index) function pointer
    roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__fetch_function__Osc__strings,  // fetch(index, &value) function pointer
    roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__assign_function__Osc__strings,  // assign(index, value) function pointer
    roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__resize_function__Osc__strings  // resize(index) function pointer
  }
};

static const rosidl_typesupport_introspection_c__MessageMembers roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__Osc_message_members = {
  "roc_interfaces__msg",  // message namespace
  "Osc",  // message name
  4,  // number of fields
  sizeof(roc_interfaces__msg__Osc),
  false,  // has_any_key_member_
  roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__Osc_message_member_array,  // message members
  roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__Osc_init_function,  // function to initialize message memory (memory has to be allocated)
  roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__Osc_fini_function  // function to terminate message instance (will not free memory)
};

// this is not const since it must be initialized on first access
// since C does not allow non-integral compile-time constants
static rosidl_message_type_support_t roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__Osc_message_type_support_handle = {
  0,
  &roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__Osc_message_members,
  get_message_typesupport_handle_function,
  &roc_interfaces__msg__Osc__get_type_hash,
  &roc_interfaces__msg__Osc__get_type_description,
  &roc_interfaces__msg__Osc__get_type_description_sources,
};

ROSIDL_TYPESUPPORT_INTROSPECTION_C_EXPORT_roc_interfaces
const rosidl_message_type_support_t *
ROSIDL_TYPESUPPORT_INTERFACE__MESSAGE_SYMBOL_NAME(rosidl_typesupport_introspection_c, roc_interfaces, msg, Osc)() {
  if (!roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__Osc_message_type_support_handle.typesupport_identifier) {
    roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__Osc_message_type_support_handle.typesupport_identifier =
      rosidl_typesupport_introspection_c__identifier;
  }
  return &roc_interfaces__msg__Osc__rosidl_typesupport_introspection_c__Osc_message_type_support_handle;
}
#ifdef __cplusplus
}
#endif
